#!/bin/sh
# usr/libexec/banana/battery against the AYN Thor's stand-in /sys (system/tests/thor-sys.sh): the page's numbers,
# the history (one sample a minute, two days kept), the time left from the last minutes' draw, a game's energy and its
# hours per charge, nothing counted on the charger, nothing at all without a battery; and game.d/30-battery calling it.
#   sh system/tests/battery-test.sh
cd "$(dirname "$0")/../.." || exit 1
L=$PWD/system/rootfs/usr/libexec/banana
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL battery: $*"; fail=1; }
sh system/tests/thor-sys.sh "$T/sys"
B=$T/sys/class/power_supply/qcom-battmgr-bat
export BANANA_SYS="$T/sys" BANANA_DATA="$T/data" BANANA_RUN="$T/run"
bt() { BANANA_NOW=$NOW sh "$L/battery" "$@"; }
NOW=1767225600

# info: the stand-in's 72 %, 7650000 of 8000000 uAh (95 %), 41 cycles, 31.2 degrees, 3.198 W out, the driver's 390 min
o=$(bt info)
for want in percent=72 state=Discharging health=95 cycles=41 temp_c=31.2 watts=-3.2 minutes=390; do
    echo "$o" | grep -qx "$want" || bad "info: no $want in: $(echo "$o" | tr '\n' ' ')"
done
# samples: one a minute at most
bt sample; NOW=$((NOW + 20)); bt sample
[ "$(wc -l < "$T/data/battery-history")" = 1 ] || bad "two samples within a minute"
# ten minutes at 6 W: the time left from that, not the driver's (5508 mAh x 3.9 V = 21481 mWh, / 6000 mW = 214 min)
echo 6000000 > "$B/power_now"
for i in 1 2 3 4 5 6 7 8 9 10; do NOW=$((NOW + 60)); bt sample; done
[ "$(tail -n 1 "$T/data/battery-history")" = "$NOW 72 -6000 Discharging" ] || bad "sample line: $(tail -n 1 "$T/data/battery-history")"
bt info | grep -qx minutes=214 || bad "minutes from the last draw: $(bt info | grep minutes)"
[ "$(bt history 1 | wc -l)" = 11 ] || bad "history 1: $(bt history 1 | wc -l) lines"
NOW=$((NOW + 7200)); [ "$(bt history 1 | wc -l)" = 0 ] || bad "history of the last hour two hours later"
# charging: minutes to full from the driver, the watts in
echo Charging > "$B/status"; echo 2400 > "$B/time_to_full_avg"
o=$(bt info); echo "$o" | grep -qx minutes_full=40 && echo "$o" | grep -qx watts=6.0 || bad "charging: $(echo "$o" | tr '\n' ' ')"
echo Discharging > "$B/status"
# two days kept
awk -v n=$NOW 'BEGIN { for (i = 3700; i > 0; i--) print n - i * 60, 50, -3000, "Discharging" }' > "$T/data/battery-history"
bt sample; [ "$(wc -l < "$T/data/battery-history")" = 2880 ] || bad "history not cut back: $(wc -l < "$T/data/battery-history")"

# a game: an hour that took 1000 mAh at 3.9 V (3900 mWh): 7650 mAh x 3.87 V / 3900 mW = 7.6 h a charge
echo 5000000 > "$B/charge_now"
bt game-start psx /roms/psx/Peel.chd
NOW=$((NOW + 3600)); echo 4000000 > "$B/charge_now"; bt game-end
[ -f "$T/run/battery-game" ] && bad "the game's start left behind"
[ "$(bt games)" = "$(printf '/roms/psx/Peel.chd\tpsx\t3600\t3900\t7.6')" ] || bad "games: $(bt games)"
# again: added to its line
bt game-start psx /roms/psx/Peel.chd; NOW=$((NOW + 1800)); echo 3500000 > "$B/charge_now"; bt game-end
bt games | grep -q "$(printf '^/roms/psx/Peel.chd\tpsx\t5400\t5850\t')" || bad "the second time not added: $(bt games)"
# on the charger at the start: not counted
echo 1 > "$T/sys/class/power_supply/qcom-battmgr-usb/online"
bt game-start gba /roms/gba/Zelda.gba; echo 0 > "$T/sys/class/power_supply/qcom-battmgr-usb/online"
NOW=$((NOW + 3600)); echo 3000000 > "$B/charge_now"; bt game-end
bt games | grep -q Zelda && bad "a game on the charger counted"
# under a minute: not counted
bt game-start gba /roms/gba/Kirby.gba; NOW=$((NOW + 30)); echo 2990000 > "$B/charge_now"; bt game-end
bt games | grep -q Kirby && bad "a 30 s game counted"
# the hook: start and end through battery, in the background
mkdir -p "$T/lx"; printf '#!/bin/sh\necho "$*" >> "%s/calls"\n' "$T" > "$T/lx/battery"; chmod +x "$T/lx/battery"
BANANA_LIBEXEC="$T/lx" sh "$L/game.d/30-battery" start nds /roms/nds/a.nds
BANANA_LIBEXEC="$T/lx" sh "$L/game.d/30-battery" held nds /roms/nds/a.nds
BANANA_LIBEXEC="$T/lx" sh "$L/game.d/30-battery" end nds /roms/nds/a.nds; sleep 0.3
[ "$(tr '\n' '|' < "$T/calls")" = "game-start nds /roms/nds/a.nds|game-end|" ] || bad "hook calls: $(tr '\n' '|' < "$T/calls")"
# the charge limit: nothing offered without the kernel's node; with it, the end and start written (start 5 under)
[ -z "$(bt limit-caps)" ] || bad "limit offered without charge_control_end_threshold"
bt limit 80; [ ! -e "$B/charge_control_end_threshold" ] || bad "a limit node made up"
echo 100 > "$B/charge_control_end_threshold"; echo 95 > "$B/charge_control_start_threshold"
[ "$(bt limit-caps)" = limit ] || bad "limit-caps with the node: $(bt limit-caps)"
bt limit 80; [ "$(cat "$B/charge_control_end_threshold") $(cat "$B/charge_control_start_threshold")" = "80 75" ] || bad "limit 80: $(cat "$B/charge_control_end_threshold") $(cat "$B/charge_control_start_threshold")"
bt limit 77 2>/dev/null && bad "limit 77 taken"
mkdir -p "$T/data"; echo "charge_limit = 90" > "$T/data/settings.conf"
# handheld boot (rcS, and after each sleep) puts settings.conf's limit in force
BANANA_LIBEXEC=$L BANANA_TOOLS="$T/none" ROCKNIX_SETTINGS= sh "$L/handheld" boot
for p in "$T"/run/*.pid; do [ -f "$p" ] && kill "$(cat "$p")" 2>/dev/null; done
[ "$(cat "$B/charge_control_end_threshold")" = 90 ] || bad "handheld boot: limit $(cat "$B/charge_control_end_threshold")"
bt limit 100; [ "$(cat "$B/charge_control_end_threshold") $(cat "$B/charge_control_start_threshold")" = "100 95" ] || bad "limit 100"
# the battery saver: on at its level on the battery (lights off, a notice), games on powersave meanwhile, off on the
# charger (the owner's lights back); nothing with the setting off
S=$T/saver; mkdir -p "$S"
for t in handheld notify backlight; do printf '#!/bin/sh\necho "%s $*" >> "%s/calls"\n[ "$1" = get ] && echo 600\nexit 0\n' "$t" "$S" > "$S/$t"; chmod +x "$S/$t"; done
sv() { BANANA_LIBEXEC="$S" BANANA_NOW=$NOW sh "$L/battery" "$@"; }
printf 'battery_saver = off\nleds = blue\n' > "$T/data/settings.conf"; echo 12 > "$B/capacity"; echo Discharging > "$B/status"
echo "600 400" > "$T/data/backlight"     # (the owner's own levels; the stand-in's "get" says 600, as a profile's push would)
sv saver-check; [ -f "$T/run/saver" ] && bad "saver on with the setting off"
printf 'battery_saver = 20\nleds = blue\n' > "$T/data/settings.conf"; echo 25 > "$B/capacity"
sv saver-check; [ -f "$T/run/saver" ] && bad "saver on at 25 % for a 20 % level"
echo 20 > "$B/capacity"; NOW=$((NOW + 120)); sv sample
[ -f "$T/run/saver" ] || bad "saver not on at 20 % (from sample)"
grep -qx "handheld leds off" "$S/calls" && grep -q "^notify --icon battery Battery saver on" "$S/calls" && grep -qx "backlight push saver 300 200" "$S/calls" || bad "saver on: $(tr '\n' '|' < "$S/calls")"
[ "$(cat "$T/run/refresh-ask" 2>/dev/null)" = 60 ] || bad "saver on: no 60 Hz asked"
mkdir -p "$T/g"; printf '#!/bin/sh\necho "perf $*" >> "%s/calls"\n' "$S" > "$T/g/perf"; chmod +x "$T/g/perf"
BANANA_PERF="$T/g/perf" sh "$L/game.d/32-saver" start psx /roms/a.chd; grep -qx "perf powersave" "$S/calls" || bad "a game's start in saver: no powersave"
: > "$S/calls"; sv saver-check; [ -s "$S/calls" ] && bad "saver-check again did something: $(cat "$S/calls")"
echo 1 > "$T/sys/class/power_supply/qcom-battmgr-usb/online"; echo Charging > "$B/status"
sv saver-check; [ ! -f "$T/run/saver" ] && grep -qx "handheld leds blue" "$S/calls" && grep -qx "backlight pop saver" "$S/calls" && [ ! -f "$T/run/refresh-ask" ] || bad "saver off on the charger: $(tr '\n' '|' < "$S/calls")"
: > "$S/calls"; BANANA_PERF="$T/g/perf" sh "$L/game.d/32-saver" start psx /roms/a.chd; [ -s "$S/calls" ] && bad "powersave with the saver off"
echo 0 > "$T/sys/class/power_supply/qcom-battmgr-usb/online"; echo Discharging > "$B/status"; echo 72 > "$B/capacity"
# ROCKNIX's route: the menu's start script puts the kept limit in force at each boot too
grep -q '^/usr/libexec/banana/battery limit' rocknix/packages/ui/banana-frontend/sources/start_banana.sh || bad "start_banana.sh doesn't apply the charge limit"
# the owner's level, not what a screen shows: one a game darkened (0 now) still gets half its own; none kept: left alone
# (read as bananad's read_pair: a 0 is the other screen's level, one number is both's, no file the levels shown now)
for kv in "800 0:400 400" "1000:500 500" "0 600:300 300" ":300 300"; do
    rm -f "$T/run/saver"; : > "$S/calls"; echo 20 > "$B/capacity"
    if [ -n "${kv%%:*}" ]; then echo "${kv%%:*}" > "$T/data/backlight"; else rm -f "$T/data/backlight"; fi
    sv saver-check; grep -qx "backlight push saver ${kv#*:}" "$S/calls" || bad "saver from the kept '${kv%%:*}': $(tr '\n' '|' < "$S/calls")"
done
# two checks at once (the menu's sample and bananad's): one push, one notice
rm -f "$T/run/saver"; : > "$S/calls"
printf '#!/bin/sh\necho "backlight $*" >> "%s/calls"\nsleep 0.5\nexit 0\n' "$S" > "$S/backlight"
sv saver-check & sv saver-check; wait
[ "$(grep -c '^backlight push' "$S/calls")" = 1 ] && [ "$(grep -c '^notify' "$S/calls")" = 1 ] || bad "two checks at once: $(tr '\n' '|' < "$S/calls")"
rm -f "$T/run/saver"; echo 72 > "$B/capacity"
# the lock isn't left held by a child that runs on (handheld leds' breathing or battery loop, in the background)
rm -f "$T/run/saver"; echo 20 > "$B/capacity"
printf '#!/bin/sh\necho "handheld $*" >> "%s/calls"\n( sleep 30 ) >/dev/null 2>&1 &\necho $! >> "%s/loops"\nexit 0\n' "$S" "$S" > "$S/handheld"
sv saver-check
if command -v flock >/dev/null 2>&1; then flock -n "$T/run/saver.lock" true || bad "the saver's lock stays held by a background child"; fi
for p in $(cat "$S/loops" 2>/dev/null); do kill "$p" 2>/dev/null; done; rm -f "$T/run/saver"; echo 72 > "$B/capacity"
# ROCKNIX's route: the saver's lights-off goes through ROCKNIX's ledcontrol and its own led.color setting, which its
# sleep hooks turn off before a sleep (quirks/platforms/SM8550/sleep.d/pre/001-led) and, as far as can be told from
# here (ROCKNIX's hooks aren't in this repo: unverified), put back from that setting after: so "off" it stays
# through ROCKNIX's sleep; the saver's end writes the owner's colour back the same way
RX=$T/rx; mkdir -p "$RX/tools" "$RX/run"
for t in ledcontrol analog_sticks_ledcontrol; do printf '#!/bin/sh\necho "%s $*" >> "%s/log"\n' "$t" "$RX" > "$RX/tools/$t"; chmod +x "$RX/tools/$t"; done
printf 'battery_saver = 20\nleds = blue\n' > "$T/data/settings.conf"; echo 18 > "$B/capacity"; echo Discharging > "$B/status"
rx() { env BANANA_TOOLS="$RX/tools" ROCKNIX_SETTINGS="$RX/system.cfg" BANANA_RUN="$RX/run" BANANA_LIBEXEC="$L" BANANA_NOW=$NOW sh "$L/battery" "$@"; }
rx saver-check
grep -qx "led.color=off" "$RX/system.cfg" 2>/dev/null && grep -q "ledcontrol off" "$RX/log" || bad "ROCKNIX: the saver's lights-off not in ROCKNIX's setting ($(cat "$RX/system.cfg" 2>/dev/null))"
echo 1 > "$T/sys/class/power_supply/qcom-battmgr-usb/online"; echo Charging > "$B/status"
rx saver-check
grep -qx "led.color=rgb" "$RX/system.cfg" 2>/dev/null || bad "ROCKNIX: the owner's colour not back in ROCKNIX's setting ($(cat "$RX/system.cfg" 2>/dev/null))"
echo 0 > "$T/sys/class/power_supply/qcom-battmgr-usb/online"; echo Discharging > "$B/status"; echo 72 > "$B/capacity"
# no battery (a handheld on mains, or a kernel without the driver): nothing printed, nothing written
rm -rf "$T/data"; mkdir -p "$T/none"
[ -z "$(BANANA_SYS="$T/none" bt info)" ] || bad "info without a battery"
BANANA_SYS="$T/none" bt sample; [ ! -e "$T/data/battery-history" ] || bad "a sample without a battery"
[ $fail = 0 ] && echo "battery: all checks passed"
exit $fail
