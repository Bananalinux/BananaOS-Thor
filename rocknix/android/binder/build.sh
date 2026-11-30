#!/bin/bash
# Builds binder_linux.ko for one ROCKNIX build, on the PC.
#   build.sh <KDIR> <OUT> <BUILD_ID>
# KDIR: that build's kernel tree after its own kernel build (.config, Module.symvers; ROCKNIX:
#       build.ROCKNIX-SM8550.aarch64/build/linux-7.2). CROSS_COMPILE: that build's own compiler prefix (ROCKNIX:
#       .../toolchain/bin/aarch64-rocknix-linux-gnu-). BUILD_ID: /etc/os-release's BUILD_ID of the image it is for.
# Writes OUT/binder_linux.ko and OUT/binder_linux.id (build_id, release, sha256) for binder-load.
set -euo pipefail
KDIR=$(cd "$1" && pwd); OUT=$2; BUILD_ID=$3
: "${CROSS_COMPILE:?set CROSS_COMPILE to the toolchain prefix of the image}"
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
cp "$HERE"/Kbuild "$HERE"/ksyms.h "$HERE"/deps.c "$W"/
for f in binder.c binder_alloc.c binder_alloc.h binderfs.c binder_internal.h binder_netlink.c binder_netlink.h \
         binder_trace.h dbitmap.h; do
    cp "$KDIR/drivers/android/$f" "$W/"
done
# binder_init must fail cleanly when the loader didn't pass the addresses.
python3 -I - "$W/binder.c" <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
old = "static int __init binder_init(void)\n{\n"
assert s.count(old) == 1, "binder_init not found once"
s = s.replace(old, "int binder_ks_resolve(void);\n" + old + "\tif (binder_ks_resolve())\n\t\treturn -EINVAL;\n")
open(p, "w").write(s)
PY
# Without the kernel's Module.symvers (only modules_prepare was run), modpost can't know the exports: it warns, and
# KALLSYMS (a copy of the Thor's /proc/kallsyms) is the check instead.
warn=; [ -f "$KDIR/Module.symvers" ] || warn=KBUILD_MODPOST_WARN=1
# Built in, each file's parameters get their own prefix (binder.debug_mask, binder_alloc.debug_mask); in one module
# they share binder_linux's, and two "debug_mask" make the load fail (sysfs duplicate). Rename the allocator's.
sed -i 's/^module_param_named(debug_mask, binder_alloc_debug_mask,/module_param_named(alloc_debug_mask, binder_alloc_debug_mask,/' "$W/binder_alloc.c"
grep -q '^module_param_named(alloc_debug_mask,' "$W/binder_alloc.c" || { echo "binder_alloc.c: debug_mask parameter not found" >&2; exit 1; }
make -C "$KDIR" ARCH=arm64 CROSS_COMPILE="$CROSS_COMPILE" M="$W" $warn -j"$(nproc)" modules
if [ -n "${KALLSYMS:-}" ]; then
    missing=$("${CROSS_COMPILE}nm" -u "$W/binder_linux.ko" | awk '{ print $2 }' | sort -u |
        while read -r s; do awk -v s="__ksymtab_$s" '$3 == s { f = 1 } END { exit !f }' "$KALLSYMS" || echo "$s"; done)
    [ -z "$missing" ] || { echo "not exported by the running kernel: $missing" >&2; exit 1; }
    echo "every import is exported by the kernel in $KALLSYMS"
elif [ -n "$warn" ]; then
    echo "no Module.symvers and no KALLSYMS: imports not checked" >&2; exit 1
fi
dup=$(strings "$W/binder_linux.ko" | sed -n 's/^parmtype=\([^:]*\):.*/\1/p' | sort | uniq -d)
[ -z "$dup" ] || { echo "module parameters defined twice: $dup" >&2; exit 1; }
release=$(cat "$KDIR/include/config/kernel.release")
modinfo_vermagic=$(strings "$W/binder_linux.ko" | sed -n 's/^vermagic=//p')
case "$modinfo_vermagic" in "$release "*) ;; *) echo "vermagic '$modinfo_vermagic' doesn't start with '$release'" >&2; exit 1;; esac
mkdir -p "$OUT"
cp "$W/binder_linux.ko" "$OUT/"
sum=$(sha256sum "$OUT/binder_linux.ko" | cut -d' ' -f1)
printf 'build_id=%s\nrelease=%s\nsha256=%s\nvermagic=%s\n' "$BUILD_ID" "$release" "$sum" "$modinfo_vermagic" \
    > "$OUT/binder_linux.id"
cat "$OUT/binder_linux.id"
