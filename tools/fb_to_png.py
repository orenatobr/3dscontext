#!/usr/bin/env python3
"""Turn a screenshot the service wrote (sd:/3ds/3dscontext/shot/<time>-bottom.bin, -top.bin and <time>.txt) into PNG files.

    fb_to_png.py SHOT_PREFIX            # e.g. shot/1798832000  ->  shot/1798832000-bottom.png, -top.png

The screen is stored column by column and turned 90 degrees: pixel (x, y) of a screen h pixels high is at
x * stride + (h - 1 - y) * bytes per pixel. The txt file holds the GPU format and stride of each screen.
"""
import re
import struct
import sys
import zlib

BPP = {0: 4, 1: 3, 2: 2, 3: 2, 4: 2}


def decode(data, fmt, stride, w, h):
    """The screen as h rows of w (r, g, b) tuples."""
    fmt &= 7
    bpp = BPP[fmt]
    rows = [[(0, 0, 0)] * w for _ in range(h)]
    for x in range(w):
        col = x * stride
        for y in range(h):
            o = col + (h - 1 - y) * bpp
            p = data[o:o + bpp]
            if len(p) < bpp:
                continue
            if fmt == 0:
                rgb = (p[3], p[2], p[1])
            elif fmt == 1:
                rgb = (p[2], p[1], p[0])
            else:
                v = p[0] | p[1] << 8
                if fmt == 2:
                    rgb = ((v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3)
                elif fmt == 3:
                    rgb = ((v >> 11) << 3, ((v >> 6) & 31) << 3, ((v >> 1) & 31) << 3)
                else:
                    rgb = ((v >> 12) << 4, ((v >> 8) & 15) << 4, ((v >> 4) & 15) << 4)
            rows[y][x] = rgb
    return rows


def write_png(path, rows):
    h, w = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(c for px in row for c in px) for row in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def main(argv):
    if len(argv) != 1:
        sys.exit(__doc__)
    prefix = argv[0]
    info = open(prefix + ".txt").read()
    for name, w in (("bottom", 320), ("top", 400)):
        m = re.search(rf"{name} pa=\w+ fmt=(\w+) stride=(\d+)", info)
        try:
            data = open(f"{prefix}-{name}.bin", "rb").read()
        except FileNotFoundError:
            continue
        if not m:
            continue
        write_png(f"{prefix}-{name}.png", decode(data, int(m.group(1), 16), int(m.group(2)), w, 240))
        print(f"{prefix}-{name}.png")


if __name__ == "__main__":
    main(sys.argv[1:])
