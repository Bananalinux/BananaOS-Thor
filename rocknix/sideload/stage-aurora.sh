#!/bin/sh
# SPDX-License-Identifier: MIT
# Aurora Store into a sideload kit (tools/rocknix-sideload.sh stage): the official APK copied to kit/android/ only when it
# is the pinned one - its name and SHA-256 are android-apps' (AURORA_APK, AURORA_SHA256), the file android-apps setup
# installs on the Thor and checks again there.
#   stage-aurora.sh <AuroraStore APK> <kit dir> <android-apps>
# Exit: 0 staged, 3 no APK given or there (staged without it), 1 the file isn't the pinned one (the stage must fail).
apk=$1; kit=${2:?kit dir}; aa=${3:?android-apps}
name=$(sed -n 's/^AURORA_APK=//p' "$aa"); sum=$(sed -n 's/^AURORA_SHA256=//p' "$aa")
[ -n "$name" ] && [ -n "$sum" ] || { echo "stage-aurora: no pin in $aa" >&2; exit 1; }
[ -n "$apk" ] && [ -f "$apk" ] || { echo "no Aurora Store APK (AURORA_APK=$apk): staged without it" >&2; exit 3; }
got=$(sha256sum "$apk" | cut -d' ' -f1)
[ "$got" = "$sum" ] || { echo "stage-aurora: $apk is not the pinned $name (SHA-256 $got, want $sum)" >&2; exit 1; }
mkdir -p "$kit/android" && cp "$apk" "$kit/android/$name.new" && mv -f "$kit/android/$name.new" "$kit/android/$name" || exit 1
echo "Aurora Store: $name (SHA-256 checked)" >&2
