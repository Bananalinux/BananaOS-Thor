# Parity with DS-Forever on Android

## The reference

Upstream's own Robolectric suite (`app/src/test`, the `*ShotsTest` renders among it), run unchanged by upstream's own Gradle
build at the pinned commit (UPSTREAM), on Robolectric 4.14 with `@GraphicsMode(NATIVE)` (Android 14's real Skia graphics,
`android-all-instrumented 14-robolectric-10818077-i7`), on linux-x86_64 (Robolectric ships no linux-aarch64 native graphics,
which is why the Thor needs the shim). Every `*SHOTS*` / `*_DIR` variable the tests read is pointed at a folder
(`tools/shot-env.sh`), so the run writes every reference PNG. No game art: the `*_ART_ROOT` variables stay unset on both sides.

`ref-outcomes.txt` is that run's result per test (909 tests: 22 fail and 4 are skipped on Robolectric itself, mostly shots
that need the add-on's documents or game art the run does not have). The shim run is held to the same outcome per test, and
to pixel parity on every shot both runs write.

Making the reference (scratch checkout; the build only needs the Android SDK, platform 36):
```
git clone https://github.com/Jreese702/DS-Forever && cd DS-Forever && git checkout <UPSTREAM commit>
echo "sdk.dir=$ANDROID_HOME" > local.properties
BASE=/tmp/shots/ref UPSTREAM=$PWD . /path/to/companion-linux/tools/shot-env.sh
./gradlew --continue :app:testModernDebugUnitTest --tests 'com.jrees.*' \
  -x :app:checkSessionBridge -x :app:checkTrimmedProton -x :app:checkTestDrivers -x :app:checkModernDebugAarMetadata
```
(The skipped tasks only check bundled binaries the APK needs; the unit tests do not use them.)

## The comparison

`tools/parity.py REF SHIM OUT`: a pixel differs when a channel is off by more than 8/255; a shot passes at no more than 0.5 %
differing pixels. `report.md` lists every shot; `sheets/` (not committed: build output) holds reference | shim | difference for
each failure.
