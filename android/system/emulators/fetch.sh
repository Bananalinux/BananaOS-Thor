#!/bin/sh
# Downloads the APKs that android/system/emulators/Android.bp puts in the image (as files, installed at first boot
# by HypnosGameSetup), each from its project's own release page, at a pinned version, and checks each against the
# SHA-256 recorded here (every one was downloaded and hashed to write this list: on 2026-11-14, the newer releases
# and Aurora Store on 2026-12-06). Only what was fetched goes in the image (android/product/gaming/gamemode.mk).
# Run it once before building the ROM:
#   sh vendor/hypnos/android/system/emulators/fetch.sh            all of them, into apks/ beside this script
#   sh vendor/hypnos/android/system/emulators/fetch.sh retroarch  one (or several) by name (RetroArch alone is
#                                                                  the default image: HYPNOS_EMULATORS=core)
# A file already there with the right hash is kept; a wrong hash is deleted and the script fails.
# Only open-source apps whose licences allow redistribution are listed (docs/THOR-LINEAGE-PARITY.md has the rest).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${HYPNOS_APKS:-$HERE/apks}
mkdir -p "$OUT"

# name | file | url | sha256 | package, version, licence
LIST='
retroarch|RetroArch_aarch64.apk|https://buildbot.libretro.com/stable/1.22.2/android/RetroArch_aarch64.apk|7bd5d208dfe93cc8e2ea6c04608948ce1a045980f160a58ca2d0993aa20ad213|com.retroarch.aarch64 1.22.2, GPL-3.0
dolphin|dolphin-2609b.apk|https://dl.dolphin-emu.org/releases/2609b/dolphin-2609b.apk|9171e6d39a8d691e5a1fe1e518c56f909768fa837ee21437a06241f87f4b5130|org.dolphinemu.dolphinemu 2609b, GPL-2.0-or-later
ppsspp|ppsspp-1.20.4.apk|https://www.ppsspp.org/files/1_20_4/ppsspp.apk|dd702a31270ecd68db37afee311d6efe08b1d4da9601d2750ce1a73bbd316c3f|org.ppsspp.ppsspp 1.20.4, GPL-2.0-or-later
scummvm|scummvm-2026.4.1-android-arm64-v8a.apk|https://downloads.scummvm.org/frs/scummvm/2026.4.0/scummvm-2026.4.1-android-arm64-v8a.apk|56957441024564d1e0f79600c5cd01e4f3e0dc6e55818895ab4bb6abb9ae116f|org.scummvm.scummvm 2026.4.1 (the Android build of release 2026.4.0), GPL-3.0-or-later (the same hash as the .sha256 published beside it)
flycast|flycast-2.7.apk|https://github.com/flyinghead/flycast/releases/download/v2.7/flycast-2.7.apk|1ac54d77b8283f6d58d077396d0916ec12c15b7e4ada9d957836a64590756c00|com.flycast.emulator 2.7, GPL-2.0
azahar|azahar-android-vanilla-2127.1.apk|https://github.com/azahar-emu/azahar/releases/download/2127.1/azahar-android-vanilla-2127.1.apk|237e005c31f547b85d2483aa35ad63b789a222c0fc211ec8c93f2cb1c9eda600|org.azahar_emu.azahar 2127.1, GPL-2.0-or-later
melonds|melonDS-android-1.10.0.apk|https://github.com/rafaelvcaetano/melonDS-android/releases/download/beta-1.10.0/app-gitHub-prod-release.apk|fea43a3727b4de0a384eeb00e77a6cb87ae9aaab9ba28a913e6d73ea997d1d8a|me.magnum.melonds 1.10.0 (beta), GPL-3.0
vita3k|vita3k-4539-android.apk|https://github.com/Vita3K/Vita3K-builds/releases/download/4539/vita3k-4539-5a11c960-android.apk|ef5eb924751589cbc96f972fbeaf4fda10e6fd7f8245aa916576dfa5d9b14bc0|org.vita3k.emulator build 4539 (commit 5a11c960), GPL-2.0
armsx2|ARMSX2-3.0.2-a15-armv8.2-sdk35.apk|https://github.com/ARMSX2/ARMSX2/releases/download/3.0.2/ARMSX2-3.0.2-a15-armv8.2-sdk35.apk|4d39609f49cc650f6878fcdd1fec9e469b8124886fef7b8fe298d9282039430d|com.armsx2 3.0.2, GPL-3.0-or-later (the Android 15+ build)
gamenative|gamenative-v1.4.1.apk|https://github.com/utkarshdalal/GameNative/releases/download/v1.4.1/gamenative-v1.4.1.apk|4bd5ea979a38afd65a2eb076793b3d3435ecbeb301006d7d91580d7334dccad6|app.gamenative 1.4.1, GPL-3.0
winlator|Winlator_11.2.apk|https://github.com/brunodev85/winlator/releases/download/v11.2.0/Winlator_11.2.apk|ea5c81bf0e5b90a6b9ccb8007121ab6738c8646a5a60b341ce0ac2b33f1d100a|com.winlator 11.2, LGPL-2.1
aurorastore|com.aurora.store_76.apk|https://f-droid.org/repo/com.aurora.store_76.apk|fd9c75d90d0f4a7c132b9b4a5a2cf1992a45e03b8d8ff988b7dcfbc0db2c4d11|com.aurora.store 4.8.4 (the F-Droid build, versionCode 76), GPL-3.0-or-later: the optional store of the lite edition
'

sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }

# a name not in the list (a typo) fails, rather than fetching nothing and succeeding
for n in "$@"; do
    case $LIST in *"
$n|"*) ;; *) echo "fetch.sh: no app named \"$n\"; the names are:" $(echo "$LIST" | cut -d'|' -f1) >&2; exit 2 ;; esac
done
want=" $* "
echo "$LIST" | while IFS='|' read -r name file url sum what; do
    [ -n "$name" ] || continue
    [ $# -eq 0 ] || case $want in *" $name "*) ;; *) continue ;; esac
    f=$OUT/$file
    if [ -f "$f" ] && [ "$(sha "$f")" = "$sum" ]; then echo "ok    $name ($what)"; continue; fi
    echo "fetch $name: $url"
    curl -fL --retry 3 -o "$f.part" "$url"
    got=$(sha "$f.part")
    if [ "$got" != "$sum" ]; then
        rm -f "$f.part"
        echo "WRONG $name: sha256 $got, expected $sum" >&2
        exit 1
    fi
    mv -f "$f.part" "$f"
    echo "ok    $name ($what)"
done
