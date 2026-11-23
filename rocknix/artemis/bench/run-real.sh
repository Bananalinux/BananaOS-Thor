#!/bin/bash
# SPDX-License-Identifier: MIT
# PC side of a real-stream test run: the Thor's run (thor-stream-test.sh) started over ssh, and while Vibepollo's virtual
# display exists, ffplay's synthetic testsrc2 (moving, no personal files) full screen on it; closed when the run ends,
# whatever happens (trap), and checked gone.
#   run-real.sh <tag> <seconds> [tile key=value ...]
set -u
D=$(cd "$(dirname "$0")" && pwd)
tag=$1 secs=$2; shift 2
THOR=root@192.168.50.160
ff=; sid=
cleanup() {
    [ -n "$ff" ] && kill "$ff" 2>/dev/null
    for p in $(pgrep -x ffplay); do tr '\0' ' ' < /proc/$p/cmdline | grep -q artemis-testsrc && kill "$p"; done
    [ -n "$sid" ] && qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript artemis-testsrc >/dev/null 2>&1
    sleep 0.5
    for p in $(pgrep -x ffplay); do tr '\0' ' ' < /proc/$p/cmdline | grep -q artemis-testsrc && echo "WARNING: ffplay $p still running on the PC" >&2; done
}
trap cleanup EXIT INT TERM
# (the pattern's frame rate: the run's fps key, 60 without one - the host only sends frames that changed)
rate=60; for kv in "$@"; do case $kv in fps=*) rate=${kv#fps=} ;; esac; done
ssh $THOR "flock /run/thor-panels.lock sh /storage/artemis-bench/thor-stream-test.sh '$tag' '$secs' $* 9>&-" > "/tmp/run-real-$tag.out" 2>&1 &
sp=$!
# the virtual display: up to 40 s
i=0; virt=
while [ $i -lt 80 ] && kill -0 $sp 2>/dev/null; do
    kscreen-doctor -o 2>/dev/null | sed 's/\x1b\[[0-9;]*m//g' | grep -q "^Output: [0-9]* Virtual" && { virt=1; break; }
    sleep 0.5; i=$((i+1))
done
if [ -n "$virt" ]; then
    qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript artemis-testsrc >/dev/null 2>&1
    sid=$(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$D/place-testsrc.js" artemis-testsrc 2>/dev/null)
    qdbus6 org.kde.KWin /Scripting/Script$sid org.kde.kwin.Script.run >/dev/null 2>&1
    ffplay -loglevel error -an -fs -window_title artemis-testsrc -f lavfi \
        -i "testsrc2=size=1920x1080:rate=$rate,noise=alls=10:allf=t+u" >/dev/null 2>&1 &
    ff=$!
else
    echo "(no virtual display appeared: no test pattern)" >&2
fi
wait $sp
cat "/tmp/run-real-$tag.out"
