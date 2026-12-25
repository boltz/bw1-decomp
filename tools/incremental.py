"""Lay out VC6 incremental contributions for a subsequent lld-link PE link."""

import re
import struct
import sys
from pathlib import Path

from decomp_binary import Coff


def write_object(sections, definitions):
    strings = bytearray(4)
    symbols = bytearray()
    indices = {}

    def symbol(name, value=0, section=0, kind=0, storage=2):
        if name not in indices:
            indices[name] = len(symbols) // 18
            symbols.extend(struct.pack("<IIIhHBB", 0, len(strings), value, section, kind, storage, 0))
            strings.extend(name.encode("ascii") + b"\0")
        return indices[name]

    for name, fields in definitions.items():
        symbol(name, *fields)

    out = bytearray(20 + 40 * len(sections))
    for i, (name, flags, data, relocations) in enumerate(sections):
        start = len(out)
        out.extend(data)
        struct.pack_into("<8sIIIIIIHHI", out, 20 + 40 * i, name.encode(), 0, 0, len(data),
                         start, len(out) if relocations else 0, 0, len(relocations), 0, flags)
        for offset, target, kind in relocations:
            out.extend(struct.pack("<IIH", offset, symbol(target), kind))

    struct.pack_into("<HHIIIHH", out, 0, 0x14C, len(sections), 0, len(out), len(indices), 0, 0)
    struct.pack_into("<I", strings, 0, len(strings))
    return out + symbols + strings


def layout(obj, directory, unit, deleting_destructor_slot):
    splits = (directory / "splits.txt").read_text().split(unit + ":", 1)[1].split("\n\n")[0]
    ranges = {key: (int(lo, 16), int(hi, 16)) for key, lo, hi in
              re.findall(r"(\S+)\s+start:(0x\w+) end:(0x\w+)", splits)}
    addresses = {}
    thunks = {}
    for line in (directory / "symbols.txt").read_text().splitlines():
        match = re.match(r"(\S+) = \S+:(0x\w+);", line)
        if match:
            name, address = match.groups()
            addresses[name] = int(address, 16)
            if name.startswith("@ILT+"):
                _, target = name.split("_", 1)
                thunks.setdefault(target, []).append(name)

    def reference(sym):
        if sym.storage == 105:
            fallback, = struct.unpack_from("<I", sym.aux[0])
            target = obj.symbols[fallback].name
            entry = f"@ILT+{deleting_destructor_slot}_{target}"
            if entry not in thunks[target]:
                raise ValueError(f"Missing weak reference thunk for {sym.name}")
            return entry
        if sym.name in thunks:
            entry, = thunks[sym.name]
            return entry
        return sym.name

    groups = {key: [] for key in ranges}
    for sec in obj.sections:
        if sec.name.startswith((".debug", ".drectve")):
            continue
        lo, hi = ranges[sec.name]
        members = [s for s in obj.symbols.values() if s.section == sec.index
                   and s.storage in (2, 3, 6) and s.name != sec.name]
        anchor = next(s for s in members if s.value == 0)
        key = anchor.name
        if key == "_THIS_FILE":
            key += "$" + Path(unit).stem
        start = addresses[key]
        if not lo <= start < hi:
            if not sec.flags & 0x1000:
                raise ValueError(f"{key} is outside {unit}")
            continue
        groups[sec.name].append((start, sec, members))

    sections = []
    definitions = {}
    for name, contributions in groups.items():
        lo, hi = ranges[name]
        contributions.sort(key=lambda item: item[0])
        if not contributions or contributions[0][0] != lo:
            raise ValueError(f"Missing {name} contribution in {unit}")
        for i, (start, sec, members) in enumerate(contributions):
            end = contributions[i + 1][0] if i + 1 < len(contributions) else hi
            code = bool(sec.flags & 0x20)
            data = obj.bytes(sec.index, 0, sec.size)
            reserve = end - start - len(data)
            divisor = 4 if code else 10 if name == ".xdata$x" else 5
            if not len(data) // divisor <= reserve < len(data) // divisor + 16:
                raise ValueError(f"{unit} outgrew its {name} allocation")
            index = len(sections) + 1
            for sym in members:
                definitions[key if sym == anchor else sym.name] = (sym.value, index, sym.type, 2 if sym.storage == 2 else 3)
            if reserve:
                number, segment = (0, "text") if code else (2, "data") if name == ".data" else (1, "rdata")
                label = f"gap_{number:02}_{start + len(data):08X}_{segment}"
                definitions[label] = (len(data), index, 0x20 if code else 0, 3)
                data += (b"\xcc" if code else b"\0") * reserve
            relocations = []
            for r in sec.relocations:
                sym = obj.symbols[r.symbol_index]
                if sym.name == "__except_list":
                    if r.type != 6 or data[r.offset:r.offset + 4] != bytes(4):
                        raise ValueError("Expected FS:[0] for the exception chain")
                    continue
                relocations.append((r.offset, reference(sym), r.type))
            sections.append((name, sec.flags & ~0x1000, data, relocations))
    return write_object(sections, definitions)


if __name__ == "__main__":
    source, directory, unit, slot, output = sys.argv[1:]
    Path(output).write_bytes(layout(Coff.read(source), Path(directory), unit, int(slot)))
