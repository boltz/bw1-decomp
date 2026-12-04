"""Pair renamed objdiff function rows using tracked symbols and split ownership."""
from collections import Counter, defaultdict
from dataclasses import dataclass

from symbol_map import InputError, WINDOWS, attributes, read_map


@dataclass(frozen=True)
class Rename:
    old_name: str
    new_name: str
    section: str
    address: int
    before: float
    after: float


def exclusive_names(before, after):
    counts = Counter(row["name"] for row in before)
    return {name for name, count in counts.items() if count == 1} - {row["name"] for row in after}


def owned_functions(image, functions, names, tu):
    by_name, by_address = defaultdict(list), defaultdict(list)
    for symbol in image.symbols:
        if symbol.name in names:
            by_name[symbol.name].append(symbol)
        if symbol.section:
            by_address[symbol.section, symbol.addr].append(symbol)

    locations = {}
    for row in functions:
        name = row["name"]
        if name not in names or len(by_name[name]) != 1:
            continue
        symbol = by_name[name][0]
        if symbol.is_extern or symbol.is_alias or attributes(symbol).get("type") != "function":
            continue
        key = symbol.section, symbol.addr
        if len(by_address[key]) != 1 or row.get("virtual_address", symbol.addr) != symbol.addr:
            continue
        if row["size"] <= 0:
            continue
        end = symbol.addr + max(symbol.size, row["size"])
        overlaps = [(start, stop, owner) for start, stop, owner in image.claimed.get(symbol.section, [])
                    if start < stop and start < end and symbol.addr < stop]
        if len(overlaps) == 1:
            start, stop, owner = overlaps[0]
            if owner == tu and start <= symbol.addr and end <= stop:
                locations[key] = row
    return locations


def match_renames(before, after, before_map, after_map, tu):
    old = owned_functions(before_map, before, exclusive_names(before, after), tu)
    new = owned_functions(after_map, after, exclusive_names(after, before), tu)
    return [Rename(old[key]["name"], new[key]["name"], key[0], key[1],
                   old[key]["fuzzy_match_percent"], new[key]["fuzzy_match_percent"])
            for key in sorted(old.keys() & new.keys())]


def revision_renames(repo, before, after, module, tu):
    old_sha, _, old_profiles = before
    new_sha, _, new_profiles = after
    result = {}
    for version in WINDOWS:
        old, new = old_profiles[version].unit, new_profiles[version].unit
        if old is None or new is None:
            continue
        namespace = (module or "runblack").casefold()
        if any(unit["name"].partition("/")[0].casefold() != namespace for unit in (old, new)):
            continue
        old_rows, new_rows = old["functions"], new["functions"]
        if not exclusive_names(old_rows, new_rows) or not exclusive_names(new_rows, old_rows):
            continue
        try:
            _, old_map = read_map(repo, old_sha, version, module)
            _, new_map = read_map(repo, new_sha, version, module)
            result[version] = match_renames(old_rows, new_rows, old_map, new_map, tu)
        except InputError:
            # Missing or unparseable maps leave the native comparison visible.
            continue
    return result
