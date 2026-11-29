#!/bin/bash
# SPDX-License-Identifier: MIT
# real 120 fps streams, one config per launch: the Desktop session is quit after each run (only when Vibepollo's
# virtual display is the only one: no other client), so the next launch negotiates its own mode; stops at the first
# display error; ends with no session (the PC's own display back)
R=~/Projects/thor-rocknix/artemis-bananaos/pc/run-real.sh
T=root@192.168.50.160
endsession() {
    n=$(kscreen-doctor -o 2>/dev/null | sed 's/\x1b\[[0-9;]*m//g' | grep -c "^Output: [0-9]* Virtual")
    if [ "$n" -gt 1 ]; then echo "!!! $n virtual displays: another client? not quitting"; exit 1; fi
    ssh $T 'pidof artemis >/dev/null && exit 1; cd /storage/artemis && QT_QPA_PLATFORM=offscreen timeout 40 ./artemis.sh quit cachyos-x8664 >/dev/null 2>&1'
    i=0; while [ $i -lt 30 ]; do kscreen-doctor -o 2>/dev/null | sed 's/\x1b\[[0-9;]*m//g' | grep -q "^Output: [0-9]* Virtual" || break; sleep 1; i=$((i+1)); done
}
run() {
    "$R" "$@" 2>&1 | grep -v "^$"
    for p in $(pgrep -x ffplay); do echo "!!! ffplay $p left"; done
    endsession
    e=$(ssh $T 'dmesg | grep -cE "frame done timeout|tx failed"')
    [ "$e" != 0 ] && { echo "!!! display errors: $e - stopping"; exit 1; }
    sleep 10
}
endsession
run r120-hevc-lat    60 fps=120 pacing=latency   panel_page=stats
run r120-hevc-bal    60 fps=120 pacing=balanced  panel_page=stats
run r120-hevc-smooth 60 fps=120 pacing=smoothest panel_page=stats
run r120-h264-lat    60 fps=120 pacing=latency   codec=H.264 panel_page=stats
run r120-h264-bal    60 fps=120 pacing=balanced  codec=H.264 panel_page=stats
run r720-hevc-bal    60 fps=120 pacing=balanced  resolution=1280x720 panel_page=stats
run r720-hevc-lat    60 fps=120 pacing=latency   resolution=1280x720 panel_page=stats
run r720-h264-bal    60 fps=120 pacing=balanced  resolution=1280x720 codec=H.264 panel_page=stats
run r60-hevc-bal     60 fps=60  pacing=balanced  panel_page=stats
kscreen-doctor -o 2>/dev/null | sed 's/\x1b\[[0-9;]*m//g' | grep -E "^Output|enabled|disabled"
