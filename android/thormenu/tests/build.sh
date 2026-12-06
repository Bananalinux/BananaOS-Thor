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
javac --release 17 -d "$OUT/test" -cp "$OUT/classes:$OUT/stubs:$ANDROID_JAR" "$here/tests/host/org/bananaos/thormenu/HostTests.java"
java -cp "$OUT/test:$OUT/classes:$OUT/stubs:$ANDROID_JAR" org.bananaos.thormenu.HostTests

echo "== MenuView on the host (tests/preview: Java2D stand-ins for the Android classes it draws with)"
# onDraw must allocate nothing while its springs move: counted per frame with -Xint (no JIT escape analysis), and a
# control run with an allocating text measure proves the count isn't blind. With PREVIEW_OUT (and FONT_REGULAR,
# FONT_MEDIUM: Roboto files) it also renders the preview PNGs there.
mkdir -p "$OUT/preview"
javac -nowarn --release 17 -d "$OUT/preview" $(find "$here/tests/preview" -name '*.java') \
    "$here/src/org/bananaos/thormenu/MenuView.java" "$here/src/org/bananaos/thormenu/Row.java" \
    "$here/src/org/bananaos/thormenu/Options.java" "$here/src/org/bananaos/thormenu/Theme17.java" 2>&1 | grep -v '^Note:' || true
java -Xint -Djava.awt.headless=true -cp "$OUT/preview" org.bananaos.thormenu.Preview alloc
java -Xint -Djava.awt.headless=true -cp "$OUT/preview" org.bananaos.thormenu.Preview control
if [ -n "${PREVIEW_OUT:-}" ]; then
    java -Djava.awt.headless=true -Dfont.regular="${FONT_REGULAR:-}" -Dfont.medium="${FONT_MEDIUM:-}" \
        -cp "$OUT/preview" org.bananaos.thormenu.Preview render "$PREVIEW_OUT"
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
