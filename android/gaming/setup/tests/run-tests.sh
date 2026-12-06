#!/bin/sh
# BananaGameSetup on a PC: compiles the whole app against the public SDK's android.jar (with tests/SystemCalls.java
# standing in for the two system-API calls), then runs PlanTest (the decisions, and the shipped allowlist).
#   ANDROID_JAR=/path/to/android.jar sh android/gaming/setup/tests/run-tests.sh
# Without ANDROID_JAR only Plan.java and its test are compiled (they use no Android class).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$HERE/..
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
SRC=$APP/src/org/bananaos/gamesetup

if [ -n "${ANDROID_JAR:-}" ]; then
    mkdir -p "$WORK/app"
    javac -Xlint:all -Werror -Xlint:-options -Xlint:-classfile --release 17 -cp "$ANDROID_JAR" -d "$WORK/app" \
        $(ls "$SRC"/*.java | grep -v '/SystemCalls.java$') "$HERE/SystemCalls.java"
    echo "BananaGameSetup: compiled against $ANDROID_JAR"
fi
mkdir -p "$WORK/plan"
javac -Xlint:all -Werror --release 17 -d "$WORK/plan" "$SRC/Plan.java" "$HERE/PlanTest.java"
java -cp "$WORK/plan" org.bananaos.gamesetup.PlanTest "$APP/storage-allowlist.conf"
