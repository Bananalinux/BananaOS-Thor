#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Builds nologo.cpio: a newc cpio with one file, usr/bin/rocknix-splash (this folder's stand-in), owned by root,
# mode 0755, all times 0, so the same input always gives the same bytes. The boot entry banana.conf hands it to the
# kernel as an initrd; the kernel unpacks it over its built-in initramfs (README.md here).
#   make-cpio.sh [--top keep|black] <out.cpio>
# Prints the cpio's md5 and sha256 (banana-bootlogo install checks the md5 on the Thor).
set -euo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
top=keep
if [[ ${1:-} == --top ]]; then
    top=${2:?--top keep or black}
    shift 2
fi
[[ $top == keep || $top == black ]] || { echo "make-cpio.sh: --top is keep or black, not $top" >&2; exit 2; }
out=${1:?usage: make-cpio.sh [--top keep|black] <out.cpio>}
command -v cpio >/dev/null || { echo "make-cpio.sh: needs cpio" >&2; exit 1; }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/root/usr/bin"
sed "s/^BANANA_TOP=keep\$/BANANA_TOP=$top/" "$HERE/rocknix-splash" > "$T/root/usr/bin/rocknix-splash"
grep -qx "BANANA_TOP=$top" "$T/root/usr/bin/rocknix-splash" || { echo "make-cpio.sh: BANANA_TOP line not found" >&2; exit 1; }
sh -n "$T/root/usr/bin/rocknix-splash"
chmod 0755 "$T/root/usr" "$T/root/usr/bin" "$T/root/usr/bin/rocknix-splash"
touch -h -d @0 "$T/root/usr" "$T/root/usr/bin" "$T/root/usr/bin/rocknix-splash"
# only the file is listed (not usr/ or usr/bin/): the built-in initramfs has those directories already, and a
# directory entry would reset their modes and times
(cd "$T/root" && printf '%s\n' usr/bin/rocknix-splash |
    cpio --quiet -o -H newc -R 0:0 --reproducible > "$T/out.cpio")
mv "$T/out.cpio" "$out"
md5sum "$out"
sha256sum "$out"
