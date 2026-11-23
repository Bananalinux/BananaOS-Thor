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
[ $fail = 0 ] && echo "game-profile: all checks passed"
exit $fail
