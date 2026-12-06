#!/bin/sh
# BananaLauncher's two views on a PC (a JDK 17+, no Android, no device): TopView and BottomView are compiled, as they
# are, against the Java2D stand-ins in tests/preview/shim (never packaged) and driven by tests/preview's Preview:
#   - the allocation check: onDraw must allocate 0 bytes while its springs move, and ask for no frame once settled
#     (counted per frame under -Xint; a control run proves the count isn't blind),
#   - the contrast check: every text and surface pair the views draw is 4.5:1 or more, in two palettes,
#   - with PREVIEW_OUT=<dir>: preview PNGs there (launcher-design-*.png), at the panels' sizes and density 2.
#     FONT_REGULAR and FONT_MEDIUM name the font files (default: Roboto from Debian's fonts-roboto-unhinted, if it
#     is installed; the fonts are for these renders only and are not in the APK).
# The pictures are previews with made-up games and generated art, not device screenshots.
#   - with PREVIEW_MEDIA=<dir> as well: a second set (launcher-design-*-media.png) whose games come from that folder,
#     to see the launcher with a real collection's box art: <dir>/<System name>/<Game title>.png is a game's cover,
#     <Game title>.snap.png beside it a screenshot (used as a running task's picture). The folder is yours: keep it
#     outside the repository. No cover, list of titles or render made from one is committed, and none is in the APK.
#
#   sh android/launcher/tests/preview.sh
#   PREVIEW_OUT=/tmp/shots sh android/launcher/tests/preview.sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../src/main/java/org/bananaos/launcher
out=${TMPDIR:-/tmp}/banana-launcher-preview
rm -rf "$out"
mkdir -p "$out"
javac --release 17 -nowarn -d "$out" $(find "$here/preview" -name '*.java') \
	"$src/TopView.java" "$src/BottomView.java" "$src/Draw.java" "$src/Tokens.java" "$src/Spring.java" "$src/Tile.java"
java -Xint -Djava.awt.headless=true -cp "$out" org.bananaos.launcher.Preview alloc
java -Xint -Djava.awt.headless=true -cp "$out" org.bananaos.launcher.Preview control
java -Djava.awt.headless=true -cp "$out" org.bananaos.launcher.Preview contrast
if [ -n "${PREVIEW_OUT:-}" ]; then
	roboto=/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF
	[ -f "$roboto/Roboto-Regular.ttf" ] || roboto=
	java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
		-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
		-cp "$out" org.bananaos.launcher.Preview render "$PREVIEW_OUT"
	# and again with the games of a folder of your own, if PREVIEW_MEDIA names one (see the head of this file)
	if [ -n "${PREVIEW_MEDIA:-}" ]; then
		java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
			-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
			-cp "$out" org.bananaos.launcher.Preview render "$PREVIEW_OUT" "$PREVIEW_MEDIA"
	fi
fi
