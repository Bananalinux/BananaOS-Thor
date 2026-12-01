#!/bin/sh
# Banana Theme Studio: all its tests.
#   sh tools/theme-studio/tests/run.sh
# expr.test.js needs g++ (it builds tests/parity.cpp against ui/src/expr.cpp); serve.test.py and engine.test.js need
# ui/banana-ui (they build it if they can) and ImageMagick for the fixture; browser.test.py needs Firefox; schema.test.py
# needs the jsonschema package. Each skips what it can't run. Every test runs even when one before it fails (the
# failures are listed at the end, and the exit status is 1); BANANA_UI=<path>: engine.test.js compares with
# a banana-ui built elsewhere (a scratch copy of ui/) instead of ui/banana-ui.
D=$(dirname "$0")
FAILED=""
t() { name=$1; shift; "$@" || FAILED="$FAILED $name"; }
echo "== templates.js and guide.js are up to date =="
# the example themes and the guides are inlined for the offline editor, so a changed one has to regenerate them
T=$(mktemp); G=$(mktemp)
cp "$D/../templates.js" "$T"; cp "$D/../guide.js" "$G"
python3 "$D/../make-templates.py" >/dev/null
if ! cmp -s "$T" "$D/../templates.js" || ! cmp -s "$G" "$D/../guide.js"; then
    cp "$T" "$D/../templates.js"; cp "$G" "$D/../guide.js"
    echo "  FAIL templates.js or guide.js was stale: run python3 tools/theme-studio/make-templates.py"
    FAILED="$FAILED templates"
else
    echo "  ok"
fi
rm -f "$T" "$G"
echo
echo "== expressions (port vs the real engine) =="
t expr node "$D/expr.test.js"
echo
echo "== Optimize for the handheld (optimize.js) =="
t optimize node "$D/optimize.test.js"
echo
echo "== the browser's engine (wasm) vs banana-ui =="
t engine node "$D/engine.test.js"
echo
echo "== preview server (end to end) =="
t serve python3 "$D/serve.test.py"
echo
echo "== the page from file://, in Firefox =="
t browser python3 "$D/browser.test.py"
echo
echo "== the page from serve.py, in Chromium =="
t ui sh "$D/ui.test.sh"
echo
echo "== example themes vs docs/theme.schema.json =="
t schema python3 "$D/schema.test.py"
echo
if [ -n "$FAILED" ]; then echo "theme-studio tests FAILED:$FAILED"; exit 1; fi
echo "all theme-studio tests passed"