#!/bin/sh
# BananaLauncher's tests on a PC (a JDK 17+, no Android): the launch table and the library (ModelTest), then the
# switcher's and the drawer's rules (java/run.sh). With ANDROID_JAR=<platforms/android-NN/android.jar> the whole app
# is also compiled against that SDK.  sh android/launcher/tests/run.sh
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../src/main/java/org/bananaos/launcher
out=${TMPDIR:-/tmp}/banana-launcher-tests
rm -rf "$out"
mkdir -p "$out"
javac --release 17 -Xlint:all -Werror -d "$out" "$src/LaunchTable.java" "$src/Library.java" "$here/java/ModelTest.java"
java -cp "$out" org.bananaos.launcher.ModelTest "$here" "$here/../../.."
sh "$here/java/run.sh"
if [ -n "$ANDROID_JAR" ]; then
	mkdir -p "$out/app"
	# (R.java as aapt2 would make it: the two resources the code names)
	mkdir -p "$out/gen/org/bananaos/launcher"
	printf 'package org.bananaos.launcher;\npublic final class R { public static final class drawable { public static final int icon = 0; } public static final class style { public static final int Banana = 0; } }\n' \
		> "$out/gen/org/bananaos/launcher/R.java"
	javac --release 17 -nowarn -cp "$ANDROID_JAR" -d "$out/app" $(find "$here/../src/main/java" "$out/gen" -name '*.java')
	echo "the whole app: compiles against $ANDROID_JAR"
fi
