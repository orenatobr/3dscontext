#!/bin/sh
# Move titles around a layout with the host CLI and check each result with the independent Python parser.
#   tests/sweep.sh CLI FIXTURE_DIR OUT_DIR
# Every title that is at the top level goes into each folder; the first title of each folder goes to
# the top level. The fixture is never modified: results go to OUT_DIR.
set -eu
cli=$1
dir=$2
out=$3
here=$(cd "$(dirname "$0")" && pwd)
list=$("$cli" list "$dir/Launcher.dat" "$dir/SaveData.dat")
folders=$(printf '%s\n' "$list" | sed -n 's/^ *[0-9]* \[folder \([0-9]*\)\].*/\1/p')
tops=$(printf '%s\n' "$list" | grep -E '^ {0,2}[0-9]+ [0-9A-F]{16}$' | awk '{print $2}')
firsts=$(printf '%s\n' "$list" | awk '/\[folder/ {want=1; next} want && /^ +0 / {print $2; want=0}')
n=0
for t in $tops; do
	for f in $folders; do
		"$cli" move "$dir/Launcher.dat" "$dir/SaveData.dat" "$t" "$f" "$out" >/dev/null
		python3 -I "$here/check_layout.py" "$dir" "$out" "$t" "$f" >/dev/null
		n=$((n + 1))
	done
done
for t in $firsts; do
	"$cli" move "$dir/Launcher.dat" "$dir/SaveData.dat" "$t" -1 "$out" >/dev/null
	python3 -I "$here/check_layout.py" "$dir" "$out" "$t" -1 >/dev/null
	n=$((n + 1))
done
echo "sweep: $n moves checked by the independent parser"
