#!/bin/sh
# ThorMenu without the ROM's build: compile it with javac against the public SDK's android.jar (plus the stand-ins in
# tests/stubs for the few hidden framework classes, never packaged), run the host tests, then package a real APK with
# the SDK's build tools (aapt2, d8, zipalign, apksigner) to measure its size and check its manifest and resources.
# The APK is signed with a throwaway key: the ROM's Soong build signs it with the platform key (Android.bp).
#
#   ANDROID_JAR=.../platforms/android-37/android.jar BUILD_TOOLS=.../build-tools/37.0.0 sh tests/build.sh
#
# Both come from dl.google.com/android/repository (platform-37.0_r02.zip, build-tools_r37_linux.zip). Without
# BUILD_TOOLS it stops after the host tests. Output: $OUT (default ./out-thormenu).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
: "${ANDROID_JAR:?set ANDROID_JAR to an SDK platform android.jar (API 37)}"
OUT=${OUT:-$PWD/out-thormenu}
rm -rf "$OUT"
mkdir -p "$OUT/classes" "$OUT/stubs" "$OUT/test"

echo "== javac (app + stand-ins) against $(basename "$(dirname "$ANDROID_JAR")")/android.jar"
find "$here/tests/stubs" -name '*.java' > "$OUT/stubs.list"
javac -nowarn --release 17 -d "$OUT/stubs" -cp "$ANDROID_JAR" @"$OUT/stubs.list"
find "$here/src" -name '*.java' > "$OUT/src.list"
javac -Xlint:all,-deprecation,-options -Werror --release 17 -d "$OUT/classes" -cp "$OUT/stubs:$ANDROID_JAR" @"$OUT/src.list"

echo "== host tests"
javac --release 17 -d "$OUT/test" -cp "$OUT/classes:$OUT/stubs:$ANDROID_JAR" "$here/tests/host/org/hypnos/thormenu/HostTests.java" \
    "$here/tests/host/org/hypnos/thormenu/ChordsTest.java" "$here/tests/host/org/hypnos/thormenu/FakeHub.java" \
    "$here/tests/host/org/hypnos/thormenu/HubTests.java"
java -cp "$OUT/test:$OUT/classes:$OUT/stubs:$ANDROID_JAR" org.hypnos.thormenu.HostTests
# the pad's window chords (Chords.java, docs/gaming-lineage/gestures.md)
java -cp "$OUT/test:$OUT/classes:$OUT/stubs:$ANDROID_JAR" org.hypnos.thormenu.ChordsTest
# HypnOS settings (HubModel, Remap, docs/gaming-lineage/settings.md): the lines sent to hypnos-hwd, the remap flow,
# the hub's navigation, the pages' rows, the colors' contrast
java -cp "$OUT/test:$OUT/classes:$OUT/stubs:$ANDROID_JAR" org.hypnos.thormenu.HubTests

echo "== MenuView on the host (tests/preview: Java2D stand-ins for the Android classes it draws with)"
# onDraw must allocate nothing while it moves (the entrance, focus, presses, tabs, a switch's morph, a slider, the
# loading indicators, the exit): counted per frame with -Xint (no JIT escape analysis), and a control run with an
# allocating text measure proves the count isn't blind. "motion" checks the motion's rules on the real onDraw (the
# entrance settles, the exit lets go in about 215 ms, frames stop at rest, the animator duration scale is obeyed).
# With PREVIEW_OUT (and FONT_REGULAR, FONT_MEDIUM: Roboto files) it also renders the preview PNGs there (the
# thormenu-motion-* ones mid-motion); with PREVIEW_FILM, a film of the menu at 60 fps as numbered PNGs.
mkdir -p "$OUT/preview"
javac -nowarn --release 17 -d "$OUT/preview" $(find "$here/tests/preview" -name '*.java') \
    "$here/tests/host/org/hypnos/thormenu/FakeHub.java" \
    "$here/src/org/hypnos/thormenu/MenuView.java" "$here/src/org/hypnos/thormenu/Row.java" \
    "$here/src/org/hypnos/thormenu/Options.java" "$here/src/org/hypnos/thormenu/Theme17.java" \
    "$here/src/org/hypnos/thormenu/Shapes.java" "$here/src/org/hypnos/thormenu/Confirm.java" \
    "$here/src/org/hypnos/thormenu/PadArt.java" "$here/src/org/hypnos/thormenu/Guide.java" \
    "$here/src/org/hypnos/thormenu/Remap.java" "$here/src/org/hypnos/thormenu/HubModel.java" 2>&1 | grep -v '^Note:' || true
java -Xint -Djava.awt.headless=true -cp "$OUT/preview" org.hypnos.thormenu.Preview alloc
java -Xint -Djava.awt.headless=true -cp "$OUT/preview" org.hypnos.thormenu.Preview control
java -Djava.awt.headless=true -cp "$OUT/preview" org.hypnos.thormenu.Preview motion
# HypnOS settings on the same view (HubPreview: the real HubModel, a made-up device): the hub, a page opening, the
# pad's drawing and its lights, the remap flow, Help's pages, the exit; 0 bytes per frame there too. With HUB_OUT it
# renders the hub's pages as hub-r3-*.png; with HUB_FILM, a walk through it at 60 fps as numbered PNGs.
java -Xint -Djava.awt.headless=true -cp "$OUT/preview" org.hypnos.thormenu.HubPreview alloc
java -Xint -Djava.awt.headless=true -cp "$OUT/preview" org.hypnos.thormenu.HubPreview control
if [ -n "${HUB_OUT:-}" ]; then
    java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-}" -Dfont.medium="${FONT_MEDIUM:-}" \
        -cp "$OUT/preview" org.hypnos.thormenu.HubPreview render "$HUB_OUT"
fi
if [ -n "${HUB_FILM:-}" ]; then
    java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-}" -Dfont.medium="${FONT_MEDIUM:-}" \
        -cp "$OUT/preview" org.hypnos.thormenu.HubPreview film "$HUB_FILM"
fi
if [ -n "${PREVIEW_OUT:-}" ]; then
    java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-}" -Dfont.medium="${FONT_MEDIUM:-}" \
        -cp "$OUT/preview" org.hypnos.thormenu.Preview render "$PREVIEW_OUT"
fi
if [ -n "${PREVIEW_FILM:-}" ]; then
    java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-}" -Dfont.medium="${FONT_MEDIUM:-}" \
        -cp "$OUT/preview" org.hypnos.thormenu.Preview film "$PREVIEW_FILM"
fi
# The audit's scripted films (tests/preview Films.java): PREVIEW_FILMS=<dir> writes each as numbered PNGs and an
# events.csv; PREVIEW_FILM_SCRIPT picks them (comma-separated, default all), PREVIEW_FILM_PALETTE=blue the made-up
# blue system palette, PREVIEW_MEDIA a folder of game screenshots for the game behind the menu.
if [ -n "${PREVIEW_FILMS:-}" ]; then
    java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-}" -Dfont.medium="${FONT_MEDIUM:-}" \
        -cp "$OUT/preview" org.hypnos.thormenu.Films "${PREVIEW_FILM_SCRIPT:-all}" "$PREVIEW_FILMS" "${PREVIEW_FILM_PALETTE:-violet}"
fi

[ -n "${BUILD_TOOLS:-}" ] || { echo "(no BUILD_TOOLS: not packaged)"; exit 0; }

echo "== aapt2 + d8 + zipalign + apksigner"
"$BUILD_TOOLS/aapt2" compile --dir "$here/res" -o "$OUT/res.zip"
"$BUILD_TOOLS/aapt2" link -o "$OUT/base.apk" -I "$ANDROID_JAR" --manifest "$here/AndroidManifest.xml" \
    --min-sdk-version 36 --target-sdk-version 37 "$OUT/res.zip"
# (only ThorMenu's own classes are dexed: the stand-ins are the framework's, on the device already)
find "$OUT/classes" -name '*.class' > "$OUT/classes.list"
"$BUILD_TOOLS/d8" --release --min-api 36 --lib "$ANDROID_JAR" --classpath "$OUT/stubs" --output "$OUT" @"$OUT/classes.list"
cp "$OUT/base.apk" "$OUT/unaligned.apk"
(cd "$OUT" && zip -q -j unaligned.apk classes.dex)
"$BUILD_TOOLS/zipalign" -f -p 4 "$OUT/unaligned.apk" "$OUT/aligned.apk"
[ -f "$OUT/test.jks" ] || keytool -genkeypair -keystore "$OUT/test.jks" -storepass testtest -keypass testtest \
    -alias t -keyalg RSA -keysize 2048 -validity 1 -dname CN=ThorMenuTest >/dev/null 2>&1
"$BUILD_TOOLS/apksigner" sign --ks "$OUT/test.jks" --ks-pass pass:testtest --out "$OUT/ThorMenu.apk" "$OUT/aligned.apk"
"$BUILD_TOOLS/apksigner" verify "$OUT/ThorMenu.apk"
"$BUILD_TOOLS/aapt2" dump badging "$OUT/ThorMenu.apk" | head -3
echo "ThorMenu.apk: $(wc -c < "$OUT/ThorMenu.apk") bytes (classes.dex $(wc -c < "$OUT/classes.dex"))"

echo "== the two resource overlays (built as RROs: their manifests and values must link)"
for o in lineage framework; do
    "$BUILD_TOOLS/aapt2" compile --dir "$here/overlay/$o/res" -o "$OUT/ov-$o.zip"
    "$BUILD_TOOLS/aapt2" link -o "$OUT/ov-$o.apk" -I "$ANDROID_JAR" --manifest "$here/overlay/$o/AndroidManifest.xml" \
        --min-sdk-version 36 "$OUT/ov-$o.zip"
    "$BUILD_TOOLS/aapt2" dump resources "$OUT/ov-$o.apk" | grep -E 'config_|^\s+\(\)' | head -4
done
