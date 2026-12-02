#!/bin/sh
# Peak memory of the companion (headless, no game) under given JVM options: samples PSS / RSS from /proc every 0.5 s.
#   tools/memprobe.sh SECONDS "JVM OPTIONS"
# Prints: peak PSS, peak RSS (MB) and the Java heap used at the end (from the JVM's own report).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
secs=${1:-15}
opts=${2:-}
data=$(mktemp -d)
trap 'rm -rf "$data"' EXIT
DSF_DATA=$data DSF_FONTS=$here/fonts DSF_ASSETS=$here/upstream/companion/app/src/main/assets JAVA_OPTS="$opts" \
    "$here/host/build/install/dsf-companion/bin/dsf-companion" --headless --seconds "$secs" >"$data/out.log" 2>&1 &
pid=$!
peak_pss=0; peak_rss=0
while kill -0 "$pid" 2>/dev/null; do
    jp=$(pgrep -P "$pid" java 2>/dev/null || true)
    [ -z "$jp" ] && jp=$pid
    if [ -r "/proc/$jp/smaps_rollup" ]; then
        pss=$(awk '/^Pss:/ {print $2}' "/proc/$jp/smaps_rollup")
        rss=$(awk '/^Rss:/ {print $2}' "/proc/$jp/smaps_rollup")
        [ "${pss:-0}" -gt "$peak_pss" ] && peak_pss=$pss
        [ "${rss:-0}" -gt "$peak_rss" ] && peak_rss=$rss
    fi
    sleep 0.5
done
echo "opts: ${opts:-<launcher defaults>}"
echo "peak PSS $((peak_pss / 1024)) MB, peak RSS $((peak_rss / 1024)) MB"
grep -E '^frames' "$data/out.log" || tail -3 "$data/out.log"
