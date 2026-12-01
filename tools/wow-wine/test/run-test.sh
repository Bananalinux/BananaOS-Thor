#!/bin/sh
# Run the copied-syscall regression test against one Wine tree (a GE-style files/ directory).
#
# Usage: tools/wow-wine/test/run-test.sh <wine files/ dir> [prefix dir]
# Env:   MINGW_CC   aarch64 Windows compiler (default: aarch64-w64-mingw32-clang from PATH, e.g. llvm-mingw)
#        QEMU_LD_PREFIX   on a non-aarch64 host: an arm64 root with the glibc the Wine tree needs; the test then
#                         runs through qemu-user (binfmt_misc must have qemu-aarch64 registered)
# Exit:  the test's exit code: 0 = every check passed, 1 = a check failed (the bug), other = could not run.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
files=$(cd "$1" && pwd)
prefix=$(realpath -m "${2:-$(mktemp -d)/pfx}")
out=$(mktemp -d)
cc=${MINGW_CC:-aarch64-w64-mingw32-clang}

"$cc" -O2 -Wall -o "$out/copied-syscall.exe" "$here/copied-syscall.c"

if [ "$(uname -m)" != aarch64 ] && [ -z "${QEMU_LD_PREFIX:-}" ]; then
    echo "not an aarch64 host: set QEMU_LD_PREFIX to an arm64 root for qemu-user" >&2
    exit 2
fi

export WINEPREFIX="$prefix" WINEDEBUG=-all DISPLAY= WAYLAND_DISPLAY= WINEDLLOVERRIDES="mscoree,mshtml="
echo "wine: $("$files/bin/wine" --version 2>/dev/null)"
[ -d "$prefix" ] || "$files/bin/wine" wineboot -i >/dev/null 2>&1 || true
# run it from C:\ (under qemu-user, some programs started from a path outside the prefix, e.g. in /tmp, crash in qemu
# itself on both the stock and the patched Wine)
cp "$out/copied-syscall.exe" "$prefix/drive_c/"
status=0
"$files/bin/wine" 'C:\copied-syscall.exe' || status=$?
"$files/bin/wineserver" -w 2>/dev/null || true
rm -rf "$out"
echo "exit code: $status"
exit "$status"
