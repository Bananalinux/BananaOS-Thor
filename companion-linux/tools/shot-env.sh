#!/bin/sh
# Source with BASE set: exports every *SHOTS* / *_OUT / *_DIR variable upstream's Robolectric tests read, each to $BASE/<NAME>,
# so the reference run (upstream on Robolectric) and the shim run write their renders side by side for tools/parity.py.
#   BASE=/tmp/shots/ref . tools/shot-env.sh
: "${BASE:?set BASE}"
here=$(cd "$(dirname "$0")/.." 2>/dev/null && pwd)
for v in $(grep -rhoE 'getenv\("[A-Z0-9_]+"\)' "${UPSTREAM:-$here/upstream}/app/src/test/java" | sed 's/getenv("//; s/")//' | sort -u | grep -E 'SHOTS|_OUT$|_DIR$' | grep -vE '_(PREFIX|TAG|LOG)$'); do
    mkdir -p "$BASE/$v"
    export "$v=$BASE/$v"
done
