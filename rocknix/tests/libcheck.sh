#!/bin/sh
# The sideload's guard against a ROCKNIX update (rocknix/sideload/banana-libcheck): before banana-root.service lays the
# menu's files over ROCKNIX's root, every ELF file of the sideload (the overlay's usr/bin and usr/lib, /storage/.banana/bin)
# must find each library it needs (the overlay's own first, then ROCKNIX's) with the symbol versions it asks for. On
# stand-ins built here (a library with versions FAKE_1.0 / FAKE_2.0, a program that needs FAKE_2.0, no libc):
# a complete root passes; a missing library, an old library and a bundled library whose own library is missing fail,
# with a reason file and the overlay left unmounted, so 099-banana keeps EmulationStation and schedules a toast;
# a second run with nothing changed is skipped (cache), a new ROCKNIX version or a new binary checks again.
HERE=$(cd "$(dirname "$0")/.." && pwd)
K=$HERE/sideload
C=$K/banana-libcheck
fail=0
f() { echo "FAIL libcheck: $*"; fail=1; }
command -v cc >/dev/null || { echo "libcheck test skipped (no cc)"; exit 0; }
bash --posix -n "$C" || f "banana-libcheck isn't POSIX sh"
bash --posix -n "$K/099-banana" || f "099-banana isn't POSIX sh"
T=$(mktemp -d)
trap '[ -n "$KEEP" ] || rm -rf "$T"' EXIT
[ -n "$KEEP" ] && echo "$T"

# ---- the stand-ins ----
S=$T/src; mkdir -p "$S/v1" "$S/v2" "$S/dep"
printf 'FAKE_1.0 { global: f1; local: *; };\n' > "$S/v1.map"
printf 'FAKE_1.0 { global: f1; local: *; };\nFAKE_2.0 { global: f2; } FAKE_1.0;\n' > "$S/v2.map"
printf 'int f1(void){return 1;}\n' > "$S/v1.c"
printf 'int f1(void){return 1;}\nint f2(void){return 2;}\n' > "$S/v2.c"
printf 'int f2(void);\nvoid _start(void){f2();for(;;);}\n' > "$S/prog.c"
printf 'int f2(void);\nint g(void){return f2();}\n' > "$S/bundled.c"
cc -shared -fPIC -nostdlib -Wl,-soname,libfake.so.1 -Wl,--version-script="$S/v1.map" -o "$S/v1/libfake.so.1" "$S/v1.c" &&
cc -shared -fPIC -nostdlib -Wl,-soname,libfake.so.1 -Wl,--version-script="$S/v2.map" -o "$S/v2/libfake.so.1" "$S/v2.c" &&
cc -nostdlib -fPIE -pie -Wl,--dynamic-linker=/lib/ld-fake.so.1 -o "$S/banana-ui" "$S/prog.c" -L"$S/v2" -l:libfake.so.1 &&
cc -shared -fPIC -nostdlib -Wl,-soname,libbundled.so.1 -o "$S/libbundled.so.1" "$S/bundled.c" -L"$S/v2" -l:libfake.so.1 ||
    { echo "FAIL libcheck: cannot build the stand-ins"; exit 1; }

# a ROCKNIX root ($1) and a sideload ($2: /storage/.banana) with the program in the overlay's usr/bin, a script beside it
rocknix() {
    mkdir -p "$1/usr/lib" "$1/etc"; ln -sfn usr/lib "$1/lib"; : > "$1/usr/lib/ld-fake.so.1"
    printf 'OS_NAME="ROCKNIX"\nOS_VERSION="20261113"\nBUILD_ID="71c631012c9b"\n' > "$1/etc/os-release"
}
sideload() {
    mkdir -p "$1/root/usr/bin" "$1/root/usr/lib" "$1/bin"
    cp "$S/banana-ui" "$1/root/usr/bin/"
    printf '#!/bin/sh\necho start\n' > "$1/root/usr/bin/start_banana.sh"; printf '#!/bin/sh\n' > "$1/bin/banana-ns"
}
run() { LIBCHECK_ROOT=$1 BANANA_DIR=$2 sh "$C" >"$T/out" 2>&1; }

# complete: libfake with FAKE_2.0 in ROCKNIX's /usr/lib
R=$T/ok/root; B=$T/ok/banana; rocknix "$R"; sideload "$B"
cp "$S/v2/libfake.so.1" "$R/usr/lib/libfake.so.1.2"; ln -s libfake.so.1.2 "$R/usr/lib/libfake.so.1"
run "$R" "$B" || f "a complete root failed: $(cat "$T/out" "$B/libcheck.failed" 2>/dev/null)"
[ -s "$B/libcheck.ok" ] || f "no libcheck.ok after a pass"
[ -e "$B/libcheck.failed" ] && f "libcheck.failed after a pass"
# nothing changed: skipped (the library gone unnoticed proves no check ran)
rm "$R/usr/lib/libfake.so.1.2"
run "$R" "$B" || f "the second run wasn't skipped from the cache: $(cat "$B/libcheck.failed" 2>/dev/null)"
# a new ROCKNIX version: checked again, now failing
sed -i 's/20261113/20261201/' "$R/etc/os-release"
run "$R" "$B" && f "a new ROCKNIX without libfake passed (cache not keyed on os-release)"
grep -q 'banana-ui.*libfake.so.1' "$B/libcheck.failed" 2>/dev/null || f "no reason naming banana-ui and libfake.so.1: $(cat "$B/libcheck.failed" 2>/dev/null)"
grep -q '20261201' "$B/libcheck.failed" 2>/dev/null || f "the reason doesn't name the ROCKNIX version"
[ -e "$B/libcheck.ok" ] && f "libcheck.ok kept after a failure"
# fixed again (ROCKNIX brings it back): passes, the reason goes
cp "$S/v2/libfake.so.1" "$R/usr/lib/libfake.so.1.2"
run "$R" "$B" || f "the fixed root failed"
[ -e "$B/libcheck.failed" ] && f "libcheck.failed left after a pass"
# a new binary in the overlay (same ROCKNIX): checked again
cp "$S/v1/libfake.so.1" "$R/usr/lib/libfake.so.1.2"
printf '\n' >> "$B/root/usr/bin/banana-ui"
run "$R" "$B" && f "a changed overlay binary wasn't checked again (cache not keyed on the overlay)"

# an old library: libfake without FAKE_2.0
R=$T/old/root; B=$T/old/banana; rocknix "$R"; sideload "$B"; cp "$S/v1/libfake.so.1" "$R/usr/lib/"
run "$R" "$B" && f "an old libfake (no FAKE_2.0) passed"
grep -q 'FAKE_2.0' "$B/libcheck.failed" 2>/dev/null || f "the reason doesn't name FAKE_2.0: $(cat "$B/libcheck.failed" 2>/dev/null)"

# the program interpreter gone (ld-linux-aarch64.so.1 on the Thor)
R=$T/interp/root; B=$T/interp/banana; rocknix "$R"; sideload "$B"; cp "$S/v2/libfake.so.1" "$R/usr/lib/"; rm "$R/usr/lib/ld-fake.so.1"
run "$R" "$B" && f "a missing program interpreter passed"
grep -q 'ld-fake.so.1' "$B/libcheck.failed" 2>/dev/null || f "the reason doesn't name the interpreter: $(cat "$B/libcheck.failed" 2>/dev/null)"

# a bundled library (like libssh2.so.1) in the overlay's usr/lib: found there; its own needs checked against ROCKNIX
R=$T/bun/root; B=$T/bun/banana; rocknix "$R"; sideload "$B"
cc -nostdlib -fPIE -pie -Wl,--dynamic-linker=/lib/ld-fake.so.1 -o "$B/bin/banana-bootsplash" "$S/prog.c" -L"$S" -l:libbundled.so.1 -L"$S/v2" -l:libfake.so.1 2>/dev/null ||
    f "cannot build the bundled stand-in"
cp "$S/libbundled.so.1" "$B/root/usr/lib/"; cp "$S/v2/libfake.so.1" "$R/usr/lib/"
run "$R" "$B" || f "a bundled library in the overlay wasn't found: $(cat "$B/libcheck.failed" 2>/dev/null)"
rm "$R/usr/lib/libfake.so.1"; rm -f "$B/libcheck.ok"
run "$R" "$B" && f "a bundled library's missing dependency passed"
grep -q 'libbundled.so.1.*libfake.so.1' "$B/libcheck.failed" 2>/dev/null || f "the reason doesn't name libbundled's libfake: $(cat "$B/libcheck.failed" 2>/dev/null)"

# another version's files (banana-swap's and the update script's candidate: LIBCHECK_UPPER, LIBCHECK_BIN), the result
# files in a folder of their own: the candidate's missing library fails it while the running version's root passes,
# and the running version's libcheck.ok / libcheck.failed aren't touched
R=$T/cand/root; B=$T/cand/banana; rocknix "$R"; sideload "$B"; cp "$S/v1/libfake.so.1" "$R/usr/lib/"
rm -f "$B/root/usr/bin/banana-ui"     # (the running version: no ELF file needing FAKE_2.0)
run "$R" "$B" || f "candidate: the running version failed: $(cat "$B/libcheck.failed" 2>/dev/null)"
cp "$B/libcheck.ok" "$T/cand.ok"
mkdir -p "$T/cand/new/root/usr/bin" "$T/cand/new/kit" "$T/cand/check"; cp "$S/banana-ui" "$T/cand/new/root/usr/bin/"
LIBCHECK_ROOT=$R BANANA_DIR=$T/cand/check LIBCHECK_UPPER=$T/cand/new/root LIBCHECK_BIN=$T/cand/new/kit sh "$C" >"$T/out" 2>&1 &&
    f "candidate: a new root needing FAKE_2.0 passed against a ROCKNIX with FAKE_1.0 only"
grep -q 'FAKE_2.0' "$T/cand/check/libcheck.failed" 2>/dev/null || f "candidate: the reason isn't in its own folder: $(cat "$T/out")"
cmp -s "$B/libcheck.ok" "$T/cand.ok" && [ ! -e "$B/libcheck.failed" ] || f "candidate: the running version's result files changed"
# and its kit's programs (the boot animation) are checked too
rm "$T/cand/new/root/usr/bin/banana-ui"; cp "$S/banana-ui" "$T/cand/new/kit/banana-bootsplash"; rm -rf "$T/cand/check"; mkdir -p "$T/cand/check"
LIBCHECK_ROOT=$R BANANA_DIR=$T/cand/check LIBCHECK_UPPER=$T/cand/new/root LIBCHECK_BIN=$T/cand/new/kit sh "$C" >/dev/null 2>&1 &&
    f "candidate: a kit program needing FAKE_2.0 passed"

# no python3 to check with: failed too (the menu needs it for its systems list anyway)
R=$T/ok/root; B=$T/ok/banana; rm -f "$B/libcheck.ok"; mkdir -p "$T/nopy"
for t in sh cat stat sed rm mv printf grep head tr; do p=$(command -v $t) && ln -sf "$p" "$T/nopy/$t"; done
PATH=$T/nopy LIBCHECK_ROOT=$R BANANA_DIR=$B "$T/nopy/sh" "$C" >/dev/null 2>&1 && f "passed without python3"
grep -q 'python3' "$B/libcheck.failed" 2>/dev/null || f "the reason doesn't say python3 is missing"

# ---- banana-root.service: the check before the overlay; a failure keeps it unmounted ----
U=$K/banana-root.service
grep -qx 'ExecStartPre=/storage/.banana/bin/banana-libcheck' "$U" || f "banana-root.service doesn't run banana-libcheck before the mount"
# its Exec lines in order as systemd runs them (stop at the first failure), paths into $T, a stand-in mount
boot() {   # $1: ROCKNIX root, $2: sideload dir; leaves $T/mounts
    : > "$T/mounts"; install -m 0755 "$C" "$2/bin/banana-libcheck"
    mkdir -p "$T/bin"; printf '#!/bin/sh\necho "overlay /run/banana-root overlay rw 0 0" >> "%s/mounts"\n' "$T" > "$T/bin/mount"; chmod +x "$T/bin/mount"
    sed -n 's/^ExecStartPre=//p; s/^ExecStart=//p' "$U" | sed "s|/storage/.banana|$2|g; s|/run/banana-root|$T/run-banana-root|g; s|/bin/sh -c|sh -c|" > "$T/exec"
    # (a line starting with "-": its failure doesn't stop the unit, as systemd runs it; banana-swap's, not installed here)
    while IFS= read -r l; do
        case $l in -*) (export PATH="$T/bin:$PATH" LIBCHECK_ROOT="$1" BANANA_DIR="$2"; eval "${l#-}") >/dev/null 2>&1; continue ;; esac
        (export PATH="$T/bin:$PATH" LIBCHECK_ROOT="$1" BANANA_DIR="$2"; eval "$l") >/dev/null 2>&1 || break
    done < "$T/exec"
}
# and 099-banana after it, with its paths into $T and a stand-in systemd-run (the toast)
autostart() {
    mkdir -p "$T/config/profile.d"; : > "$T/systemd-run.log"; : > "$T/001-functions"
    printf '#!/bin/sh\necho "$*" >> "%s/systemd-run.log"\n' "$T" > "$T/bin/systemd-run"; chmod +x "$T/bin/systemd-run"
    sed "s|/storage/.config|$T/config|g; s|/storage/.banana|$1|g; s|/proc/mounts|$T/mounts|g; s|/etc/profile.d/001-functions|$T/001-functions|" \
        "$K/099-banana" > "$T/099-banana"
    PATH=$T/bin:$PATH sh "$T/099-banana" >"$T/autostart.log" 2>&1
}
R=$T/boot/root; B=$T/boot/banana; rocknix "$R"; sideload "$B"; cp "$S/v2/libfake.so.1" "$R/usr/lib/"
boot "$R" "$B"
grep -q banana-root "$T/mounts" || f "boot: the overlay wasn't mounted with a complete root"
autostart "$B"
[ -f "$T/config/profile.d/099-banana-ui_service" ] || f "boot: 099-banana didn't choose the menu with a complete root"
[ -s "$T/systemd-run.log" ] && f "boot: a toast with nothing wrong: $(cat "$T/systemd-run.log")"
rm "$R/usr/lib/libfake.so.1"; sed -i 's/20261113/20261201/' "$R/etc/os-release"
boot "$R" "$B"
grep -q banana-root "$T/mounts" && f "boot: the overlay was mounted with libfake missing"
autostart "$B"
[ -f "$T/config/profile.d/099-banana-ui_service" ] && f "boot: 099-banana chose the menu with libfake missing (not EmulationStation)"
grep -q 'mako-notify' "$T/systemd-run.log" || f "boot: no toast scheduled for the failed check"

[ $fail = 0 ] && echo "libcheck: all passed"
exit $fail
