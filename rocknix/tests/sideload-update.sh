#!/bin/sh
# The sideload's updates from the card (rocknix/sideload/README.md, "Updates"), no ROCKNIX and no network needed:
# - tools/rocknix-sideload.sh package: a staged root/ + kit/ as one tar, a manifest (version, sha256 of the payload)
#   beside the payload
# - the update script on ROCKNIX's sideload (hw.conf HW_SERVICES=systemd, /storage/.banana/root there): list reads the
#   packages in banana/updates, apply checks the SHA-256 and stages it in /storage/.banana/new (ROCKNIX's /storage/.update
#   and /flash untouched), switch asks for the previous version at the next boot
# - banana-swap (banana-root.service's first ExecStartPre): the staged one becomes root at the boot when it passes the
#   lib check, the old one kept as prev; a rollback swaps the two; a failing candidate leaves root as it was; a swap cut
#   off half way (power gone) is finished at the next boot
# - banana-kit-apply: a version's kit into /storage/.banana/bin and ROCKNIX's /storage/.config
HERE=$(cd "$(dirname "$0")/.." && pwd)
TOP=$HERE/..
UPD=$TOP/system/rootfs/usr/libexec/banana/update
SWAP=$HERE/sideload/banana-swap
KITAPPLY=$HERE/sideload/banana-kit-apply
fail=0
f() { echo "FAIL sideload-update: $*"; fail=1; }
for s in "$UPD" "$SWAP" "$KITAPPLY"; do
    [ -f "$s" ] || { f "missing $s"; continue; }
    bash --posix -n "$s" || f "$(basename "$s") isn't POSIX sh"
    command -v busybox >/dev/null && { busybox sh -n "$s" || f "$(basename "$s") doesn't parse in busybox sh"; }
done
T=$(mktemp -d)
trap '[ -n "$KEEP" ] || rm -rf "$T"' EXIT
[ -n "$KEEP" ] && echo "$T"

# ---- a staged sideload (what stage makes, in small): root/ with the menu and its version, kit/ with the scripts ----
# staged <dir> <version>
staged() {
    mkdir -p "$1/root/usr/bin" "$1/root/etc/banana" "$1/kit"
    printf '#!/bin/sh\necho %s\n' "$2" > "$1/root/usr/bin/banana-ui"; chmod 755 "$1/root/usr/bin/banana-ui"
    echo "$2" > "$1/root/etc/banana/version"
    for k in banana-ns banana-libcheck banana-root.service bananasway.service essway-banana.conf 099-banana steam-thorbtn.py \
             banana-bootsplash.service; do
        [ -f "$HERE/sideload/$k" ] && cp "$HERE/sideload/$k" "$1/kit/"
    done
    [ -f "$SWAP" ] && cp "$SWAP" "$1/kit/"; [ -f "$KITAPPLY" ] && cp "$KITAPPLY" "$1/kit/"
    echo "$2" > "$1/kit/kit-version"
}
P=$T/pkgs; mkdir -p "$P"
staged "$T/st1" 0.5.4-sideload.202611181200
bash "$TOP/tools/rocknix-sideload.sh" package "$P/banana-rocknix-0.5.4-sideload.202611181200.sideload.tar" --from "$T/st1" >"$T/out" 2>&1 ||
    f "package failed: $(cat "$T/out")"
PK=$P/banana-rocknix-0.5.4-sideload.202611181200.sideload.tar
[ -f "$PK" ] && [ "$(tar -tf "$PK" | sort | tr '\n' ' ')" = "manifest payload.tar.gz " ] || f "the package isn't manifest + payload.tar.gz: $(tar -tf "$PK" 2>&1 | tr '\n' ' ')"
tar -xOf "$PK" manifest > "$T/manifest" 2>/dev/null
grep -qx 'kind=banana-rocknix-sideload' "$T/manifest" || f "manifest: no kind: $(cat "$T/manifest")"
grep -qx 'version=0.5.4-sideload.202611181200' "$T/manifest" || f "manifest: the version isn't root/etc/banana/version's"
grep -qx 'arch=aarch64' "$T/manifest" || f "manifest: no arch"
[ "$(sed -n 's/^sha256=//p' "$T/manifest")" = "$(tar -xOf "$PK" payload.tar.gz | sha256sum | cut -d' ' -f1)" ] || f "manifest: sha256 isn't the payload's"
[ "$(tar -xOf "$PK" payload.tar.gz | tar -tzf - | grep -cE '^(\./)?(root/usr/bin/banana-ui|kit/banana-libcheck)$')" = 2 ] || f "payload: no root/ and kit/"
bash "$TOP/tools/rocknix-sideload.sh" package "$T/x.tar" --from "$T/nothing" >/dev/null 2>&1 && f "package of a missing stage succeeded"

# a second, newer one; a damaged one (its payload not the manifest's); one for another machine
staged "$T/st2" 0.5.5-sideload.202611201200
bash "$TOP/tools/rocknix-sideload.sh" package "$P/banana-rocknix-0.5.5-sideload.202611201200.sideload.tar" --from "$T/st2" >/dev/null 2>&1
mkdir -p "$T/dmg"; (cd "$T/dmg" && tar -xf "$PK" && printf 'x' >> payload.tar.gz && tar -cf "$P/banana-rocknix-0.5.6.sideload.tar" manifest payload.tar.gz)
sed -i 's/^version=.*/version=0.5.6/' "$T/dmg/manifest"; (cd "$T/dmg" && tar -cf "$P/banana-rocknix-0.5.6.sideload.tar" manifest payload.tar.gz)
mkdir -p "$T/x86"; (cd "$T/x86" && tar -xf "$PK" && sed -i 's/^arch=.*/arch=x86_64/; s/^version=.*/version=0.5.7/' manifest &&
    tar -cf "$P/banana-rocknix-0.5.7.sideload.tar" manifest payload.tar.gz)

# ---- a Thor: /storage with the sideload, the menu's data, ROCKNIX's update folder ----
# thor <case>: $S (/storage), $B (/storage/.banana), $D (banana-data/banana), $C (/storage/.config)
thor() {
    S=$T/$1/storage; B=$S/.banana; C=$S/.config; D=$C/banana-data/banana
    mkdir -p "$B/bin" "$D/updates" "$S/.update" "$T/$1/run" "$T/$1/flash"
    staged "$T/$1/cur" 0.5.3; mv "$T/$1/cur/root" "$B/root"; mv "$T/$1/cur/kit" "$B/kit"
    mkdir -p "$B/work/work"
    printf 'HW_SERVICES=systemd\nHW_UPDATE=local\n' > "$T/$1/hw.conf"
    # the lib check: a pass unless the root it is given has usr/bin/needs-missing-lib
    printf '#!/bin/sh\nif [ -e "${LIBCHECK_UPPER:-$BANANA_DIR/root}/usr/bin/needs-missing-lib" ]; then echo "needs-missing-lib: needs libgone.so.1, not found" > "$BANANA_DIR/libcheck.failed"; exit 1; fi\nexit 0\n' > "$B/bin/banana-libcheck"
    chmod 755 "$B/bin/banana-libcheck"
    cp "$P"/*.tar "$D/updates/"
}
upd() {
    c=$1; shift
    env BANANA_HW_CONF="$T/$c/hw.conf" BANANA_SIDELOAD="$T/$c/storage/.banana" BANANA_DATA="$T/$c/storage/.config/banana-data/banana" \
        BANANA_RUN="$T/$c/run" BANANA_BOARD=thor BANANA_VERSION=0.5.3 BANANA_ARCH=aarch64 BANANA_UPDATE_FREE_KB=${FREE:-9999999} \
        sh "$UPD" "$@"
}
swap() {
    env BANANA_DIR="$T/$1/storage/.banana" BANANA_CONFIG="$T/$1/storage/.config" BANANADS_DIR="$T/$1/storage/bananads" sh "$SWAP" >"$T/$1/swap.out" 2>&1
}
ver() { cat "$T/$1/storage/.banana/$2/etc/banana/version" 2>/dev/null; }
st() { cat "$T/$1/run/update-status" 2>/dev/null; }

# list: the sideload packages, this handheld's when their arch is this one's; nothing of ROCKNIX's .update
thor a; echo junk > "$T/a/storage/.update/ROCKNIX-SM8550.aarch64-20261201.tar"
upd a list > "$T/a/list" 2>&1
grep -q "banana-rocknix-0.5.4-sideload.202611181200.sideload.tar	0.5.4-sideload.202611181200	thor$" "$T/a/list" || f "list: no 0.5.4 line for thor: $(cat "$T/a/list")"
grep -q "banana-rocknix-0.5.7.sideload.tar	0.5.7	x86_64$" "$T/a/list" || f "list: the x86_64 one isn't marked another machine's: $(cat "$T/a/list")"
grep -q 'ROCKNIX-SM8550' "$T/a/list" && f "list: ROCKNIX's own update listed"

# apply: checked and staged in .banana/new; root, ROCKNIX's .update and /flash untouched
upd a apply "$T/a/storage/.config/banana-data/banana/updates/banana-rocknix-0.5.4-sideload.202611181200.sideload.tar" >"$T/a/out" 2>&1 || f "apply failed: $(cat "$T/a/out") $(st a)"
[ "$(st a)" = "done 0.5.4-sideload.202611181200" ] || f "apply: status '$(st a)'"
[ "$(ver a new/root)" = 0.5.4-sideload.202611181200 ] && [ -f "$T/a/storage/.banana/new/kit/banana-libcheck" ] && [ -f "$T/a/storage/.banana/new/manifest" ] ||
    f "apply: new/ isn't the package (root, kit, manifest)"
[ "$(ver a root)" = 0.5.3 ] || f "apply touched the running root"
[ -e "$T/a/storage/.banana/new.tmp" ] && f "apply left new.tmp"
[ "$(ls "$T/a/storage/.update")" = ROCKNIX-SM8550.aarch64-20261201.tar ] && [ -z "$(ls -A "$T/a/flash")" ] || f "apply wrote to ROCKNIX's .update or /flash"
# a damaged package: refused, the one staged before kept as it was
upd a apply "$T/a/storage/.config/banana-data/banana/updates/banana-rocknix-0.5.6.sideload.tar" >"$T/a/out" 2>&1 && f "a damaged package was applied"
case $(st a) in "failed: "*SHA-256*) ;; *) f "damaged: status '$(st a)'" ;; esac
[ "$(ver a new/root)" = 0.5.4-sideload.202611181200 ] || f "a damaged package changed what was staged"
# another machine's: refused
upd a apply "$T/a/storage/.config/banana-data/banana/updates/banana-rocknix-0.5.7.sideload.tar" >/dev/null 2>&1 && f "an x86_64 package was applied"
case $(st a) in "failed: "*x86_64*) ;; *) f "x86_64: status '$(st a)'" ;; esac
# not a package at all
echo junk > "$T/a/junk.sideload.tar"
upd a apply "$T/a/junk.sideload.tar" >/dev/null 2>&1 && f "junk was applied"
# no room: refused before anything is written
thor room; FREE=10 upd room apply "$T/room/storage/.config/banana-data/banana/updates/banana-rocknix-0.5.4-sideload.202611181200.sideload.tar" >/dev/null 2>&1 &&
    f "applied with no room"
case $(st room) in "failed: "*space*) ;; *) f "room: status '$(st room)'" ;; esac
[ -e "$T/room/storage/.banana/new" ] && f "room: new/ made anyway"
# a package whose files don't fit this ROCKNIX (the lib check, before the restart): refused
thor libs; mkdir -p "$T/libs/st/root/usr/bin"; staged "$T/libs/st" 0.5.8; : > "$T/libs/st/root/usr/bin/needs-missing-lib"
bash "$TOP/tools/rocknix-sideload.sh" package "$T/libs/l.sideload.tar" --from "$T/libs/st" >/dev/null 2>&1
upd libs apply "$T/libs/l.sideload.tar" >/dev/null 2>&1 && f "a package failing the lib check was applied"
case $(st libs) in "failed: "*libgone*) ;; *) f "libs: status '$(st libs)'" ;; esac
[ -e "$T/libs/storage/.banana/new" ] && f "libs: new/ kept"

# ---- the boot: the staged one becomes root, the old one prev ----
swap a || f "swap exited non-zero: $(cat "$T/a/swap.out")"
[ "$(ver a root)" = 0.5.4-sideload.202611181200 ] || f "swap: root is $(ver a root), not the staged 0.5.4"
[ "$(ver a prev/root)" = 0.5.3 ] && [ "$(cat "$T/a/storage/.banana/prev/kit/kit-version")" = 0.5.3 ] || f "swap: prev isn't 0.5.3's root and kit"
[ "$(cat "$T/a/storage/.banana/kit/kit-version")" = 0.5.4-sideload.202611181200 ] || f "swap: kit isn't the new one's"
[ -e "$T/a/storage/.banana/new" ] || [ -e "$T/a/storage/.banana/swap" ] && f "swap: new/ or the swap marker left"
[ -e "$T/a/storage/.banana/work" ] && f "swap: the overlay's old work dir kept (it belongs to the old upper dir)"
# ...and its kit applied: the boot pieces, ROCKNIX's unit dirs
[ -x "$T/a/storage/.banana/bin/banana-ns" ] && [ -x "$T/a/storage/.banana/bin/banana-swap" ] && [ -x "$T/a/storage/.banana/bin/banana-libcheck" ] ||
    f "swap: the new kit's bin not installed"
[ -f "$T/a/storage/.config/system.d/banana-root.service" ] && [ -L "$T/a/storage/.config/system.d/rocknix.target.wants/banana-root.service" ] &&
    [ -x "$T/a/storage/.config/autostart/099-banana" ] && [ -f "$T/a/storage/.config/system.d/essway.service.d/banana.conf" ] || f "swap: the new kit's units not installed"
grep -q 'updated .*0.5.3 .*0.5.4-sideload.202611181200' "$T/a/storage/.banana/update.log" || f "swap: no line in update.log: $(cat "$T/a/storage/.banana/update.log" 2>/dev/null)"
# a boot with nothing pending: nothing changes
swap a; [ "$(ver a root)" = 0.5.4-sideload.202611181200 ] && [ "$(ver a prev/root)" = 0.5.3 ] || f "a boot with nothing pending changed root or prev"
# Previous version: switch asks for it, the boot swaps the two (so Previous version goes forward again)
upd a switch >"$T/a/out" 2>&1 || f "switch failed: $(cat "$T/a/out")"
[ -f "$T/a/storage/.banana/rollback" ] || f "switch: no rollback request"
[ "$(ver a root)" = 0.5.4-sideload.202611181200 ] || f "switch changed root before the restart"
swap a
[ "$(ver a root)" = 0.5.3 ] && [ "$(ver a prev/root)" = 0.5.4-sideload.202611181200 ] || f "rollback: root $(ver a root), prev $(ver a prev/root)"
[ "$(cat "$T/a/storage/.banana/kit/kit-version")" = 0.5.3 ] || f "rollback: kit isn't 0.5.3's"
[ -e "$T/a/storage/.banana/rollback" ] && f "rollback: the request left"
grep -q 'rolled back .*0.5.4-sideload.202611181200 .*0.5.3' "$T/a/storage/.banana/update.log" || f "rollback: no line in update.log"
# an update staged, then Previous version chosen: the last choice wins (no update at that boot)
upd a apply "$T/a/storage/.config/banana-data/banana/updates/banana-rocknix-0.5.5-sideload.202611201200.sideload.tar" >/dev/null 2>&1
upd a switch >/dev/null 2>&1
[ -e "$T/a/storage/.banana/new" ] && f "switch left a staged update"
# ...and the other way round: apply after switch drops the rollback request
upd a switch >/dev/null 2>&1
upd a apply "$T/a/storage/.config/banana-data/banana/updates/banana-rocknix-0.5.5-sideload.202611201200.sideload.tar" >/dev/null 2>&1
[ -e "$T/a/storage/.banana/rollback" ] && f "apply left a rollback request"
# switch with no previous version: refused
thor noprev; upd noprev switch >/dev/null 2>&1 && f "switch with no previous version succeeded"
[ -e "$T/noprev/storage/.banana/rollback" ] && f "noprev: a rollback request was written"

# a staged one that fails the lib check at the boot (ROCKNIX updated meanwhile): root kept, new dropped, the reason kept
thor bad; staged "$T/bad/storage/.banana/new" 0.5.9; : > "$T/bad/storage/.banana/new/root/usr/bin/needs-missing-lib"
echo 'version=0.5.9' > "$T/bad/storage/.banana/new/manifest"
swap bad || f "swap exited non-zero on a bad candidate"
[ "$(ver bad root)" = 0.5.3 ] || f "bad: root replaced by a candidate failing the lib check"
[ -e "$T/bad/storage/.banana/new" ] && f "bad: the failing candidate stays staged (tried at every boot)"
grep -q libgone "$T/bad/storage/.banana/update.failed" 2>/dev/null || f "bad: no reason in update.failed"
[ -e "$T/bad/storage/.banana/prev" ] && f "bad: a prev made"
# a new/ without a manifest (an install from the PC cut off, or apply's own half): not a candidate
thor half; staged "$T/half/storage/.banana/new" 0.6.0
swap half; [ "$(ver half root)" = 0.5.3 ] || f "half: a new/ without a manifest was swapped in"
# a rollback whose prev fails the lib check: root kept
thor badprev; staged "$T/badprev/storage/.banana/prev" 0.5.1; : > "$T/badprev/storage/.banana/prev/root/usr/bin/needs-missing-lib"
: > "$T/badprev/storage/.banana/rollback"
swap badprev; [ "$(ver badprev root)" = 0.5.3 ] && [ "$(ver badprev prev/root)" = 0.5.1 ] || f "badprev: swapped to a prev failing the lib check"
[ -e "$T/badprev/storage/.banana/rollback" ] && f "badprev: the request stays (tried at every boot)"

# ---- power gone half way: the next boot finishes the swap ----
# update cut off after root went to prev.tmp (step 1 done, marker says step 2)
thor cut1; staged "$T/cut1/storage/.banana/new" 0.5.4; echo 'version=0.5.4' > "$T/cut1/storage/.banana/new/manifest"
B=$T/cut1/storage/.banana; mkdir -p "$B/prev.tmp"; mv "$B/root" "$B/prev.tmp/root"; mv "$B/kit" "$B/prev.tmp/kit"; echo 'update 2' > "$B/swap"
swap cut1; [ "$(ver cut1 root)" = 0.5.4 ] && [ "$(ver cut1 prev/root)" = 0.5.3 ] && [ ! -e "$B/swap" ] || f "cut1: root $(ver cut1 root), prev $(ver cut1 prev/root)"
# update cut off inside step 1 (root moved, the kit not yet; marker still step 1)
thor cut0; staged "$T/cut0/storage/.banana/new" 0.5.4; echo 'version=0.5.4' > "$T/cut0/storage/.banana/new/manifest"
B=$T/cut0/storage/.banana; mkdir -p "$B/prev.tmp"; mv "$B/root" "$B/prev.tmp/root"; echo 'update 1' > "$B/swap"
swap cut0; [ "$(ver cut0 root)" = 0.5.4 ] && [ "$(ver cut0 prev/root)" = 0.5.3 ] && [ "$(cat "$B/prev/kit/kit-version")" = 0.5.3 ] ||
    f "cut0: root $(ver cut0 root), prev $(ver cut0 prev/root)"
# rollback cut off after root went aside (marker step 2)
thor cut2; staged "$T/cut2/storage/.banana/prev" 0.5.1
B=$T/cut2/storage/.banana; mkdir -p "$B/swap.tmp"; mv "$B/root" "$B/swap.tmp/root"; mv "$B/kit" "$B/swap.tmp/kit"; echo 'rollback 2' > "$B/swap"
swap cut2; [ "$(ver cut2 root)" = 0.5.1 ] && [ "$(ver cut2 prev/root)" = 0.5.3 ] && [ ! -e "$B/swap.tmp" ] || f "cut2: root $(ver cut2 root), prev $(ver cut2 prev/root)"
# rollback cut off after prev came in, before the old root was made prev (marker step 3)
thor cut3; staged "$T/cut3/storage/.banana/prev" 0.5.1
B=$T/cut3/storage/.banana; mkdir -p "$B/swap.tmp"; mv "$B/root" "$B/swap.tmp/root"; mv "$B/kit" "$B/swap.tmp/kit"
mv "$B/prev/root" "$B/root"; mv "$B/prev/kit" "$B/kit"; echo 'rollback 3' > "$B/swap"
swap cut3; [ "$(ver cut3 root)" = 0.5.1 ] && [ "$(ver cut3 prev/root)" = 0.5.3 ] || f "cut3: root $(ver cut3 root), prev $(ver cut3 prev/root)"
# no root at all and nothing to finish (whatever happened): prev brought back rather than a boot to EmulationStation
thor gone; staged "$T/gone/storage/.banana/prev" 0.5.1; rm -rf "$T/gone/storage/.banana/root"
swap gone; [ "$(ver gone root)" = 0.5.1 ] || f "gone: root not brought back from prev"

# ---- banana-root.service: the swap first (its failure never stops the boot), then the lib check; it runs with no root
# (a swap to finish) ----
U=$HERE/sideload/banana-root.service
pre=$(sed -n 's/^ExecStartPre=//p' "$U" | tr '\n' ' ')
[ "$pre" = "-/storage/.banana/bin/banana-swap /storage/.banana/bin/banana-libcheck " ] || f "banana-root.service's ExecStartPre: '$pre'"
grep -qx 'ConditionPathIsDirectory=/storage/.banana' "$U" || f "banana-root.service: not run when root is missing (a swap cut off)"

# ---- the PC installer: through banana-kit-apply too, the version before kept as prev ----
grep -q 'banana-kit-apply' "$TOP/tools/rocknix-sideload.sh" || f "install doesn't use banana-kit-apply"
grep -q '/storage/.update' "$TOP/tools/rocknix-sideload.sh" && f "the installer mentions ROCKNIX's /storage/.update"
cat "$UPD" "$SWAP" "$KITAPPLY" | grep -v '^[[:space:]]*#' | grep -q '/flash' && f "the update scripts use /flash"
[ $fail = 0 ] && echo "sideload-update: all passed"
exit $fail
