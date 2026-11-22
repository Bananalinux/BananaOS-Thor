#!/bin/sh
# banana-pad (system/pad): the sticks' calibration from what the menu measured, without a pad: one axis's range and
# dead zone (calc), controls.conf read into what apply would set (plan), and apply with no matching device. Writing it
# onto a real pad (EVIOCSABS) needs /dev/input: not provable here.
#   sh system/tests/banana-pad-test.sh
cd "$(dirname "$0")/../.." || exit 1
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
passed=0 failed=0
check() { if [ "$1" = "$2" ]; then passed=$((passed + 1)); echo "  ok: $3"; else failed=$((failed + 1)); echo "  FAIL: $3 (got '$1', want '$2')"; fi; }
${CC:-cc} -O2 -Wall -Wextra -o "$T/banana-pad" system/pad/banana-pad.c || { echo "banana-pad didn't build"; exit 1; }
P=$T/banana-pad

echo "one axis: centred on its rest, as far out as its shorter side, the rest's wobble and a twentieth as dead zone"
check "$("$P" calc -30 40 -1800 1750)" "-1740 1750 122" "rest -30..40, reach -1800..1750"
check "$("$P" calc 0 0 -1800 1800)" "-1800 1800 90" "a perfect stick: its own range"
check "$("$P" calc 500 520 -1000 1900)" "-880 1900 79" "off centre: the range moves with it, its shorter side kept"
"$P" calc 0 0 0 100 2>/dev/null; check $? 1 "rolled one way only: refused"
"$P" calc 10 0 -100 100 2>/dev/null; check $? 1 "rest the wrong way round: refused"
"$P" calc -5 5 -1 1 2>/dev/null; check $? 1 "a reach inside the rest: refused"

echo "controls.conf into what apply would set"
cat > "$T/controls.conf" <<'C'
# the sticks' calibration
device = AYN Odin2 Gamepad
lx = -30 40 -1800 1750
ly = 0 0 -1800 1800
rx = 0 0 0 100
ry = 5 5 -900 900
C
check "$("$P" plan "$T/controls.conf" 2>/dev/null | tr '\n' '|')" "device AYN Odin2 Gamepad|0 -1740 1750 122|1 -1800 1800 90|4 -890 900 44|" \
    "lx, ly and ry by their codes; rx (not rolled both ways) left out"
check "$(BANANA_PAD_CONF="$T/controls.conf" "$P" plan 2>/dev/null | head -n 1)" "device AYN Odin2 Gamepad" "BANANA_PAD_CONF names it"

echo "apply"
mkdir "$T/dev"; : > "$T/dev/event0"
BANANA_PAD_DEV=$T/dev "$P" apply "$T/controls.conf" >/dev/null 2>&1; check $? 1 "no device of that name: fails (the menu says so)"
"$P" apply "$T/none.conf"; check $? 0 "no calibration: nothing to do"
printf 'lx = 0 0 -10 10\n' > "$T/nodev.conf"
"$P" apply "$T/nodev.conf" 2>/dev/null; check $? 1 "no device line: fails"

echo "a game's start applies it (game.d/40-pad), never on ROCKNIX, never on the other moments"
H=system/rootfs/usr/libexec/banana/game.d/40-pad
mkdir "$T/lx"; printf '#!/bin/sh\necho "$@" >> "%s/calls"\n' "$T" > "$T/lx/banana-pad"; chmod +x "$T/lx/banana-pad"
BANANA_LIBEXEC=$T/lx sh "$H" start gba /roms/gba/a.gba
BANANA_LIBEXEC=$T/lx sh "$H" end gba /roms/gba/a.gba
BANANA_LIBEXEC=$T/lx BANANA_ROCKNIX=1 sh "$H" start gba /roms/gba/a.gba
check "$(cat "$T/calls" 2>/dev/null | tr '\n' '|')" "apply|" "one apply, at the start"
BANANA_LIBEXEC=$T/none sh "$H" start gba x; check $? 0 "no banana-pad: the start goes on"

echo "the udev rule: each input device that comes gets the calibration, the haptics device the vibration's strength"
R=system/rootfs/etc/udev/rules.d/61-banana-pad.rules
check "$(grep -c '^ACTION=="add", SUBSYSTEM=="input", KERNEL=="event\[0-9\]\*", RUN+="/usr/libexec/banana/banana-pad apply"$' "$R")" 1 "banana-pad apply on every event device's add"
check "$(grep -c 'ATTRS{name}=="qcom-hv-haptics", RUN+="/usr/libexec/banana/vibration boot"$' "$R")" 1 "vibration boot on the haptics device's add"
check "$(grep -c 'install .*/usr/libexec/banana/banana-pad' system/pad/Makefile)" 1 "the tool is installed where the rule and the hook look"
[ -x system/rootfs/usr/libexec/banana/vibration ]; check $? 0 "vibration is in the image"

echo "banana-pad test: $passed passed, $failed failed"
[ $failed = 0 ]
