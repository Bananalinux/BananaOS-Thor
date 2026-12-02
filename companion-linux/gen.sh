#!/bin/sh
# Re-list the Android API the companion uses (api-used.txt) and regenerate the shim's skeletons (shim/src/gen/java).
# Needs an Android SDK's android.jar for the API level upstream compiles against: ANDROID_JAR=.../platforms/android-36/android.jar
set -eu
cd "$(dirname "$0")"
: "${ANDROID_JAR:?set ANDROID_JAR to an SDK platform android.jar (android-36)}"
gradle -q -PandroidJar="$ANDROID_JAR" :androidref:classes :androidref:testClasses :androidref:dsfTestClasses
R=$PWD/androidref/build/classes
gradle -q -PandroidJar="$ANDROID_JAR" :apiscan:run --args="--android $ANDROID_JAR --classes $R/kotlin/main:$R/java/main:$R/kotlin/test:$R/java/test:$R/kotlin/dsfTest --handwritten $PWD/shim/src/main/java --gen $PWD/shim/src/gen/java --report $PWD/api-used.txt --sources $PWD/upstream/companion/app/src/main/java:$PWD/upstream/dsforever/src/main/java:$PWD/upstream/app/src/test/java/com/jrees:$PWD/upstream/dsforever/src/test/java"
