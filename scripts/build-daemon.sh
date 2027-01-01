#!/bin/sh
# Build out/0004013000F7E502.cxi, the background service Luma3DS loads from sdmc:/luma/sysmodules/.
# Needs 3dscontextd.elf (docker run ... make -f Makefile.daemon) and makerom on PATH. Run from the repository root.
set -eu
mkdir -p out
[ -f 3dscontextd.elf ] || { echo "3dscontextd.elf missing: run make -f Makefile.daemon" >&2; exit 1; }
makerom -f ncch -rsf meta/daemon.rsf -elf 3dscontextd.elf -o out/0004013000F7E502.cxi
ls -l out/0004013000F7E502.cxi
