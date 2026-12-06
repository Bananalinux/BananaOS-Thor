#!/usr/bin/env bash
#
# overlay-compile.sh: compile and link a runtime resource overlay (RRO) the way Soong's runtime_resource_overlay
# does (aapt2 compile + aapt2 link), with no Android tree. Then check that every resource the overlay defines exists
# in the target with the same type. An overlay resource with a misspelled name compiles fine and does nothing at
# runtime; this catches that.
#
# Usage:
#   tools/gaming-lineage/overlay-compile.sh [--target <apk|jar>] [--keep <dir>] <overlay dir> [<overlay dir>...]
#
# <overlay dir> holds AndroidManifest.xml and res/ (android/product/overlay/HypnosFrameworks), or is a directory
# whose res/ and AndroidManifest.xml sit in it under other names: pass the directory containing both.
#
# --target  the resource table to check names against. Default: the SDK's android.jar when the manifest's
#           targetPackage is "android" (the public SDK jar carries the framework's internal config_* names too).
#           For any other target (com.android.systemui, com.android.settings, ...) pass that app's APK, e.g. pulled
#           from a LineageOS build or device: adb pull /system_ext/priv-app/SystemUI/SystemUI.apk. Without it the
#           overlay is compiled and linked, and the name check is skipped with a warning.
# --keep    keep the linked overlay APKs in this directory.
#
# Tools: $AAPT2 and $ANDROID_JAR if set. Otherwise they are downloaded once from dl.google.com (Android SDK
# build-tools r37 and platform 37.2, about 135 MB) into $HYPNOS_SDK_DIR (default: ~/.cache/hypnos-sdk).
# Exit status: 0 = all overlays OK, 1 = a compile/link error or a name or type the target doesn't have.
#
set -euo pipefail

BUILD_TOOLS_ZIP=build-tools_r37_linux.zip
PLATFORM_ZIP=platform-37.2_r02.zip
SDK_URL=https://dl.google.com/android/repository

die() { echo "overlay-compile: $*" >&2; exit 1; }

target=""
keep=""
dirs=()
while [ $# -gt 0 ]; do
    case "$1" in
        --target|--keep) [ $# -ge 2 ] || die "$1 needs a value"
                         if [ "$1" = --target ]; then target=$2; else keep=$2; fi; shift 2 ;;
        -h|--help) sed -n '2,25p' "$0"; exit 0 ;;
        *) dirs+=("$1"); shift ;;
    esac
done
[ ${#dirs[@]} -gt 0 ] || die "no overlay directory given (--help)"

sdk_dir=${HYPNOS_SDK_DIR:-$HOME/.cache/hypnos-sdk}
fetch() {   # zip name, then the file to find in it
    local zip=$1 want=$2 found
    found=$(find "$sdk_dir" -name "$want" -type f 2>/dev/null | head -n1)
    if [ -z "$found" ]; then
        mkdir -p "$sdk_dir"
        echo "overlay-compile: downloading $zip into $sdk_dir" >&2
        curl -fsSL -o "$sdk_dir/$zip" "$SDK_URL/$zip" || die "download of $zip failed"
        unzip -q -o "$sdk_dir/$zip" -d "$sdk_dir" || die "unzip of $zip failed"
        rm -f "$sdk_dir/$zip"
        found=$(find "$sdk_dir" -name "$want" -type f | head -n1)
    fi
    [ -n "$found" ] || die "$want not found in $zip"
    echo "$found"
}
AAPT2=${AAPT2:-$(fetch "$BUILD_TOOLS_ZIP" aapt2)}
ANDROID_JAR=${ANDROID_JAR:-$(fetch "$PLATFORM_ZIP" android.jar)}
[ -x "$AAPT2" ] || die "aapt2 not executable: $AAPT2"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# "type/name" of every resource in an APK or jar, from aapt2's dump. A dump that fails or lists nothing stops the
# run with a message: an empty list would otherwise read as "names not checked" for every overlay.
names_of() {
    local dump
    dump=$("$AAPT2" dump resources "$1" 2>&1) || die "aapt2 dump resources $1 failed: $(echo "$dump" | tail -n 1)"
    echo "$dump" | awk '$1 == "resource" { print $3 }' | sort -u | grep . || die "aapt2 found no resources in $1"
}
android_names=""

status=0
for d in "${dirs[@]}"; do
    d=${d%/}
    name=$(basename "$d")
    man="$d/AndroidManifest.xml"
    res="$d/res"
    [ -f "$man" ] || { echo "FAIL $d: no AndroidManifest.xml" >&2; status=1; continue; }
    [ -d "$res" ] || { echo "FAIL $d: no res/" >&2; status=1; continue; }
    tpkg=$(sed -n 's/.*android:targetPackage="\([^"]*\)".*/\1/p' "$man" | head -n1)

    out="$work/$name"
    mkdir -p "$out"
    if ! "$AAPT2" compile --dir "$res" -o "$out/res.zip" 2>"$out/log"; then
        echo "FAIL $d: aapt2 compile" >&2; cat "$out/log" >&2; status=1; continue
    fi
    # As Soong links an RRO: against the framework, no Java, the overlay's own package.
    if ! "$AAPT2" link -I "$ANDROID_JAR" --manifest "$man" -o "$out/$name.apk" \
            --min-sdk-version 37 --target-sdk-version 37 --no-auto-version "$out/res.zip" 2>"$out/log"; then
        echo "FAIL $d: aapt2 link" >&2; cat "$out/log" >&2; status=1; continue
    fi
    [ -n "$keep" ] && { mkdir -p "$keep"; cp "$out/$name.apk" "$keep/"; }

    # the target's resource table
    tnames=""
    if [ -n "$target" ]; then
        tnames=$(names_of "$target")
    elif [ "$tpkg" = "android" ]; then
        [ -n "$android_names" ] || android_names=$(names_of "$ANDROID_JAR")
        tnames=$android_names
    fi
    mine=$(names_of "$out/$name.apk")
    n=$(echo "$mine" | grep -c . || true)
    if [ -z "$tnames" ]; then
        echo "OK   $d: $n resources compiled and linked (target $tpkg: names NOT checked, pass --target <its apk>)"
        continue
    fi
    missing=$(comm -23 <(echo "$mine") <(echo "$tnames") || true)
    if [ -n "$missing" ]; then
        echo "FAIL $d: not in target $tpkg (wrong name, or wrong type: bool vs integer vs string...):" >&2
        echo "$missing" | sed 's/^/       /' >&2
        status=1
    else
        echo "OK   $d: $n resources, every name and type exists in $tpkg"
    fi
done
exit $status
