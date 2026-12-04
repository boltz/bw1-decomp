"""Capture revision-verified BW1 Build artifacts using gh."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import re
import subprocess
from zipfile import ZipFile

from symbol_map import WINDOWS

MAX_REPORT = 32 * 1024 * 1024


def api(repository, endpoint):
    return subprocess.check_output(["gh", "api", f"repos/{repository}/actions/{endpoint}"])


def logged_checkout(log):
    # Checkout emits the full Git ID on the line after its own log command.
    # Ignore subsequent commands from the candidate repository.
    matches = re.findall(
        rb"(?m)^[0-9T:.Z-]+ \[command\][^\r\n]*/git log -1 --format=%H\r?\n"
        rb"[0-9T:.Z-]+ ([0-9a-f]{40})\r?$", log,
    )
    return matches[0].decode("ascii") if len(matches) == 1 else None


def checkout_log(repository, job):
    checkout = next(step for step in job["steps"] if step["name"] == "Checkout")
    raw = subprocess.check_output(["gh", "api", "--allow-escape-sequences",
                                  f"repos/{repository}/actions/jobs/{job['id']}/logs"])
    start, end = (checkout[field][:19] for field in ("started_at", "completed_at"))
    lines = (line for line in raw.splitlines() if start <= line[:19].decode("ascii", "ignore") <= end)
    return logged_checkout(b"\n".join(lines))


def build_run(repository, run_id, attempt=None):
    path = f"runs/{run_id}"
    if attempt is not None:
        path += f"/attempts/{attempt}"
    return json.loads(api(repository, path))


def attempt_jobs(repository, run_id, attempt):
    data = json.loads(api(repository, f"runs/{run_id}/attempts/{attempt}/jobs?per_page=100"))
    if data["total_count"] > 100:
        raise ValueError("Too many jobs to identify a unique profile")
    return data["jobs"]


def capture(repository, run_id, checkout, output, attempt=None):
    run = build_run(repository, run_id, attempt)
    event = run["event"]
    if event not in {"push", "pull_request", "merge_group", "workflow_dispatch"} or run["path"] != ".github/workflows/build.yml":
        raise ValueError("Expected a BW1 Build run")
    if (event == "push" and run["head_sha"] != checkout) or run["status"] != "completed":
        raise ValueError("Build run revision differs from the requested checkout, or the run is incomplete")
    attempt = run["run_attempt"]
    jobs = attempt_jobs(repository, run_id, attempt)
    listing = json.loads(api(repository, f"runs/{run_id}/artifacts?per_page=100"))
    if listing["total_count"] > 100:
        raise ValueError("Too many results to identify a unique artifact")
    output.mkdir()

    def profile(version):
        candidates = [job for job in jobs if job["name"] == f"build ({version})"]
        if len(candidates) != 1:
            return version, {"release": "not run", "report": "missing"}
        job = candidates[0]
        steps = {step["name"]: step["conclusion"] for step in job["steps"]}
        if event != "push" and steps.get("Checkout") == "success":
            if checkout_log(repository, job) != checkout:
                raise ValueError(f"Actual checkout did not match the requested revision for {version}")
        release = {"success": "passed", "failure": "failed"}.get(steps.get("Build"), "not run")
        summary = {"release": release, "report": "missing"}
        if any(steps.get(step) != "success" for step in ("Checkout", "Build", "Progress report", "Upload report")):
            return version, summary
        matches = [entry for entry in listing["artifacts"] if entry["name"] == f"{version}_report"
                   and not entry["expired"] and entry["created_at"] >= job["started_at"]]
        if len(matches) != 1:
            return version, summary
        artifact = matches[0]
        if artifact["workflow_run"]["id"] != run_id or artifact["workflow_run"]["head_sha"] != run["head_sha"]:
            raise ValueError(f"Artifact provenance mismatch for {version}")
        blob = api(repository, f"artifacts/{artifact['id']}/zip")
        if artifact["digest"] != "sha256:" + sha256(blob).hexdigest():
            raise ValueError(f"Artifact ZIP digest mismatch for {version}")
        with ZipFile(BytesIO(blob)) as archive:
            entries = archive.infolist()
            if len(entries) != 1 or entries[0].filename != "report.json" or entries[0].file_size > MAX_REPORT:
                raise ValueError(f"Unexpected report ZIP contents for {version}")
            report = archive.read(entries[0])
        (output / f"{version}.json").write_bytes(report)
        summary.update(report="available", sha256=sha256(report).hexdigest(), artifact=artifact["id"])
        return version, summary

    with ThreadPoolExecutor(max_workers=len(WINDOWS)) as executor:
        profiles = dict(executor.map(profile, WINDOWS))
    manifest = {"repository": repository, "checkout": checkout, "event": run["event"],
                "head": run["head_sha"], "run": run_id, "attempt": attempt, "profiles": profiles}
    (output / "manifest.json").write_text(json.dumps(manifest, sort_keys=True, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repository", default="openblack/bw1-decomp")
    parser.add_argument("--run", type=int, required=True)
    parser.add_argument("--checkout", required=True)
    parser.add_argument("--attempt", type=int, help="Exact run attempt, defaults to the latest")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if not re.fullmatch(r"[a-zA-Z0-9_.-]+/[a-zA-Z0-9_.-]+", args.repository) or not re.fullmatch(
            r"[0-9a-f]{40}", args.checkout) or args.run < 1 or (args.attempt is not None and args.attempt < 1):
        parser.error("Expected an owner/repo, a positive run ID, and a full checkout SHA")
    capture(args.repository, args.run, args.checkout, args.output, args.attempt)
