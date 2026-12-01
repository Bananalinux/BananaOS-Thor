#!/bin/bash
# Headless reproduction: Wine's Wayland driver under sway with a turned output.
#
#   run-test.sh <wine> <modes.exe>
#
# <wine> is the wine loader to test (a build tree's ./wine works). For each case a headless sway 1.9+ (no
# Xwayland, pixman renderer) is started with one output, modes.exe is run under winewayland.drv and its view is
# compared with sway's logical output size (1920x1080 in every case):
#   - GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN) and the current mode (EnumDisplaySettings) are 1920x1080,
#   - no listed mode is portrait (taller than wide),
#   - a game-style fullscreen window (ChangeDisplaySettings to the current mode + a monitor-sized popup) is laid
#     out by sway as 1920x1080 at 0,0, i.e. it covers the whole output.
# Exit status 0 = every case passes. Needs: sway, swaymsg, python3, a wine built with the Wayland driver.
set -u

if [ $# -ne 2 ]; then echo "usage: $0 <wine> <modes.exe>" >&2; exit 2; fi
WINE=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")   # not readlink -f: a build tree's ./wine is a symlink
EXE=$(readlink -f "$2")
# wineserver: $WINESERVER, else the build tree's server/wineserver, else the one next to an installed wine.
if [ -z "${WINESERVER:-}" ]; then
    for w in "$(dirname "$WINE")/server/wineserver" "$(dirname "$WINE")/wineserver" "${WINE}server"; do
        [ -x "$w" ] && WINESERVER=$w && break
    done
fi
if [ ! -x "${WINESERVER:-}" ]; then echo "no wineserver found next to $1; set WINESERVER" >&2; exit 2; fi
export WINESERVER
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
    "$WINESERVER" -k 2>/dev/null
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
    if ! kill -0 "$sway_pid" 2>/dev/null || ! [ -S "$RT/run/wayland-1" ]; then
        echo "sway did not start (needs sway >= 1.9 with the headless backend):" >&2
        cat "$RT/sway.log" >&2
        exit 2
    fi
    export XDG_RUNTIME_DIR="$RT/run" WAYLAND_DISPLAY=wayland-1
    SWAYSOCK=$(ls "$RT"/run/sway-ipc.*.sock); export SWAYSOCK
}

check() { # <what> <got> <want>
    if [ "$2" = "$3" ]; then echo "  ok   $1: $2"; else echo "  FAIL $1: got '$2', want '$3'"; fails=$((fails + 1)); fi
}

# One prefix made without any display, copied for every case.
(unset WAYLAND_DISPLAY DISPLAY
 "$WINE" wineboot -i > "$RT/wineboot.log" 2>&1
 "$WINE" reg add 'HKCU\Software\Wine\Drivers' /v Graphics /d wayland /f > /dev/null 2>&1
 "$WINESERVER" -k 2>/dev/null)
mv "$WINEPREFIX" "$RT/pristine"

for c in $CASES; do
    tf=${c%%:*} mode=${c#*:}
    echo "== output $mode transform $tf (sway logical size 1920x1080)"
    start_sway "$tf" "$mode"
    check "sway logical output" "$(swaymsg -r -t get_outputs | python3 -c 'import json,sys; r=json.load(sys.stdin)[0]["rect"]; print("%dx%d" % (r["width"], r["height"]))')" 1920x1080
    # A fresh prefix per case: win32u keeps the last display settings in the registry.
    rm -rf "$WINEPREFIX"; cp -a "$RT/pristine" "$WINEPREFIX"

    out=$("$WINE" "$EXE" 2>/dev/null | tr -d '\r')
    printf '%s\n' "$out" | sed 's/^/  | /' | head -3
    check "GetSystemMetrics" "$(printf '%s\n' "$out" | sed -n 's/^screen //p')" 1920x1080
    check "current mode" "$(printf '%s\n' "$out" | sed -n 's/^current \([0-9x]*\).*/\1/p')" 1920x1080
    check "portrait modes listed" "$(printf '%s\n' "$out" | awk -F'[ x]' '/^mode / && $3 > $2' | wc -l)" 0

    "$WINE" "$EXE" fullscreen 5000 > "$RT/fs.out" 2>/dev/null &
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
    tr -d '\r' < "$RT/fs.out" | grep -v '^mode ' | sed 's/^/  | /'
    check "fullscreen window in sway" "$rect" "1920x1080+0+0"
    "$WINESERVER" -k 2>/dev/null
    stop_sway
done

# The output turned while Wine runs: sway resends wl_output geometry (transform) + mode + done to the running
# process, whose driver must swap the modes it already holds, in both directions. Checked in that process's
# +waylanddrv trace (the driver's own view). A new process gets the new state from scratch and doesn't test this;
# what win32u then reports also depends on the display settings it keeps (a previously set mode stays when it is
# still valid), which is not the driver's business.
if [ -z "${SKIP_LIVE:-}" ]; then
    echo "== output 1080x1920, transform changed live: 90 -> normal -> 90 (driver trace of a running process)"
    start_sway 90 1080x1920
    rm -rf "$WINEPREFIX"; cp -a "$RT/pristine" "$WINEPREFIX"
    WINEDEBUG=+waylanddrv "$WINE" "$EXE" wait 30000 > /dev/null 2> "$RT/live.err" &
    keep_pid=$!
    # The process must hold the first state before the turn, or it would read the new one from scratch and the
    # swap of already known modes would go untested. Then wait for the done each turn brings.
    dones() { grep -ac 'wayland_output_done name=' "$RT/live.err"; }
    for _ in $(seq 100); do [ "$(dones)" -gt 0 ] && break; sleep 0.2; done
    check "running process saw the first output state" "$([ "$(dones)" -gt 0 ] && echo yes)" yes
    for step in normal:1080x1920 90:1920x1080; do
        n=$(dones)
        swaymsg output HEADLESS-1 transform "${step%%:*}" > /dev/null
        for _ in $(seq 50); do [ "$(dones)" -gt "$n" ] && break; sleep 0.1; done
        sleep 0.5   # the mode lines follow the name line
        # The driver's modes after its last done (sway offers one mode), '*' = current. Wine's desktop process
        # inherits stderr, so the trace lines are kept apart by their thread id prefix.
        got=$(awk '{ t = substr($1, 1, index($1, ":") - 1) }
            /wayland_output_done name=/ { m[t] = ""; last = t }
            /wayland_output_done mode / { m[t] = m[t] $3 ($NF == "*" ? "*" : "") " " }
            END { print m[last] }' "$RT/live.err")
        check "after transform ${step%%:*}: driver's modes" "$got" "${step#*:}* "
    done
    kill $keep_pid 2>/dev/null; wait $keep_pid 2>/dev/null
    "$WINESERVER" -k 2>/dev/null
    stop_sway
fi

if [ $fails = 0 ]; then echo "PASS"; else echo "FAIL ($fails checks)"; fi
[ $fails = 0 ]
