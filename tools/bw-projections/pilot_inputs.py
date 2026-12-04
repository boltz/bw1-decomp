"""Resolve exact revisions for the fork's opt-in review pilot."""
import argparse
import json
from pathlib import Path
import subprocess
import sys

from capture_reports import api, attempt_jobs, build_run, checkout_log
from match_status import commit, positive
from symbol_map import WINDOWS, git_blob


def verified_candidate(repository, pull, run_id, attempt):
    run = build_run(repository, run_id, attempt)
    prs = run.get("pull_requests", [])
    if (
        run.get("path") != ".github/workflows/build.yml"
        or run.get("event") != "pull_request"
        or run.get("status") != "completed"
        or run.get("head_repository", {}).get("full_name") != repository
        or len(prs) != 1
        or prs[0]["number"] != pull
        or not commit(run.get("head_sha"))
    ):
        raise ValueError("Build attempt is outside the selected fork PR")
    jobs = attempt_jobs(repository, run_id, attempt)
    for job in jobs:
        if job["name"] in {f"build ({version})" for version in WINDOWS} and any(
            step["name"] == "Checkout" and step["conclusion"] == "success" for step in job["steps"]
        ):
            checkout = checkout_log(repository, job)
            if not commit(checkout):
                raise ValueError("Build Checkout did not record a unique Git revision")
            return checkout, run["head_sha"]
    raise ValueError("No successful Build Checkout was available")


def find_base_run(repository, base):
    matching = json.loads(api(repository, f"workflows/build.yml/runs?head_sha={base}&status=success&per_page=30"))
    for run in matching["workflow_runs"]:
        if run["event"] not in {"push", "workflow_dispatch"} or run["head_sha"] != base:
            continue
        artifacts = json.loads(api(repository, f"runs/{run['id']}/artifacts?per_page=100"))
        if any(a["name"] in {f"{v}_report" for v in WINDOWS} and not a["expired"] for a in artifacts["artifacts"]):
            return run["id"], run["run_attempt"]
    return None, None


def pilot_pair(repository, pull, run_id, attempt, git_dir):
    checkout, pr_head = verified_candidate(repository, pull, run_id, attempt)
    subprocess.run(["git", "-C", str(git_dir), "fetch", "--no-tags", "--depth=2",
                    f"https://github.com/{repository}.git", checkout], check=True)
    parents = git_blob(git_dir, "show", "--no-patch", "--format=%P", checkout).split()
    if len(parents) != 2 or parents[1] != pr_head or not commit(parents[0]):
        raise ValueError("Tested checkout is not a merge of the expected PR head")
    base = parents[0]
    base_run, base_attempt = find_base_run(repository, base)
    return {"base_sha": base, "candidate_sha": checkout, "base_run": base_run, "base_attempt": base_attempt}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repository", choices=["boltz/bw1-decomp"], required=True)
    parser.add_argument("--pr", type=int, choices=[33], required=True)
    parser.add_argument("--event", type=Path, required=True)
    parser.add_argument("--git-dir", type=Path, required=True)
    args = parser.parse_args()
    run = json.loads(args.event.read_bytes())["workflow_run"]
    run_id, attempt = run["id"], run["run_attempt"]
    if not positive(run_id) or not positive(attempt):
        parser.error("Expected a Build run ID and attempt")
    try:
        pair = pilot_pair(args.repository, args.pr, run_id, attempt, args.git_dir)
        pair.update(candidate_run=run_id, candidate_attempt=attempt)
        print(json.dumps(pair))
    except (ValueError, OSError, KeyError, subprocess.CalledProcessError) as error:
        sys.exit(f"Could not resolve the pilot build: {error}")


if __name__ == "__main__":
    main()
