#!/usr/bin/env python3
"""Turn a screenshot the service wrote (sd:/3ds/3dscontext/shot/<time>-bottom.bin, -top.bin and <time>.txt) into PNG files.

    fb_to_png.py SHOT_PREFIX            # e.g. shot/1798832000  ->  shot/1798832000-bottom.png, -top.png

The screen is stored column by column and turned 90 degrees: pixel (x, y) of a screen h pixels high is at
x * stride + (h - 1 - y) * bytes per pixel. The txt file holds the GPU format and stride of each screen.
"""
import re
import sys

from PIL import Image

BPP = {0: 4, 1: 3, 2: 2, 3: 2, 4: 2}


def decode(data, fmt, stride, w, h):
    fmt &= 7
    bpp = BPP[fmt]
    img = Image.new("RGB", (w, h))
    px = img.load()
    for x in range(w):
        col = x * stride
        for y in range(h):
            o = col + (h - 1 - y) * bpp
            p = data[o:o + bpp]
            if len(p) < bpp:
                continue
            if fmt == 0:
                px[x, y] = (p[3], p[2], p[1])
            elif fmt == 1:
                px[x, y] = (p[2], p[1], p[0])
            else:
                v = p[0] | p[1] << 8
                if fmt == 2:
                    px[x, y] = ((v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3)
                elif fmt == 3:
                    px[x, y] = ((v >> 11) << 3, ((v >> 6) & 31) << 3, ((v >> 1) & 31) << 3)
                else:
                    px[x, y] = ((v >> 12) << 4, ((v >> 8) & 15) << 4, ((v >> 4) & 15) << 4)
    return img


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
        decode(data, int(m.group(1), 16), int(m.group(2)), w, 240).save(f"{prefix}-{name}.png")
        print(f"{prefix}-{name}.png")


if __name__ == "__main__":
    main(sys.argv[1:])
