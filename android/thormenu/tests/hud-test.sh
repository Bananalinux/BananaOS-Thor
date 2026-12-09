#!/bin/sh
# The in-game strip (docs/gaming-lineage/hud.md) on a PC (a JDK 17+, no Android, no device): HudModel and HudView,
# compiled as they are against the Java2D stand-ins in tests/hud/shim (never packaged), and tests/hud's HudTest:
#   - checks: what each mode shows, the frame rate hidden without a source or once stale, every field's text at its
#     edges, a change told from none, when the strip is on screen, the temperature from hwd's STATS, the clock;
#   - alloc: a tick (HudModel.format) and a frame (HudView.onDraw) allocate 0 bytes over an hour of ticks in each
#     mode; "Battery and time" is redrawn once a minute, not once a second (under -Xint, with a control run that
#     proves the count isn't blind);
#   - with ANDROID_JAR=<platforms/android-NN/android.jar>: Hud.java and the rest of ThorMenu compile against that SDK
#     and the stand-ins for hidden classes (tests/stubs), with every warning an error, as tests/build.sh does;
#   - with PREVIEW_OUT=<dir>: overlay-r3-*.png there (FONT_REGULAR, FONT_MEDIUM name the fonts; default Roboto from
#     Debian's fonts-roboto-unhinted if installed).
# The pictures are host renders over a made-up game frame, not device screenshots.
#   sh android/thormenu/tests/hud-test.sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../src/org/hypnos/thormenu
out=$(mktemp -d "${TMPDIR:-/tmp}/hypnos-hud-test.XXXXXX")
trap 'rm -rf "$out"' EXIT
trap 'exit 130' INT TERM
mkdir -p "$out/hud"
javac --release 17 -Xlint:all -Werror -d "$out/hud" $(find "$here/hud" -name '*.java') \
	"$src/HudModel.java" "$src/HudView.java" "$src/Theme17.java"
java -Djava.awt.headless=true -cp "$out/hud" org.hypnos.thormenu.HudTest checks
java -Xint -Djava.awt.headless=true -cp "$out/hud" org.hypnos.thormenu.HudTest alloc
java -Xint -Djava.awt.headless=true -cp "$out/hud" org.hypnos.thormenu.HudTest control
if [ -n "${ANDROID_JAR:-}" ]; then
	mkdir -p "$out/stubs" "$out/app"
	javac -nowarn --release 17 -d "$out/stubs" -cp "$ANDROID_JAR" $(find "$here/stubs" -name '*.java')
	javac -Xlint:all,-deprecation,-options -Werror --release 17 -d "$out/app" -cp "$out/stubs:$ANDROID_JAR" $(find "$here/../src" -name '*.java')
	echo "Hud.java and ThorMenu: compile against $ANDROID_JAR and the stand-ins"
fi
if [ -n "${PREVIEW_OUT:-}" ]; then
	roboto=/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF
	[ -f "$roboto/Roboto-Regular.ttf" ] || roboto=
	java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
		-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
		-cp "$out/hud" org.hypnos.thormenu.HudTest render "$PREVIEW_OUT"
fi
# the audit's film (HudFilm): the strip as Hud drives it at 60 fps over changing game pictures (HUD_BG: files
# separated by '|'), as numbered PNGs of the top screen's corner and an events.csv in $HUD_FILM
if [ -n "${HUD_FILM:-}" ]; then
	roboto=/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF
	[ -f "$roboto/Roboto-Regular.ttf" ] || roboto=
	java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
		-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
		-cp "$out/hud" org.hypnos.thormenu.HudFilm "$HUD_FILM"
fi
