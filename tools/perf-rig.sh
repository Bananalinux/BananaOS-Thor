#!/bin/sh
# The menu's resource use on a PC, as it runs on the AYN Thor's ROCKNIX: banana-ui built with SDL=1, both screens as
# windows of a headless sway (two outputs, 1920x1080 and 1240x1080), the test library (ui/tests/fixture.sh), Peel.
# The numbers in docs/THOR-QOL-PERF-2026-12.md come from it. Needs sway, grim (shots), strace (forks) and SDL2's,
# libdrm's and freetype's dev packages; the GL is Mesa's llvmpipe, so the GPU's share of CPU and memory is the PC's,
# not the Thor's: compare builds with each other, never with the device.
#   tools/perf-rig.sh build <dir> [<git rev>]   an SDL build of ui/ (the work tree, or that revision) in <dir>
#   tools/perf-rig.sh sway                      the headless sway (left running; RIG/sway.log)
#   tools/perf-rig.sh idle <banana-ui>          at rest 25-55 s after its start: CPU, wake-ups, RSS, frames drawn
#   tools/perf-rig.sh game <banana-ui>          a stand-in RetroArch game (the game panel): the menu 15-45 s into it
#   tools/perf-rig.sh mem <banana-ui>           two stand-in games; the menu's memory report 14 s into each
#   tools/perf-rig.sh stop                      the menu and sway stopped
# RIG (default /tmp/banana-rig) holds the library, the data and the logs.
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd)
RIG=${RIG:-/tmp/banana-rig}
export XDG_RUNTIME_DIR=$RIG/xdg
mkdir -p "$RIG" "$XDG_RUNTIME_DIR" /run/banana
chmod 700 "$XDG_RUNTIME_DIR"

fixture() {
    [ -d "$RIG/fx/data.clean" ] && return 0
    sh "$HERE/ui/tests/fixture.sh" "$RIG/fx" >/dev/null
    echo "setup 2" > "$RIG/fx/data/setup-done"
    cp -r "$RIG/fx/data" "$RIG/fx/data.clean"
    mkdir -p "$RIG/bin"
    printf '#!/bin/sh\necho "stand-in game $*" >&2\nexec sleep ${GAME_SECS:-90}\n' > "$RIG/bin/run-retroarch"
    chmod +x "$RIG/bin/run-retroarch"
    sed "s|/usr/libexec/banana/run-retroarch|$RIG/bin/run-retroarch|" "$HERE/system/rootfs/etc/banana/systems.conf" > "$RIG/systems.conf"
}
stopui() { pkill -f 'banana-ui --systems' 2>/dev/null || true; while pgrep -f 'banana-ui --systems' >/dev/null; do sleep 0.3; done; }
# startui <banana-ui> <log> [env...]: the menu as start_banana.sh starts it, on fresh data
startui() {
    b=$1; l=$2; shift 2
    stopui; fixture
    rm -rf "$RIG/fx/data"; cp -r "$RIG/fx/data.clean" "$RIG/fx/data"
    sock=$(ls "$XDG_RUNTIME_DIR"/sway-ipc.*.sock 2>/dev/null | head -n 1)
    [ -n "$sock" ] || { echo "perf-rig: no sway (tools/perf-rig.sh sway)" >&2; exit 1; }
    env "$@" WAYLAND_DISPLAY=wayland-1 SWAYSOCK="$sock" BANANA_DISPLAY=sdl SDL_VIDEODRIVER=wayland BANANA_TOP=HEADLESS-1 \
        BANANA_BOARD=thor BANANA_ROCKNIX=1 BANANA_THEMES="$HERE/system/rootfs/usr/share/banana/themes" BANANA_RUN="$RIG/run" \
        "$b" --systems "$RIG/systems.conf" --roms "$RIG/fx/roms" --data "$RIG/fx/data" --assets "$HERE/ui/assets/rnds" > "$l" 2>&1 &
    sleep 1
    PID=$(pgrep -f 'banana-ui --systems' | head -n 1)
}
# measure <secs>: CPU (% of a core), voluntary context switches a second (all threads), RSS
measure() {
    cs() { a=0; for t in /proc/$PID/task/*/status; do v=$(awk '/^voluntary_ctxt_switches/{print $2}' "$t" 2>/dev/null); a=$((a + ${v:-0})); done; echo $a; }
    cpu() { awk '{print $14 + $15}' /proc/$PID/stat; }
    c0=$(cs); u0=$(cpu); sleep "$1"; c1=$(cs); u1=$(cpu)
    echo "wake-ups $(( (c1 - c0) / $1 ))/s, CPU $(awk "BEGIN{printf \"%.1f\", ($u1 - $u0) / $1}") %, RSS $(awk '/VmRSS/{print int($2 / 1024)}' /proc/$PID/status) MB"
}
launch() { echo "$RIG/fx/roms/gba/Orchard Tactics.gba" > /run/banana/launch.new; mv /run/banana/launch.new /run/banana/launch; }

case $1 in
build)
    d=${2:?build <dir> [rev]}; mkdir -p "$d"
    if [ -n "$3" ]; then git -C "$HERE" archive "$3" ui | tar -x -C "$d" --strip-components=1; else (cd "$HERE/ui" && tar cf - --exclude=tests/out --exclude=./banana-ui .) | tar xf - -C "$d"; fi
    make -C "$d" SDL=1 ALSA=0 banana-ui >"$d/build.log" 2>&1 && echo "$d/banana-ui"
    ;;
sway)
    printf 'output HEADLESS-1 resolution 1920x1080 position 0 0\noutput HEADLESS-2 resolution 1240x1080 position 0 1080\ndefault_border none\n' > "$RIG/sway.cfg"
    WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=2 WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 \
        nohup sway -c "$RIG/sway.cfg" --unsupported-gpu > "$RIG/sway.log" 2>&1 &
    sleep 3; ls "$XDG_RUNTIME_DIR"/sway-ipc.*.sock
    ;;
idle)
    rm -f "$RIG/trace.txt"
    startui "$2" "$RIG/idle.log" BANANA_FRAME_STATS=1 BANANA_FRAME_TRACE="$RIG/trace.txt"
    sleep 24
    f0=$(wc -l < "$RIG/trace.txt"); r0=$(grep -c 'handed over again' "$RIG/idle.log" || true)
    m=$(measure 30)
    f1=$(wc -l < "$RIG/trace.txt"); r1=$(grep -c 'handed over again' "$RIG/idle.log" || true)
    echo "at rest: $m; frames drawn $((f1 - f0)), re-presents without drawing $((r1 - r0))"
    stopui
    ;;
game)
    startui "$2" "$RIG/game.log" BANANA_HOME_KEY=1 GAME_SECS=70
    sleep 19; launch; sleep 15
    echo "under a game's panel: $(measure 30)"
    stopui
    ;;
mem)
    startui "$2" "$RIG/mem.log" BANANA_HOME_KEY=1 GAME_SECS=20
    sleep 14
    for g in 1 2; do launch; sleep 14; touch /run/banana/mem-report; sleep 10; done
    grep 'mem: HWM' "$RIG/mem.log" | sed 's/banana-ui: mem: /in a game: /; s/; layout.*//'
    stopui
    ;;
stop) stopui; pkill -x sway 2>/dev/null || true ;;
*) sed -n '2,15p' "$0"; exit 2 ;;
esac
