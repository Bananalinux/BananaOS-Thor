#!/bin/sh
# Puts the Cocoon APK where android/cocoon/Android.bp takes it from (prebuilt/Cocoon.apk), checked. Run it once
# before building the ROM; the build stops with a message pointing here if the APK is missing (product/gaming/cocoon.mk).
#
#   sh vendor/hypnos/android/cocoon/fetch.sh               the pinned release, downloaded from Cocoon's own GitHub
#                                                          releases and checked against the SHA-256 below
#   sh vendor/hypnos/android/cocoon/fetch.sh --apk FILE    an APK you already have (another version): accepted if it
#                                                          is Cocoon, signed by Cocoon's release key, and fits the ROM
#   sh vendor/hypnos/android/cocoon/fetch.sh --check       only check the APK already in prebuilt/
#
# LICENCE: Cocoon is free but NOT open source. Its repository (github.com/inssekt/CocoonFE) holds the platform list,
# the update feed and the release APKs, no application source and no licence file, and its site says only
# "(c) 2026 Cocoon Shell". Nothing grants a right to redistribute it. So this repository never contains the APK: the
# owner downloads it on their own machine, from the developer's own release, for their own image. An image built
# with it must not be published or handed to others without the developer's permission (README.md).
#
# Every APK put in place is checked by apkcheck.py: package rip.moth.cocoonshell, signed by the certificate below,
# a HOME and a usable SECONDARY_HOME activity, arm64-v8a code, and every privileged permission it asks for listed in
# permissions/privapp-permissions-rip.moth.cocoonshell.xml (one missing would stop the boot). That last check needs
# frameworks/base from the source tree; run from inside the tree it is found on its own (or set FRAMEWORK_MANIFEST).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$HERE/prebuilt/Cocoon.apk

# The pinned release: Cocoon 3.12 (beta-3.12 tag at 796824f, 2026-11-26). URL, size and SHA-256 as Cocoon's own
# update feed lists them (updates.json on its main branch, 509a79f); the file was downloaded and hashed to confirm
# them on 2026-12-06. versionName 3.12, versionCode 1 (every Cocoon release so far is versionCode 1), minSdk 24,
# targetSdk 36, ABIs arm64-v8a armeabi-v7a x86 x86_64, signed with APK Signature Scheme v2 only.
COCOON_VERSION=3.12
COCOON_URL=https://github.com/inssekt/CocoonFE/releases/download/beta-3.12/cocoon-312.apk
COCOON_SHA256=dc2d5fb822d66b18204a967feb7ebbec60e5d35070833438ebb9a9f76f48bd18
COCOON_SIZE=218509596
# SHA-256 of the release signing certificate (apksigner verify --print-certs: "certificate SHA-256 digest");
# the same value is in setup/src/org/hypnos/cocoonsetup/Grants.java
COCOON_CERT=5936c7368e9f17b8087dad9b3678524a4e51b90187097b4b9dc86f4407b8e218
COCOON_PACKAGE=rip.moth.cocoonshell

sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }

framework_manifest() {
    if [ -n "${FRAMEWORK_MANIFEST:-}" ]; then echo "$FRAMEWORK_MANIFEST"; return; fi
    # vendor/hypnos/android/cocoon -> the tree's top
    f=$HERE/../../../../frameworks/base/core/res/AndroidManifest.xml
    [ -f "$f" ] && echo "$f" || echo ""
}

check() {
    fw=$(framework_manifest)
    if [ -n "$fw" ]; then
        python3 -I "$HERE/apkcheck.py" check "$1" --package "$COCOON_PACKAGE" --cert "$COCOON_CERT" \
            --privapp "$HERE/permissions/privapp-permissions-$COCOON_PACKAGE.xml" --framework-manifest "$fw"
    else
        echo "note: frameworks/base not found (set FRAMEWORK_MANIFEST): privileged permissions not checked" >&2
        python3 -I "$HERE/apkcheck.py" check "$1" --package "$COCOON_PACKAGE" --cert "$COCOON_CERT" \
            --privapp "$HERE/permissions/privapp-permissions-$COCOON_PACKAGE.xml"
    fi
}

install_apk() {  # $1: a checked file in prebuilt/
    mv -f "$1" "$OUT"
    echo "ok    $OUT"
    echo "      Cocoon is not redistributable: keep images built with it to yourself (android/cocoon/README.md)."
}

mkdir -p "$HERE/prebuilt"
# (a download cut off or refused never leaves its part behind: a 200 MB file in the tree)
trap 'rm -f "$OUT.part"' EXIT
case "${1:-}" in
--check)
    [ -f "$OUT" ] || { echo "no $OUT: run this script without --check first" >&2; exit 1; }
    check "$OUT"
    ;;
--apk)
    [ $# -eq 2 ] && [ -f "$2" ] || { echo "usage: $0 --apk FILE" >&2; exit 2; }
    cp -f "$2" "$OUT.part"
    if ! check "$OUT.part"; then
        rm -f "$OUT.part"
        echo "REFUSED $2: not an APK this ROM can use as Cocoon (see the errors above)" >&2
        exit 1
    fi
    [ "$(sha "$OUT.part")" = "$COCOON_SHA256" ] || echo "note: not the pinned $COCOON_VERSION; accepted by its signature"
    install_apk "$OUT.part"
    ;;
"")
    if [ -f "$OUT" ] && [ "$(sha "$OUT")" = "$COCOON_SHA256" ]; then
        echo "ok    $OUT (Cocoon $COCOON_VERSION, already here)"
        exit 0
    fi
    echo "fetch Cocoon $COCOON_VERSION: $COCOON_URL ($COCOON_SIZE bytes)"
    curl -fL --retry 3 -o "$OUT.part" "$COCOON_URL"
    got=$(sha "$OUT.part")
    if [ "$got" != "$COCOON_SHA256" ]; then
        rm -f "$OUT.part"
        echo "WRONG Cocoon: sha256 $got, expected $COCOON_SHA256" >&2
        exit 1
    fi
    check "$OUT.part" || { rm -f "$OUT.part"; exit 1; }
    install_apk "$OUT.part"
    ;;
*)
    echo "usage: $0 [--apk FILE | --check]" >&2
    exit 2
    ;;
esac
