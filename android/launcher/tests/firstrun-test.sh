#!/bin/sh
# The first run (docs/gaming-lineage/firstrun.md) on a PC (a JDK 17+, no Android, no device):
#   - FirstRun, the pages' state machine (tests/java/FirstRunTest): the order, Skip on every page, B back a page, what
#     A does on each row, the card's erase asked twice, the end reached once;
#   - FirstRunView, compiled as it is against the Java2D stand-ins (tests/preview/shim) and driven with the pad and by
#     touch (FirstRunPreview checks); onDraw allocates 0 bytes per frame and asks for no frame once settled (alloc,
#     under -Xint, with a control run that proves the count isn't blind); every text and surface pair 4.5:1 or more;
#   - with ANDROID_JAR=<platforms/android-NN/android.jar>: FirstRunActivity and what it uses compile against that SDK;
#   - with PREVIEW_OUT=<dir>: firstrun-r3-*.png there, at the top screen's size (FONT_REGULAR, FONT_MEDIUM name the
#     fonts; default Roboto from Debian's fonts-roboto-unhinted if installed);
#   - with PREVIEW_FILM=<dir>: the pages walked through at 60 fps as numbered PNGs;
#   - with PREVIEW_FILM_STATES=<dir>: the states the walk leaves out (Wi-Fi joining and failing, Skip and Back tapped,
#     every card state with the erase asked, taken back and confirmed, the guide) at 60 fps; PREVIEW_FILM_PALETTE=blue.
# The pictures are host renders with made-up networks and a made-up card, not device screenshots.
#   sh android/launcher/tests/firstrun-test.sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../src/main/java/org/hypnos/launcher
out=$(mktemp -d "${TMPDIR:-/tmp}/hypnos-firstrun-test.XXXXXX")
trap 'rm -rf "$out"' EXIT
trap 'exit 130' INT TERM
mkdir -p "$out/model" "$out/view"
javac --release 17 -Xlint:all -Werror -d "$out/model" "$src/FirstRun.java" "$here/java/FirstRunTest.java"
java -cp "$out/model" org.hypnos.launcher.FirstRunTest
# (the stand-ins and FirstRunPreview only: nothing of tests/preview's own previews, so the two change apart)
javac --release 17 -nowarn -d "$out/view" $(find "$here/preview/shim" "$here/firstrun" -name '*.java') \
	"$src/FirstRun.java" "$src/FirstRunView.java" "$src/Draw.java" "$src/Tokens.java" "$src/Spring.java" "$src/Tile.java" \
	"$src/Shapes.java" "$src/Systems.java"
java -Djava.awt.headless=true -cp "$out/view" org.hypnos.launcher.FirstRunPreview checks
java -Xint -Djava.awt.headless=true -cp "$out/view" org.hypnos.launcher.FirstRunPreview alloc
java -Xint -Djava.awt.headless=true -cp "$out/view" org.hypnos.launcher.FirstRunPreview control
java -Djava.awt.headless=true -cp "$out/view" org.hypnos.launcher.FirstRunPreview contrast
if [ -n "${ANDROID_JAR:-}" ]; then
	mkdir -p "$out/app" "$out/gen/org/hypnos/launcher"
	printf 'package org.hypnos.launcher;\npublic final class R { public static final class drawable { public static final int icon = 0; } public static final class style { public static final int Hypnos = 0; } }\n' \
		> "$out/gen/org/hypnos/launcher/R.java"
	javac --release 17 -nowarn -cp "$ANDROID_JAR" -d "$out/app" $(find "$here/../src/main/java" "$out/gen" -name '*.java')
	echo "FirstRunActivity and the app: compile against $ANDROID_JAR"
fi
roboto=/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF
[ -f "$roboto/Roboto-Regular.ttf" ] || roboto=
fonts="-Dfont.regular=${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}} -Dfont.medium=${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}"
if [ -n "${PREVIEW_OUT:-}" ]; then
	java -Djava.awt.headless=true $fonts -cp "$out/view" org.hypnos.launcher.FirstRunPreview render "$PREVIEW_OUT"
fi
if [ -n "${PREVIEW_FILM:-}" ]; then
	java -Djava.awt.headless=true $fonts -cp "$out/view" org.hypnos.launcher.FirstRunPreview film "$PREVIEW_FILM"
fi
if [ -n "${PREVIEW_FILM_STATES:-}" ]; then
	java -Djava.awt.headless=true $fonts -Dfilm.palette="${PREVIEW_FILM_PALETTE:-}" -cp "$out/view" org.hypnos.launcher.FirstRunPreview film-states "$PREVIEW_FILM_STATES"
fi
