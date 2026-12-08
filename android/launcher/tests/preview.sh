#!/bin/sh
# HypnosLauncher's two views on a PC (a JDK 17+, no Android, no device): TopView and BottomView are compiled, as they
# are, against the Java2D stand-ins in tests/preview/shim (never packaged) and driven by tests/preview's Preview:
#   - the views driven with the pad (checks): the top screen's tab strip and its order, L1 and R1 and their wrap,
#     left and right and their ends, the focused tile's size against its neighbours', the hint bar's words in each
#     place, the game page (its pills, values, Hide, B back, the cover's flight), favourites and options, the
#     error chip and Set up, the empty panel's Rescan, Recently added; the bottom screen's tabs, large card and
#     close actions, L2 and R2 in the Apps grid, the search finding games first,
#   - the allocation check: onDraw must allocate 0 bytes while its springs move, and ask for no frame once settled
#     (counted per frame under -Xint; a control run proves the count isn't blind),
#   - the contrast check: every text and surface pair the views draw is 4.5:1 or more, in two palettes,
#   - the focus check: a reload (new tiles, the games played last reordered, a row added) keeps the top screen's
#     focus on the game or app it was on,
#   - with PREVIEW_OUT=<dir>: preview PNGs there (launcher-design-*.png; PREVIEW_PREFIX names them otherwise), at the panels' sizes and density 2.
#     FONT_REGULAR and FONT_MEDIUM name the font files (default: Roboto from Debian's fonts-roboto-unhinted, if it
#     is installed; the fonts are for these renders only and are not in the APK).
# The pictures are previews with made-up games and generated art, not device screenshots.
#   - with PREVIEW_MEDIA=<dir> as well: a second set (launcher-design-*-media.png) whose games come from that folder,
#     to see the launcher with a real collection's box art: <dir>/<System name>/<Game title>.png is a game's cover,
#     <Game title>.snap.png beside it a screenshot (used as a running task's picture). The folder is yours: keep it
#     outside the repository. No cover, list of titles or render made from one is committed, and none is in the APK.
#   - with PREVIEW_FILM=<dir>: the motion as a film, numbered PNGs at 60 fps (frame-NNNN.png) of both screens as the
#     Thor is held (the top screen above the bottom one at their real sizes, a thin dark hinge between), and
#     screens.txt (sizes, positions, fps, frame count, the entrance's first frame). A scripted ~22 s: the entrance from
#     black as after a boot, a rest, moves right and left along the row, R1 and L1 through the tabs, a game's
#     details, R2 and L2 paging a system's row, the bottom screen's grid, a search narrowing it and cleared, its
#     tabs, a Running card closed and back, then a game chosen (its press and the loading indicator). PREVIEW_MEDIA's games if it is set. No video is
#     made; keep the frames outside the repository (renders of your media folder never belong in it).
#     PREVIEW_FILM_SCRIPT=page films the game page instead (~22 s): Recently added, a game's page (its cover flying
#     out of the row, its pills, Performance and Emulator changed, B back), a failed start's error chip, the bottom
#     screen's search finding games first, R2 and L2 paging the Apps grid.
#     PREVIEW_FILM_SCRIPT=bottom films the bottom screen (~30 s): its grid, the search typed letter by letter (games
#     first, nothing found, cleared), touch drags and taps, the Running tab's cards closed one by one and all, Select's hop.
#     PREVIEW_FILM_PALETTE=blue: the film in the made-up blue system palette.
#
#   The allocation check also runs the entrance, tab changes, the sheets, a press (the squeeze) and, on the top
#   screen, the loading indicator.
#
#   sh android/launcher/tests/preview.sh
#   PREVIEW_OUT=/tmp/shots sh android/launcher/tests/preview.sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../src/main/java/org/hypnos/launcher
# (a folder of its own for each run, removed at the end: parallel runs never collide)
out=$(mktemp -d "${TMPDIR:-/tmp}/hypnos-launcher-preview.XXXXXX")
trap 'rm -rf "$out"' EXIT
trap 'exit 130' INT TERM
javac --release 17 -nowarn -d "$out" $(find "$here/preview" -name '*.java') \
	"$src/TopView.java" "$src/BottomView.java" "$src/Draw.java" "$src/Tokens.java" "$src/Spring.java" "$src/Tile.java" \
	"$src/Shapes.java" "$src/Entrance.java" "$src/Systems.java" "$src/GestureView.java" "$src/EdgeGesture.java" "$src/Tray.java"
java -Djava.awt.headless=true -cp "$out" org.hypnos.launcher.Preview checks
java -Xint -Djava.awt.headless=true -cp "$out" org.hypnos.launcher.Preview alloc
java -Xint -Djava.awt.headless=true -cp "$out" org.hypnos.launcher.Preview control
java -Djava.awt.headless=true -cp "$out" org.hypnos.launcher.Preview contrast
java -Djava.awt.headless=true -cp "$out" org.hypnos.launcher.Preview focus
# the window gestures' feedback (GestureView: docs/gaming-lineage/gestures.md): the same three checks, and its motion
# frame by frame (checks: a cancelled carry keeps its scrim until the card covers the screen, the tray's height springs)
java -Xint -Djava.awt.headless=true -cp "$out" org.hypnos.launcher.GesturePreview alloc
java -Xint -Djava.awt.headless=true -cp "$out" org.hypnos.launcher.GesturePreview control
java -Djava.awt.headless=true -cp "$out" org.hypnos.launcher.GesturePreview checks
java -Djava.awt.headless=true -cp "$out" org.hypnos.launcher.GesturePreview contrast
roboto=/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF
[ -f "$roboto/Roboto-Regular.ttf" ] || roboto=
if [ -n "${PREVIEW_FILM:-}" ]; then
	java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
		-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
		-Dfilm.script="${PREVIEW_FILM_SCRIPT:-}" -Dfilm.palette="${PREVIEW_FILM_PALETTE:-}" -cp "$out" org.hypnos.launcher.Preview film "$PREVIEW_FILM" "${PREVIEW_MEDIA:-}"
fi
# PREVIEW_FILM_TOP=<dir>: the top screen alone (1920x1080, 60 fps, frame-NNNN.png, cues.csv, state.csv), driven by
# PREVIEW_FILM_TOP_SCRIPT (TopFilm: nav, letters, page, misc, empty, blue, strip); PREVIEW_MEDIA's covers if set
if [ -n "${PREVIEW_FILM_TOP:-}" ]; then
	java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
		-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
		-cp "$out" org.hypnos.launcher.TopFilm "$PREVIEW_FILM_TOP" "${PREVIEW_MEDIA:-}" "${PREVIEW_FILM_TOP_SCRIPT:-nav}"
fi
# PREVIEW_FILM_GESTURES=<dir>: a throw from the bottom screen to the top one at 60 fps (frame-NNNN.png), both screens
if [ -n "${PREVIEW_FILM_GESTURES:-}" ]; then
	java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
		-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
		-cp "$out" org.hypnos.launcher.GesturePreview film "$PREVIEW_FILM_GESTURES" "${PREVIEW_MEDIA:-}"
fi
# PREVIEW_FILM_ALL=<dir>: every window gesture and pad move one after another at 60 fps (GesturePreview film-all)
if [ -n "${PREVIEW_FILM_ALL:-}" ]; then
	java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
		-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" -Dfilm.palette="${PREVIEW_FILM_PALETTE:-}" \
		-cp "$out" org.hypnos.launcher.GesturePreview film-all "$PREVIEW_FILM_ALL" "${PREVIEW_MEDIA:-}"
fi
# PREVIEW_FILM_PAD=<dir>: the pad's moves (Thor + Up, then Thor + Left) at 60 fps, both screens
if [ -n "${PREVIEW_FILM_PAD:-}" ]; then
	java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
		-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
		-cp "$out" org.hypnos.launcher.GesturePreview film-pad "$PREVIEW_FILM_PAD"
fi
if [ -n "${PREVIEW_OUT:-}" ]; then
	java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
		-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
		-Dpreview.prefix="${PREVIEW_PREFIX:-launcher-design-}" -cp "$out" org.hypnos.launcher.Preview render "$PREVIEW_OUT"
	# the window gestures (gestures-*.png: both screens composed), and again with PREVIEW_MEDIA's pictures
	java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
		-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
		-cp "$out" org.hypnos.launcher.GesturePreview render "$PREVIEW_OUT"
	if [ -n "${PREVIEW_MEDIA:-}" ]; then
		java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
			-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
			-cp "$out" org.hypnos.launcher.GesturePreview render "$PREVIEW_OUT" "$PREVIEW_MEDIA"
	fi
	# and again with the games of a folder of your own, if PREVIEW_MEDIA names one (see the head of this file)
	if [ -n "${PREVIEW_MEDIA:-}" ]; then
		java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-${roboto:+$roboto/Roboto-Regular.ttf}}" \
			-Dfont.medium="${FONT_MEDIUM:-${roboto:+$roboto/Roboto-Medium.ttf}}" \
			-Dpreview.prefix="${PREVIEW_PREFIX:-launcher-design-}" -cp "$out" org.hypnos.launcher.Preview render "$PREVIEW_OUT" "$PREVIEW_MEDIA"
	fi
fi
