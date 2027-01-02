#!/bin/sh
# Build the background service for every HOME Menu region: out/0004013000F7E502-<REGION>.cxi
# (copy the one for your console to sd:/luma/sysmodules/0004013000F7E502.cxi, the name Luma loads).
# The exheader names the HOME Menu's own saves, which differ per region, so there is one file per region.
# Needs 3dscontextd.elf (docker run ... make -f Makefile.daemon) and makerom on PATH. Run from the repository root.
#
#   ./scripts/build-daemon.sh            # all regions
#   ./scripts/build-daemon.sh EUR USA    # some regions
#
# When 3dscontextd-probe.elf exists (make -f Makefile.daemon probe) it also builds out/0004013000F7E502-probe.cxi,
# the diagnostic service of docs/PROBE.md (EUR saves). Rename it to 0004013000F7E502.cxi on the SD card to use it.
set -eu
mkdir -p out
[ -f 3dscontextd.elf ] || { echo "3dscontextd.elf missing: run make -f Makefile.daemon" >&2; exit 1; }

# region extdata_id system_save_id (HOME Menu of each region)
ids() {
	case "$1" in
	JPN) echo "0x82 0x00020082" ;;
	USA) echo "0x8F 0x0002008F" ;;
	EUR) echo "0x98 0x00020098" ;;
	CHN) echo "0xA1 0x000200A1" ;;
	KOR) echo "0xA9 0x000200A9" ;;
	TWN) echo "0xB1 0x000200B1" ;;
	*) echo "unknown region: $1" >&2; exit 1 ;;
	esac
}

fill() { # region -> rsf on stdout
	# shellcheck disable=SC2046 # ids prints two words on purpose: extdata id, system save id
	set -- "$1" $(ids "$1")
	sed -e "s/@REGION@/$1/g" -e "s/@EXT@/$2/g" -e "s/@SYS@/$3/g" meta/daemon.rsf.in
}

[ $# -gt 0 ] || set -- JPN USA EUR CHN KOR TWN
for region in "$@"; do
	fill "$region" > "out/daemon-$region.rsf"
	makerom -f ncch -rsf "out/daemon-$region.rsf" -elf 3dscontextd.elf -o "out/0004013000F7E502-$region.cxi"
	ls -l "out/0004013000F7E502-$region.cxi"
done
if [ -f 3dscontextd-probe.elf ]; then
	fill EUR | awk '{ print } /OutputDebugString: 0x3D/ { print "    OpenProcess: 0x33"; print "    DebugActiveProcess: 0x60"; print "    GetProcessList: 0x65"; print "    QueryDebugProcessMemory: 0x69"; print "    ReadProcessMemory: 0x6A" }' |
		sed 's/EnableForceDebug  *: false/EnableForceDebug              : true/' > out/daemon-probe.rsf
	makerom -f ncch -rsf out/daemon-probe.rsf -elf 3dscontextd-probe.elf -o out/0004013000F7E502-probe.cxi
	ls -l out/0004013000F7E502-probe.cxi
fi
