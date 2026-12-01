#!/bin/bash
# Headless reproduction: Wine's Wayland driver under sway with a turned output.
#
#   run-test.sh <wine> <modes.exe>
#
# <wine> is the wine loader to test (a build tree's ./wine works). For each case a headless sway 1.9+ (no
# Xwayland, pixman renderer) is started with one output, modes.exe is run under winewayland.drv and its view is
# compared with sway's logical output size (1920x1080 in every case):
#   - GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN) and the current mode (EnumDisplaySettings) are 1920x1080,
#   - no listed mode is the panel's own 1080x1920,
#   - a game-style fullscreen window (ChangeDisplaySettings to the current mode + a monitor-sized popup) is laid
#     out by sway as 1920x1080 at 0,0, i.e. it covers the whole output.
# Exit status 0 = every case passes. Needs: sway, swaymsg, python3, a wine built with the Wayland driver.
set -u

WINE=$(readlink -f "$1")
EXE=$(readlink -f "$2")
CASES=${CASES:-"normal:1920x1080 90:1080x1920 270:1080x1920 flipped-90:1080x1920 180:1920x1080"}

# Wayland/sway socket paths must fit in sun_path, so keep the runtime dir short.
RT=$(mktemp -d /tmp/wwt.XXXXXX)
export WINEPREFIX="$RT/prefix" WINEDEBUG=${WINEDEBUG:--all} WINEDLLOVERRIDES="mscoree,mshtml="
fails=0
sway_pid=

stop_sway() {
    [ -n "$sway_pid" ] && kill "$sway_pid" 2>/dev/null && wait "$sway_pid" 2>/dev/null
    sway_pid=
}
cleanup() {
    "$WINE"server -k 2>/dev/null || "$(dirname "$WINE")/server/wineserver" -k 2>/dev/null
    stop_sway
    rm -rf "$RT"
}
trap cleanup EXIT

start_sway() { # <transform> <mode>
    rm -rf "$RT/run"; mkdir -m 700 "$RT/run"
    printf 'xwayland disable\noutput HEADLESS-1 mode %s@60Hz transform %s\n' "$2" "$1" > "$RT/sway.conf"
    XDG_RUNTIME_DIR="$RT/run" WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 \
        sway -c "$RT/sway.conf" > "$RT/sway.log" 2>&1 &
    sway_pid=$!
    for _ in $(seq 50); do
        ls "$RT"/run/sway-ipc.*.sock >/dev/null 2>&1 && [ -S "$RT/run/wayland-1" ] && break
        sleep 0.1
    done
    export XDG_RUNTIME_DIR="$RT/run" WAYLAND_DISPLAY=wayland-1
    SWAYSOCK=$(ls "$RT"/run/sway-ipc.*.sock); export SWAYSOCK
}

check() { # <what> <got> <want>
    if [ "$2" = "$3" ]; then echo "  ok   $1: $2"; else echo "  FAIL $1: got '$2', want '$3'"; fails=$((fails + 1)); fi
}

first=1
for c in $CASES; do
    tf=${c%%:*} mode=${c#*:}
    echo "== output $mode transform $tf (sway logical size 1920x1080)"
    start_sway "$tf" "$mode"
    check "sway logical output" "$(swaymsg -r -t get_outputs | python3 -c 'import json,sys; r=json.load(sys.stdin)[0]["rect"]; print("%dx%d" % (r["width"], r["height"]))')" 1920x1080
    if [ $first = 1 ]; then
        "$WINE" wineboot -i > "$RT/wineboot.log" 2>&1
        "$WINE" reg add 'HKCU\Software\Wine\Drivers' /v Graphics /d wayland /f > /dev/null 2>&1
        first=0
    fi

    out=$("$WINE" "$EXE" 2>/dev/null | tr -d '\r')
    printf '%s\n' "$out" | sed 's/^/  | /' | head -4
    check "GetSystemMetrics" "$(printf '%s\n' "$out" | sed -n 's/^screen //p')" 1920x1080
    check "current mode" "$(printf '%s\n' "$out" | sed -n 's/^current \([0-9x]*\).*/\1/p')" 1920x1080
    check "portrait 1080x1920 listed" "$(printf '%s\n' "$out" | grep -c '^mode 1080x1920 ')" 0

    "$WINE" "$EXE" fullscreen 5000 2>/dev/null | tr -d '\r' > "$RT/fs.out" &
    fs_pid=$!
    rect=
    for _ in $(seq 60); do
        sleep 0.25
        grep -q '^window ' "$RT/fs.out" || continue
        rect=$(swaymsg -r -t get_tree | python3 -c '
import json, sys
def walk(n):
    if n.get("name") == "modes-fullscreen":
        r = n["rect"]; print("%dx%d+%d+%d" % (r["width"], r["height"], r["x"], r["y"])); return True
    return any(walk(c) for c in n.get("nodes", []) + n.get("floating_nodes", []))
walk(json.load(sys.stdin))')
        [ -n "$rect" ] && break
    done
    wait $fs_pid
    sed 's/^/  | /' "$RT/fs.out"
    check "fullscreen window in sway" "$rect" "1920x1080+0+0"
    "$WINE"server -k 2>/dev/null || "$(dirname "$WINE")/server/wineserver" -k 2>/dev/null
    stop_sway
done

if [ $fails = 0 ]; then echo "PASS"; else echo "FAIL ($fails checks)"; fi
[ $fails = 0 ]
