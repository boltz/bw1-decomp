"""Project report and release-check evidence for one BW1 TU in all Windows profiles."""
import argparse
import ast
from dataclasses import dataclass
from hashlib import sha256
import importlib.util
import json
import math
from pathlib import Path
import re
import sys
import tempfile

from function_identity import revision_renames
from symbol_map import NAME, POLICY_REV, SAFE_LABEL, SECTION, UPSTREAM, WINDOWS, InputError
from symbol_map import git_blob, relative_name, resolve_revision, split_gaps

sys.path.insert(0, str(UPSTREAM))
spec = importlib.util.spec_from_file_location("decomp_regress", UPSTREAM / "decomp-regress.py")
regress = importlib.util.module_from_spec(spec)
spec.loader.exec_module(regress)

OBJDIFF = "3.7.2"
REPORT_VERSION = 2
COUNTERS = ("total_code", "matched_code", "complete_code", "total_data", "matched_data", "complete_data",
            "total_functions", "matched_functions", "total_units", "complete_units")
PERCENTAGES = ("matched_code_percent", "complete_code_percent", "matched_data_percent",
               "complete_data_percent", "matched_functions_percent", "fuzzy_match_percent")
RELEASE = ("passed", "failed", "not run", "unknown")
METRICS = (("Matched code", "matched_code", "total_code"), ("Matched data", "matched_data", "total_data"),
           ("Linked code", "complete_code", "total_code"), ("Linked data", "complete_data", "total_data"),
           ("Matched functions", "matched_functions", "total_functions"))


@dataclass
class Profile:
    state: str
    release: str
    config: str = "unknown"
    unit: dict | None = None
    filtered_functions: int = 0


def digest(value):
    return isinstance(value, str) and bool(re.fullmatch(r"[0-9a-f]{64}", value))


def commit(value):
    return isinstance(value, str) and bool(re.fullmatch(r"[0-9a-f]{40}", value))


def positive(value):
    return type(value) is int and value > 0


def load_manifest(folder, expected):
    data = json.loads((folder / "manifest.json").read_bytes())
    if not commit(expected) or data["checkout"] != expected:
        raise InputError("Manifest checkout does not match the requested BW1 revision")
    if not (positive(data["run"]) and positive(data["attempt"]) and
            data["event"] in {"push", "pull_request", "merge_group", "workflow_dispatch"} and
            isinstance(data["profiles"], dict)):
        raise InputError("Invalid report provenance")
    return data


def count(value):
    if isinstance(value, str) and re.fullmatch(r"[0-9]{1,20}", value):
        value = int(value)
    if type(value) is not int or not 0 <= value < 2**64:
        raise InputError("Invalid report count")
    return value


def score(value):
    if type(value) not in (int, float) or not math.isfinite(value) or not 0 <= value <= 100:
        raise InputError("Invalid report percentage")
    return value


def report_items(unit, field):
    is_function = field == "functions"
    records = []
    omissions = 0
    for item in unit.get(field, []):
        name = item["name"]
        pattern = NAME if is_function else SECTION
        if not pattern.fullmatch(name) or name.startswith(("??_C@", "_??_C@", "__real@")):
            omissions += 1
            continue
        row = {"name": name, "size": count(item.get("size", 0)),
               "fuzzy_match_percent": score(item.get("fuzzy_match_percent", 0))}
        if is_function:
            row["address"] = count(item.get("address", 0))
            virtual = item.get("metadata", {}).get("virtual_address")
            if virtual is not None:
                row["virtual_address"] = count(virtual)
        records.append(row)
    return records, omissions


def unit_report(report, unit_name):
    if type(report["version"]) is not int or report["version"] != REPORT_VERSION:
        raise InputError("Unsupported objdiff report schema")
    selected = [unit for unit in report["units"] if unit["name"] == unit_name]
    if not selected:
        return None, 0
    if len(selected) != 1:
        raise InputError("Report contains ambiguous duplicate TU entries")
    unit = selected[0]
    measures = unit.get("measures", {})
    sanitized = {key: count(measures.get(key, 0)) for key in COUNTERS}
    sanitized.update({key: score(measures.get(key, 0)) for key in PERCENTAGES})
    for _, numerator, denominator in METRICS:
        if sanitized[numerator] > sanitized[denominator]:
            raise InputError("Report measure exceeds its denominator")
    functions, excluded = report_items(unit, "functions")
    sections, _ = report_items(unit, "sections")
    metadata = {}
    linkage = unit.get("metadata", {}).get("complete")
    if type(linkage) is bool:
        metadata["complete"] = linkage
    return {"name": unit_name, "measures": sanitized, "metadata": metadata,
            "functions": functions, "sections": sections}, excluded


def configure_mode(repo, sha, tu):
    source = git_blob(repo, "show", f"{sha}:configure.py")
    tree = ast.parse(source)
    tags = [node.value.value for node in ast.walk(tree)
            if isinstance(node, ast.Assign) and isinstance(node.value, ast.Constant)
            and any(isinstance(target, ast.Attribute) and target.attr == "objdiff_tag"
                    and isinstance(target.value, ast.Name) and target.value.id == "config"
                    for target in node.targets)]
    if tags != ["v" + OBJDIFF]:
        raise InputError("BW1 revision uses an unverified objdiff version")
    modes = set()
    for call in ast.walk(tree):
        if (isinstance(call, ast.Call) and isinstance(call.func, ast.Name) and
                call.func.id.endswith("Object") and len(call.args) > 1 and
                isinstance(call.args[1], ast.Constant) and call.args[1].value == tu):
            mode = call.args[0]
            if isinstance(mode, ast.Name):
                modes.add(mode.id)
            elif isinstance(mode, ast.Call) and isinstance(mode.func, ast.Name):
                modes.add(mode.func.id)
    return next(iter(modes)) if len(modes) == 1 and modes <= {"Matching", "NonMatching", "MatchingFor"} else "unknown"


def split_presence(repo, sha, version, module, tu):
    root = f"config/{version}" + (f"/{module}" if module else "")
    try:
        text = git_blob(repo, "show", f"{sha}:{root}/splits.txt")
    except InputError:
        return None
    with tempfile.TemporaryDirectory(prefix="bw-match-status-") as folder:
        path = Path(folder) / "splits.txt"
        path.write_text(text, encoding="utf-8", errors="surrogateescape")
        _, claimed = split_gaps.parse(path)
    return any(owner == tu for ranges in claimed.values() for _, _, owner in ranges)


def read_profile(folder, manifest, version, is_present, config, unit_name):
    evidence = manifest["profiles"].get(version, {}) if manifest else {}
    release = evidence.get("release", "unknown")
    if release not in RELEASE:
        raise InputError("Invalid release-check status")
    if evidence.get("report") != "available":
        state = "absent in this profile" if is_present is False else "not compared (report missing)"
        return Profile(state, release, config)
    path = folder / f"{version}.json"
    if not path.is_file():
        return Profile("not compared (report file missing)", release, config)
    if path.stat().st_size > 32 * 1024 * 1024:
        raise InputError("Report exceeds input size limit")
    raw = path.read_bytes()
    checksum = evidence.get("sha256")
    if not digest(checksum) or sha256(raw).hexdigest() != checksum:
        raise InputError(f"{version} report digest mismatch")
    unit, excluded = unit_report(json.loads(raw), unit_name)
    if unit is None:
        state = "absent in this profile" if is_present is False else "not compared (TU missing from report)"
        return Profile(state, release, config)
    if is_present is not True:
        return Profile("not compared (split presence unverified)", release, config)
    return Profile("compared", release, config, unit, excluded)


def describe_score(value):
    if value is None:
        return "absent"
    return f"{value:.10g}%" if value != 100 else "100% exact"


def display_linkage(unit):
    return {True: "linked", False: "unlinked", None: "unknown"}[unit["metadata"].get("complete")]


def compare(old, new, renames=()):
    losses = []
    demoted = old.config == "Matching" and new.config == "NonMatching"
    if demoted and new.state != "absent in this profile":
        losses.append("Matching to NonMatching demotion needs approval recorded in the PR.")
    if old.unit is None or new.unit is None:
        if old.unit is not None and new.state == "absent in this profile":
            return losses + ["TU removed from profile"], [], []
        if new.unit is not None and old.state == "absent in this profile":
            return losses, ["TU added to profile"], []
        return losses, [], []
    name = old.unit["name"]
    old_names = {rename.new_name: rename.old_name for rename in renames}
    comparable = new.unit
    if old_names:
        comparable = {**new.unit, "functions": [
            {**func, "name": old_names[func["name"]]} if func["name"] in old_names else func
            for func in new.unit["functions"]
        ]}
    result = regress.compare_reports({"units": [old.unit]}, {"units": [comparable]}, [name])
    row = result["units"][0]
    changes, sections = [], []
    if old.unit["metadata"].get("complete") is True and new.unit["metadata"].get("complete") is False:
        losses.append("Report linkage lost")
    for key in ("complete_code", "complete_data"):
        before, after = (item.unit["measures"].get(key, 0) for item in (old, new))
        if after < before:
            losses.append(f"{key}  {before} -> {after} bytes")
    lost_functions = {(entry["name"], entry["before"], entry["after"])
                      for entry in result["regressions"] if entry["kind"].startswith("function_")}
    renamed_names = set(old_names.values())
    for rename in renames:
        text = (f"Symbol change {rename.section} 0x{rename.address:08X}  "
                f"{rename.old_name} -> {rename.new_name}  "
                f"{describe_score(rename.before)} -> {describe_score(rename.after)}")
        destination = losses if (rename.old_name, rename.before, rename.after) in lost_functions else changes
        destination.append(text)
    for change in row["functions"]:
        if change["name"] in renamed_names:
            continue
        scores = change["score_percent"]
        before, after = scores["before"], scores["after"]
        name = change["name"]
        text = f"{name}#{change['occurrence']}  {describe_score(before)} -> {describe_score(after)}"
        if (name, before, after) in lost_functions:
            losses.append(text)
        elif before != after and after == 100:
            changes.append("New exact match  " + text)
        elif before == after:
            changes.append(text + "  layout changed")
        else:
            changes.append(text)
    for entry in result["regressions"]:
        if entry["kind"] == "measure_drop":
            losses.append(f"{entry['name']}  {entry['before']:.10g} -> {entry['after']:.10g}")
        elif entry["kind"].startswith("section_"):
            sections.append(f"Regression  {entry['name']}  {entry['before']:.10g} -> {entry['after']:.10g}")
    for change in row["sections"]:
        fields = (f"{metric} {amount['before']:.10g} -> {amount['after']:.10g}"
                  for metric, amount in change.items()
                  if isinstance(amount, dict) and amount["before"] is not None
                  and amount["after"] is not None and abs(amount["delta"]) > regress.EPSILON)
        text = " / ".join(fields)
        if text:
            sections.append(f"{change['name']}  {text}")
    return losses, changes, sections


def profile_text(profile, previous=None):
    lines = [f"Release check       {profile.release}", f"Configured status   {profile.config}"]
    if profile.unit is None:
        return "\n".join(lines + [profile.state])
    lines.append("Report linkage      " + display_linkage(profile.unit))
    measures = profile.unit["measures"]
    for label, key, total in METRICS:
        value = f"{measures[key]}/{measures[total]}"
        if previous and previous.unit is not None:
            change = measures[key] - previous.unit["measures"][key]
            if change:
                value += f" ({change:+d})"
        lines.append(f"{label:19} {value}")
    if profile.filtered_functions:
        lines.append(f"Filtered function names  {profile.filtered_functions}")
    return "\n".join(lines)


def snapshots(unit, manifests, profiles, renames=None):
    renames = renames or {}

    def output(key, label, text):
        return {"id": key, "kind": "output", "label": label, "data": {"text": text}}
    entities = [[], []]
    for side, manifest in enumerate(manifests):
        text = (f"BW1 {manifest['checkout']}\n"
                f"{manifest['event']} run {manifest['run']} attempt {manifest['attempt']}\n"
                f"Report schema {REPORT_VERSION} / objdiff {OBJDIFF} / BW1 comparator {POLICY_REV}")
        entities[side].append(output("00.provenance", unit, text))
    details = []
    missing = []
    different = False
    for index, version in enumerate(WINDOWS, 1):
        old, new = (profile[version] for profile in profiles)
        for side, item in enumerate((old, new)):
            entities[side].append(output(f"{index:02}.{version}", version, profile_text(item, old if side else None)))
        losses, changes, sections = compare(old, new, renames.get(version, ()))
        if any(p.state.startswith("not compared") for p in (old, new)):
            missing.append(version)
        different |= profile_text(old) != profile_text(new) or bool(losses or changes or sections)
        for label, rows in (("Regression", losses), ("Function/TU changes", changes), ("Section-only evidence", sections)):
            if rows:
                details.append(f"{version} / {label}\n" + "\n".join(rows))
    if missing:
        details.insert(0, "Not compared  " + ", ".join(missing))
    elif not different:
        stable = output("90.findings", "Comparison findings", "No measurement changes across the five profiles")
        for rows in entities:
            rows.append(stable)
    if details:
        entities[1].append(output("90.findings", "Comparison findings", "\n\n".join(details)))
    pair = [{"protocolVersion": 0, "schema": "graph/v0", "entities": rows, "relationships": []} for rows in entities]
    documents = []
    for document in pair:
        validate(document)
        encoded = (json.dumps(document, sort_keys=True, separators=(",", ":")) + "\n").encode()
        if len(encoded) > 8 * 1024 * 1024:
            raise InputError("Match-status selection exceeds the Projections limit")
        documents.append(encoded)
    return tuple(documents)


def validate(document):
    if (set(document) != {"protocolVersion", "schema", "entities", "relationships"}
            or document["schema"] != "graph/v0" or document["protocolVersion"] != 0
            or document["relationships"] != []):
        raise InputError("Invalid match-status document")
    for row in document["entities"]:
        text = row.get("data", {}).get("text")
        if (set(row) != {"id", "kind", "label", "data"} or row["kind"] != "output"
                or not re.fullmatch(r"[0-9]{2}\.[A-Za-z0-9]+", row["id"])
                or not SAFE_LABEL.fullmatch(row["label"]) or row["label"].startswith("/")
                or set(row["data"]) != {"text"} or not isinstance(text, str)
                or not re.fullmatch(r"[A-Za-z0-9_?@$.,&'()+ /\[\]:=\-#%>\n]{1,131072}", text)
                or "??_C@" in text or re.search(r"(^|\s)/[^\s]", text)):
            raise InputError("Forbidden match-status metadata or an overlarge selection")


def load_side(repo, revision, folder, unit_name, tu, module):
    sha = resolve_revision(repo, revision)
    manifest = load_manifest(folder, sha) if folder else None
    mode = configure_mode(repo, sha, tu)
    profiles = {version: read_profile(folder, manifest, version,
                                      split_presence(repo, sha, version, module, tu),
                                      mode, unit_name) for version in WINDOWS}
    return sha, manifest, profiles


def valid_selection(unit, tu, module):
    return (all(relative_name(item) for item in (unit, tu))
            and (not module or ("/" not in module and relative_name(module)))
            and unit.partition("/")[2] in {tu, tu.rsplit(".", 1)[0]})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", required=True)
    parser.add_argument("--before", type=Path, required=True, help="Captured baseline folder")
    parser.add_argument("--after", type=Path, required=True, help="Captured candidate folder")
    parser.add_argument("--before-sha", required=True)
    parser.add_argument("--after-sha", required=True)
    parser.add_argument("--unit", required=True, help="Exact objdiff unit name")
    parser.add_argument("--tu", required=True, help="Exact splits.txt TU name")
    parser.add_argument("--module", help="DLL directory for splits, if applicable")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if not valid_selection(args.unit, args.tu, args.module):
        parser.error("The objdiff unit must identify the same TU as --tu, with a valid module name")
    try:
        baseline = load_side(args.repo, args.before_sha, args.before, args.unit, args.tu, args.module)
        candidate = load_side(args.repo, args.after_sha, args.after, args.unit, args.tu, args.module)
        renames = revision_renames(args.repo, baseline, candidate, args.module, args.tu)
        manifests = baseline[1], candidate[1]
        before, after = snapshots(args.unit, manifests, (baseline[2], candidate[2]), renames)
        args.output.mkdir()
        (args.output / "before.json").write_bytes(before)
        (args.output / "after.json").write_bytes(after)
        provenance = {"before": manifests[0]["checkout"], "after": manifests[1]["checkout"],
                      "projection": "match-status"}
        (args.output / "revisions.json").write_text(json.dumps(provenance, sort_keys=True) + "\n")
    except InputError as error:
        sys.exit(str(error))
    except (OSError, KeyError, ValueError, TypeError):
        sys.exit("Could not read or write a match-status input")


if __name__ == "__main__":
    main()
