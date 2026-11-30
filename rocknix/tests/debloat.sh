#!/bin/sh
# The sideload's debloat (rocknix/sideload/banana-debloat, docs/superpowers/plans/2026-11-30-thor-debloat-plan.md) on a
# made-up ROCKNIX: stand-ins for systemctl, udevadm, mount and umount on PATH, a mounts file, a system.cfg and the
# Thor's real sway config as ROCKNIX writes it (tests/fake/thor-sway-config.rocknix). Applied only while the menu's
# overlay is mounted and banana.frontend isn't 0; EmulationStation's boot gets nothing and loses the one persistent
# change (system.gamesdevice, only when BananaOS set it); undo takes everything back.
HERE=$(cd "$(dirname "$0")/.." && pwd)
D=$HERE/sideload/banana-debloat
fail=0
f() { echo "FAIL debloat: $*"; fail=1; }
[ -f "$D" ] || { f "no $D"; exit 1; }
command -v dash >/dev/null && { dash -n "$D" || f "banana-debloat isn't POSIX sh"; }
T=$(mktemp -d)
trap '[ -n "$KEEP" ] || rm -rf "$T"' EXIT
[ -n "$KEEP" ] && echo "$T"
mkdir -p "$T/bin" "$T/run/udev/rules.d" "$T/usr/config" "$T/cfg/sway" "$T/banana"
for c in systemctl udevadm mount umount; do
    printf '#!/bin/sh\necho "%s $*" >> "%s/log"\n' "$c" "$T" > "$T/bin/$c"
done
chmod +x "$T/bin/"*
printf 'd /storage/roms/gba 0755 root root - -\n' > "$T/usr/config/system-dirs.conf"
export PATH="$T/bin:$PATH" ROCKNIX_SETTINGS="$T/system.cfg" BANANA_MOUNTS="$T/mounts" BANANA_DIR="$T/banana" \
    BANANA_UDEV_RULES="$T/run/udev/rules.d" BANANA_SYSTEM_DIRS="$T/usr/config/system-dirs.conf" \
    BANANA_DEBLOAT_RUN="$T/run/banana-debloat" BANANA_SWAY_CONFIG="$T/cfg/sway/config"
OVERLAY='overlay /run/banana-root overlay rw,relatime 0 0'
CARD='/dev/mmcblk0p1 /storage/games-external exfat rw,relatime 0 0'
log() { cat "$T/log" 2>/dev/null; }
has() { log | grep -qF -- "$1"; }
reset() { rm -f "$T/log"; }
# boot does its masks in the background: give them time before the log is read
settle() { sleep 0.5; }

# ---- boot, menu active ----
printf '%s\n%s\n' "$OVERLAY" "$CARD" > "$T/mounts"
printf 'ssh.enabled=1\n' > "$T/system.cfg"
sh "$D" boot || f "boot (active) failed"; settle
for u in touchkeyboard.service rpcbind.service rpcbind.socket rocknix-report-stats.timer rocknix-report-stats.service; do
    has "systemctl mask --runtime --now" && log | grep "systemctl mask --runtime --now" | grep -qw "$u" || f "boot: $u not masked for this boot"
done
log | grep "systemctl mask" | grep -qv -- "--runtime" && f "boot: a mask that outlives the boot"
has "systemctl mask --runtime --now avahi" && f "boot: avahi masked (the owner keeps it)"
R=$T/run/udev/rules.d/99-input.rules
[ -f "$R" ] || f "boot: no udev rule over ROCKNIX's 99-input.rules"
grep -q 'DEVPATH=="/devices/virtual/input/\*"' "$R" && grep -q 'GOTO="banana_input_end"' "$R" && grep -q 'LABEL="banana_input_end"' "$R" ||
    f "boot: the rule doesn't skip /devices/virtual/input"
# ROCKNIX's three lines kept after the skip (real controllers, Bluetooth, uhid pads still restart input_sense)
for l in 'ACTION=="add|change", SUBSYSTEM=="input", KERNEL=="event\*", RUN+="/usr/bin/killall input_sense"' \
         'ACTION=="remove", SUBSYSTEM=="input", KERNEL=="event\*", RUN+="/usr/bin/killall input_sense"' \
         'ACTION=="add|change", KERNEL=="hci\*", RUN+="/usr/bin/killall input_sense"'; do
    grep -q "^$l\$" "$R" || f "boot: ROCKNIX's line missing from the rule: $l"
done
[ "$(grep -n 'GOTO=' "$R" | cut -d: -f1)" -lt "$(grep -n 'killall' "$R" | head -n 1 | cut -d: -f1)" ] || f "boot: the skip comes after ROCKNIX's lines"
[ "$(grep -n 'LABEL=' "$R" | cut -d: -f1)" -gt "$(grep -n 'killall' "$R" | tail -n 1 | cut -d: -f1)" ] || f "boot: the label isn't after ROCKNIX's lines"
if udevadm --version >/dev/null 2>&1 && /usr/bin/udevadm verify --help >/dev/null 2>&1; then
    /usr/bin/udevadm verify --no-style "$R" >/dev/null 2>&1 || f "boot: udevadm verify rejects the rule"
fi
has "udevadm control --reload" || f "boot: udev not reloaded"
log | grep -q "mount --bind .* $T/usr/config/system-dirs.conf" || f "boot: system-dirs.conf not covered"
E=$(log | sed -n "s|^mount --bind \(.*\) $T/usr/config/system-dirs.conf\$|\1|p" | tail -n 1)
[ -f "$E" ] && [ ! -s "$E" ] || f "boot: what covers system-dirs.conf isn't an empty file ($E)"
grep -q 'roms/gba' "$T/usr/config/system-dirs.conf" || f "boot: ROCKNIX's system-dirs.conf itself was changed"
grep -q '^system.gamesdevice=' "$T/system.cfg" && f "boot: system.gamesdevice set at boot (learn does that, after automount)"
# the masks cost a systemd reload (0.8 s on the Thor): they mustn't hold up the boot (automount and autostart wait for
# this unit), while the bind mount and the udev rule must be in place when boot returns
printf '#!/bin/sh\nsleep 2\necho "systemctl $*" >> "%s/log"\n' "$T" > "$T/bin/systemctl"; chmod +x "$T/bin/systemctl"
printf '%s\n%s\n' "$OVERLAY" "$CARD" > "$T/mounts"; reset; rm -f "$R"
t0=$(date +%s); sh "$D" boot; t1=$(date +%s)
[ $((t1 - t0)) -le 1 ] || f "boot waited $((t1 - t0)) s for the masks (they hold up automount and autostart)"
[ -f "$R" ] && has "mount --bind" || f "boot returned before the udev rule and the bind mount"
sleep 3; has "systemctl mask --runtime --now" || f "boot: the masks never ran when done in the background"
printf '#!/bin/sh\necho "systemctl $*" >> "%s/log"\n' "$T" > "$T/bin/systemctl"
# boot twice (a restart of the unit): no second bind mount over the first
printf '%s\n%s\ntmpfs %s tmpfs ro 0 0\n' "$OVERLAY" "$CARD" "$T/usr/config/system-dirs.conf" > "$T/mounts"
reset; sh "$D" boot || f "boot again failed"; settle
has "mount --bind" && f "boot again: a second bind mount over system-dirs.conf"
printf '%s\n%s\n' "$OVERLAY" "$CARD" > "$T/mounts"

# ---- learn: the card's partition into system.gamesdevice, once ----
reset; sh "$D" learn || f "learn failed"
grep -qx 'system.gamesdevice=/dev/mmcblk0p1' "$T/system.cfg" || f "learn: system.gamesdevice isn't the card's partition"
grep -qx 'ssh.enabled=1' "$T/system.cfg" || f "learn: other settings lost"
[ "$(cat "$T/banana/gamesdevice.set" 2>/dev/null)" = /dev/mmcblk0p1 ] || f "learn: no marker of BananaOS's value"
cp "$T/system.cfg" "$T/cfg1"; sh "$D" learn; cmp -s "$T/system.cfg" "$T/cfg1" || f "learn: rewrote an unchanged setting"
# the owner's own value (no marker) is never taken back
printf '%s\n' "$OVERLAY" > "$T/mounts"
sh "$D" learn; grep -qx 'system.gamesdevice=/dev/mmcblk0p1' "$T/system.cfg" || f "learn: no card mounted removed the setting"

# ---- boot, menu not active (no overlay: EmulationStation) ----
printf '%s\n' "$CARD" > "$T/mounts"
reset; rm -f "$R"; sh "$D" boot || f "boot (inactive) failed"; settle
has "systemctl mask" && f "inactive: units masked for EmulationStation"
[ -f "$R" ] && f "inactive: udev rule written"
has "mount --bind" && f "inactive: system-dirs.conf covered"
grep -q '^system.gamesdevice=' "$T/system.cfg" && f "inactive: BananaOS's system.gamesdevice left for EmulationStation"
[ -e "$T/banana/gamesdevice.set" ] && f "inactive: marker left"
# an owner's own system.gamesdevice (no marker) stays
echo 'system.gamesdevice=/dev/sdb1' >> "$T/system.cfg"
sh "$D" boot; grep -qx 'system.gamesdevice=/dev/sdb1' "$T/system.cfg" || f "inactive: the owner's own system.gamesdevice removed"
sed -i '/^system.gamesdevice=/d' "$T/system.cfg"

# ---- frontend switched to EmulationStation (banana.frontend=0) with the overlay mounted ----
printf '%s\n%s\n' "$OVERLAY" "$CARD" > "$T/mounts"
echo 'banana.frontend=0' >> "$T/system.cfg"
reset; rm -f "$R"; sh "$D" boot; settle
has "systemctl mask" && f "frontend=0: units masked"; [ -f "$R" ] && f "frontend=0: udev rule written"
reset; sh "$D" learn; grep -q '^system.gamesdevice=' "$T/system.cfg" && f "frontend=0: learn set system.gamesdevice"
sed -i '/^banana.frontend=/d' "$T/system.cfg"

# ---- sway: ROCKNIX's Thor config without the bottom panel's on/rotate/off at sway's start ----
S=$T/cfg/sway/config
cp "$HERE/tests/fake/thor-sway-config.rocknix" "$S"
sh "$D" sway || f "sway failed"
grep -q 'transform 90; sleep 1' "$S" && f "sway: ROCKNIX's power on/rotate/off exec is still there"
grep -qx 'output DSI-1 power off' "$S" && f "sway: the bottom panel is still powered off at sway's start"
[ "$(grep -cx 'output DSI-1 transform 90' "$S")" = 1 ] || f "sway: no single static 'output DSI-1 transform 90'"
grep -qx 'output DSI-2 transform 90' "$S" || f "sway: the top panel's line lost"
# everything else as ROCKNIX wrote it, in order (emulator window rules, touch mapping, ES's own lines)
grep -vx 'output DSI-1 power off' "$HERE/tests/fake/thor-sway-config.rocknix" | grep -v 'transform 90; sleep 1' > "$T/want"
grep -vx 'output DSI-1 transform 90' "$S" > "$T/got"
cmp -s "$T/want" "$T/got" || f "sway: other lines changed: $(diff "$T/want" "$T/got" | head -n 4)"
# start_banana.sh's wait for that exec no longer applies (its own grep, on this file)
grep -qF "swaymsg output DSI-1 transform 90; sleep 1; swaymsg output DSI-1 power off" "$S" && f "sway: start_banana.sh would still wait"
cp "$S" "$T/sway1"; sh "$D" sway; cmp -s "$S" "$T/sway1" || f "sway: a second run changed the file"
# a config without ROCKNIX's exec (a future ROCKNIX, the owner's own) is left alone
printf 'output DSI-1 power off\nexec_always mako\n' > "$S"; cp "$S" "$T/sway2"
sh "$D" sway; cmp -s "$S" "$T/sway2" || f "sway: a config without ROCKNIX's exec was changed"
# not active: left alone
cp "$HERE/tests/fake/thor-sway-config.rocknix" "$S"; printf '%s\n' "$CARD" > "$T/mounts"
sh "$D" sway; cmp -s "$S" "$HERE/tests/fake/thor-sway-config.rocknix" || f "sway: changed for EmulationStation"

# ---- undo ----
printf '%s\n%s\ntmpfs %s tmpfs ro 0 0\n' "$OVERLAY" "$CARD" "$T/usr/config/system-dirs.conf" > "$T/mounts"
sh "$D" boot >/dev/null; settle; sh "$D" learn
reset; sh "$D" undo || f "undo failed"
for u in touchkeyboard.service rpcbind.service rpcbind.socket rocknix-report-stats.timer rocknix-report-stats.service; do
    log | grep "systemctl unmask --runtime" | grep -qw "$u" || f "undo: $u not unmasked"
done
log | grep -q "systemctl start .*rpcbind.socket" && log | grep -q "systemctl start .*touchkeyboard.service" || f "undo: rpcbind/touchkeyboard not started again"
log | grep -q "systemctl start .*rocknix-report-stats.timer" && f "undo: report-stats started (its timer comes back at the next boot)"
[ -f "$R" ] && f "undo: udev rule left"; has "udevadm control --reload" || f "undo: udev not reloaded"
has "umount -l $T/usr/config/system-dirs.conf" || f "undo: system-dirs.conf still covered"
grep -q '^system.gamesdevice=' "$T/system.cfg" && f "undo: BananaOS's system.gamesdevice left"
sh "$D" status >/dev/null 2>&1 || f "status failed"

# ---- the kit: banana-kit-apply puts the tool and the unit in place; stage and uninstall know them ----
K=$T/kit; C=$T/config; B=$T/b2
mkdir -p "$K"; cp "$D" "$HERE/sideload/banana-debloat.service" "$K/" 2>/dev/null || f "no banana-debloat.service"
BANANA_DIR=$B BANANA_CONFIG=$C BANANA_SWAY_CONFIG=/nonexistent sh "$HERE/sideload/banana-kit-apply" "$K" >/dev/null 2>&1
[ -x "$B/bin/banana-debloat" ] || f "kit-apply: no banana-debloat in bin/"
[ -f "$C/system.d/banana-debloat.service" ] && [ -L "$C/system.d/rocknix.target.wants/banana-debloat.service" ] || f "kit-apply: the unit isn't installed and wanted"
U=$HERE/sideload/banana-debloat.service
grep -q '^After=.*banana-root.service' "$U" && grep -q '^Before=.*rocknix-autostart.service' "$U" || f "unit: not between banana-root and ROCKNIX's autostart"
# rocknix-automount is wanted by rocknix.target itself, not only started by autostart: without this order it created
# the 145 folders before the empty file was over system-dirs.conf (Thor boot 2026-11-30 12:28: automount 4.77 s,
# the bind mount 5.70 s)
grep -q '^Before=.*rocknix-automount.service' "$U" || f "unit: not before rocknix-automount (it runs in parallel otherwise)"
grep -q 'banana-debloat boot' "$U" || f "unit: doesn't run boot"
grep -q '^D=/storage/.banana/bin/banana-debloat$' "$HERE/sideload/099-banana" && grep -q '"${D}" sway' "$HERE/sideload/099-banana" &&
    grep -q '"${D}" learn' "$HERE/sideload/099-banana" || f "099-banana: no sway/learn"
grep -q 'banana-debloat' "$HERE/../tools/rocknix-sideload.sh" || f "rocknix-sideload.sh: stage/uninstall don't know banana-debloat"
grep -q 'banana-debloat undo' "$HERE/../tools/rocknix-sideload.sh" || f "rocknix-sideload.sh uninstall doesn't undo"

[ $fail = 0 ] && echo "debloat: ok"
exit $fail
