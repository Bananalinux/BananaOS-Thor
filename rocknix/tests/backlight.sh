#!/bin/sh
# usr/libexec/banana/backlight against made-up /sys trees: the AYN Thor's two DSI panels' backlights (which is the top,
# by the DSI hosts' order and BANANA_TOP), the RG DS's backlight0/1, levels set and kept per screen, a screen off and
# on for a game, ROCKNIX's per-screen settings kept the same.
HERE=$(cd "$(dirname "$0")/.." && pwd)
BL=$HERE/../system/rootfs/usr/libexec/banana/backlight
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL backlight: $*"; fail=1; }
# mk <root> <name> <device path under root> <max>
mk() {
    mkdir -p "$1/devices/$3" "$1/class/backlight"
    d=$1/devices/$3/backlight/$2; mkdir -p "$d"
    echo $4 > "$d/max_brightness"; echo $(( $4 / 2 )) > "$d/brightness"
    ln -s "$d" "$1/class/backlight/$2"; ln -s "$1/devices/$3" "$d/device"
}
# the Thor: its bottom panel on the first DSI host (ae94000.dsi), its top on the second (ae96000.dsi); the backlights'
# names don't sort the way the hosts do
mk "$T/thor" ae96000.dsi.0 platform/soc/ae00000.display-subsystem/ae96000.dsi/ae96000.dsi.0 4095
mk "$T/thor" ae94000.dsi.0 platform/soc/ae00000.display-subsystem/ae94000.dsi/ae94000.dsi.0 2047
printf 'HW_SERVICES=systemd\n' > "$T/hw.conf"
run() { env BANANA_SYS="$T/thor" BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_HW_CONF="$T/hw.conf" \
    ROCKNIX_SETTINGS="$T/system.cfg" BANANA_TOP=DSI-2 sh "$BL" "$@"; }
[ "$(run names)" = "ae96000.dsi.0 ae94000.dsi.0" ] || bad "the Thor's names: $(run names)"
[ "$(env BANANA_SYS="$T/thor" BANANA_TOP=DSI-1 sh "$BL" names)" = "ae94000.dsi.0 ae96000.dsi.0" ] || bad "DSI-1 as the top"
run set 0 800; run set 1 300
[ "$(cat "$T/thor/class/backlight/ae96000.dsi.0/brightness")" = 3276 ] || bad "the top's level: $(cat "$T/thor/class/backlight/ae96000.dsi.0/brightness")"
[ "$(cat "$T/thor/class/backlight/ae94000.dsi.0/brightness")" = 614 ] || bad "the bottom's level"
[ "$(cat "$T/data/backlight")" = "800 300" ] || bad "banana/backlight: $(cat "$T/data/backlight")"
[ "$(run get 0)" = 800 ] || bad "get 0: $(run get 0)"
# ROCKNIX's screens in /sys/class/backlight's order: ae94000 (the bottom) first
grep -qx 'display.brightness=30' "$T/system.cfg" && grep -qx 'display.brightness2=80' "$T/system.cfg" ||
    bad "ROCKNIX's settings: $(tr '\n' ' ' < "$T/system.cfg")"
run off 1; [ "$(cat "$T/thor/class/backlight/ae94000.dsi.0/brightness")" = 0 ] || bad "off 1"
run on 1; [ "$(cat "$T/thor/class/backlight/ae94000.dsi.0/brightness")" = 614 ] || bad "on 1 didn't restore"
# with no level kept (a Thor nobody set the brightness on in Settings): "on" brings back the level "off" took, not 0
# (the owner's bottom screen stayed dark after PokeDaisy, 2026-11-14)
mv "$T/data/backlight" "$T/data/backlight.kept"; echo 1500 > "$T/thor/class/backlight/ae94000.dsi.0/brightness"
run off 1; run on 1; [ "$(cat "$T/thor/class/backlight/ae94000.dsi.0/brightness")" = 1500 ] || bad "on 1 with nothing kept: $(cat "$T/thor/class/backlight/ae94000.dsi.0/brightness")"
run off 1; run off 1; run on 1; [ "$(cat "$T/thor/class/backlight/ae94000.dsi.0/brightness")" = 1500 ] || bad "off twice lost the level"
mv "$T/data/backlight.kept" "$T/data/backlight"
echo 1 > "$T/thor/class/backlight/ae96000.dsi.0/brightness"; run restore
[ "$(cat "$T/thor/class/backlight/ae96000.dsi.0/brightness")" = 3276 ] || bad "restore"
# the menu's idle dim (ROCKNIX: no bananad): both screens to 30% of their level now, back as they were at undim; the
# levels before kept in its marker, not in banana/backlight (the user's brightness untouched); a second dim doesn't
# take the dimmed level for the user's. A screen off (a game's unused one) stays off
TOPF=$T/thor/class/backlight/ae96000.dsi.0/brightness; BOTF=$T/thor/class/backlight/ae94000.dsi.0/brightness
kept=$(cat "$T/data/backlight"); echo 3000 > "$TOPF"; echo 1000 > "$BOTF"
run dim 30; [ "$(cat "$TOPF") $(cat "$BOTF")" = "900 300" ] || bad "dim 30: $(cat "$TOPF") $(cat "$BOTF")"
run dim 30; [ "$(cat "$TOPF") $(cat "$BOTF")" = "900 300" ] || bad "dim twice: $(cat "$TOPF") $(cat "$BOTF")"
[ "$(cat "$T/data/backlight")" = "$kept" ] || bad "dim changed banana/backlight: $(cat "$T/data/backlight")"
run undim; [ "$(cat "$TOPF") $(cat "$BOTF")" = "3000 1000" ] || bad "undim: $(cat "$TOPF") $(cat "$BOTF")"
[ -e "$T/run/backlight-dim" ] && bad "undim left its marker"
run undim; [ "$(cat "$TOPF") $(cat "$BOTF")" = "3000 1000" ] || bad "undim with nothing dimmed"
echo 0 > "$BOTF"; run dim 30; run undim; [ "$(cat "$TOPF") $(cat "$BOTF")" = "3000 0" ] || bad "a screen off was lit: $(cat "$TOPF") $(cat "$BOTF")"
run dim x 2>/dev/null && bad "dim x taken"
# a level the panel already has isn't written again (the Thor's top is a command-mode panel: each write is a DSI
# command while it takes frames, and one before a wedge on 2026-11-23): restore at every menu start writes nothing when
# the panels already show the kept levels (a read-only file stands in for a write that must not happen)
echo "800 300" > "$T/data/backlight"
echo 3276 > "$T/thor/class/backlight/ae96000.dsi.0/brightness"; echo 614 > "$T/thor/class/backlight/ae94000.dsi.0/brightness"
chmod 444 "$T/thor/class/backlight/ae96000.dsi.0/brightness" "$T/thor/class/backlight/ae94000.dsi.0/brightness"
out=$(run restore 2>&1) || bad "restore with the levels already shown failed: $out"
[ -z "$out" ] || bad "restore wrote a level the panel had: $out"
chmod 644 "$T/thor/class/backlight/ae96000.dsi.0/brightness" "$T/thor/class/backlight/ae94000.dsi.0/brightness"
# a screen the profile keeps steady (BANANA_BACKLIGHT_STEADY: the Thor's top, "0") is left alone by the menu's idle
# dim and undim; the other screen dims as before
echo 3000 > "$TOPF"; echo 1000 > "$BOTF"; rm -f "$T/run/backlight-dim"
printf 'HW_SERVICES=systemd\nBANANA_BACKLIGHT_STEADY=0\n' > "$T/hw.conf"
chmod 444 "$TOPF"
out=$(run dim 30 2>&1); [ -z "$out" ] || bad "dim wrote the steady top: $out"
[ "$(cat "$TOPF") $(cat "$BOTF")" = "3000 300" ] || bad "dim with the top steady: $(cat "$TOPF") $(cat "$BOTF")"
out=$(run undim 2>&1); [ -z "$out" ] || bad "undim wrote the steady top: $out"
[ "$(cat "$TOPF") $(cat "$BOTF")" = "3000 1000" ] || bad "undim with the top steady: $(cat "$TOPF") $(cat "$BOTF")"
chmod 644 "$TOPF"
printf 'HW_SERVICES=systemd\n' > "$T/hw.conf"
# the RG DS: backlight0 and backlight1 under no DSI host, backlight1 the top
mk "$T/rgds" backlight0 platform/backlight0 255
mk "$T/rgds" backlight1 platform/backlight1 255
[ "$(env BANANA_SYS="$T/rgds" sh "$BL" names)" = "backlight1 backlight0" ] || bad "the RG DS's names"
# the profile's names win
[ "$(env BANANA_SYS="$T/rgds" BANANA_BACKLIGHT_TOP=a BANANA_BACKLIGHT_BOTTOM=b sh "$BL" names)" = "a b" ] || bad "the profile's names"
# the boot animation left the top panel dark (banana-bootsplash --dark: its level in $RUN/boot-dark-0): restore lights
# it again at that level when nothing is kept, the kept level wins when there is one, the mark goes; a top panel lit
# since keeps its level
rm -f "$T/data/backlight"; echo 0 > "$T/thor/class/backlight/ae96000.dsi.0/brightness"; mkdir -p "$T/run"; echo 500 > "$T/run/boot-dark-0"
run restore; [ "$(cat "$T/thor/class/backlight/ae96000.dsi.0/brightness")" = 2048 ] || bad "restore after the boot, nothing kept: $(cat "$T/thor/class/backlight/ae96000.dsi.0/brightness")"
[ -e "$T/run/boot-dark-0" ] && bad "the boot's mark left after restore"
echo "800 300" > "$T/data/backlight"; echo 0 > "$T/thor/class/backlight/ae96000.dsi.0/brightness"; echo 500 > "$T/run/boot-dark-0"
run restore; [ "$(cat "$T/thor/class/backlight/ae96000.dsi.0/brightness")" = 3276 ] || bad "restore after the boot, a level kept"
rm -f "$T/data/backlight"; echo 1000 > "$T/thor/class/backlight/ae96000.dsi.0/brightness"; echo 500 > "$T/run/boot-dark-0"
run restore; [ "$(cat "$T/thor/class/backlight/ae96000.dsi.0/brightness")" = 1000 ] || bad "restore after the boot changed a lit panel"
[ $fail = 0 ] && echo "backlight: all passed"
exit $fail
