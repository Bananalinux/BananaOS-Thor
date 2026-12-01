#!/bin/sh
# base/rsinput.c from a ROCKNIX checkout: the SM8550 kernel's rsinput.c as ROCKNIX builds it (the driver patch, then
# the rsinput.c parts of the later rsinput patches, in ROCKNIX's order). Checks it matches base/rsinput.c, or with
# --write replaces it. Run it when ROCKNIX changes the driver, then test/run.sh.
#   base/rebuild.sh <rocknix checkout> [--write]
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
[ -d "$1/projects/ROCKNIX/devices/SM8550/patches/linux" ] || { echo "usage: $0 <rocknix checkout> [--write]" >&2; exit 2; }
P=$1/projects/ROCKNIX/devices/SM8550/patches/linux
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT INT TERM
for p in $(cd "$P" && grep -l 'drivers/input/joystick/rsinput\.c' -- *.patch | sort); do
	# only the hunks for rsinput.c (1003 also changes qcom-hv-haptics.c, 0031 Kconfig and Makefile)
	awk '/^diff /{keep = ($0 ~ /rsinput\.c/)} keep' "$P/$p" > "$T/p"
	patch -s -p1 -f -d "$T" < "$T/p" || { echo "rebuild: $p doesn't apply" >&2; exit 1; }
	echo "applied $p"
done
if [ "$2" = --write ]; then
	cp "$T/drivers/input/joystick/rsinput.c" "$HERE/rsinput.c"; echo "wrote base/rsinput.c"
elif cmp -s "$T/drivers/input/joystick/rsinput.c" "$HERE/rsinput.c"; then
	echo "base/rsinput.c matches"
else
	diff -u "$HERE/rsinput.c" "$T/drivers/input/joystick/rsinput.c" || true
	echo "base/rsinput.c differs from this checkout's driver (--write to take it)"; exit 1
fi
