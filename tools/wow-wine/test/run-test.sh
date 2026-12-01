#!/bin/sh
# Run the copied-syscall regression test against one Wine tree (a GE-style files/ directory).
#
# Usage: tools/wow-wine/test/run-test.sh <wine files/ dir> [prefix dir]
# Env:   MINGW_CC   aarch64 Windows compiler (default: aarch64-w64-mingw32-clang from PATH, e.g. llvm-mingw)
#        QEMU_LD_PREFIX   on a non-aarch64 host: an arm64 root with the glibc the Wine tree needs; the test then
#                         runs through qemu-user (binfmt_misc must have qemu-aarch64 registered)
# Exit:  the test's exit code: 0 = every check passed, 1 = a check failed (the bug), other = could not run.
set -u

fail() { echo "could not run the test: $*" >&2; exit 2; }   # exit 1 is kept for "the bug is there"
[ $# -ge 1 ] || fail "usage: $0 <wine files/ dir> [prefix dir]"
here=$(cd "$(dirname "$0")" && pwd)
files=$(cd "$1" 2>/dev/null && pwd) || fail "no such Wine tree: $1"
[ -x "$files/bin/wine" ] || fail "$files/bin/wine is missing"
tmp=$(mktemp -d) || fail "mktemp"
trap 'rm -rf "$tmp"' EXIT
prefix=$(realpath -m "${2:-$tmp/pfx}")
cc=${MINGW_CC:-aarch64-w64-mingw32-clang}

"$cc" -O2 -Wall -o "$tmp/copied-syscall.exe" "$here/copied-syscall.c" || fail "compiling with $cc"

if [ "$(uname -m)" != aarch64 ] && [ -z "${QEMU_LD_PREFIX:-}" ]; then
    fail "not an aarch64 host: set QEMU_LD_PREFIX to an arm64 root for qemu-user"
fi

export WINEPREFIX="$prefix" WINEDEBUG=-all DISPLAY= WAYLAND_DISPLAY= WINEDLLOVERRIDES="mscoree,mshtml="
echo "wine: $("$files/bin/wine" --version 2>/dev/null)"
[ -d "$prefix/drive_c" ] || "$files/bin/wine" wineboot -i >/dev/null 2>&1
[ -d "$prefix/drive_c" ] || fail "wineboot did not make $prefix"
# run it from C:\ (under qemu-user, some programs started from a path outside the prefix, e.g. in /tmp, crash in qemu
# itself on both the stock and the patched Wine)
cp "$tmp/copied-syscall.exe" "$prefix/drive_c/" || fail "copying the test into $prefix"
status=0
"$files/bin/wine" 'C:\copied-syscall.exe' || status=$?
"$files/bin/wineserver" -w 2>/dev/null
echo "exit code: $status"
exit "$status"
