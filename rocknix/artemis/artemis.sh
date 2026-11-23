#!/bin/bash
# SPDX-License-Identifier: MIT
# BananaOS' Artemis on ROCKNIX (AYN Thor): the program in this folder's bin/, its own Qt and the libraries ROCKNIX
# lacks in lib/ (glibc, Mesa, FFmpeg, SDL2 are ROCKNIX's own). Installed as /storage/artemis/artemis.sh; the menu
# starts it through run-artemis, EmulationStation's Ports through Artemis.sh. Arguments are Artemis' own
# (none: the app; "stream <host> <app>", "list <host> [--csv]", "pair <host>", "quit <host>").
# Its settings and pairing keys: $HOME/.config/Artemis Desktop Project (HOME=/storage). The log: logs/artemis.log
# (the one before as artemis.1.log); "list" prints to stdout and doesn't touch the logs.
# The first start of this build on a handheld sets the Thor's defaults once (Artemis' own settings afterwards): V-sync
# on and frame pacing off ("balanced": measured on real streams, frame pacing added queue delay and twice the late
# frames), and the top screen's 1920x1080 at 30 Mbps where the settings still had upstream's 1280x720 at 10 Mbps.
# Defaults version 2 (the marker file holds it) turns off the frame pacing version 1 turned on, once.
A=$(cd "$(dirname "$0")" && pwd)
[ -f /etc/profile ] && . /etc/profile >/dev/null 2>&1
export LD_LIBRARY_PATH=$A/lib
export QT_QPA_PLATFORM=${QT_QPA_PLATFORM:-wayland}
export QT_WAYLAND_SHELL_INTEGRATION=xdg-shell
export QT_WAYLAND_DISABLE_WINDOWDECORATION=1
export SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-wayland}
export LANG=C.UTF-8 LC_ALL=C.UTF-8
export HOME=${ARTEMIS_HOME:-/storage}
# the handheld UI (modelled on Artemis' Android app: big tiles, the pad and touch, an on-screen keyboard), 2x for the
# Thor's 6" 1080p screen; ARTEMIS_UI=desktop for the desktop one
export ARTEMIS_UI=${ARTEMIS_UI:-android}

CONF="$HOME/.config/Artemis Desktop Project/Artemis.conf"
MARK="$HOME/.config/Artemis Desktop Project/.bananaos-thor-defaults"
set_key() {  # set_key <key> <value>: in [General] (Artemis' keys there are unique in the file)
    if grep -q "^$1=" "$CONF"; then
        sed -i "s|^$1=.*|$1=$2|" "$CONF"
    else
        sed -i "s|^\[General\]\$|[General]\n$1=$2|" "$CONF"
    fi
}
if [ "$1" != list ] && [ -e "$MARK" ] && [ "$(cat "$MARK" 2>/dev/null)" != 2 ] && [ -f "$CONF" ]; then
    # (version 1 of the defaults turned frame pacing on: off now, once)
    set_key framepacing false
    echo 2 > "$MARK"
fi
if [ "$1" != list ] && [ ! -e "$MARK" ]; then
    mkdir -p "${CONF%/*}"
    if [ ! -f "$CONF" ]; then
        # (full-screen UI: sway shows it on the top screen without a window frame)
        printf '[General]\nuidisplaymode=2\nframepacing=false\nvsync=true\nwidth=1920\nheight=1080\nfps=60\nbitrate=30000\n' > "$CONF"
    else
        grep -q '^\[General\]$' "$CONF" || sed -i '1i [General]' "$CONF"
        set_key framepacing false
        set_key vsync true
        if grep -qx 'width=1280' "$CONF" && grep -qx 'height=720' "$CONF" && grep -qx 'bitrate=10000' "$CONF"; then
            set_key width 1920
            set_key height 1080
            set_key bitrate 30000
        fi
    fi
    echo 2 > "$MARK"
fi

cd "$A" || exit 1
mkdir -p "$A/logs"
if [ "$1" = list ]; then
    exec "$A/bin/artemis" "$@" 2>>"$A/logs/list.log"
fi
command -v set_kill >/dev/null 2>&1 && set_kill set "-9 artemis"
[ -f "$A/logs/artemis.log" ] && mv -f "$A/logs/artemis.log" "$A/logs/artemis.1.log"
"$A/bin/artemis" "$@" > "$A/logs/artemis.log" 2>&1
rc=$?
command -v set_kill >/dev/null 2>&1 && set_kill stop
exit $rc
