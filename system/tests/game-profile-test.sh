#!/bin/sh
# usr/libexec/banana/game-profile and game.d/31-profile against a stand-in handheld: a game's fan and lights kept,
# merged and dropped key by key, nonsense refused; applied at its start, the owner's own settings put back at its end
# (only what the profile changed), nothing done for a game without one; refresh and brightness stored for stream A.
#   sh system/tests/game-profile-test.sh
cd "$(dirname "$0")/../.." || exit 1
L=$PWD/system/rootfs/usr/libexec/banana
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL game-profile: $*"; fail=1; }
mkdir -p "$T/lx" "$T/data"
printf '#!/bin/sh\necho "handheld $*" >> "%s/calls"\n' "$T" > "$T/lx/handheld"; chmod +x "$T/lx/handheld"
printf '#!/bin/sh\necho "backlight $*" >> "%s/calls"\n' "$T" > "$T/lx/backlight"; chmod +x "$T/lx/backlight"
cp "$L/game-profile" "$T/lx/"
export BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/lx"
gp() { sh "$L/game-profile" "$@"; }
R="/roms/psx/Peel Quest.chd"
printf 'fan = quiet\nleds = blue\n' > "$T/data/settings.conf"
gp set "$R" fan=aggressive leds=red refresh=60
gp set "$R" leds=green brightness=40
[ "$(gp get "$R" | tr '\n' ' ')" = "fan=aggressive refresh=60 leds=green brightness=40 " ] || bad "get: $(gp get "$R" | tr '\n' ' ')"
gp set "$R" fan=loud 2>/dev/null && bad "fan=loud taken"
gp set "$R" refresh=; gp get "$R" | grep -q refresh && bad "refresh= didn't drop the key"
gp set /roms/gba/Zelda.gba fan=quiet
[ "$(wc -l < "$T/data/game-profiles.conf")" = 2 ] || bad "two games' lines: $(cat "$T/data/game-profiles.conf")"
# the hook: applied at the start, the owner's back at the end
: > "$T/calls"
sh "$L/game.d/31-profile" start psx "$R"; sleep 0.3
[ "$(tr '\n' '|' < "$T/calls")" = "backlight push profile 400 400|handheld fan aggressive|handheld leds green|" ] || bad "start: $(tr '\n' '|' < "$T/calls")"
: > "$T/calls"; sh "$L/game.d/31-profile" held psx "$R"; sh "$L/game.d/31-profile" resumed psx "$R"; sleep 0.2
[ -s "$T/calls" ] && bad "held/resumed did something: $(cat "$T/calls")"
sh "$L/game.d/31-profile" end psx "$R"; sleep 0.3
[ "$(tr '\n' '|' < "$T/calls")" = "handheld fan quiet|handheld leds blue|backlight pop profile|" ] || bad "end: $(tr '\n' '|' < "$T/calls")"
# a profile with the fan only: the lights left alone, at both ends
: > "$T/calls"; sh "$L/game.d/31-profile" start gba /roms/gba/Zelda.gba; sleep 0.3; sh "$L/game.d/31-profile" end gba /roms/gba/Zelda.gba; sleep 0.3
[ "$(tr '\n' '|' < "$T/calls")" = "handheld fan quiet|handheld fan quiet|" ] || bad "fan only: $(tr '\n' '|' < "$T/calls")"
# no profile: nothing at either end
: > "$T/calls"; sh "$L/game.d/31-profile" start nds /roms/nds/a.nds; sleep 0.3; sh "$L/game.d/31-profile" end nds /roms/nds/a.nds; sleep 0.3
[ -s "$T/calls" ] && bad "a game without a profile: $(cat "$T/calls")"
gp clear "$R"; [ -z "$(gp get "$R")" ] || bad "clear"
# a sleep in the game (sleep.d/30-handheld's post runs handheld boot): the profile in force and the battery saver's
# lights off come back over Settings' own, not Settings' fan and lights for the rest of the game (the real handheld,
# BananaOS's own image, on the Thor's stand-in /sys)
Y=$T/y; sh system/tests/thor-sys.sh "$Y/sys"; mkdir -p "$Y/data" "$Y/run"
for z in "$Y"/sys/class/thermal/thermal_zone*; do echo 60000 > "$z/temp"; done
printf 'fan = quiet\nleds = blue\nleds_level = high\n' > "$Y/data/settings.conf"
hb() { env BANANA_SYS="$Y/sys" BANANA_DATA="$Y/data" BANANA_RUN="$Y/run" BANANA_TOOLS="$Y/none" BANANA_LIBEXEC="$L" BANANA_FAN_INTERVAL=0.2 ROCKNIX_SETTINGS= sh "$L/handheld" "$@"; }
R4=$Y/sys/devices/platform/multi-ledr4/leds/rgb:r4
echo "fan=aggressive leds=red" > "$Y/run/game-profile"
hb boot; sleep 0.6
[ "$(cat "$R4/multi_intensity")" = "0 0 255" ] || bad "after a wake: the profile's red lights not back ($(cat "$R4/multi_intensity"))"
[ "$(cat "$Y/sys/class/hwmon/hwmon0/pwm1")" = 77 ] || bad "after a wake: the profile's fan (aggressive at 60: 77) not back ($(cat "$Y/sys/class/hwmon/hwmon0/pwm1"))"
echo 20 > "$Y/run/saver"
hb boot; sleep 0.4
[ "$(cat "$R4/brightness")" = 0 ] || bad "after a wake: the saver's lights off undone ($(cat "$R4/brightness"))"
rm -f "$Y/run/saver" "$Y/run/game-profile"
hb boot; sleep 0.6
[ "$(cat "$R4/multi_intensity")" = "255 0 0" ] && [ "$(cat "$Y/sys/class/hwmon/hwmon0/pwm1")" = 0 ] || bad "no game: Settings' own (blue, quiet) ($(cat "$R4/multi_intensity"), $(cat "$Y/sys/class/hwmon/hwmon0/pwm1"))"
for f in fan leds-effect leds-battery; do [ -f "$Y/run/$f.pid" ] && kill "$(cat "$Y/run/$f.pid")" 2>/dev/null; done
[ $fail = 0 ] && echo "game-profile: all checks passed"
exit $fail
