#!/bin/sh
# tests/thor-run.sh <a|b|c|d> ...: one stream's Thor checks alone (run.sh runs them all), with banana-ui already built
HERE=$(cd "$(dirname "$0")/.." && pwd); OUT=$HERE/tests/out; fail=0
mkdir -p "$OUT"
[ -x "$HERE/banana-ui" ] || { echo "build banana-ui first (make -C ui host)"; exit 1; }
for x in "$@"; do . "$HERE/tests/thor-$x.sh"; done
[ $fail = 0 ] && echo "thor $*: all checks passed"
exit $fail
