#!/bin/sh
# usr/libexec/banana/osd-watch (ROCKNIX: no bananad, so the menu's volume and brightness card comes from this) against
# a made-up /sys with the AYN Thor's two backlights, a stand-in for pactl's subscribe and for the volume script, and a
# stand-in menu that logs what /run/banana/osd says each time it gets SIGUSR2: a panel's new level as a card (the top's
# or the bottom's), a sink's new volume as one, nothing at the start, for an unchanged level, a source's change, or a
# panel switched off or back on (a game's screen); the watcher gone with the menu, its pactl with it.
HERE=$(cd "$(dirname "$0")/.." && pwd)
W=$HERE/../system/rootfs/usr/libexec/banana/osd-watch
T=$(mktemp -d)
M=; P=
trap '[ -n "$M" ] && kill $M 2>/dev/null; [ -n "$P" ] && kill $P 2>/dev/null; [ -f "$T/pactl.pid" ] && kill $(cat "$T/pactl.pid") 2>/dev/null; rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL osd: $*"; fail=1; }
B=$T/sys/class/backlight
mkdir -p "$B/top0" "$B/bot0" "$T/run" "$T/bin"
echo 1000 > "$B/top0/max_brightness"; echo 500 > "$B/top0/brightness"
echo 255 > "$B/bot0/max_brightness"; echo 128 > "$B/bot0/brightness"
echo 50 > "$T/vol"
printf '#!/bin/sh\n[ "$1" = get ] && cat "%s/vol"\n' "$T" > "$T/bin/volume"
# (pactl subscribe: the lines of each file dropped as ev, as they come)
printf '#!/bin/sh\n[ "$1" = subscribe ] || exit 1\necho $$ > "%s/pactl.pid"\nwhile :; do [ -f "%s/ev" ] && { cat "%s/ev"; rm -f "%s/ev"; }; sleep 0.05; done\n' "$T" "$T" "$T" "$T" > "$T/bin/pactl"
chmod +x "$T/bin/volume" "$T/bin/pactl"
: > "$T/sig"
sh -c 'trap "cat \"$1/run/osd\" >> \"$1/sig\"" USR2; while :; do sleep 0.05; done' menu "$T" &
M=$!
env BANANA_SYS="$T/sys" BANANA_RUN="$T/run" BANANA_BACKLIGHT_TOP=top0 BANANA_BACKLIGHT_BOTTOM=bot0 BANANA_PACTL="$T/bin/pactl" \
    BANANA_VOLUME="$T/bin/volume" BANANA_OSD_INTERVAL=0.1 sh "$W" "$M" &
P=$!
ev() { echo "$1" > "$T/ev"; sleep 0.5; }
sleep 0.6
[ -s "$T/sig" ] && bad "a card at the start: $(cat "$T/sig")"
echo 700 > "$B/top0/brightness"; sleep 0.5
[ "$(tail -n 1 "$T/sig")" = "brightness 70" ] || bad "the top's brightness: $(tail -n 1 "$T/sig")"
echo 64 > "$B/bot0/brightness"; sleep 0.5
[ "$(tail -n 1 "$T/sig")" = "brightness 25" ] || bad "the bottom's brightness: $(tail -n 1 "$T/sig")"
echo 40 > "$T/vol"; ev "Event 'change' on sink #56"
[ "$(tail -n 1 "$T/sig")" = "volume 40" ] || bad "the volume: $(tail -n 1 "$T/sig")"
n=$(wc -l < "$T/sig")
ev "Event 'change' on sink #56"
ev "Event 'change' on source #57"
echo 30 > "$T/vol"; ev "Event 'change' on source #57"
[ "$(wc -l < "$T/sig")" = "$n" ] || bad "a card for no new volume or a source's change: $(tail -n 1 "$T/sig")"
echo 0 > "$B/bot0/brightness"; sleep 0.5; echo 64 > "$B/bot0/brightness"; sleep 0.5
[ "$(wc -l < "$T/sig")" = "$n" ] || bad "a card for a panel switched off or on: $(tail -n 1 "$T/sig")"
[ "$(cat "$T/run/osd")" = "brightness 25" ] || [ "$(cat "$T/run/osd")" = "volume 40" ] || bad "osd file: $(cat "$T/run/osd")"
# the menu gone: the watcher and its pactl go too
kill $M; M=
i=0; while [ $i -lt 20 ] && kill -0 $P 2>/dev/null; do sleep 0.1; i=$((i + 1)); done
kill -0 $P 2>/dev/null && bad "the watcher outlived the menu"
sleep 0.2
kill -0 "$(cat "$T/pactl.pid")" 2>/dev/null && bad "pactl subscribe outlived the watcher"
ls "$T/run" | grep -q fifo && bad "the watcher's fifo was left: $(ls "$T/run")"
# no menu named: nothing to do
sh "$W" 2>/dev/null && bad "osd-watch ran with no menu pid"
[ $fail = 0 ] && echo "osd: all passed"
exit $fail
