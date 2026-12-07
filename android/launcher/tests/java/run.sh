#!/bin/sh
# Host tests of the launcher's plain-Java model parts (Lru, TaskRules: what Apps and Switcher decide without Android).
# A JDK 17+ is all it needs. sh android/launcher/tests/java/run.sh
# With ANDROID_JAR=<platforms/android-NN/android.jar> it also compiles Apps.java and Switcher.java against that SDK
# (compile only: they need a device to run).
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src/main/java/org/hypnos/launcher
# (a folder of its own for each run, removed at the end: parallel runs never collide)
out=$(mktemp -d "${TMPDIR:-/tmp}/hypnos-launcher-java-tests.XXXXXX")
trap 'rm -rf "$out"' EXIT
trap 'exit 130' INT TERM
javac --release 17 -Xlint:all -Werror -d "$out" "$src/Lru.java" "$src/TaskRules.java" "$src/PlayClock.java" "$here/SwitcherRulesTest.java"
java -cp "$out" org.hypnos.launcher.SwitcherRulesTest
# the window gestures' recogniser and the tray (docs/gaming-lineage/gestures.md)
javac --release 17 -Xlint:all -Werror -d "$out" "$src/EdgeGesture.java" "$src/Tray.java" "$src/ChordTap.java" "$here/GestureTest.java"
java -cp "$out" org.hypnos.launcher.GestureTest
if [ -n "$ANDROID_JAR" ]; then
	mkdir -p "$out/android"
	javac --release 17 -Xlint:all -Xlint:-options -Werror -cp "$ANDROID_JAR" -d "$out/android" \
		"$src/Apps.java" "$src/Switcher.java" "$src/Lru.java" "$src/TaskRules.java"
	echo "Apps.java, Switcher.java: compile against $ANDROID_JAR"
fi
