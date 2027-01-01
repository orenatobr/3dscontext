#!/usr/bin/env python3
"""Read a Luma3DS ARM11 crash dump (sd:/luma/dumps/arm11/crash_dump_*.dmp).

    decode_crash.py DUMP.dmp [ELF]

Prints which process crashed (name and title id), the exception type and the registers. With the ELF
the process was built from (3dscontext.elf for the app, 3dscontextd.elf for the service) it also
turns pc and lr into function and line with arm-none-eabi-addr2line (from devkitARM, or in Docker).
Layout from Luma3DS `exceptions.h`: a header, the registers, the code and stack around pc and sp,
then additional data that ends with the process name and the title id.
"""
import struct
import subprocess
import sys

TYPES = {0: "reset", 1: "undefined instruction", 2: "prefetch abort", 3: "data abort", 4: "svc (user break)", 5: "fiq", 6: "irq"}
REGS = [f"r{i}" for i in range(13)] + ["sp", "lr", "pc", "cpsr", "fpexc", "fpinst", "fpinst2"]


def main(argv):
    if not 1 <= len(argv) <= 2:
        sys.exit(__doc__)
    d = open(argv[0], "rb").read()
    magic1, magic2, vmaj, vmin, proc, core, etype, total, regsz, codesz, stacksz, addsz = struct.unpack_from("<IIHHHHIIIIII", d, 0)
    if (magic1, magic2) != (0xDEADC0DE, 0xDEADCAFE):
        sys.exit("not a Luma crash dump")
    print(f"Luma dump v{vmaj}.{vmin}, processor {'arm11' if proc == 11 else proc}, core {core}, exception: {TYPES.get(etype, etype)}")
    regs = struct.unpack_from(f"<{regsz // 4}I", d, 0x28)
    named = dict(zip(REGS, regs))
    print("  " + "  ".join(f"{k}={v:08x}" for k, v in named.items() if k in ("pc", "lr", "sp", "cpsr")))
    print("  " + "  ".join(f"{k}={named[k]:08x}" for k in REGS[:13] if k in named))
    add = d[0x28 + regsz + codesz + stacksz:0x28 + regsz + codesz + stacksz + addsz]
    if len(add) >= 16:
        name = add[:8].rstrip(b"\0").decode(errors="replace")
        tid = struct.unpack_from("<Q", add, 8)[0]
        print(f"process: {name!r}, title id {tid:016X}")
    if len(argv) == 2:
        for label in ("pc", "lr"):
            if label not in named:
                continue
            out = subprocess.run(["arm-none-eabi-addr2line", "-f", "-C", "-e", argv[1], f"{named[label]:#x}"], capture_output=True, text=True)
            print(f"  {label} -> " + (" at ".join(out.stdout.split("\n")[:2]) if out.returncode == 0 else out.stderr.strip()))


main(sys.argv[1:])
