#!/bin/sh
# Start the 3dscontext service on every boot: turn Luma3DS's autoboot on or off, over the console's FTP server.
#
#   ./scripts/autoboot.sh on  [3dscontext-boot.3dsx]   # needs the 3DSX from the release or `make -f Makefile.boot`
#   ./scripts/autoboot.sh off
#
# on:  keeps your current /boot.3dsx (the homebrew menu, or another launcher) as /3ds/3dscontext/prev-boot.3dsx,
#      puts the launcher in its place, and sets autoboot_mode = 3ds in /luma/config.ini (the old file is kept as
#      config.ini.3dscontext.bak).
# off: sets autoboot_mode = off and puts your previous boot.3dsx back.
# The FTP server is CTX_FTP (default 192.168.1.75:5000): open ftpd on the console first.
set -eu

ftp=${CTX_FTP:-192.168.1.75:5000}
url="ftp://$ftp"
mode=${1:-}
launcher=${2:-3dscontext-boot.3dsx}
tmp=$(mktemp -d)

get() { curl -fsS --max-time 60 "$url$1" -o "$2"; }
put() { curl -fsS --max-time 120 -T "$1" "$url$2"; }
exists() { curl -fsS --max-time 20 -I "$url$1" >/dev/null 2>&1; }
setmode() { # rewrite autoboot_mode in /luma/config.ini
	get /luma/config.ini "$tmp/config.ini"
	grep -q '^autoboot_mode = ' "$tmp/config.ini" || { echo "no autoboot_mode line in /luma/config.ini, left alone" >&2; exit 1; }
	exists /luma/config.ini.3dscontext.bak || put "$tmp/config.ini" /luma/config.ini.3dscontext.bak
	sed "s/^autoboot_mode = .*/autoboot_mode = $1/" "$tmp/config.ini" > "$tmp/config.new"
	put "$tmp/config.new" /luma/config.ini
}

case "$mode" in
on)
	[ -f "$launcher" ] || { echo "$launcher not found" >&2; exit 1; }
	exists /luma/sysmodules/0004013000F7E502.cxi || { echo "install /luma/sysmodules/0004013000F7E502.cxi first" >&2; exit 1; }
	exists /boot.3dsx || { echo "no /boot.3dsx on the SD card" >&2; exit 1; }
	if ! exists /3ds/3dscontext/prev-boot.3dsx; then # never overwrite the saved boot.3dsx with the launcher
		get /boot.3dsx "$tmp/boot.3dsx"
		put "$tmp/boot.3dsx" /3ds/3dscontext/prev-boot.3dsx
	fi
	put "$launcher" /boot.3dsx
	setmode 3ds
	echo "autoboot on: the service starts at every boot. Undo with: $0 off"
	;;
off)
	setmode off
	if exists /3ds/3dscontext/prev-boot.3dsx; then
		get /3ds/3dscontext/prev-boot.3dsx "$tmp/prev.3dsx"
		put "$tmp/prev.3dsx" /boot.3dsx
	fi
	echo "autoboot off, your previous boot.3dsx is back"
	;;
*)
	echo "usage: $0 on [3dscontext-boot.3dsx] | off" >&2
	exit 2
	;;
esac
