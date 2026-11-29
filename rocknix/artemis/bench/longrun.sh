#!/bin/bash
# SPDX-License-Identifier: MIT
# a long real stream (balanced pacing, the new default) with the Home button pressed twice in it (KEY_F24 through a
# uinput keyboard: the Thor button's code) and the bottom screen grabbed around it
R=~/Projects/thor-rocknix/artemis-bananaos/pc/run-real.sh
T=root@192.168.50.160
secs=${1:-720}
"$R" long $secs pacing=balanced panel_page=stats > /tmp/longrun.out 2>&1 &
rp=$!
sleep 120
ssh $T 'export XDG_RUNTIME_DIR=/var/run/0-runtime-dir WAYLAND_DISPLAY=wayland-1; D=/storage/artemis-bench/results
  grim -o DSI-1 $D/long-before-home.png
  python3 /storage/artemis-bench/key24.py 1 0.2; sleep 1.5; grim -o DSI-1 $D/long-home-open.png
  sleep 3; python3 /storage/artemis-bench/key24.py 1 0.2; sleep 1.5; grim -o DSI-1 $D/long-home-closed.png
  grep -a -E "Thor panel|home" /storage/artemis/logs/artemis.log | tail -5'
wait $rp
cat /tmp/longrun.out
ssh $T 'grep -a "Thor panel:" /storage/artemis-bench/results/long.log | sed "s/^[0-9:]* - SDL Info (0): //" | sort | uniq -c | sort -rn | head; grep -a "home" /storage/.config/banana-data/banana/logs/*.log 2>/dev/null | tail -3'
