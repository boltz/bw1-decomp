"""Write a read-only BW1 review summary from the same evidence as the projections."""
import argparse
from collections import defaultdict
from pathlib import Path
import re
import sys

from function_identity import revision_renames
from match_status import METRICS, commit, compare, load_side, valid_selection
from symbol_map import InputError, POLICY_REV, WINDOWS, git_blob, label_address, read_splits
from symbol_map import selected_split_ranges

SUMMARY_LIMIT = 1024 * 1024
REPOSITORY = re.compile(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+")


def code(value):
    return f"`{value}`"


def run_link(manifest):
    repository, run, attempt = manifest.get("repository"), manifest["run"], manifest["attempt"]
    label = f"Build {run}, attempt {attempt}"
    if isinstance(repository, str) and REPOSITORY.fullmatch(repository):
        return f"[{label}](https://github.com/{repository}/actions/runs/{run}/attempts/{attempt})"
    return label


def provenance(label, side, parents=()):
    sha, manifest, _ = side
    if not manifest:
        return f"- {label} {code(sha)} · no verified Build run supplied"
    event = manifest["event"]
    if event == "pull_request":
        kind = "PR Build tested merge" if len(parents) == 2 else "PR Build checkout"
        if commit(manifest.get("head")):
            kind += f" (PR head {code(manifest['head'])})"
    else:
        kind = {"push": "Build push", "merge_group": "Merge queue Build", "workflow_dispatch": "Manual Build"}[event]
    return f"- {label} {code(sha)} · {kind} · {run_link(manifest)}"


def show_metric(old, new, key, total):
    values = [f"{p.unit['measures'][key]}/{p.unit['measures'][total]}" if p.unit else "—"
              for p in (old, new)]
    if old.unit is None or new.unit is None:
        return f"{values[0]} → {values[1]}" if old.unit or new.unit else "—"
    if values[0] == values[1]:
        return values[1]
    gain = new.unit["measures"][key] - old.unit["measures"][key]
    return f"{values[0]} → {values[1]}" + (f" ({gain:+d})" if gain else "")


def profile_verdict(old, new):
    missing = [f"{side} {p.state.removeprefix('not compared ').strip('()')}" for side, p in
               (("base", old), ("candidate", new)) if p.state.startswith("not compared")]
    if missing:
        return "**Not compared** · " + ", ".join(missing)
    if old.unit is None and new.unit is None:
        return "TU absent on both sides"
    if old.unit is None:
        return "TU added in profile"
    if new.unit is None:
        return "TU removed from profile"
    return "Compared"


def split_changes(repo, before, after, module, tu):
    changes, unknown = [], []
    for version in WINDOWS:
        try:
            images = [read_splits(repo, sha, version, module) for sha in (before, after)]
        except InputError:
            unknown.append(version)
            continue
        for section, atoms in selected_split_ranges(images, version, module, tu):
            for start, end, (old, new) in atoms:
                if old[:2] != new[:2]:
                    changes.append((version, section, start, end, old, new))
    return changes, unknown


def split_owner(state):
    owners, status, _ = state
    if not owners:
        return status
    return ", ".join(code(owner) for owner in owners) + (" (overlap)" if status == "overlap" else "")


def render_summary(tu, base, tip, parents, splits, split_unknown, renames=None):
    renames = renames or {}
    rows = []
    regressions, sections, improvements = defaultdict(list), defaultdict(list), defaultdict(list)
    missing, failures = [], []
    compared = 0
    for version in WINDOWS:
        old, new = base[2][version], tip[2][version]
        verdict = profile_verdict(old, new)
        compared += old.unit is not None and new.unit is not None
        if "Not compared" in verdict:
            missing.append(version)
        if new.release == "failed":
            failures.append(version)
        losses, changes, section_notes = compare(old, new, renames.get(version, ()))
        regressions[version] = losses
        improvements[version] = changes
        sections[version] = section_notes
        release = old.release if old.release == new.release else f"{old.release} → {new.release}"
        measured = [show_metric(old, new, key, total) for _, key, total in METRICS]
        config = old.config if old.config == new.config else f"{old.config} → {new.config}"
        rows.append((version, *measured, config, release, verdict))

    lines = [f"# BW1 review summary · {code(tu)}", "", "## Review first", ""]
    loss_count = sum(map(len, regressions.values()))
    section_loss_count = sum(row.startswith("Regression ") for notes in sections.values() for row in notes)
    if loss_count or section_loss_count:
        profiles = [version for version in WINDOWS if regressions[version] or
                    any(note.startswith("Regression ") for note in sections[version])]
        lines.append(f"- **Regressions** · {loss_count} matching or linkage findings and "
                     f"{section_loss_count} section {'finding' if section_loss_count == 1 else 'findings'} "
                     f"in {', '.join(profiles)}. See the details below.")
    elif not compared:
        lines.append("- No paired TU measurements available for a regression verdict.")
    else:
        lines.append(f"- No matching, linkage or section regressions in {compared} compared profiles.")
    rename_count = sum(map(len, renames.values()))
    if rename_count:
        noun = "change" if rename_count == 1 else "changes"
        lines.append(f"- **Confirmed symbol {noun}** · {rename_count} paired report rows. See the function details below.")
    if failures:
        lines.append(f"- **Candidate release check failed** · {', '.join(failures)}.")
    if missing:
        lines.append(f"- **Not compared** · {', '.join(missing)}. See the profile table for the missing side.")
    transfers = [row for row in splits if row[4][1] == row[5][1] == "claimed"]
    if splits:
        lines.append(f"- **Split changes** · {len(splits)} address intervals changed. "
                     f"{sum(row[3] - row[2] for row in transfers):,} bytes transferred between named owners.")
    split_warnings = [row for row in splits if row[5][1] in {"gap", "overlap"}]
    if split_warnings:
        lines.append(f"- **New or changed gaps and overlaps** · {len(split_warnings)} affected intervals. "
                     "See the ownership table.")
    if split_unknown:
        lines.append(f"- **Split evidence unavailable** · {', '.join(split_unknown)}.")
    lines += ["", "## Tested revisions", "", provenance("Base", base), provenance("Candidate", tip, parents)]
    if tip[1] and tip[1]["event"] == "pull_request" and len(parents) == 2 and parents[0] != base[0]:
        lines.append(f"- The tested merge’s first parent is {code(parents[0])}. "
                     "These deltas use the separately supplied base.")
    lines += ["", "## Windows profiles", "",
              "| Profile | Matched code | Matched data | Linked code | Linked data | Exact report rows | Configuration | Release check | Coverage |",
              "|---|---:|---:|---:|---:|---:|---|---|---|"]
    lines.extend("| " + " | ".join(row) + " |" for row in rows)
    lines += ["", "Code and data are in bytes. Exact report rows include named padding gaps.", "",
              f"## Split ownership · policy {code(POLICY_REV)}", ""]
    if splits:
        lines += ["| Profile | Section | Address range | Bytes | Before | After |", "|---|---|---|---:|---|---|"]
        for version, section, start, end, old, new in splits:
            address = code(f"[{label_address(start)}, {label_address(end)})")
            lines.append(f"| {version} | {code(section)} | {address} | {end - start:,} | "
                         f"{split_owner(old)} | {split_owner(new)} |")
    elif split_unknown:
        lines.append("No ownership changes in the split maps available on both sides.")
    else:
        lines.append("No ownership changes in the selected TU’s ranges.")
    for title, bucket in (("Regressions", regressions), ("Section details", sections),
                          ("Other function and TU changes", improvements)):
        if any(bucket.values()):
            lines += ["", "<details>", f"<summary>{title}</summary>", ""]
            for version in WINDOWS:
                if bucket[version]:
                    lines.append(f"**{version}**")
                    lines.append("")
                    lines.extend("- " + code(item) for item in bucket[version])
                    lines.append("")
            lines.append("</details>")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", required=True)
    parser.add_argument("--before-sha", required=True)
    parser.add_argument("--after-sha", required=True)
    parser.add_argument("--before", type=Path, help="Captured base reports, if available")
    parser.add_argument("--after", type=Path, help="Captured candidate reports, if available")
    parser.add_argument("--unit", required=True, help="Exact objdiff unit name")
    parser.add_argument("--tu", required=True, help="Exact splits.txt TU name")
    parser.add_argument("--module", help="DLL folder under the profile config")
    args = parser.parse_args()
    if not valid_selection(args.unit, args.tu, args.module):
        parser.error("The objdiff unit must identify the same TU as --tu, with a valid module name")
    try:
        base = load_side(args.repo, args.before_sha, args.before, args.unit, args.tu, args.module)
        tip = load_side(args.repo, args.after_sha, args.after, args.unit, args.tu, args.module)
        parents = git_blob(args.repo, "show", "--no-patch", "--format=%P", tip[0]).split()
        splits, unknown = split_changes(args.repo, base[0], tip[0], args.module, args.tu)
        renames = revision_renames(args.repo, base, tip, args.module, args.tu)
        summary = render_summary(args.tu, base, tip, parents, splits, unknown, renames)
        if len(summary.encode()) > SUMMARY_LIMIT:
            raise InputError("Summary exceeds GitHub's 1 MiB limit for a step")
        sys.stdout.write(summary)
    except InputError as error:
        sys.exit(str(error))
    except (KeyError, ValueError, OSError, TypeError):
        sys.exit("Could not read or render the review inputs")


if __name__ == "__main__":
    main()
