#!/usr/bin/env python3
"""tools/probe_diff.py finds the one word that moved between two synthetic dumps."""
import os
import struct
import subprocess
import sys
import tempfile

here = os.path.dirname(os.path.abspath(__file__))
tool = os.path.join(here, "..", "tools", "probe_diff.py")


def dump(path, selected, noise):
    heap = bytearray(0x1000)
    struct.pack_into("<I", heap, 0x100, selected)        # the selected index
    struct.pack_into("<I", heap, 0x200, 100000 + noise)  # a big number that changes: not an index
    struct.pack_into("<I", heap, 0x300, 7)               # a small number that does not change
    for i in range(12):                                    # the title id table
        struct.pack_into("<Q", heap, 0x400 + 8 * i, 0x0004000000000100 + (i << 8))
    with open(path, "wb") as f:
        f.write(b"CTXP")
        f.write(struct.pack("<II", 0x08000000, len(heap)))
        f.write(heap)


with tempfile.TemporaryDirectory() as d:
    a, b, sd = (os.path.join(d, n) for n in ("a.bin", "b.bin", "SaveData.dat"))
    dump(a, 3, 1)
    dump(b, 9, 2)
    raw = bytearray(11680)
    for i in range(12):
        struct.pack_into("<Q", raw, 0x8 + 8 * i, 0x0004000000000100 + (i << 8))
    open(sd, "wb").write(raw)
    out = subprocess.run([sys.executable, "-I", tool, a, b, "--savedata", sd], capture_output=True, text=True, check=True).stdout
    assert "1 candidate word(s)" in out, out
    assert "0x08000100: 3 -> 9" in out, out
    assert "table+-768" in out, out  # the index sits 0x300 below the title id table
    assert "0x8000400" in out.split("\n")[0], out
    bad = os.path.join(d, "bad.bin")
    open(bad, "wb").write(b"nope")
    r = subprocess.run([sys.executable, "-I", tool, bad, b], capture_output=True, text=True)
    assert r.returncode != 0 and "not a probe dump" in r.stderr
print("probe_diff OK")
