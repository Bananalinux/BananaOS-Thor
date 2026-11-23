#!/bin/sh
# android/system/hwd/tests/hwd-test.sh under a TMPDIR deeper than a Unix socket's path allows (107 bytes): it used to
# stop at "starts" with "File name too long"; its socket now goes in a short folder of its own.
HERE=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
L=$T/a-folder-name-long-enough-that-the-test-trees-below-it/leave-no-room-for-the-socket-of-the-daemon
mkdir -p "$L"
out=$(TMPDIR=$L sh "$HERE/android/system/hwd/tests/hwd-test.sh" 2>&1)
printf '%s\n' "$out" | tail -n 1 | grep -q ' 0 failed$' || { echo "FAIL hwd-long-tmpdir: $(printf '%s\n' "$out" | grep -A2 '^FAIL' | head -n 6)"; exit 1; }
echo "hwd-long-tmpdir: all checks passed"
