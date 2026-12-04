"""Compare bounded selections of committed BW1 split and symbol maps."""
import argparse
from bisect import bisect_right
from collections import Counter, defaultdict
from dataclasses import dataclass
import importlib.util
import json
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

from upstream import symbols_txt

UPSTREAM = Path(__file__).with_name("upstream")
POLICY_REV = "f496c3a7"
WINDOWS = ("BW1W100", "BW1W110", "BW1W120", "BW1W130", "BW1WCI")
PROFILES = WINDOWS + ("BW1M119", "BW1MCI119")
NAME = re.compile(r"[A-Za-z0-9_?@$.\-+]{1,512}")
OWNER = re.compile(r"[A-Za-z0-9_.$&'()+ \-]+(?:/[A-Za-z0-9_.$&'()+ \-]+)*")
SECTION = re.compile(r"[A-Za-z0-9_.$-]{1,40}")
RANGE = re.compile(r"(0x[0-9A-Fa-f]{1,8})-(0x[0-9A-Fa-f]{1,8})")
STATUS = {"claimed", "overlap", "gap", "padding", "unclaimed outside CI range"}
DATA = {"section", "address", "end", "bytes", "status", "ci_range", "owners",
        "name", "type", "scope", "identity", "unit", "version", "module",
        "section_filter", "selection", "policy"}
SAFE_LABEL = re.compile(r"[A-Za-z0-9_?@$.,&'()+ /\[\]:=\-]{1,1200}")
RAW_ATTRIBUTES = {"data:string", "data:wstring", "data:string_table",
                  "data:wstring_table", "data:sjis", "data:sjis_table"}

spec = importlib.util.spec_from_file_location("split_gaps", UPSTREAM / "split-gaps.py")
split_gaps = importlib.util.module_from_spec(spec)
spec.loader.exec_module(split_gaps)


class InputError(ValueError):
    pass


@dataclass
class ImageMap:
    extents: dict
    claimed: dict
    symbols: list


def relative_name(value):
    return (len(value) <= 512 and bool(OWNER.fullmatch(value))
            and all(part not in {".", ".."} for part in value.split("/")))


def parse_address_range(value):
    match = RANGE.fullmatch(value)
    if not match:
        raise argparse.ArgumentTypeError("Expected 0xSTART-0xEND")
    start, end = (int(part, 16) for part in match.groups())
    if start >= end:
        raise argparse.ArgumentTypeError("Range must have positive length")
    return start, end


def git_blob(repo, *args):
    result = subprocess.run(["git", "-C", repo, *args], capture_output=True, check=False)
    if result.returncode != 0:
        raise InputError("Git could not read the specified revision or tracked map")
    return result.stdout.decode("utf-8", errors="surrogateescape")


def resolve_revision(repo, revision):
    return git_blob(repo, "rev-parse", "--verify", "--end-of-options", f"{revision}^{{commit}}").strip()


def map_path(version, module):
    return f"config/{version}" + (f"/{module}" if module else "")


def read_splits(repo, sha, version, module):
    splits = git_blob(repo, "show", f"{sha}:{map_path(version, module)}/splits.txt")
    with tempfile.TemporaryDirectory(prefix="bw-projections-") as folder:
        path = Path(folder) / "splits.txt"
        path.write_text(splits, encoding="utf-8", errors="surrogateescape")
        extents, claimed = split_gaps.parse(path)
    for section, ranges in claimed.items():
        if not SECTION.fullmatch(section) or any(end < start or not relative_name(unit)
                                                for start, end, unit in ranges):
            raise InputError("Invalid section, owner, or address range in split map")
    return ImageMap(extents, claimed, [])


def read_map(repo, revision, version, module):
    sha = resolve_revision(repo, revision)
    image = read_splits(repo, sha, version, module)
    symbols = git_blob(repo, "show", f"{sha}:{map_path(version, module)}/symbols.txt")
    try:
        parsed = symbols_txt.parse("\n".join(line for line in symbols.splitlines()
                                             if not line.lstrip().startswith(("//", "#"))))
    except symbols_txt.ParseError:
        raise InputError("Unrecognized field in symbol map") from None
    image.symbols = parsed
    return sha, image


def policy(version, section, image, module):
    if module:
        return [], []
    for row in (UPSTREAM / "split-checks.txt").read_text().splitlines():
        args = shlex.split(row)
        if args[args.index("-v") + 1] != version or args[args.index("-s") + 1] != section:
            continue
        ranges = image.claimed.get(section, [])
        checks = [parse_address_range(args[i + 1]) for i, arg in enumerate(args) if arg == "--range"]
        if not checks:
            extent = image.extents.get(section)
            checks = [extent] if extent else ([(min(r[0] for r in ranges), max(r[1] for r in ranges))]
                                               if ranges else [])
        gaps = split_gaps.gaps(image.extents.get(section), ranges)
        padding = []
        if "--allow-padding" in args:
            for start, end in gaps:
                for first, last in checks:
                    if start < last and first < end:
                        piece = max(start, first), min(end, last)
                        if split_gaps.is_padding(*piece):
                            padding.append(piece)
        return checks, padding
    return [], []


def state(active, side):
    owners = tuple(sorted(key[2] for key in active if key[:2] == (side, "owner")))
    count = sum(active[(side, "owner", owner)] for owner in owners)
    checked = bool(active[(side, "check", "")])
    if count > 1:
        status = "overlap"
    elif count == 1:
        status = "claimed"
    elif not checked:
        status = "unclaimed outside CI range"
    else:
        status = "padding" if active[(side, "padding", "")] else "gap"
    return owners, status, checked


def sweep(selection, images, policies):
    """Return intervals in the shared selection, coalesced where both sides agree."""
    events = defaultdict(Counter)

    def add(start, end, key):
        if start < end:
            events[start][key] += 1
            events[end][key] -= 1

    for side, claims in enumerate(images):
        for start, end, owner in claims:
            add(start, end, (side, "owner", owner))
        for kind, ranges in zip(("check", "padding"), policies[side]):
            for start, end in ranges:
                add(start, end, (side, kind, ""))
    for start, end in selection:
        add(start, end, (2, "selected", ""))

    active = Counter()
    edges = sorted(events)
    result = []
    for start, end in zip(edges, edges[1:]):
        active.update(events[start])
        active += Counter()
        if active[(2, "selected", "")]:
            pair = state(active, 0), state(active, 1)
            if result and result[-1][1] == start and result[-1][2] == pair:
                result[-1] = result[-1][0], end, pair
            else:
                result.append((start, end, pair))
    return result


def entity(key, kind, label, **data):
    return {"id": key, "kind": kind, "label": label, "data": data}


def label_address(value):
    return f"0x{value:08X}"


def attributes(symbol):
    return dict(token.split(":", 1) for token in symbol.tokens if ":" in token)


def symbol_rows(image, section, atoms, prefix):
    starts = [item[0] for item in atoms]
    indexed = defaultdict(dict)
    for symbol in image.symbols:
        if symbol.section != section:
            continue
        pos = bisect_right(starts, symbol.addr) - 1
        if pos < 0 or symbol.addr >= atoms[pos][1]:
            continue
        if (symbol.name.startswith(("??_C@", "_??_C@", "__real@"))
                or RAW_ATTRIBUTES.intersection(symbol.tokens)
                or not NAME.fullmatch(symbol.name)):
            continue
        indexed[symbol.key][symbol.name] = symbol
    for key, names in sorted(indexed.items()):
        category = key[0]
        for symbol in sorted(names.values(), key=lambda item: item.name):
            attrs = attributes(symbol)
            kind = attrs.get("type", "unknown")
            scope = attrs.get("scope", "global")
            if kind not in {"function", "object", "label", "unknown"}:
                kind = "unknown"
            if scope not in {"global", "local", "weak"}:
                scope = "unknown"
            address = label_address(symbol.addr)
            item_id = f"{prefix}:symbol:{section}:{address}:{category}"
            item = entity(item_id, "symbol", f"{symbol.name} [{address}]",
                          section=section, address=symbol.addr, bytes=symbol.size,
                          name=symbol.name, type=kind, scope=scope, identity=category)
            yield item, symbol.name


def canonical(entities, relationships):
    payload = {"protocolVersion": 0, "schema": "graph/v0",
               "entities": sorted(entities.values(), key=lambda row: row["id"]),
               "relationships": sorted(relationships, key=lambda row: row["id"])}
    validate(payload)
    encoded = (json.dumps(payload, sort_keys=True, separators=(",", ":")) + "\n").encode()
    if len(entities) > 10_000 or len(relationships) > 50_000 or len(encoded) > 8 * 1024 * 1024:
        raise InputError("Selection exceeds the Projections limit. Select a smaller TU or range.")
    return encoded


def validate(payload):
    """Enforce the metadata contract even when a supplied map contains unexpected fields."""
    def safe(value):
        return (isinstance(value, str) and bool(SAFE_LABEL.fullmatch(value))
                and not value.startswith("/") and "??_C@" not in value)

    def valid_field(key, value):
        if key == "owners":
            return isinstance(value, list) and all(isinstance(x, str) and relative_name(x) for x in value)
        if key in {"address", "end", "bytes"}:
            return type(value) is int and 0 <= value <= 0x100000000
        if key == "ci_range":
            return type(value) is bool
        if key == "status":
            return isinstance(value, str) and value in STATUS
        if key == "name":
            return safe(value) and bool(NAME.fullmatch(value)) and not value.startswith("__real@")
        if key == "unit":
            return isinstance(value, str) and relative_name(value)
        if key == "version":
            return value in PROFILES
        if key == "policy":
            return value == POLICY_REV
        if key in {"type", "scope", "identity"}:
            values = {"type": {"function", "object", "label", "unknown"},
                      "scope": {"global", "local", "weak", "unknown"}, "identity": {"p", "a", "e"}}
            return isinstance(value, str) and value in values[key]
        return safe(value)

    if (set(payload) != {"protocolVersion", "schema", "entities", "relationships"}
            or payload["protocolVersion"] != 0 or payload["schema"] != "graph/v0"):
        raise InputError("Projection payload has an unexpected envelope")
    for row in payload["entities"]:
        if (set(row) != {"id", "kind", "label", "data"} or row["kind"] not in
                {"selection", "translation unit", "split range", "symbol"}
                or not all(safe(row[k]) for k in ("id", "label"))
                or row["data"].keys() - DATA
                or not all(valid_field(key, value) for key, value in row["data"].items())):
            raise InputError("Projection payload has forbidden entity metadata")
    for row in payload["relationships"]:
        if (set(row) != {"id", "kind", "from", "to"} or row["kind"] not in {"owned by", "in split"}
                or not all(safe(row[k]) for k in ("id", "from", "to"))):
            raise InputError("Projection payload has forbidden relationship metadata")


def selected_split_ranges(images, version, module, tu=None, section=None, address_range=None):
    sections = {section} if section else set(images[0].claimed) | set(images[1].claimed)
    for selected_section in sorted(sections):
        ranges = [image.claimed.get(selected_section, []) for image in images]
        selection = [(start, end) for claims in ranges for start, end, owner in claims if owner == tu and start < end]
        if address_range:
            lo, hi = address_range
            selection = ([(max(start, lo), min(end, hi)) for start, end in selection if lo < end and start < hi]
                         if tu else [address_range])
        if not selection:
            continue
        policies = [policy(version, selected_section, image, module) for image in images]
        atoms = sweep(selection, ranges, policies)
        yield selected_section, atoms


def snapshots(before, after, version, module, tu=None, section=None, address_range=None):
    images = before, after
    module_label = module or "main EXE"
    prefix = f"{version}:{module_label}"
    selection_label = tu or "-".join(map(label_address, address_range))
    entities = [{}, {}]
    relationships = [[], []]
    selection_id = f"{prefix}:selection"

    def connect(side, kind, start, end):
        relationships[side].append({"id": f"{kind} {start} + {end}", "kind": kind,
                                    "from": start, "to": end})

    owner_names = set()
    had_scope = False
    for selected_section, atoms in selected_split_ranges(images, version, module, tu, section, address_range):
        had_scope = True
        atom_starts = [atom[0] for atom in atoms]
        range_ids = []
        for start, end, sides in atoms:
            address = f"[{label_address(start)}-{label_address(end)})"
            key = f"{prefix}:split:{selected_section}:{address}"
            range_ids.append(key)
            for side, (owners, status, checked) in enumerate(sides):
                description = ", ".join(owners) if status == "claimed" else status
                row = entity(key, "split range", f"{selected_section} {address} {end - start} bytes ({description})",
                             section=selected_section, address=start, end=end, bytes=end - start,
                             owners=list(owners), status=status, ci_range=checked)
                entities[side][key] = row
                owner_names.update(owners)
                for owner in owners:
                    connect(side, "owned by", key, f"{prefix}:TU:{owner}")

        symbol_pairs = [list(symbol_rows(image, selected_section, atoms, prefix)) for image in images]
        ambiguous = set()
        for rows in symbol_pairs:
            ambiguous.update(key for key, count in Counter(item["id"] for item, _ in rows).items() if count > 1)
        for side, rows in enumerate(symbol_pairs):
            for item, name in rows:
                key = item["id"]
                if key in ambiguous or item["data"]["identity"] != "p":
                    key = f"{key}:{name}"
                entities[side][key] = {**item, "id": key}
                pos = bisect_right(atom_starts, item["data"]["address"]) - 1
                connect(side, "in split", key, range_ids[pos])

    if not had_scope:
        raise InputError("Selection did not intersect any split on either side")
    for side in range(2):
        for owner in sorted(owner_names):
            key = f"{prefix}:TU:{owner}"
            entities[side][key] = entity(key, "translation unit", owner, unit=owner)
        entities[side][selection_id] = entity(
            selection_id, "selection", f"{prefix} / {section or 'all sections'} / {selection_label}",
            version=version, module=module_label, section_filter=section or "all sections",
            selection=selection_label, policy=POLICY_REV,
        )
    return tuple(canonical(ents, rels) for ents, rels in zip(entities, relationships))


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", required=True, help="Local BW1 repository")
    parser.add_argument("--before", required=True, help="Committed BW1 revision")
    parser.add_argument("--after", required=True, help="Committed BW1 revision")
    parser.add_argument("--version", choices=PROFILES, required=True)
    parser.add_argument("--module", help="Module directory, defaults to the main executable")
    parser.add_argument("--section", help="Section name, defaults to every selected TU section")
    parser.add_argument("--tu", help="Exact unit name in splits.txt")
    parser.add_argument("--range", dest="address_range", type=parse_address_range)
    parser.add_argument("--output", type=Path, required=True, help="Fresh scratch directory")
    args = parser.parse_args()
    if not args.tu and not args.address_range:
        parser.error("Select a TU, a section and range, or both")
    if args.address_range and not args.section:
        parser.error("An address range requires a section")
    if args.section and not SECTION.fullmatch(args.section):
        parser.error("Invalid section name")
    if args.tu and not relative_name(args.tu):
        parser.error("Invalid TU name")
    if args.module and ("/" in args.module or not relative_name(args.module)):
        parser.error("Invalid module name")
    return args


def main():
    args = arguments()
    try:
        before_sha, before = read_map(args.repo, args.before, args.version, args.module)
        after_sha, after = read_map(args.repo, args.after, args.version, args.module)
        old, new = snapshots(before, after, args.version, args.module, args.tu, args.section, args.address_range)
        args.output.mkdir()
        (args.output / "before.json").write_bytes(old)
        (args.output / "after.json").write_bytes(new)
        provenance = {"before": before_sha, "after": after_sha, "split_policy": POLICY_REV}
        (args.output / "revisions.json").write_text(json.dumps(provenance, sort_keys=True) + "\n")
        print(f"{before_sha} -> {after_sha}")
    except (ValueError, OSError) as error:
        message = str(error) if isinstance(error, InputError) else "Could not read or write projection inputs"
        sys.exit(message)


if __name__ == "__main__":
    main()
