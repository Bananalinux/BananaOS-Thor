#!/bin/sh
# usr/libexec/banana/backlight push/pop against a made-up /sys with the AYN Thor's two DSI backlights: a level pushed
# over the owner's, a second one over it, popped out of order, the owner's levels back exactly (kept in
# banana/backlight, or with none kept what the screens had); "-" leaves a screen; a screen a game left dark stays dark
# and "on" brings the pushed level; banana/backlight never holds a pushed level.
#   sh system/tests/backlight-push-test.sh
cd "$(dirname "$0")/../.." || exit 1
BL=$PWD/system/rootfs/usr/libexec/banana/backlight
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
passed=0 failed=0
check() { if [ "$1" = "$2" ]; then passed=$((passed + 1)); echo "  ok: $3"; else failed=$((failed + 1)); echo "  FAIL: $3 (got '$1', want '$2')"; fi; }
SH=sh; command -v busybox >/dev/null && SH="busybox ash"
mk() {
    d=$T/sys/devices/$2/backlight/$1; mkdir -p "$d" "$T/sys/class/backlight"
    echo 1000 > "$d/max_brightness"; echo 500 > "$d/brightness"
    ln -s "$d" "$T/sys/class/backlight/$1"; ln -s "$T/sys/devices/$2" "$d/device"
}
mk ae96000.dsi.0 platform/soc/ae96000.dsi/ae96000.dsi.0
mk ae94000.dsi.0 platform/soc/ae94000.dsi/ae94000.dsi.0
run() { env BANANA_SYS="$T/sys" BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_HW_CONF=/dev/null BANANA_TOP=DSI-2 $SH "$BL" "$@"; }
lv() { echo "$(cat "$T/sys/class/backlight/ae96000.dsi.0/brightness") $(cat "$T/sys/class/backlight/ae94000.dsi.0/brightness")"; }

run set 0 700; run set 1 400
check "$(lv)" "700 400" "the owner's levels"
run push saver 300 200; check "$(lv)" "300 200" "the saver's pushed"
check "$(cat "$T/data/backlight")" "700 400" "banana/backlight keeps the owner's"
run push game 900 -; check "$(lv)" "900 200" "a game's over it (its bottom '-': the saver's stays)"
run pop saver; check "$(lv)" "900 400" "the saver popped first: the game's top, the owner's bottom"
run pop game; check "$(lv)" "700 400" "the game popped: the owner's exactly"
check "$([ -e "$T/run/backlight-push" ] && echo left || echo gone)" gone "nothing left pushed"
run pop game; check "$(lv)" "700 400" "a pop of nothing changes nothing"
# a dark screen (a game that doesn't use it) stays dark through a push; "on" brings the pushed level, then the owner's
run off 1; run push saver 300 200; check "$(lv)" "300 0" "the dark bottom stays dark"
run on 1; check "$(lv)" "300 200" "on: the pushed level"
run pop saver; check "$(lv)" "700 400" "popped: the owner's"
# nothing kept in banana/backlight (nobody set it in Settings): the levels the screens had before the first push
rm -f "$T/data/backlight"; echo 650 > "$T/sys/class/backlight/ae96000.dsi.0/brightness"; echo 450 > "$T/sys/class/backlight/ae94000.dsi.0/brightness"
run push saver 100 100; run pop saver; check "$(lv)" "650 450" "with nothing kept: the screens' own levels back"
run push 'a b' 1 1 2>/dev/null; check "$?" 2 "a name with a space refused"
# never 0 by a level (the owner, 2026-12-01): "set" with 0 or 5 thousandths gives 1 %; only "off" darkens a screen
run set 1 0; check "$(cat "$T/sys/class/backlight/ae94000.dsi.0/brightness")" 10 "set 0: 1 %, not dark"
run set 1 5; check "$(cat "$T/sys/class/backlight/ae94000.dsi.0/brightness")" 10 "set 5: 1 %"
run set 1 400
run push x 5x 1 2>/dev/null; check "$?" 2 "a level that isn't one refused"
# the owner's own change while a level is pushed (Settings' slider during the battery saver): shown at once and
# the screen taken back from the push, so its pop doesn't jump; the other screen still the pushed one's
run set 0 700; run set 1 400
run push saver 300 200; run set 0 800; check "$(lv)" "800 200" "the owner's top shown at once, the bottom still pushed"
run pop saver; check "$(lv)" "800 400" "popped: the owner's levels, no jump back"
check "$(cat "$T/data/backlight")" "800 400" "banana/backlight: the owner's"
# set on a screen a game darkened (backlight off): the panel stays dark, the level is kept as the owner's and "on"
# after the game brings it (a 2026-11 review: it lit the dark screen)
run set 1 400; run off 1
run set 1 600; check "$(lv | cut -d' ' -f2)" 0 "set on a darkened screen: still dark"
check "$(cut -d' ' -f2 "$T/data/backlight")" 600 "...its level kept as the owner's"
run on 1; check "$(lv | cut -d' ' -f2)" 600 "on: the owner's new level"
echo "backlight-push-test: $passed passed, $failed failed"
[ $failed = 0 ]
