#!/bin/sh
# banana-slot (usr/libexec/banana/slot) on made-up cards, through whole boots: what the bootloader would pick (the
# DEFAULT of extlinux.conf), what rcS does with it (slot boot) and whether the menu came up (banana-ui's line in
# /run/banana/boot-times). A good update kept once its menu is up; a bad one gone back from by itself on its third boot;
# a menu that crashes and is started again over and over; power lost at each step of an apply and of a trial; the
# AYN Thor's card (its BLS entry follows the slot back); a download cancelled while it fetches the checksum; rcK's
# confirm, a slow menu, a boot that hangs before /data, a trial file cut half way, a busy /data, a stale VERSION.
# The scripts run under dash when it is there (BusyBox ash's POSIX sh), else bash --posix.
#   sh system/tests/slot-test.sh
# (SLOT_SCRIPT, UPDATE_SCRIPT: other copies of the scripts, e.g. ones whose mount, umount, cp, dd and pidof are named
# bb_mount... for a BusyBox that runs its own applets before anything on PATH; every stub here has a bb_ twin)
R=$(cd "$(dirname "$0")/../.." && pwd)
SLOTSH=${SLOT_SCRIPT:-$R/system/rootfs/usr/libexec/banana/slot}
UPD=${UPDATE_SCRIPT:-$R/system/rootfs/usr/libexec/banana/update}
# a directory of its own (OUT=<dir>: <dir>/slot-test instead). Not ui/tests/out: ui/tests/run.sh empties that at its
# start, and two runs at once (dash beside bash --posix) emptied each other's; either took a card from under a boot
# still being watched ("cannot open .../crash/reboots", the crash case's being the longest wait)
TMPOUT=; if [ -n "$OUT" ]; then OUT=$OUT/slot-test; else OUT=$(mktemp -d "${TMPDIR:-/tmp}/slot-test.XXXXXX") && TMPOUT=1 || exit 1; fi
SH=${SLOT_SH:-"bash --posix"}; [ -z "$SLOT_SH" ] && command -v dash >/dev/null && SH=dash
rm -rf "$OUT"; mkdir -p "$OUT"
fails=0; n=0
bad() { echo "FAIL slot: $*"; fails=$((fails + 1)); }
ok() { n=$((n + 1)); }
check() { if eval "$2"; then ok; else bad "$1"; fi; }

# card <case> [thor]: running slot a, both slots holding a system (a: 0.5.2, no VERSION file as on a first-flash
# card's slot a before this change; b: 0.5.1), DEFAULT a. thor: the Thor's entries, its BLS entry and dtbs/ beside.
# Stubs: mount and umount do nothing; a cp that fails on a target matching CP_FAIL; pidof says banana-ui runs when
# run/ui-alive is there
REALCP=$(command -v cp)
bbstubs() { for f in mount umount pidof cp dd; do [ -f "$C/bin/$f" ] && "$REALCP" "$C/bin/$f" "$C/bin/bb_$f"; done; }
card() {
    C=$OUT/$1; rm -rf "${C:?}"; mkdir -p "$C/boot/extlinux" "$C/boot/a" "$C/boot/b" "$C/run" "$C/data/banana" "$C/bin"
    if [ "$2" = thor ]; then
        sed 's/@DTB@/qcs8550-ayn-thor/g' "$R/buildroot/board/thor/extlinux.conf.in" > "$C/boot/extlinux/extlinux.conf"
        mkdir -p "$C/boot/loader/entries" "$C/boot/dtbs/qcom"
        sed -e 's/@DTB@/qcs8550-ayn-thor/g' -e 's/@VERSION@/0.5.2/' "$R/buildroot/board/thor/banana.conf.in" > "$C/boot/loader/entries/banana.conf"
        D=qcs8550-ayn-thor.dtb
    else
        sed 's/@DTB@/rk3568-anbernic-rg-ds-plus/g' "$R/buildroot/board/rgds/extlinux.conf.in" > "$C/boot/extlinux/extlinux.conf"
        D=rk3568-anbernic-rg-ds-plus.dtb
    fi
    for s in a b; do echo "kernel-$s" > "$C/boot/$s/Image"; echo "dtb-$s" > "$C/boot/$s/$D"; done
    echo 0.5.1 > "$C/boot/b/VERSION"
    [ "$2" = thor ] && { cp "$C/boot/a/$D" "$C/boot/dtbs/qcom/$D"; cp "$C/boot/a/$D" "$C/boot/dtbs/$D"; }
    echo a > "$C/run/slot"; echo "$C/dev/mmcblk0" > "$C/run/disk"; : > "$C/reboots"
    printf '#!/bin/sh\nexit 0\n' > "$C/bin/mount"; cp "$C/bin/mount" "$C/bin/umount"
    printf '#!/bin/sh\nif [ -n "$CP_FAIL" ]; then case "$2" in *"$CP_FAIL"*) exit 1 ;; esac; fi\nexec %s "$@"\n' "$REALCP" > "$C/bin/cp"
    printf '#!/bin/sh\n[ -e %s/run/ui-alive ]\n' "$C" > "$C/bin/pidof"
    # a restart: noted, not done
    printf '#!/bin/sh\necho "$1" >> %s/reboots\n' "$C" > "$C/bin/reboot-note"
    printf '#!/bin/sh\nexec %s %s "$@"\n' "$SH" "$SLOTSH" > "$C/bin/slot"
    chmod +x "$C/bin/"*; bbstubs
}
# (SLOT_SH: the shell the scripts run under, e.g. a BusyBox ash: SLOT_SH="busybox sh")
# slot <case> <command>...: banana-slot on that card, the menu watched for WAIT s and kept once up GRACE s
slot() {
    c=$1; shift; C=$OUT/$c
    env PATH="$C/bin:$PATH" BANANA_BOOT=$C/boot BANANA_RUN=$C/run BANANA_DATA=$C/data/banana BANANA_HW_CONF=$C/hw.conf \
        BANANA_CMDLINE=$C/run/cmdline BANANA_VERSION_FILE=$C/version BANANA_MOUNTS=$C/mounts BANANA_DATA_MNT=$C/data \
        BANANA_SLOT_WAIT=${WAIT:-3} BANANA_SLOT_GRACE=${GRACE:-1} BANANA_SLOT_REBOOT=$C/bin/reboot-note \
        $SH "$SLOTSH" "$@" > "$C/out" 2>&1
}
dflt() { sed -n 's/^DEFAULT *//p' "$OUT/$1/boot/extlinux/extlinux.conf" | head -n 1; }
# the trial file's banana_trial, _from and _tries lines (its banana_sum and banana_spared aside: tf and spared)
trial() { [ -f "$OUT/$1/boot/banana-trial" ] && tr -d '\000' < "$OUT/$1/boot/banana-trial" | grep -v '^banana_sum=\|^banana_spared=' | tr '\n' ' '; }
tries() { trial "$1" | sed -n 's/.*banana_tries=\([0-9]*\).*/\1/p'; }
spared() { grep -q '^banana_spared=1$' "$OUT/$1/boot/banana-trial" 2>/dev/null; }
reboots() { tr '\n' ' ' < "$OUT/$1/reboots"; }
ulog() { cat "$OUT/$1/data/banana/logs/updates.log" 2>/dev/null; }
# boot <case> <menu: up|never|crash|slow> [<slot>]: power on. The bootloader runs DEFAULT (or <slot> given as $3: a
# bootloader that fell back, or the Thor's OpenABL going by the BLS entry), rcS runs slot boot (a restart there ends
# the boot), then slot boot-late (not with HANG set: rcS hung in between, at udev or /data), and its watcher (waited
# for here, unless NOWAIT is set) sees the menu come up, never, start over and over, or come late after "panels open".
# /run is new each boot (the slot-* notes gone)
boot() {
    C=$OUT/$1; s=${3:-$(dflt "$1")}
    echo "$s" > "$C/run/slot"; : > "$C/run/boot-times"; rm -f "$C/run/slot-"* "$C/run/ui-alive"
    echo "root=PARTLABEL=banana-root-$s rootwait panic=10" > "$C/run/cmdline"
    wp=
    case $2 in
    up) printf '%-28s %6.2f s\n' "banana-ui: the menu" 4.2 >> "$C/run/boot-times" ;;
    crash) ( i=0; while [ $i -lt 12 ]; do printf '%-28s %6.2f s\n' "banana-ui: the menu" $i >> "$C/run/boot-times"; sleep 0.5; i=$((i + 1)); done ) & wp=$! ;;
    slow) ( sleep 1.5; printf '%-28s %6.2f s\n' "banana-ui: panels open" 1.5 >> "$C/run/boot-times"
            sleep 3.3; printf '%-28s %6.2f s\n' "banana-ui: the menu" 4.8 >> "$C/run/boot-times" ) & wp=$! ;;
    esac
    r=$(wc -l < "$C/reboots")
    slot "$1" boot
    if [ "$(wc -l < "$C/reboots")" = "$r" ] && [ -z "$HANG" ]; then
        slot "$1" boot-late
        # the watcher boot-late started in the background: done when the trial is gone or a restart was noted
        [ -n "$NOWAIT" ] || {
            i=0; while [ $i -lt 60 ] && [ -f "$C/boot/banana-trial" ] && [ "$(wc -l < "$C/reboots")" = "$r" ]; do sleep 0.2; i=$((i + 1)); done
        }
    fi
    [ -n "$NOWAIT" ] && return 0
    [ -n "$wp" ] && kill $wp 2>/dev/null
    sleep 0.3
}
# rcK on <case>: the watcher told to stop and given time to (it looks once a second)
shutdown() { slot "$1" shutdown; sleep 1.3; }

# 1. a good update: slot b on trial from a, its first boot counted, its menu up: kept (the trial over), b the default
card good
slot good trial b; rc=$?; check "good: trial b failed: $(cat "$OUT/good/out")" '[ $rc = 0 ]'
check "good: after trial b the file is '$(trial good)'" '[ "$(trial good)" = "banana_trial=b banana_from=a banana_tries=0 " ]'
check "good: after trial b the default is $(dflt good)" '[ "$(dflt good)" = b ]'
boot good up
check "good: the menu came up but the trial is still '$(trial good)'" '[ ! -e "$OUT/good/boot/banana-trial" ]'
check "good: confirmed, yet the default is $(dflt good)" '[ "$(dflt good)" = b ]'
check "good: a restart was asked for: $(reboots good)" '[ -z "$(reboots good)" ]'
check "good: no fallback.conf after the trial" '[ ! -e "$OUT/good/boot/extlinux/fallback.conf" ]'
check "good: updates.log doesn't say confirmed" 'grep -q "slot b (0.5.1) confirmed" "$OUT/good/data/banana/logs/updates.log"'
boot good up
check "good: the next boot did something: $(reboots good) / $(trial good)" '[ -z "$(reboots good)" ] && [ "$(dflt good)" = b ]'

# 2. a bad update: the menu never comes up. Each boot restarts after WAIT s; the third boot goes back to slot a
card badu
slot badu trial b
boot badu never
check "bad: boot 1: '$(trial badu)', restarts '$(reboots badu)'" '[ "$(trial badu)" = "banana_trial=b banana_from=a banana_tries=1 " ] && [ "$(reboots badu)" = "timeout " ]'
boot badu never
check "bad: boot 2: '$(trial badu)', restarts '$(reboots badu)'" '[ "$(trial badu)" = "banana_trial=b banana_from=a banana_tries=2 " ] && [ "$(reboots badu)" = "timeout timeout " ]'
boot badu never
check "bad: boot 3 didn't go back: default $(dflt badu), trial '$(trial badu)', restarts '$(reboots badu)'" \
    '[ "$(dflt badu)" = a ] && [ ! -e "$OUT/badu/boot/banana-trial" ] && [ "$(reboots badu)" = "timeout timeout rollback " ]'
check "bad: no note on /boot for the next boot (banana-rolled-back)" '[ "$(cut -d" " -f1-5 "$OUT/badu/boot/banana-rolled-back" 2>/dev/null)" = "0.5.1 b ? a 2" ]'
boot badu up
check "bad: slot a after the rollback: default $(dflt badu), restarts '$(reboots badu)'" '[ "$(dflt badu)" = a ] && [ "$(reboots badu)" = "timeout timeout rollback " ]'
# (the rollback restarted before /data was mounted: slot a's late half says it, and tells the menu)
check "bad: no note for the menu (updates/.rolled-back)" '[ "$(cat "$OUT/badu/data/banana/updates/.rolled-back" 2>/dev/null)" = "0.5.1 b ? a" ] && [ ! -e "$OUT/badu/boot/banana-rolled-back" ]'
check "bad: updates.log doesn't say why" 'grep -q "slot b (0.5.1) didn.t reach the menu in 2 boots: back to slot a" "$OUT/badu/data/banana/logs/updates.log"'

# 3. a menu that crashes and is started again (inittab's respawn: its line comes again and again) is not up: no keep
card crash
slot crash trial b
WAIT=5 boot crash crash
check "crash: a crash-looping menu was kept: '$(trial crash)', restarts '$(reboots crash)'" \
    '[ "$(trial crash)" = "banana_trial=b banana_from=a banana_tries=1 " ] && [ "$(reboots crash)" = "timeout " ]'

# 4. a kernel that dies before rcS (no slot boot at all) can't be counted here; a bootloader that falls back by itself
# (U-Boot with the boot counter docs/review/16-banana-slot.md proposes, reading extlinux/fallback.conf) boots slot a:
# the trial ends there and slot a is the default again
card fall
slot fall trial b
check "fall: no fallback.conf naming slot a" 'grep -q "^DEFAULT a$" "$OUT/fall/boot/extlinux/fallback.conf"'
check "fall: fallback.conf isn't whole" '[ "$(grep -c "^LABEL " "$OUT/fall/boot/extlinux/fallback.conf")" = 2 ]'
boot fall up a
check "fall: slot a booted during b's trial: default $(dflt fall), trial '$(trial fall)'" '[ "$(dflt fall)" = a ] && [ ! -e "$OUT/fall/boot/banana-trial" ]'
# ...and a trial file U-Boot wrote back with env export (its own counter in it, a NUL at the end) still reads
card ub
slot ub trial b
printf 'banana_from=a\nbanana_trial=b\nbanana_tries=1\nbanana_uboot=1\n\000' > "$OUT/ub/boot/banana-trial"
boot ub never
check "uboot: U-Boot's file: '$(trial ub)'" '[ "$(trial ub)" = "banana_trial=b banana_from=a banana_tries=2 " ]'

# 5. power lost during a trial's switch: after the trial was written, before the entries (DEFAULT still a). The next
# boot runs slot a, which ends the trial
card cut1
printf 'banana_trial=b\nbanana_from=a\nbanana_tries=0\n' > "$OUT/cut1/boot/banana-trial"
boot cut1 up
check "cut1: trial left: '$(trial cut1)', default $(dflt cut1)" '[ ! -e "$OUT/cut1/boot/banana-trial" ] && [ "$(dflt cut1)" = a ]'
# ...while the trial file itself was written (only banana-trial.new there): nothing on trial
card cut2
printf 'banana_trial=b\n' > "$OUT/cut2/boot/banana-trial.new"
boot cut2 up
check "cut2: a half-written trial file counted: '$(trial cut2)'" '[ ! -e "$OUT/cut2/boot/banana-trial" ] && [ "$(dflt cut2)" = a ] && [ -z "$(reboots cut2)" ]'
# ...a damaged one (a card error): removed, the boot goes on
card cut3
printf 'garbage\377\n' > "$OUT/cut3/boot/banana-trial"
boot cut3 up
check "cut3: a damaged trial file is still there" '[ ! -e "$OUT/cut3/boot/banana-trial" ] && [ -z "$(reboots cut3)" ]'
# ...a damaged count: started again, never an error that stops rcS
card cut4
slot cut4 trial b; printf 'banana_trial=b\nbanana_from=a\nbanana_tries=1x\n' > "$OUT/cut4/boot/banana-trial"
boot cut4 never
check "cut4: a damaged count: '$(trial cut4)'" '[ "$(trial cut4)" = "banana_trial=b banana_from=a banana_tries=1 " ]'
# ...a count of more digits than the shell's numbers hold: the same (it ended slot boot before the watcher: never kept,
# never gone back from)
card cut6
slot cut6 trial b; printf 'banana_trial=b\nbanana_from=a\nbanana_tries=99999999999999999999\n' > "$OUT/cut6/boot/banana-trial"
boot cut6 never
check "cut6: a count too long: '$(trial cut6)', restarts '$(reboots cut6)', $(cat "$OUT/cut6/out")" '[ "$(trial cut6)" = "banana_trial=b banana_from=a banana_tries=1 " ] && [ "$(reboots cut6)" = "timeout " ]'
# ...on the Thor, after the BLS entry was switched to b but before extlinux.conf: whichever the bootloader reads, the
# card is whole again after the next boot. Read by extlinux.conf: slot a, all a's (dtbs/ left as it was: OpenABL takes
# the entry's own device tree over it, docs/review/verify-06.md BR-01)
card cut5 thor
B=$OUT/cut5/boot
printf 'banana_trial=b\nbanana_from=a\nbanana_tries=0\n' > "$B/banana-trial"
cp "$B/b/qcs8550-ayn-thor.dtb" "$B/dtbs/qcom/"; cp "$B/b/qcs8550-ayn-thor.dtb" "$B/dtbs/"
sed -i -e 's|/a/|/b/|' -e 's|banana-root-a|banana-root-b|' "$B/loader/entries/banana.conf"
boot cut5 up a
check "cut5: the Thor's card after a cut switch: dtbs $(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb") $(cat "$B/dtbs/qcs8550-ayn-thor.dtb"), BLS $(grep -c banana-root-a "$B/loader/entries/banana.conf")" \
    '[ "$(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb")$(cat "$B/dtbs/qcs8550-ayn-thor.dtb")" = dtb-bdtb-b ] && grep -q "^linux */a/Image" "$B/loader/entries/banana.conf" && grep -q banana-root-a "$B/loader/entries/banana.conf" && [ ! -e "$B/banana-trial" ]'
# ...the same, read by the BLS entry as OpenABL v1.2 does (SL-11): slot b boots on trial, extlinux.conf follows it,
# and slot status says b is the default from the start
card cut7 thor
B=$OUT/cut7/boot
printf 'banana_trial=b\nbanana_from=a\nbanana_tries=0\n' > "$B/banana-trial"
sed -i -e 's|/a/|/b/|' -e 's|banana-root-a|banana-root-b|' "$B/loader/entries/banana.conf"
echo b > "$OUT/cut7/run/slot"; slot cut7 status
check "cut7: status reads extlinux.conf, not the BLS entry: $(tr '\n' '|' < "$OUT/cut7/out")" 'grep -q "^running: b, default: b$" "$OUT/cut7/out" && grep -q "^extlinux.conf: DEFAULT a " "$OUT/cut7/out"'
boot cut7 up b
check "cut7: after the BLS boot of b: extlinux $(dflt cut7), trial '$(trial cut7)', $(tr '\n' '|' < "$OUT/cut7/out")" '[ "$(dflt cut7)" = b ] && grep -q banana-root-b "$B/loader/entries/banana.conf" && [ ! -e "$B/banana-trial" ]'
# ...and with no trial at all (a slot set cut between the two): the entries made the booted slot's
card cut8 thor
B=$OUT/cut8/boot
sed -i -e 's|/a/|/b/|' -e 's|banana-root-a|banana-root-b|' "$B/loader/entries/banana.conf"
boot cut8 up b
check "cut8: no trial, BLS b booted, extlinux.conf still $(dflt cut8)" '[ "$(dflt cut8)" = b ] && grep -q banana-root-b "$B/loader/entries/banana.conf"'
# (and never on a slot the kernel's command line doesn't name: rcS's slot file says a for anything that isn't b)
card cut9 thor
B=$OUT/cut9/boot
sed -i -e 's|/a/|/b/|' -e 's|banana-root-a|banana-root-b|' "$B/loader/entries/banana.conf"
echo a > "$OUT/cut9/run/slot"; echo "root=/dev/vda" > "$OUT/cut9/run/cmdline"; slot cut9 boot
check "cut9: entries rewritten for a slot the kernel didn't name" 'grep -q banana-root-b "$B/loader/entries/banana.conf" && [ "$(dflt cut9)" = a ]'

# 6. the Thor: a bad update rolled back at boot takes the BLS entry back to slot a. dtbs/ is left alone (SL-08: OpenABL
# takes the entry's device tree; a write there can't fail a good apply), unless hw.conf says HW_SLOT_DTBS=yes
card thor thor; B=$OUT/thor/boot
slot thor trial b
check "thor: trial b switched dtbs/: $(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb")" '[ "$(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb")$(cat "$B/dtbs/qcs8550-ayn-thor.dtb")" = dtb-adtb-a ]'
check "thor: trial b: BLS version $(grep '^version' "$B/loader/entries/banana.conf")" 'grep -q "^version *0.5.1$" "$B/loader/entries/banana.conf"'
boot thor never b; boot thor never b; boot thor never b
check "thor: after the rollback: default $(dflt thor), dtbs $(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb"), BLS $(grep '^linux' "$B/loader/entries/banana.conf")" \
    '[ "$(dflt thor)" = a ] && [ "$(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb")$(cat "$B/dtbs/qcs8550-ayn-thor.dtb")" = dtb-adtb-a ] && grep -q "^linux */a/Image" "$B/loader/entries/banana.conf" && grep -q "^devicetree */a/" "$B/loader/entries/banana.conf"'
check "thor: slot a has no VERSION, the BLS version line changed: $(grep '^version' "$B/loader/entries/banana.conf")" 'grep -q "^version *0.5.1$" "$B/loader/entries/banana.conf"'
check "thor: panic=10 not on the BLS options" '[ "$(grep -c " panic=10" "$B/loader/entries/banana.conf")" = 1 ]'
# HW_SLOT_DTBS=yes: dtbs/ follows the slot; a copy there that fails is logged and the switch goes on
card thdt thor; B=$OUT/thdt/boot; echo HW_SLOT_DTBS=yes > "$OUT/thdt/hw.conf"
slot thdt trial b
check "thdt: HW_SLOT_DTBS=yes: dtbs/ $(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb") $(cat "$B/dtbs/qcs8550-ayn-thor.dtb")" '[ "$(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb")$(cat "$B/dtbs/qcs8550-ayn-thor.dtb")" = dtb-bdtb-b ]'
CP_FAIL=dtbs slot thdt set a; rc=$?
check "thdt: a failing dtbs/ copy failed the switch: rc $rc, $(cat "$OUT/thdt/out")" '[ $rc = 0 ] && [ "$(dflt thdt)" = a ] && grep -q banana-root-a "$B/loader/entries/banana.conf" && grep -q "qcs8550-ayn-thor.dtb not written" "$OUT/thdt/data/banana/logs/updates.log"'

# 7. nowhere to go back to (the slot it came from has no kernel any more): the trial ends, the slot stays
card gone
slot gone trial b; rm -f "$OUT/gone/boot/a/Image"
boot gone never; boot gone never; boot gone never
check "gone: went back to an empty slot: default $(dflt gone), restarts '$(reboots gone)'" '[ "$(dflt gone)" = b ] && [ ! -e "$OUT/gone/boot/banana-trial" ] && [ "$(reboots gone)" = "timeout timeout " ]'

# 8. by hand: the running slot is never on trial; trial to an empty slot refused; confirm and rollback; status
card hand
slot hand trial a; check "hand: trial of the running slot wrote a trial" '[ ! -e "$OUT/hand/boot/banana-trial" ] && [ "$(dflt hand)" = a ]'
rm -f "$OUT/hand/boot/b/Image"; slot hand trial b
check "hand: trial to an empty slot: $(cat "$OUT/hand/out")" '[ ! -e "$OUT/hand/boot/banana-trial" ] && [ "$(dflt hand)" = a ] && grep -q "holds no system" "$OUT/hand/out"'
echo kernel-b > "$OUT/hand/boot/b/Image"; slot hand trial b; echo b > "$OUT/hand/run/slot"
slot hand status
check "hand: status: $(tr '\n' '|' < "$OUT/hand/out")" 'grep -q "^running: b, default: b$" "$OUT/hand/out" && grep -q "^trial: slot b, boot 0" "$OUT/hand/out" && grep -q "^slot b: 0.5.1 " "$OUT/hand/out" && grep -q "^slot a: ? " "$OUT/hand/out"'
slot hand rollback
check "hand: rollback: default $(dflt hand), trial '$(trial hand)'" '[ "$(dflt hand)" = a ] && [ ! -e "$OUT/hand/boot/banana-trial" ]'
slot hand trial a     # (running b: a on trial from b)
echo a > "$OUT/hand/run/slot"; slot hand confirm
check "hand: confirm: '$(trial hand)' $(cat "$OUT/hand/out")" '[ ! -e "$OUT/hand/boot/banana-trial" ] && [ "$(dflt hand)" = a ]'
echo HW_SLOT_TRIAL=no > "$OUT/hand/hw.conf"; slot hand trial b
check "hand: HW_SLOT_TRIAL=no wrote a trial" '[ ! -e "$OUT/hand/boot/banana-trial" ] && [ "$(dflt hand)" = b ]'
rm -f "$OUT/hand/hw.conf"
slot hand trial c; check "hand: trial c accepted" '[ "$(dflt hand)" = b ] && grep -q "a or b" "$OUT/hand/out"'

# 9. update apply end to end (as ui/tests/update-apply.sh's card), then the boots: a good package kept, a power cut
# while writing leaving no trial, and an apply from a slot still on trial (over SSH, before its menu) keeping it first
# appcard <case>: a card as above with its root partitions as files, update beside it (C is that card). A dd that
# fails at the second 16 MB piece when DD_FAIL is set; a cp that fails on a target matching CP_FAIL
REALDD=$(command -v dd)
appcard() {
    card "$1"; C=$OUT/$1
    mkdir -p "$C/dev" "$C/sys/class/block/mmcblk0p2" "$C/sys/class/block/mmcblk0p3" "$C/data/banana/updates"
    for p in 2 3; do head -c $((24 * 1048576)) /dev/zero > "$C/dev/mmcblk0p$p"; echo $((24 * 2048)) > "$C/sys/class/block/mmcblk0p$p/size"; done
    printf '#!/bin/sh\nif [ -n "$DD_FAIL" ]; then for a in "$@"; do [ "$a" = seek=1 ] && exit 1; done; fi\nexec %s "$@"\n' "$REALDD" > "$C/bin/dd"
    printf '#!/bin/sh\nif [ -n "$CP_FAIL" ]; then case "$2" in *"$CP_FAIL"*) exit 1 ;; esac; fi\nexec %s "$@"\n' "$REALCP" > "$C/bin/cp"
    chmod +x "$C/bin/dd" "$C/bin/cp"; bbstubs
    sed -e "s#/boot/#$C/boot/#g; s#/proc/sys/vm/drop_caches#/dev/null#; s#/sys/class/block/#$C/sys/class/block/#; s#\[ -b \"\$PART\" \]#[ -f \"\$PART\" ]#" "$UPD" > "$C/update"
}
appcard app
pkg() {
    d=$C/pkgsrc; rm -rf "$d"; U=banana-rgds-plus-$1.update; mkdir -p "$d/$U"
    echo "kernel-$1" > "$d/$U/Image"; echo "dtb-$1" > "$d/$U/rk3568-anbernic-rg-ds-plus.dtb"
    head -c $((20 * 1048576)) /dev/zero | tr '\0' "$2" > "$d/$U/rootfs.squashfs"
    echo "$1" > "$d/$U/VERSION"; echo rgds-plus > "$d/$U/board"
    (cd "$d/$U" && sha256sum Image ./*.dtb rootfs.squashfs | sed 's# \./# #' > sha256sums)
    tar -cf "$C/data/banana/updates/$U.tar" -C "$d" "$U"; rm -rf "$d"; echo "$C/data/banana/updates/$U.tar"
}
upd() { env PATH="$C/bin:$PATH" BANANA_RUN=$C/run BANANA_DATA=$C/data/banana BANANA_BOARD=rgds-plus BANANA_VERSION=0.5.2 BANANA_BOOT=$C/boot \
    BANANA_SLOT_CMD=$C/bin/slot BANANA_HW_CONF=$C/hw.conf $SH "$C/update" "$@" > "$C/out" 2>&1; }
P=$(pkg 0.5.3 x)
DD_FAIL=1 upd apply "$P"; rc=$?; check "app: a cut-off apply reported success" '[ $rc != 0 ]'
check "app: a cut-off apply left a trial '$(trial app)' or default $(dflt app)" '[ ! -e "$C/boot/banana-trial" ] && [ "$(dflt app)" = a ] && [ ! -e "$C/boot/b/Image" ]'
boot app up
check "app: the boot after a cut-off apply: $(dflt app) $(reboots app)" '[ "$(dflt app)" = a ] && [ -z "$(reboots app)" ]'
upd apply "$P"; rc=$?; check "app: apply failed: $(cat "$C/out")" '[ $rc = 0 ]'
check "app: apply didn't put b on trial: '$(trial app)'" '[ "$(trial app)" = "banana_trial=b banana_from=a banana_tries=0 " ] && [ "$(dflt app)" = b ]'
boot app never      # (its first boot over SSH: the menu not up yet, an update applied from it)
P2=$(pkg 0.5.4 y)
upd apply "$P2"; rc=$?; check "app: apply from a slot on trial failed: $(cat "$C/out")" '[ $rc = 0 ]'
check "app: apply from b on trial: '$(trial app)', default $(dflt app)" '[ "$(trial app)" = "banana_trial=a banana_from=b banana_tries=0 " ] && [ "$(dflt app)" = a ]'
check "app: updates.log doesn't say b was kept" 'grep -q "slot b (0.5.3) confirmed" "$C/data/banana/logs/updates.log"'

# 9b. an apply cut off between the device tree and the kernel: the other slot holds no kernel (Previous version, update
# switch and a rollback can't pick it), never the new kernel beside the release before's device tree
appcard ord
P=$(pkg 0.5.3 x)
CP_FAIL=.dtb.new upd apply "$P"; rc=$?
check "ord: an apply cut off at the device tree reported success" '[ $rc != 0 ]'
check "ord: slot b kept a kernel ($(cat "$C/boot/b/Image" 2>/dev/null)) beside device tree $(cat "$C/boot/b/rk3568-anbernic-rg-ds-plus.dtb")" '[ ! -e "$C/boot/b/Image" ]'
upd switch b; rc=$?
check "ord: Previous version went to the half-written slot" '[ $rc != 0 ] && [ "$(dflt ord)" = a ] && [ ! -e "$C/boot/banana-trial" ]'
CP_FAIL=Image.new upd apply "$P"; rc=$?
check "ord: an apply cut off at the kernel left one: rc $rc" '[ $rc != 0 ] && [ ! -e "$C/boot/b/Image" ] && [ ! -e "$C/boot/b/Image.new" ]'
upd apply "$P"; rc=$?
check "ord: the apply after: $(cat "$C/out")" '[ $rc = 0 ] && [ "$(cat "$C/boot/b/Image")$(cat "$C/boot/b/rk3568-anbernic-rg-ds-plus.dtb")$(cat "$C/boot/b/VERSION")" = kernel-0.5.3dtb-0.5.30.5.3 ]'

# 9c. update's own /boot writes wait for the boot lock (/run/banana/boot-rw.lock: banana-slot's and the panel tuner's):
# a remount,rw while someone else holds it is noted by this card's mount
appcard lk
printf '#!/bin/sh\ncase "$*" in *remount,rw*) [ -e %s/released ] || echo "$*" >> %s/unlocked ;; esac\nexit 0\n' "$C" "$C" > "$C/bin/mount"; bbstubs
P=$(pkg 0.5.3 x)
( flock 9; : > "$C/held"; sleep 2; : > "$C/released" ) 9> "$C/run/boot-rw.lock" &
i=0; while [ $i -lt 50 ] && [ ! -e "$C/held" ]; do sleep 0.1; i=$((i + 1)); done
upd apply "$P"; rc=$?
check "lk: apply failed: $(cat "$C/out")" '[ $rc = 0 ] && [ "$(trial lk)" = "banana_trial=b banana_from=a banana_tries=0 " ]'
check "lk: /boot made writable under another's lock: $(cat "$C/unlocked" 2>/dev/null | tr '\n' '|')" '[ -e "$C/held" ] && [ ! -e "$C/unlocked" ]'
wait

# 11. SL-05: rcK (slot shutdown). A trial slot whose menu came up and is shut down (or switched off from the menu)
# before the trial's GRACE s were over is kept: two such boots no longer go back
card rk1
slot rk1 trial b
GRACE=30 NOWAIT=1 boot rk1 up; sleep 1.5; : > "$OUT/rk1/run/ui-alive"
check "rk1: the menu reached, yet the boot still counted: '$(trial rk1)'" '[ "$(tries rk1)" = 0 ] && spared rk1'
shutdown rk1
check "rk1: rcK after the menu didn't keep it: '$(trial rk1)', $(cat "$OUT/rk1/out")" '[ ! -e "$OUT/rk1/boot/banana-trial" ] && [ "$(dflt rk1)" = b ] && [ -z "$(reboots rk1)" ]'
check "rk1: updates.log doesn't say why it was kept" 'ulog rk1 | grep -q "slot b (0.5.1) confirmed: its menu came up, then a clean shutdown"'
# ...not the watcher's own restart (a menu that never came, its line there by the time rcK runs)
card rk2
slot rk2 trial b
boot rk2 never
printf '%-28s %6.2f s\n' "banana-ui: the menu" 9.9 >> "$OUT/rk2/run/boot-times"; : > "$OUT/rk2/run/ui-alive"
shutdown rk2
check "rk2: the timeout's restart was taken for a clean shutdown: '$(trial rk2)'" '[ "$(trial rk2)" = "banana_trial=b banana_from=a banana_tries=1 " ]'
# ...nor a menu crashing over and over that happens to be up when rcK runs: counted
card rk3
slot rk3 trial b
GRACE=30 NOWAIT=1 boot rk3 crash; sleep 2.5; : > "$OUT/rk3/run/ui-alive"
shutdown rk3; kill $wp 2>/dev/null
check "rk3: a crash-looping menu was kept at shutdown: '$(trial rk3)'" '[ "$(trial rk3)" = "banana_trial=b banana_from=a banana_tries=1 " ]'
# ...a boot shut down cleanly before its menu (a user giving up on a slow first boot) isn't counted, once: a system
# whose menu never comes still goes back, on the fourth power-on instead of the third
card rk4
slot rk4 trial b
WAIT=30 NOWAIT=1 boot rk4 never; shutdown rk4
check "rk4: a clean shutdown before the menu counted: '$(trial rk4)'" '[ "$(tries rk4)" = 0 ] && spared rk4 && ulog rk4 | grep -q "boot 1 not counted (shut down before its menu came up)"'
WAIT=30 NOWAIT=1 boot rk4 never; shutdown rk4
check "rk4: the second clean shutdown wasn't counted: '$(trial rk4)'" '[ "$(tries rk4)" = 1 ]'
boot rk4 never; boot rk4 never
check "rk4: no rollback by the fourth power-on: default $(dflt rk4), restarts '$(reboots rk4)'" '[ "$(dflt rk4)" = a ] && [ "$(reboots rk4)" = "timeout rollback " ]'
# ...a boot that reached its menu and then lost its power (no rcK) isn't counted, once
card rk5
slot rk5 trial b
GRACE=30 NOWAIT=1 boot rk5 up; sleep 1.5; : > "$OUT/rk5/run/slot-stop"; sleep 1.3
check "rk5: the menu reached, then the power gone: '$(trial rk5)'" '[ "$(tries rk5)" = 0 ]'
GRACE=30 NOWAIT=1 boot rk5 up; sleep 1.5; : > "$OUT/rk5/run/slot-stop"; sleep 1.3
check "rk5: the second time is counted: '$(trial rk5)'" '[ "$(tries rk5)" = 1 ]'
boot rk5 up
check "rk5: kept at last: '$(trial rk5)'" '[ ! -e "$OUT/rk5/boot/banana-trial" ] && [ "$(dflt rk5)" = b ]'

# 12. SL-05: a slow menu ("panels open" at 1.5 s, the menu at 4.8 s, after WAIT=5 s from boot-late's start): kept, no
# restart. The deadline moved once, WAIT s on from "panels open"
card slow
slot slow trial b
WAIT=5 boot slow slow
check "slow: a menu after WAIT but within WAIT of panels open: '$(trial slow)', restarts '$(reboots slow)'" '[ ! -e "$OUT/slow/boot/banana-trial" ] && [ -z "$(reboots slow)" ] && [ "$(dflt slow)" = b ]'

# 13. SL-06: rcS hangs after the early half (udev, the data partition's mount, data-layout): each power-on counted,
# the third goes back from the early half, and slot a's late half then logs it and tells the menu
card hang
slot hang trial b
HANG=1 boot hang never
check "hang: a boot that hung before /data wasn't counted: '$(trial hang)'" '[ "$(tries hang)" = 1 ] && [ -z "$(reboots hang)" ]'
HANG=1 boot hang never; HANG=1 boot hang never
check "hang: the third power-on didn't go back: default $(dflt hang), restarts '$(reboots hang)'" '[ "$(dflt hang)" = a ] && [ "$(reboots hang)" = "rollback " ] && [ ! -e "$OUT/hang/boot/banana-trial" ]'
check "hang: something written to /data before it was mounted" '[ ! -e "$OUT/hang/data/banana/logs/updates.log" ] || ! ulog hang | grep -q "didn.t reach"'
boot hang up
check "hang: slot a's late half didn't log the rollback: $(ulog hang | tail -n 2 | tr '\n' '|')" 'ulog hang | grep -q "slot b (0.5.1) didn.t reach the menu in 2 boots: back to slot a" && [ "$(cat "$OUT/hang/data/banana/updates/.rolled-back")" = "0.5.1 b ? a" ]'
# (the early half's own lines wait in /run for the late half: a damaged trial file removed)
card hlog
printf 'garbage\n' > "$OUT/hlog/boot/banana-trial"
HANG=1 boot hlog up
check "hlog: the early half wrote /data" '! ulog hlog | grep -q damaged && grep -q damaged "$OUT/hlog/run/slot-log"'
slot hlog boot-late
check "hlog: the late half didn't write the early half's lines" 'ulog hlog | grep -q "a damaged .*banana-trial removed" && [ ! -e "$OUT/hlog/run/slot-log" ]'

# 14. SL-07: the trial file on FAT, written in place twice (banana-trial.bak, then banana-trial), each with its hash
card tf
slot tf trial b
check "tf: banana-trial isn't hashed: $(head -n 1 "$OUT/tf/boot/banana-trial")" 'head -n 1 "$OUT/tf/boot/banana-trial" | grep -q "^banana_sum=[0-9a-f]\{16\}$" && cmp -s "$OUT/tf/boot/banana-trial" "$OUT/tf/boot/banana-trial.bak"'
# a write of banana-trial cut half way (its hash wrong): the backup's
sed -i 's/banana_tries=0/banana_tries=7/' "$OUT/tf/boot/banana-trial"
boot tf never b
check "tf: a torn banana-trial read as it is: '$(trial tf)'" '[ "$(trial tf)" = "banana_trial=b banana_from=a banana_tries=1 " ]'
# ...cut at its truncation (empty)
: > "$OUT/tf/boot/banana-trial"
boot tf never b
check "tf: an empty banana-trial: '$(trial tf)'" '[ "$(trial tf)" = "banana_trial=b banana_from=a banana_tries=2 " ] && [ "$(reboots tf)" = "timeout timeout " ]'
# ...an older banana-slot's file (no hash) still counts, and is written back with one
card tfo
slot tfo trial b; printf 'banana_trial=b\nbanana_from=a\nbanana_tries=1\n' > "$OUT/tfo/boot/banana-trial"
boot tfo never b
check "tfo: an older file: '$(trial tfo)'" '[ "$(trial tfo)" = "banana_trial=b banana_from=a banana_tries=2 " ] && head -n 1 "$OUT/tfo/boot/banana-trial" | grep -q "^banana_sum="'
# ...a trial ended with only its backup's removal cut short: no trial, and the backup goes
card tfb
slot tfb trial b; rm -f "$OUT/tfb/boot/banana-trial"
boot tfb up a
check "tfb: a backup alone made a trial: $(dflt tfb) '$(reboots tfb)'" '[ ! -e "$OUT/tfb/boot/banana-trial" ] && [ ! -e "$OUT/tfb/boot/banana-trial.bak" ] && [ -z "$(reboots tfb)" ]'
# ...an extlinux.conf.new the same as extlinux.conf (a rename the power cut half way: on FAT both may hold the same
# clusters) is left alone until fsck.fat has run; with rcS's fsck.fat answer 0 it is used again
card xl; E=$OUT/xl/boot/extlinux
cp "$E/extlinux.conf" "$E/extlinux.conf.new"; cp "$E/extlinux.conf" "$OUT/xl/before"
slot xl trial b
check "xl: a suspect extlinux.conf.new was written: $(cat "$OUT/xl/out")" '[ "$(dflt xl)" = b ] && cmp -s "$E/extlinux.conf.new" "$OUT/xl/before" && [ ! -e "$E/extlinux.conf.tmp" ]'
echo 0 > "$OUT/xl/run/boot-fsck"; slot xl set a
check "xl: after fsck.fat the leftover is still there" '[ "$(dflt xl)" = a ] && [ ! -e "$E/extlinux.conf.new" ] && [ ! -e "$E/extlinux.conf.tmp" ]'

# 15. SL-09: a rollback with /data mounted and busy (no longer at the early half: there for anything else): said in
# updates.log, tried again, and the restart still happens
card bz
slot bz trial b
boot bz never; boot bz never
echo "/dev/mmcblk0p4 $OUT/bz/data exfat rw 0 0" > "$OUT/bz/mounts"
printf '#!/bin/sh\ncase "$*" in *%s/data*) exit 1 ;; esac\nexit 0\n' "$OUT/bz" > "$OUT/bz/bin/mount"; cp "$OUT/bz/bin/mount" "$OUT/bz/bin/umount"; C=$OUT/bz; bbstubs
boot bz never
check "bz: a busy /data: restarts '$(reboots bz)', $(ulog bz | grep busy | tr '\n' '|')" '[ "$(reboots bz)" = "timeout timeout rollback " ] && ulog bz | grep -q "data is busy before the rollback" && ulog bz | grep -q "still busy: restarting with it read-write"'

# 16. SL-10: the running slot's VERSION put right from its system's /etc/banana/version (a card's first slot a had
# none; the update before banana-slot left the release before's), once
card vf
echo 0.5.2 > "$OUT/vf/version"
boot vf up a
check "vf: slot a's VERSION: $(cat "$OUT/vf/boot/a/VERSION" 2>/dev/null)" '[ "$(cat "$OUT/vf/boot/a/VERSION")" = 0.5.2 ] && ulog vf | grep -q "slot a.s VERSION said ?, its system 0.5.2"'
boot vf up a
check "vf: written again when it was right" '[ "$(ulog vf | grep -c VERSION)" = 1 ]'
slot vf set b; echo 0.5.9 > "$OUT/vf/version"
boot vf up b
check "vf: slot b's stale VERSION: $(cat "$OUT/vf/boot/b/VERSION")" '[ "$(cat "$OUT/vf/boot/b/VERSION")" = 0.5.9 ] && [ "$(cat "$OUT/vf/boot/a/VERSION")" = 0.5.2 ]'

# 10. a download cancelled while it fetches the release's SHA256SUMS (a slow server): it says cancelled at once, and
# leaves no pid behind (SYS-11)
if command -v python3 >/dev/null && command -v curl >/dev/null; then
    W=$OUT/web; mkdir -p "$W/files"
    : > "$W/files/banana-rgds-1.0.update.tar"
    # a SHA256SUMS of 3 MB: 10 s from the slow path
    { i=0; while [ $i -lt 40000 ]; do echo "0000000000000000000000000000000000000000000000000000000000000000  padding-$i.tar"; i=$((i + 1)); done; } > "$W/files/SHA256SUMS-rgds.txt"
    python3 -I "$R/ui/tests/fake-http.py" "$W" "$OUT/port" & SRV=$!
    i=0; while [ $i -lt 40 ] && [ ! -s "$OUT/port" ]; do sleep 0.25; i=$((i + 1)); done
    U=http://127.0.0.1:$(cat "$OUT/port")
    C=$OUT/dl; mkdir -p "$C/data/updates" "$C/run"
    printf 'state=newer\nboard=rgds\nchannel=github\nlatest=1.0\nfile=banana-rgds-1.0.update.tar\nurl=%s/files/banana-rgds-1.0.update.tar\nsize=1000\nsums=%s/slow/files/SHA256SUMS-rgds.txt\n' "$U" "$U" > "$C/data/updates/.check"
    dlu() { env BANANA_DATA=$C/data BANANA_RUN=$C/run BANANA_BOARD=rgds BANANA_VERSION=0.9 BANANA_HW_CONF=$C/hw.conf $SH "$UPD" "$@"; }
    dlu download > "$C/out" 2>&1 & D=$!
    i=0; while [ $i -lt 40 ] && ! grep -q '^downloading' "$C/run/update-download" 2>/dev/null; do sleep 0.1; i=$((i + 1)); done
    sleep 1
    t0=$(date +%s); dlu cancel > "$C/cancel" 2>&1
    i=0; while [ $i -lt 50 ] && kill -0 $D 2>/dev/null; do sleep 0.1; i=$((i + 1)); done
    t1=$(date +%s)
    check "cancel: not said: $(cat "$C/cancel")" 'grep -q "^cancelled" "$C/cancel"'
    check "cancel: the download still runs $((t1 - t0)) s later" '! kill -0 $D 2>/dev/null'
    check "cancel: status '$(cat "$C/run/update-download" 2>/dev/null)'" 'grep -q "^cancelled 0 1000$" "$C/run/update-download"'
    check "cancel: the pid file is still there" '[ ! -e "$C/run/update-download.pid" ]'
    check "cancel: the checksum's part file is still there" '[ -z "$(ls "$C/run" | grep update-sums)" ]'
    dlu cancel > "$C/cancel" 2>&1
    check "cancel: a second cancel: $(cat "$C/cancel")" 'grep -q "^no download running" "$C/cancel"'
    # a stale pid (a download killed outright) naming some other process: not killed
    sleep 30 & S=$!; echo $S > "$C/run/update-download.pid"
    dlu cancel > "$C/cancel" 2>&1
    check "cancel: a stale pid's process was killed" 'kill -0 $S 2>/dev/null && grep -q "^no download running" "$C/cancel" && [ ! -e "$C/run/update-download.pid" ]'
    kill $S $SRV $D 2>/dev/null
else
    echo "slot-test: no python3 or curl: the cancel case skipped"
fi

# (the watchers are all done by now: a passed run's own cards go)
if [ $fails = 0 ]; then echo "slot-test: all $n passed ($SH)"; [ -n "$TMPOUT" ] && rm -rf "$OUT"; else echo "slot-test: $fails failed, $n passed ($SH; the cards in $OUT)"; fi
exit $((fails > 0))
