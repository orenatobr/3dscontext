#!/bin/sh
# Build out/0004013000F7E502.cxi, the background service Luma3DS loads from sdmc:/luma/sysmodules/.
# Needs 3dscontextd.elf (docker run ... make -f Makefile.daemon) and makerom on PATH. Run from the repository root.
#
# When 3dscontextd-probe.elf exists (make -f Makefile.daemon probe) it also builds out/0004013000F7E502-probe.cxi,
# the diagnostic service of docs/PROBE.md. Its exheader adds the debug system calls and the force debug flag; rename
# it to 0004013000F7E502.cxi on the SD card to use it, and put the normal one back afterwards.
set -eu
mkdir -p out
[ -f 3dscontextd.elf ] || { echo "3dscontextd.elf missing: run make -f Makefile.daemon" >&2; exit 1; }
makerom -f ncch -rsf meta/daemon.rsf -elf 3dscontextd.elf -o out/0004013000F7E502.cxi
ls -l out/0004013000F7E502.cxi
if [ -f 3dscontextd-probe.elf ]; then
	awk '{ print } /OutputDebugString: 0x3D/ { print "    OpenProcess: 0x33"; print "    DebugActiveProcess: 0x60"; print "    GetProcessList: 0x65"; print "    QueryDebugProcessMemory: 0x69"; print "    ReadProcessMemory: 0x6A" }' meta/daemon.rsf |
		sed 's/EnableForceDebug  *: false/EnableForceDebug              : true/' > out/daemon-probe.rsf
	makerom -f ncch -rsf out/daemon-probe.rsf -elf 3dscontextd-probe.elf -o out/0004013000F7E502-probe.cxi
	ls -l out/0004013000F7E502-probe.cxi
fi
