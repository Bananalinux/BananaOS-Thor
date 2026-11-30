#!/bin/sh
# rocknix/android/binder-load against a fake /proc/kallsyms, os-release and module folder, with stub insmod/mount:
# it loads only the module built for the running BUILD_ID and release, passes every one of the 13 addresses, and
# refuses missing or ambiguous symbols without calling insmod.
HERE=$(cd "$(dirname "$0")/.." && pwd)
L=$HERE/android/binder-load
fail=0
SYMS="can_nice file_close_fd list_lru_del lock_vma_under_rcu put_ipc_ns security_binder_set_context_mgr
security_binder_transaction security_binder_transfer_binder security_binder_transfer_file task_work_add
__wake_up_pollfree zap_vma_range init_ipc_ns"
setup() {
    T=$(mktemp -d)
    mkdir -p "$T/kmod/abc123" "$T/bin" "$T/dev"
    printf 'OS_NAME="ROCKNIX"\nBUILD_ID="abc123"\n' > "$T/os-release"
    i=16
    : > "$T/kallsyms"
    for s in $SYMS; do
        printf 'ffffdb639dd%05x T %s\n' $i "$s" >> "$T/kallsyms"; i=$((i + 16))
    done
    printf 'ffffdb639de00000 t can_nice_helper\nffffdb639de00010 T __ksymtab_can_nice\nffffdb639de00020 t can_nice\t[somemod]\n' >> "$T/kallsyms"
    printf 'MODULEBYTES' > "$T/kmod/abc123/binder_linux.ko"
    sum=$(sha256sum "$T/kmod/abc123/binder_linux.ko" | cut -d' ' -f1)
    printf 'build_id=abc123\nrelease=7.2.0\nsha256=%s\n' "$sum" > "$T/kmod/abc123/binder_linux.id"
    printf '#!/bin/sh\necho "$@" > %s/insmod.args\n' "$T" > "$T/bin/insmod"
    printf '#!/bin/sh\necho "$@" > %s/mount.args\nmkdir -p %s/dev/binderfs && : > %s/dev/binderfs/binder-control\n' "$T" "$T" "$T" > "$T/bin/mount"
    chmod +x "$T/bin/insmod" "$T/bin/mount"
    : > "$T/modules"
}
run() {
    BL_OS_RELEASE=$T/os-release BL_KALLSYMS=$T/kallsyms BL_RELEASE=7.2.0 BL_MODULES=$T/modules \
    BL_BINDERFS=$T/dev/binderfs BL_INSMOD=$T/bin/insmod BL_MOUNT=$T/bin/mount sh "$L" "$T/kmod" > "$T/out" 2>&1
    echo $? > "$T/rc"
}
check() { # name expected-rc expect-insmod(yes/no)
    rc=$(cat "$T/rc")
    [ "$rc" = "$2" ] || { echo "FAIL android-binder-load ($1): exit $rc, want $2: $(cat "$T/out")"; fail=1; }
    if [ "$3" = yes ]; then [ -f "$T/insmod.args" ] || { echo "FAIL android-binder-load ($1): insmod not called"; fail=1; }
    else [ ! -f "$T/insmod.args" ] || { echo "FAIL android-binder-load ($1): insmod called"; fail=1; }; fi
}

setup; run; check "good" 0 yes
if [ -f "$T/insmod.args" ]; then
    args=$(cat "$T/insmod.args")
    case "$args" in "$T/kmod/abc123/binder_linux.ko "*) ;; *) echo "FAIL android-binder-load: insmod args '$args'"; fail=1;; esac
    i=16
    for s in $SYMS; do
        want=$(printf 'addr_%s=0xffffdb639dd%05x' "$s" $i); i=$((i + 16))
        printf '%s\n' $args | grep -qxF "$want" || { echo "FAIL android-binder-load: no $want"; fail=1; }
    done
    [ "$(printf '%s\n' $args | grep -c '^addr_')" = 13 ] || { echo "FAIL android-binder-load: not 13 addresses"; fail=1; }
    grep -q -- "-t binder binder $T/dev/binderfs" "$T/mount.args" || { echo "FAIL android-binder-load: binderfs not mounted"; fail=1; }
fi
rm -rf "$T"

setup; sed -i 's/abc123/zzz999/' "$T/os-release"; run; check "other BUILD_ID" 2 no; rm -rf "$T"
setup; run_rel() { BL_OS_RELEASE=$T/os-release BL_KALLSYMS=$T/kallsyms BL_RELEASE=7.2.1 BL_MODULES=$T/modules \
    BL_BINDERFS=$T/dev/binderfs BL_INSMOD=$T/bin/insmod BL_MOUNT=$T/bin/mount sh "$L" "$T/kmod" > "$T/out" 2>&1; echo $? > "$T/rc"; }
run_rel; check "other release" 2 no; rm -rf "$T"
setup; printf 'X' >> "$T/kmod/abc123/binder_linux.ko"; run; check "checksum" 2 no; rm -rf "$T"
setup; grep -v ' zap_vma_range$' "$T/kallsyms" > "$T/k2"; mv "$T/k2" "$T/kallsyms"; run; check "missing symbol" 3 no; rm -rf "$T"
setup; printf 'ffffdb639df00000 t task_work_add\n' >> "$T/kallsyms"; run; check "ambiguous symbol" 3 no; rm -rf "$T"
setup; sed -i 's/^[0-9a-f]* \(T init_ipc_ns\)/0000000000000000 \1/' "$T/kallsyms"; run; check "hidden addresses" 3 no; rm -rf "$T"
# already loaded: only binderfs is mounted
setup; echo "binder_linux 393216 0 - Live 0x0" > "$T/modules"; run; check "loaded" 0 no
[ -f "$T/mount.args" ] || { echo "FAIL android-binder-load (loaded): binderfs not mounted"; fail=1; }; rm -rf "$T"
# ready: nothing to do
setup; mkdir -p "$T/dev/binderfs"; : > "$T/dev/binderfs/binder-control"; echo "binder_linux 1 0 - Live 0x0" > "$T/modules"
run; check "ready" 0 no; [ ! -f "$T/mount.args" ] || { echo "FAIL android-binder-load (ready): mounted again"; fail=1; }; rm -rf "$T"
sh -n "$L" || { echo "FAIL android-binder-load: sh -n"; fail=1; }
[ $fail = 0 ] && echo "android-binder-load: all passed"
exit $fail
