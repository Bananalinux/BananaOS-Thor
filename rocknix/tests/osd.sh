#!/bin/sh
# usr/libexec/banana/osd-watch (ROCKNIX: no bananad, so the menu's volume and brightness card comes from this) against
# a made-up /sys with the AYN Thor's two backlights, a stand-in for pactl's subscribe and for the volume script, and a
# stand-in menu that logs what /run/banana/osd says each time it gets SIGUSR2: a panel's new level as a card (the top's
# or the bottom's), a sink's new volume as one, nothing at the start, for an unchanged level, a source's change, or a
# panel switched off or back on (a game's screen); the watcher gone with the menu, its pactl with it. With udevadm
# (a stand-in for its monitor's lines) a brightness wakes it as it is written, and at rest it starts no process for
# seconds (it polled 4 times a second before, 8-11 processes a second); without udevadm the levels are polled as before.
HERE=$(cd "$(dirname "$0")/.." && pwd)
W=$HERE/../system/rootfs/usr/libexec/banana/osd-watch
T=$(mktemp -d)
M=; P=
trap '[ -n "$M" ] && kill $M 2>/dev/null; [ -n "$P" ] && kill $P 2>/dev/null; for f in "$T"/*.pid; do [ -f "$f" ] && kill $(cat "$f") 2>/dev/null; done; rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL osd: $*"; fail=1; }
B=$T/sys/class/backlight
mkdir -p "$B/top0" "$B/bot0" "$T/run" "$T/bin"
echo 1000 > "$B/top0/max_brightness"; echo 500 > "$B/top0/brightness"
echo 255 > "$B/bot0/max_brightness"; echo 128 > "$B/bot0/brightness"
echo 50 > "$T/vol"
printf '#!/bin/sh\n[ "$1" = get ] && cat "%s/vol"\n' "$T" > "$T/bin/volume"
# (pactl subscribe, and udevadm monitor: the lines of each file dropped as ev / uev, as they come; their waits not
# through PATH, which has the counting sleep below)
printf '#!/bin/sh\n[ "$1" = subscribe ] || exit 1\necho $$ > "%s/pactl.pid"\nwhile :; do [ -f "%s/ev" ] && { cat "%s/ev"; rm -f "%s/ev"; }; command -p sleep 0.05; done\n' "$T" "$T" "$T" "$T" > "$T/bin/pactl"
printf '#!/bin/sh\n[ "$1" = monitor ] || exit 1\necho "$*" > "%s/udevadm.args"\necho $$ > "%s/udevadm.pid"\necho "monitor will print the received events for:"\nwhile :; do [ -f "%s/uev" ] && { cat "%s/uev"; rm -f "%s/uev"; }; command -p sleep 0.05; done\n' "$T" "$T" "$T" "$T" "$T" > "$T/bin/udevadm"
# (the watcher's own sleeps, counted: a sleep in PATH that logs a line and sleeps)
printf '#!/bin/sh\necho x >> "%s/sleeps"\nexec /bin/sleep "$@"\n' "$T" > "$T/bin/sleep"
chmod +x "$T/bin/volume" "$T/bin/pactl" "$T/bin/udevadm" "$T/bin/sleep"
: > "$T/sig"
sh -c 'trap "cat \"$1/run/osd\" >> \"$1/sig\"" USR2; while :; do command -p sleep 0.05; done' menu "$T" &
M=$!
# watch <udevadm or "">: the watcher started for the menu
watch() {
    env PATH="$T/bin:$PATH" BANANA_SYS="$T/sys" BANANA_RUN="$T/run" BANANA_BACKLIGHT_TOP=top0 BANANA_BACKLIGHT_BOTTOM=bot0 BANANA_PACTL="$T/bin/pactl" \
        BANANA_VOLUME="$T/bin/volume" BANANA_UDEVADM="${1:-$T/none}" BANANA_OSD_INTERVAL=0.1 sh "$W" "$M" &
    P=$!
}
ev() { echo "$1" > "$T/ev"; command -p sleep 0.5; }
# a level written, and the kernel's uevent for it
bl() { echo "$2" > "$B/$1/brightness"; echo "KERNEL[12.3] change   /devices/platform/soc/ae94000.dsi.0/backlight/$1 (backlight)" > "$T/uev"; command -p sleep 0.5; }
watch "$T/bin/udevadm"
command -p sleep 0.6
[ -s "$T/sig" ] && bad "a card at the start: $(cat "$T/sig")"
grep -q -- '--subsystem-match=backlight' "$T/udevadm.args" 2>/dev/null || bad "udevadm monitor not asked for the backlights: $(cat "$T/udevadm.args" 2>/dev/null)"
# (half a second: the uevent, not the look every 2 s)
bl top0 700
[ "$(tail -n 1 "$T/sig")" = "brightness 70" ] || bad "the top's brightness: $(tail -n 1 "$T/sig")"
bl bot0 64
[ "$(tail -n 1 "$T/sig")" = "brightness 25" ] || bad "the bottom's brightness: $(tail -n 1 "$T/sig")"
# (a level written with no uevent seen: the look every 2 s still finds it)
echo 600 > "$B/top0/brightness"; command -p sleep 2.5
[ "$(tail -n 1 "$T/sig")" = "brightness 60" ] || bad "a level with no uevent, not found by the look every 2 s: $(tail -n 1 "$T/sig")"
echo 40 > "$T/vol"; ev "Event 'change' on sink #56"
[ "$(tail -n 1 "$T/sig")" = "volume 40" ] || bad "the volume: $(tail -n 1 "$T/sig")"
n=$(wc -l < "$T/sig")
ev "Event 'change' on sink #56"
ev "Event 'change' on source #57"
echo 30 > "$T/vol"; ev "Event 'change' on source #57"
[ "$(wc -l < "$T/sig")" = "$n" ] || bad "a card for no new volume or a source's change: $(tail -n 1 "$T/sig")"
bl bot0 0; bl bot0 64
[ "$(wc -l < "$T/sig")" = "$n" ] || bad "a card for a panel switched off or on: $(tail -n 1 "$T/sig")"
[ "$(cat "$T/run/osd")" = "brightness 25" ] || [ "$(cat "$T/run/osd")" = "volume 40" ] || bad "osd file: $(cat "$T/run/osd")"
# at rest: no process a quarter of a second (4 s: two looks at most, each one sleep)
: > "$T/sleeps"; command -p sleep 4
s4=$(wc -l < "$T/sleeps")
[ "$s4" -le 3 ] || bad "at rest the watcher slept $s4 times in 4 s (polling)"
# udevadm gone (the device's events stopped): started again
kill "$(cat "$T/udevadm.pid")"; rm -f "$T/udevadm.pid"; command -p sleep 2.5
[ -f "$T/udevadm.pid" ] || bad "udevadm monitor not started again"
bl top0 800
[ "$(tail -n 1 "$T/sig")" = "brightness 80" ] || bad "the top's brightness after udevadm came back: $(tail -n 1 "$T/sig")"
# the menu gone: the watcher, its pactl and its udevadm go too
kill $M; M=
i=0; while [ $i -lt 40 ] && kill -0 $P 2>/dev/null; do command -p sleep 0.1; i=$((i + 1)); done
kill -0 $P 2>/dev/null && bad "the watcher outlived the menu"
command -p sleep 0.2
kill -0 "$(cat "$T/pactl.pid")" 2>/dev/null && bad "pactl subscribe outlived the watcher"
kill -0 "$(cat "$T/udevadm.pid")" 2>/dev/null && bad "udevadm monitor outlived the watcher"
ls "$T/run" | grep -q -e fifo -e '\.bl\.' && bad "the watcher's fifo was left: $(ls "$T/run")"
# no udevadm: the levels polled, as before
: > "$T/sig"
sh -c 'trap "cat \"$1/run/osd\" >> \"$1/sig\"" USR2; while :; do command -p sleep 0.05; done' menu "$T" &
M=$!
watch ""
command -p sleep 0.6
echo 300 > "$B/top0/brightness"; command -p sleep 0.5
[ "$(tail -n 1 "$T/sig")" = "brightness 30" ] || bad "no udevadm: the top's brightness: $(tail -n 1 "$T/sig")"
kill $M; M=
i=0; while [ $i -lt 20 ] && kill -0 $P 2>/dev/null; do command -p sleep 0.1; i=$((i + 1)); done
kill -0 $P 2>/dev/null && bad "no udevadm: the watcher outlived the menu"
# no menu named: nothing to do
sh "$W" 2>/dev/null && bad "osd-watch ran with no menu pid"
[ $fail = 0 ] && echo "osd: all passed"
exit $fail
