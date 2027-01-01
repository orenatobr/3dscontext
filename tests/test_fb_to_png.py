#!/usr/bin/env python3
"""tools/fb_to_png.py reads what the C code (source/core/fb.c) wrote: a red bar along the top of a 320x240 screen
in every format, drawn here the way fb.c lays it out, must come back as a red bar along the top."""
import os
import subprocess
import sys
import tempfile

from PIL import Image

here = os.path.dirname(os.path.abspath(__file__))
tool = os.path.join(here, "..", "tools", "fb_to_png.py")


def raw(fmt, stride, rgb):
    bpp = {0: 4, 1: 3, 2: 2, 3: 2, 4: 2}[fmt]
    buf = bytearray(stride * 320)
    r, g, b = rgb
    for x in range(320):
        for y in range(240):
            if y < 10 or x < 5:  # bar along the top, and one along the left edge
                o = x * stride + (239 - y) * bpp
                if fmt == 0:
                    buf[o:o + 4] = bytes([255, b, g, r])
                elif fmt == 1:
                    buf[o:o + 3] = bytes([b, g, r])
                else:
                    v = {2: (r >> 3) << 11 | (g >> 2) << 5 | b >> 3, 3: (r >> 3) << 11 | (g >> 3) << 6 | (b >> 3) << 1 | 1, 4: (r >> 4) << 12 | (g >> 4) << 8 | (b >> 4) << 4 | 15}[fmt]
                    buf[o:o + 2] = bytes([v & 255, v >> 8])
    return bytes(buf)


with tempfile.TemporaryDirectory() as d:
    for fmt in range(5):
        stride = 240 * {0: 4, 1: 3, 2: 2, 3: 2, 4: 2}[fmt]
        prefix = os.path.join(d, f"s{fmt}")
        open(prefix + "-bottom.bin", "wb").write(raw(fmt, stride, (248, 0, 0)))
        open(prefix + ".txt", "w").write(f"bottom pa=18000000 fmt=0000030{fmt} stride={stride} sel=0\ntop pa=18000000 fmt=00000002 stride=480 sel=0\n")
        subprocess.run([sys.executable, "-I", tool, prefix], check=True, capture_output=True)
        img = Image.open(prefix + "-bottom.png")
        assert img.size == (320, 240)
        assert img.getpixel((100, 3))[0] >= 240 and img.getpixel((100, 3))[1] < 16, (fmt, img.getpixel((100, 3)))
        assert img.getpixel((2, 100))[0] >= 240, fmt  # left edge
        assert img.getpixel((100, 100)) == (0, 0, 0), fmt  # the rest is untouched
        assert img.getpixel((100, 236)) == (0, 0, 0), fmt
print("fb_to_png OK")
