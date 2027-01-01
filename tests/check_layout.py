#!/usr/bin/env python3
"""Independent check of a moved HOME layout (no code shared with the C core).

    check_layout.py BEFORE_DIR AFTER_DIR TITLE_ID_HEX FOLDER_INDEX

Parses both Launcher.dat/SaveData.dat pairs from the documented offsets (docs/FORMAT.md) and
checks what a correct move must leave: the same set of titles, the moved title in its new place,
every other title in the same folder, folders packed from slot 0, top cells used once, and no
byte changed outside the position, folder index and folder tables.
"""
import struct
import sys

L_SIZE, S_SIZE = 9560, 11680
MAP = {  # file: (titles, positions, folder index)
    "L": (0x8, 0xD9A, 0x106A),
    "S": (0x8, 0xCB0, 0xF80),
}
FOLDER_POS, FOLDER_NAMES, CARD = 0x11DC, 0x1560, 0x2
EMPTY = 0xFFFFFFFFFFFFFFFF


def load(d):
    return open(f"{d}/Launcher.dat", "rb").read(), open(f"{d}/SaveData.dat", "rb").read()


def titles(b, kind):
    t, p, f = MAP[kind]
    out = {}
    for i in range(360):
        tid = struct.unpack_from("<Q", b, t + 8 * i)[0]
        pos = struct.unpack_from("<h", b, p + 2 * i)[0]
        fol = struct.unpack_from("<b", b, f + i)[0]
        if tid != EMPTY and pos >= 0:
            assert tid not in out, "title listed twice"
            out[tid] = (fol, pos)
    return out


def folders(l):
    out = {}
    for i in range(60):
        pos = struct.unpack_from("<h", l, FOLDER_POS + 2 * i)[0]
        raw = l[FOLDER_NAMES + 0x22 * i:FOLDER_NAMES + 0x22 * (i + 1)]
        if pos >= 0 and raw[:2] != b"\0\0":
            out[i] = pos
    return out


def everything(pair):
    l, s = pair
    t = titles(l, "L")
    for k, v in titles(s, "S").items():
        assert k not in t
        t[k] = v
    return t, folders(l)


def check_packed(t, fo, card):
    top = [pos for (fol, pos) in t.values() if fol < 0] + list(fo.values())
    assert len(top) == len(set(top)), "a top level cell is used twice"
    for f in fo:
        slots = sorted(pos for (fol, pos) in t.values() if fol == f)
        assert slots == list(range(len(slots))), f"folder {f} is not packed: {slots}"
    assert all(fol == -1 or fol in fo for fol, _ in t.values()), "title in a missing folder"


def main():
    before_dir, after_dir, tid_hex, want = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
    tid = int(tid_hex, 16)
    b, a = load(before_dir), load(after_dir)
    assert len(a[0]) == L_SIZE and len(a[1]) == S_SIZE
    tb, fb = everything(b)
    ta, fa = everything(a)
    card = struct.unpack_from("<H", a[0], CARD)[0]

    assert set(tb) == set(ta), "the set of titles changed"
    assert ta[tid][0] == want, f"title is in folder {ta[tid][0]}, wanted {want}"
    old_folder = tb[tid][0]
    for k in tb:
        if k != tid and tb[k][0] != old_folder:
            assert ta[k] == tb[k], f"{k:016X} moved but should not have"  # other folders untouched
        if k != tid and tb[k][0] == old_folder and old_folder >= 0:
            assert ta[k][0] == old_folder, "a neighbour left its folder"
            assert ta[k][1] == tb[k][1] - (1 if tb[k][1] > tb[tid][1] else 0), "gap not closed by one slot"
        if k != tid and old_folder < 0 and tb[k][0] < 0:
            assert ta[k] == tb[k], "a top level title moved"
    if want >= 0:
        assert ta[tid][1] == sum(1 for v in tb.values() if v[0] == want), "not placed last in the folder"
    else:
        assert ta[tid][1] != card, "placed on the game card's cell"
    lost = set(fb) - set(fa)
    if lost:
        assert old_folder in lost and not any(v[0] == old_folder for v in ta.values()), "a non-empty folder vanished"
    else:
        assert set(fb) == set(fa)
    check_packed(ta, fa, card)

    # nothing but the tables we own may differ
    own = {"L": [], "S": []}
    for kind, buf_b, buf_a in (("L", b[0], a[0]), ("S", b[1], a[1])):
        _, p, f = MAP[kind]
        for i in range(360):
            own[kind] += [p + 2 * i, p + 2 * i + 1, f + i]
    own["L"] += list(range(FOLDER_POS, FOLDER_POS + 120)) + list(range(FOLDER_NAMES, FOLDER_NAMES + 0x22 * 60))
    for kind, buf_b, buf_a in (("L", b[0], a[0]), ("S", b[1], a[1])):
        diff = {i for i in range(len(buf_b)) if buf_b[i] != buf_a[i]}
        assert diff <= set(own[kind]), f"bytes outside the position tables changed in {kind}: {sorted(diff - set(own[kind]))[:5]}"
    print("independent check OK")


main()
