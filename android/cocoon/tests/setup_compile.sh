#!/bin/sh
# CocoonSetup without the ROM's build: its sources compiled with javac against the public SDK's android.jar, with
# compile-only stand-ins (tests/stubs, never packaged) for the hidden members it calls (SystemProperties,
# AppOpsManager.setMode and setUidMode). It checks the setup's own Java and its public-SDK calls (the package
# manager's), not that the hidden members are still there in lineage-24.0, nor the ROM's build.
#
#   ANDROID_JAR=.../platforms/android-37/android.jar sh android/cocoon/tests/setup_compile.sh
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
: "${ANDROID_JAR:?set ANDROID_JAR to an SDK platform android.jar (API 37)}"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/stubs" "$out/classes"
find "$here/tests/stubs" -name '*.java' > "$out/stubs.list"
javac -nowarn --release 17 -d "$out/stubs" -cp "$ANDROID_JAR" @"$out/stubs.list"
find "$here/setup/src" -name '*.java' > "$out/src.list"
javac -Xlint:all,-options -Werror --release 17 -d "$out/classes" -cp "$out/stubs:$ANDROID_JAR" @"$out/src.list"
echo "CocoonSetup: compiles against $(basename "$(dirname "$ANDROID_JAR")")/android.jar and the stand-ins"
