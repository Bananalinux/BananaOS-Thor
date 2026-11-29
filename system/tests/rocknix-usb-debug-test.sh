#!/bin/sh
# rocknix/tests/thor.sh's usb-debug checks hold whatever the caller's machine is like: run in a temporary folder whose
# name has a space, with BANANA_USBGADGET and BANANA_SYSTEMCTL left in the environment pointing nowhere (both made
# "usb-debug status: down" and "a second up" fail before: the stand-ins were found on PATH and their paths unquoted).
# Only the usb-debug lines are judged here (update's own paths are unquoted: on the handheld they have no spaces).
HERE=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/with space"
out=$(TMPDIR="$T/with space" BANANA_USBGADGET=/nonexistent/usbgadget BANANA_SYSTEMCTL=/nonexistent/systemctl sh "$HERE/rocknix/tests/thor.sh" 2>&1)
bad=$(printf '%s\n' "$out" | grep -E '^FAIL rocknix thor: (usb-debug|a second up)')
[ -z "$bad" ] || { printf 'FAIL rocknix-usb-debug: %s\n' "$bad"; exit 1; }
echo "rocknix-usb-debug: all checks passed"
