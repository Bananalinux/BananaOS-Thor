# Cocoon in the image

Cocoon (Cocoon Shell, package `rip.moth.cocoonshell`, github.com/inssekt/CocoonFE) is an **owner-supplied launcher
option**: built with `HYPNOS_LAUNCHER=cocoon`, it replaces every other launcher (HypnosLauncher included). Boot
lands in it, Home returns to it, and it is the HOME of both screens. The default build (`HYPNOS_LAUNCHER` unset or
`hypnos`) uses HypnOS's own launcher, contains nothing of Cocoon, and needs no APK. The design, the sources it rests on and
what is still unverified are in `docs/gaming-lineage/cocoon.md`. This file is the how-to.

## Before the first build: get the APK

Cocoon is free but **not open source and not licensed for redistribution** (its repository holds no application
source and no licence; the site says only "(c) 2026 Cocoon Shell"). So the APK is never in this repository. You
fetch it on your own build machine, from the developer's own release:

    sh vendor/hypnos/android/cocoon/fetch.sh               # the pinned 3.12, SHA-256 checked
    sh vendor/hypnos/android/cocoon/fetch.sh --apk FILE    # a Cocoon APK you have (any version signed by Cocoon's key)
    sh vendor/hypnos/android/cocoon/fetch.sh --check       # re-check what is in prebuilt/

**An image built with Cocoon in it is for your own Thor.** Don't publish it or give it to others without the
Cocoon developer's permission. Public builds use the default launcher; a user of one can still install Cocoon
themselves and pick it as Home (Android asks, as on stock).

With `HYPNOS_LAUNCHER=cocoon` but no APK (and no `HYPNOS_COCOON_ALLOW_MISSING=true`),
`android/product/gaming/cocoon.mk` stops the build with a message pointing here, because Cocoon's module is what
removes the other launchers and an image with no launcher stays on Settings' blank "FallbackHome".

Every APK put in place is checked by `apkcheck.py` (standard-library Python): the package name, the signer
(Cocoon's release key, SHA-256 `5936c736…e218`), a HOME activity, a SECONDARY_HOME activity that may run on the
bottom screen (not singleTask or singleInstance), arm64 code, and every privileged permission it asks for listed in
`permissions/privapp-permissions-rip.moth.cocoonshell.xml`. A privileged app that asks for a privileged permission
not in that list stops the boot (`ro.control_privapp_permissions=enforce`), so a new Cocoon release that asks for
one more permission is caught here, not on the Thor. Run from inside the source tree, the check reads
`frameworks/base/core/res/AndroidManifest.xml` on its own; elsewhere set `FRAMEWORK_MANIFEST`.

## What is here

| path | what |
| --- | --- |
| `Android.bp` | `Cocoon` (android_app_import: presigned, preprocessed, privileged on /product, overrides every Launcher3 variant), its permission xmls, `CocoonSetup`, the bottom-screen overlay |
| `fetch.sh` | puts a checked APK at `prebuilt/Cocoon.apk` |
| `apkcheck.py` | reads an APK's manifest and v2/v3 signer; `info` and `check` |
| `permissions/` | privileged permissions (usage stats, widgets) and first-boot runtime permissions (notifications, Bluetooth) |
| `setup/` | CocoonSetup: platform-signed, no UI, grants Cocoon's special app accesses once per install |
| `overlay/CocoonFrameworks` | Cocoon is the bottom screen's HOME (`config_secondaryHomePackage`) |
| `tests/test_apkcheck.py` | host tests (`python3 -I android/cocoon/tests/test_apkcheck.py`; set `COCOON_APK` to also test a real APK) |
| `tests/cocoon_mk_test.sh` | evaluates `cocoon.mk` with GNU make for each `HYPNOS_LAUNCHER` / APK case |
| `tests/setup_compile.sh` | compiles CocoonSetup against an SDK `android.jar` (`ANDROID_JAR=...`), with compile-only stand-ins (`tests/stubs`) for the hidden members it calls |

## Updating Cocoon

- On the device, Cocoon's own updater installs new releases over the built-in copy (same signing key), into
  /data. That copy then wins over the image's, **even if a later image carries a newer Cocoon**: every Cocoon
  release so far has `versionCode 1`, and Android only switches back to the image's copy when its versionCode is
  greater (lineage-24.0 frameworks/base `InstallPackageHelper.java`, `newPkgVersionGreater` / `isSystemPkgBetter`).
  Harmless while users keep updating; to force the image's copy, uninstall the update (`adb shell pm
  uninstall-system-updates rip.moth.cocoonshell`).
- In the ROM: change `COCOON_VERSION`, `COCOON_URL`, `COCOON_SHA256` and `COCOON_SIZE` in `fetch.sh` (Cocoon's
  update feed, `updates.json` on its main branch, lists all four), run it, and fix the permission xml if
  `apkcheck.py` says so. If the developer ever rotates the signing key, `COCOON_CERT` in `fetch.sh` and
  `COCOON_CERT_SHA256` in `setup/.../Grants.java` change together (the tests check that they match).
