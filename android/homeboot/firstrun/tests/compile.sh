#!/bin/sh
# HypnosFirstRun without the ROM's build: FirstRunProvider compiled with javac against the public SDK's android.jar,
# with compile-only stand-ins (tests/stubs, never packaged) for the framework's hidden classes and methods it calls
# (LocalePicker, DiskInfo, VolumeInfo, StorageManager's disks and volumes, WifiManager.connect). It checks the
# provider's own Java (types, names, every call it makes on the public SDK), not that the hidden members are still
# there in lineage-24.0: the stand-ins are written from the framework's sources and say which.
#
#   ANDROID_JAR=.../platforms/android-37/android.jar sh android/homeboot/firstrun/tests/compile.sh
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
: "${ANDROID_JAR:?set ANDROID_JAR to an SDK platform android.jar (API 37)}"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/stubs" "$out/classes"
find "$here/tests/stubs" -name '*.java' > "$out/stubs.list"
javac -nowarn --release 17 -d "$out/stubs" -cp "$ANDROID_JAR" @"$out/stubs.list"
find "$here/src" -name '*.java' > "$out/src.list"
javac -Xlint:all,-deprecation,-options -Werror --release 17 -d "$out/classes" -cp "$out/stubs:$ANDROID_JAR" @"$out/src.list"
echo "FirstRunProvider: compiles against $(basename "$(dirname "$ANDROID_JAR")")/android.jar and the stand-ins"
