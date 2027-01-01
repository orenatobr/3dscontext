#!/usr/bin/env python3
"""Write a synthetic HOME layout (Launcher.dat, SaveData.dat) at the scale of a real console:
system titles in Launcher.dat, games in SaveData.dat, six folders, the game card on cell 1.

    make_fixture.py OUT_DIR
"""
import struct
import sys

out = sys.argv[1]
L, S = bytearray(9560), bytearray(11680)
EMPTY = 0xFFFFFFFFFFFFFFFF
for buf, (t, p, f) in ((L, (0x8, 0xD9A, 0x106A)), (S, (0x8, 0xCB0, 0xF80))):
    for i in range(360):
        struct.pack_into("<Q", buf, t + 8 * i, EMPTY)
        struct.pack_into("<h", buf, p + 2 * i, -1)
        buf[f + i] = 0xFF
for i in range(60):
    struct.pack_into("<h", L, 0x11DC + 2 * i, -1)
struct.pack_into("<H", L, 2, 1)

folder_names = ["GBA", "GBC", "GB", "3DS", "DS", "N64"]
sizes = [31, 8, 9, 40, 42, 31]  # as on a real console
cells = iter(c for c in range(400) if c != 1)  # the game card owns cell 1
slot = 0
for k in range(12):  # system titles
    hi = 0x00040010 if k < 11 else 0x00048004
    struct.pack_into("<Q", L, 0x8 + 8 * k, hi << 32 | (0x22000 + 0x100 * k))
    struct.pack_into("<h", L, 0xD9A + 2 * k, next(cells))
for i, name in enumerate(folder_names):
    struct.pack_into("<h", L, 0x11DC + 2 * i, next(cells))
    L[0x1560 + 0x22 * i:0x1560 + 0x22 * i + 2 * len(name)] = name.encode("utf-16le")
game = 0
for i in range(19):  # top level games
    struct.pack_into("<Q", S, 0x8 + 8 * slot, 0x0004000000000000 | (0x10000 + 0x100 * game))
    struct.pack_into("<h", S, 0xCB0 + 2 * slot, next(cells))
    S[0xF80 + slot] = 0xFF
    slot += 1
    game += 1
for i, n in enumerate(sizes):
    for j in range(n):
        struct.pack_into("<Q", S, 0x8 + 8 * slot, 0x0004000000000000 | (0x10000 + 0x100 * game))
        struct.pack_into("<h", S, 0xCB0 + 2 * slot, j)
        S[0xF80 + slot] = i
        slot += 1
        game += 1
open(f"{out}/Launcher.dat", "wb").write(L)
open(f"{out}/SaveData.dat", "wb").write(S)
print(f"fixture: {game} games, {len(folder_names)} folders")
