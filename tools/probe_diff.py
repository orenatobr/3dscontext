#!/usr/bin/env python3
"""Find the selected-icon index of the HOME Menu in two memory dumps (docs/PROBE.md).

    probe_diff.py DUMP_A DUMP_B [--savedata SaveData.dat]

Dump A was taken with one icon selected, dump B with another. The tool lists the 32 bit words that
hold a small number in both dumps and differ between them: the selected index is one of them. With
--savedata it also finds the title id table of SaveData.dat in memory and prints each candidate's
address relative to it, and the index of the selected icon in both dumps if the words match.
"""
import struct
import sys


def load(path):
    data = open(path, "rb").read()
    if data[:4] != b"CTXP":
        sys.exit(f"{path}: not a probe dump")
    regions, pos = {}, 4
    while pos + 8 <= len(data):
        addr, size = struct.unpack_from("<II", data, pos)
        pos += 8
        regions[addr] = data[pos:pos + size]
        pos += size
    return regions


def words(regions):
    out = {}
    for base, blob in regions.items():
        for off in range(0, len(blob) - 3, 4):
            out[base + off] = struct.unpack_from("<I", blob, off)[0]
    return out


def find_table(regions, needle):
    hits = []
    for base, blob in regions.items():
        start = 0
        while (i := blob.find(needle, start)) >= 0:
            hits.append(base + i)
            start = i + 1
    return hits


def main(argv):
    args = [a for a in argv if not a.startswith("--")]
    save = argv[argv.index("--savedata") + 1] if "--savedata" in argv else None
    if save:
        args.remove(save)
    if len(args) != 2:
        sys.exit(__doc__)
    a, b = load(args[0]), load(args[1])
    wa, wb = words(a), words(b)
    cands = sorted(addr for addr, va in wa.items() if addr in wb and va != wb[addr] and va < 400 and wb[addr] < 400)
    tables = {}
    if save:
        raw = open(save, "rb").read()
        needle = raw[0x8:0x8 + 8 * 12]  # the first twelve title ids of the layout
        tables = {"A": find_table(a, needle), "B": find_table(b, needle)}
        print("title id table in memory: A", [hex(x) for x in tables["A"]], "B", [hex(x) for x in tables["B"]])
    print(f"{len(cands)} candidate word(s) (small number, differs between the dumps):")
    for addr in cands[:200]:
        rel = ""
        if tables.get("A"):
            rel = f"  table+{addr - tables['A'][0]:+d}"
        print(f"  {addr:#010x}: {wa[addr]} -> {wb[addr]}{rel}")
    if len(cands) > 200:
        print(f"  ... and {len(cands) - 200} more")


if __name__ == "__main__":
    main(sys.argv[1:])
