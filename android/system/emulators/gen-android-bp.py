"""Writes Android.bp beside it: python3 gen-android-bp.py Android.bp (when fetch.sh's list changes; the output is committed)."""
import sys

out = sys.argv[1]
# module suffix (= fetch.sh name = soong config variable), apk file, comment
APPS = [
    ("retroarch", "RetroArch_aarch64.apk", "RetroArch 1.22.2 (com.retroarch.aarch64), GPL-3.0"),
    ("dolphin", "dolphin-2609b.apk", "Dolphin 2609b (org.dolphinemu.dolphinemu), GPL-2.0-or-later"),
    ("ppsspp", "ppsspp-1.20.4.apk", "PPSSPP 1.20.4 (org.ppsspp.ppsspp), GPL-2.0-or-later"),
    ("scummvm", "scummvm-2026.4.1-android-arm64-v8a.apk",
     "ScummVM 2026.4.1, release 2026.4.0's Android build (org.scummvm.scummvm), GPL-3.0-or-later"),
    ("flycast", "flycast-2.7.apk", "Flycast 2.7 (com.flycast.emulator), GPL-2.0"),
    ("azahar", "azahar-android-vanilla-2127.1.apk", "Azahar 2127.1 (org.azahar_emu.azahar), GPL-2.0-or-later"),
    ("melonds", "melonDS-android-1.10.0.apk", "melonDS 1.10.0 beta (me.magnum.melonds), GPL-3.0"),
    ("vita3k", "vita3k-4539-android.apk", "Vita3K build 4539 (org.vita3k.emulator), GPL-2.0"),
    ("armsx2", "ARMSX2-3.0.2-a15-armv8.2-sdk35.apk", "ARMSX2 3.0.2 (com.armsx2), GPL-3.0-or-later"),
    ("gamenative", "gamenative-v1.4.1.apk", "GameNative 1.4.1 (app.gamenative), GPL-3.0; 576 MB"),
    ("winlator", "Winlator_11.2.apk", "Winlator 11.2 (com.winlator), LGPL-2.1; 158 MB"),
    ("aurorastore", "com.aurora.store_76.apk",
     "Aurora Store 4.8.4 (com.aurora.store), GPL-3.0-or-later, F-Droid's build: not an emulator, the lite "
     "edition's optional app store"),
]
PHONIES = [
    ("banana_emulators", ["retroarch", "dolphin", "ppsspp", "scummvm", "flycast", "azahar", "melonds", "vita3k",
                          "armsx2", "gamenative"],
     "every emulator the launch table (android/system/launch.conf) uses by default"),
    ("banana_emulators_core", ["retroarch"],
     "RetroArch alone: the default (android/product/gaming/gamemode.mk, BANANA_EMULATORS)"),
    ("banana_emulators_extra", ["winlator"], "Winlator, which a frontend can only open, not start a game in"),
    ("banana_aurora_store", ["aurorastore"], "Aurora Store (gamemode.mk, BANANA_AURORA_STORE=true)"),
]

HEAD = """\
// The prebuilt apps BananaOS can ship for its first boot: the open-source, redistributable emulators (and Aurora
// Store), as their projects publish them, signed by them. Written by gen-android-bp.py from its list, which must match fetch.sh's.
//
// They are NOT installed as system apps. Every one of these APKs but melonDS and Aurora Store keeps its JNI
// libraries compressed (extractNativeLibs=true), and Android never extracts the libraries of a bundled system app
// (frameworks/base services/core/java/com/android/server/pm/PackageAbiHelperImpl.java, shouldExtractLibs): such an
// app on /product could not load its native code. The build can only fix that by rewriting the APK
// (build/soong java/app_import.go, uncompressEmbeddedJniLibs), which breaks the projects' v2/v3 signatures (RetroArch
// and GameNative even mark their v1 signature "X-Android-APK-Signed: 2", so the stripped APK is rejected), and
// preprocessed: true copies it untouched with the libraries still compressed. So each APK is copied as a plain
// file to /product/etc/banana/apks/, and BananaGameSetup (android/gaming/setup) installs it once, at first boot, as
// an ordinary app in /data: libraries extracted as usual, updates from the project's own channel replace it with
// nothing left behind on /product's side, the owner can uninstall it.
//
// The APKs are not in git: fetch.sh downloads them into apks/ at pinned versions and checks their SHA-256. So that
// the tree parses and builds without them, each module is enabled, and its src set, only by a soong config bool
// (namespace "banana_apks", named as in fetch.sh) that android/product/gaming/gamemode.mk sets only when the file
// is there; the phonies below require only what is enabled. gamemode.mk warns about a wanted APK that is missing.
//
// Not here: DraStic (paid, closed), MAME4droid 2024 (no pinnable release asset found), and everything
// docs/THOR-LINEAGE-PARITY.md lists as "owner installs".
"""


def app(name, apk, comment):
    return f"""
// {comment}
prebuilt_etc {{
    name: "banana-apk-{name}",
    enabled: select(soong_config_variable("banana_apks", "{name}"), {{
        true: true,
        default: false,
    }}),
    src: select(soong_config_variable("banana_apks", "{name}"), {{
        true: "apks/{apk}",
        default: unset,
    }}),
    filename: "{name}.apk",
    sub_dir: "banana/apks",
    product_specific: true,
}}
"""


def phony(name, members, comment):
    parts = [f"""select(soong_config_variable("banana_apks", "{m}"), {{
        true: ["banana-apk-{m}"],
        default: [],
    }})""" for m in members]
    req = " + ".join(parts)
    return f"""
// {comment}
phony {{
    name: "{name}",
    required: {req},
}}
"""


with open(out, "w") as f:
    f.write(HEAD)
    for a in APPS:
        f.write(app(*a))
    for p in PHONIES:
        f.write(phony(*p))
print("wrote", out)
