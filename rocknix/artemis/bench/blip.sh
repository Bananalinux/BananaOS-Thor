#!/bin/bash
# SPDX-License-Identifier: MIT
# a real stream with the network to the PC cut for <cut> s at 25 s (a blackhole route on the Thor, put back by a
# detached shell on the Thor itself - the ssh from this PC is cut too)
R=~/Projects/thor-rocknix/artemis-bananaos/pc/run-real.sh
cut=$1 tag=blip$1
"$R" $tag 70 pacing=balanced panel_page=stats > /tmp/$tag.out 2>&1 &
rp=$!
sleep 32
ssh root@192.168.50.160 "setsid sh -c 'ip route add blackhole 192.168.50.113/32; sleep $cut; ip route del blackhole 192.168.50.113/32; echo cut-done > /tmp/blip.done' </dev/null >/dev/null 2>&1 &"
wait $rp
cat /tmp/$tag.out | grep -E "^==|Frames dropped|Rendering frame|pacing \(whole|samples"
ssh root@192.168.50.160 "cat /tmp/blip.done; ip route | grep -c blackhole; grep -a -E 'Connection terminated|terminated|Network|unstable|poor|Thor top|Thor panel: (off|dim)' /storage/artemis-bench/results/$tag.log | head -8 | cut -c1-160"
