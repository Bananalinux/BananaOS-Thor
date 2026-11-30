#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# runemu.sh's standalone "azaharplus-sa" (its default branch: /usr/bin/start_<core>.sh), the sideload's 3DS default:
# BananaOS' AzaharPlus (/storage/azaharplus, rocknix/azaharplus) with the menu's screen settings. Made from ROCKNIX's
# start_azahar.sh (GPL-2.0-or-later, (C) 2024-present ROCKNIX): its pad keys (gptokeyb), cores and Qt platform; NOT its
# scan-out scaling (no sway output scale, sharpening or resolution override: a setting changed mid-game must never
# reconfigure a panel) and NOT its screen_layout/resolution_scale mapping (azaharplus-config writes the menu's rows).
#   start_azaharplus.sh <rom> <platform>
# Its own folder, /storage/.config/azaharplus: Azahar's portable "user" folder (it starts there), its settings
# (user/config/qt-config.ini, the first time ROCKNIX Azahar's, so the pad and other choices carry over) and states;
# the 3DS's SD card, NAND and system files are ROCKNIX Azahar's (links), so saves are the same in both.
# The running emulator's pid in /run/banana/azaharplus.pid: the in-game menu rewrites the settings and sends SIGUSR1
# (AzaharPlus reads them again and applies them without stopping the game).
. /etc/profile
set_kill set "-9 azahar"
control-gen_init.sh
source /storage/.config/gptokeyb/control.ini
get_controls

A=/storage/azaharplus
D=/storage/.config/azaharplus
U=$D/user
R=/storage/.config/azahar
PID=/run/banana/azaharplus.pid
mkdir -p "$U/config" "$U/states" "$R/nand" "$R/sysdata" /storage/roms/3ds/azahar/sdmc
if [ ! -f "$U/config/qt-config.ini" ]; then
    for c in "$R/qt-config.ini" /usr/config/azahar/qt-config.ini; do [ -f "$c" ] && { cp "$c" "$U/config/qt-config.ini"; break; }; done
fi
# the shared 3DS data (a real folder there already, a user's own, is left alone)
for l in "sdmc:/storage/roms/3ds/azahar/sdmc" "nand:$R/nand" "sysdata:$R/sysdata"; do
    n=${l%%:*}; t=${l#*:}
    [ -e "$U/$n" ] && [ ! -L "$U/$n" ] || ln -sfn "$t" "$U/$n"
done
GPTK=$R/azahar.gptk; [ -f "$GPTK" ] || GPTK=/usr/config/azahar/azahar.gptk

GAME=$(echo "${1}" | sed "s#^/.*/##")
PLATFORM=$(echo "${2:-3ds}" | sed "s#^/.*/##")
/usr/libexec/banana/azaharplus-config "$U/config/qt-config.ini" "$PLATFORM" "$GAME" ||
    echo "start_azaharplus: the screen settings weren't written (the file's own are used)" >&2

unset EMUPERF
CORES=$(get_setting "cores" "${PLATFORM}" "${GAME}")
[ "${CORES}" = "little" ] && EMUPERF="${SLOW_CORES}"
[ "${CORES}" = "big" ] && EMUPERF="${FAST_CORES}"
# "prepare shaders before start" (es_features-extra.cfg): AzaharPlus waits at load until the game's cached shaders and
# pipelines are built (patch 0009)
[ "$(get_setting "prepare_shaders_before_start" "${PLATFORM}" "${GAME}")" = "on" ] && export BANANA_PREPARE_SHADERS=1
case ${HW_DEVICE} in
    SM8550|SM8250) [[ "${DEVICE_HAS_DUAL_SCREEN}" = "true" ]] && export QT_QPA_PLATFORM=xcb ;;
esac

# test hooks (files in /run: gone at the next boot): azaharplus-perf.on -> speed log /run/banana/azaharplus-perf.log
# (patch 0007: speed %, fps, ms split, a line a second, emptied at each start); azaharplus-test.env -> extra variables
# for A/B runs (driver switches, Qt platform...), sourced here
if [ -f /run/banana/azaharplus-perf.on ]; then
    : > /run/banana/azaharplus-perf.log
    export AZAHAR_PERF_LOG=/run/banana/azaharplus-perf.log
fi
[ -f /run/banana/azaharplus-test.env ] && . /run/banana/azaharplus-test.env

# SDL (the pads) turns SIGTERM into a quit event AzaharPlus never acts on: the menu's quit then left the game running
# (seen on the Thor 2026-11-30: SigCgt had SIGTERM; with this, the default action ends it at once)
export SDL_NO_SIGNAL_HANDLERS=1

# The main window on the top panel: ROCKNIX's sway config only places the second one ("Secondary" in its title, on
# DSI-1); the main one opens on the output that has the focus, and when that was the bottom panel the two windows
# ended up there, one hidden behind the other, and its swapchain held every frame ~1 s (Thor 2026-11-30: Pokemon X
# at 1-2 % speed). So for 15 s after the start a main window found elsewhere is moved there. (Not "focus output DSI-2"
# before the start: that moved the focus and the cursor to the top panel as the menu handed it over, and the top panel
# logged a frame-done timeout and a kickoff timeout at that moment, 2026-11-30.)
[ -n "$SWAYSOCK" ] || SWAYSOCK=$(ls /run/0-runtime-dir/sway-ipc.*.sock 2>/dev/null | head -n 1)
export SWAYSOCK
(
    i=0
    while [ $i -lt 30 ]; do
        sleep 0.5; i=$((i + 1))
        o=$(swaymsg -t get_tree -r 2>/dev/null | python3 -c 'import json, sys
def walk(n, out=None):
    out = n["name"] if n.get("type") == "output" else out
    t = n.get("name") or ""
    if (n.get("window_properties") or {}).get("class", "").lower().startswith("azahar") and "Secondary" not in t and t.startswith("Azahar"):
        print(out); raise SystemExit
    for c in n.get("nodes", []) + n.get("floating_nodes", []): walk(c, out)
walk(json.load(sys.stdin))' 2>/dev/null)
        [ -z "$o" ] && continue
        [ "$o" = DSI-2 ] && break
        swaymsg '[class="(?i)azahar" title="^Azahar((?!Secondary).)*$"] move window to output DSI-2' > /dev/null 2>&1
        echo "start_azaharplus: the main window was on $o: moved to DSI-2" >&2
        break
    done
) &

cd "$D" || exit 1
${GPTOKEYB} azahar -c "$GPTK" &
# (AZP_BIN: another build of the program, from azaharplus-test.env, for an A/B run)
LD_LIBRARY_PATH=$A/lib ${EMUPERF} "${AZP_BIN:-$A/bin/azahar}" "${1}" &
P=$!
echo "$P" > "$PID"
trap 'kill -TERM $P 2>/dev/null' TERM INT
wait $P; rc=$?
# (a signal ended the wait: the emulator is told and waited for)
while kill -0 $P 2>/dev/null; do wait $P; rc=$?; done
rm -f "$PID"
kill -9 $(pidof gptokeyb) 2>/dev/null
exit $rc
