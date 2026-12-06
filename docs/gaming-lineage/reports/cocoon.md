# Report: Cocoon (agent 3)

## Outcome

Cocoon is an **owner-supplied launcher option**, `BANANA_LAUNCHER=cocoon`. This follows the owner's decision after
the research showed that Cocoon has no licence. The default build uses BananaOS's own launcher and contains nothing
of Cocoon. The design, with upstream citations, is in `docs/gaming-lineage/cocoon.md`; the how-to is in
`android/cocoon/README.md`.

## What was made

| path | what |
| --- | --- |
| `android/cocoon/Android.bp` | Cocoon (`android_app_import`: presigned, preprocessed, privileged, /product, enabled only when the APK was fetched), its permission xmls, CocoonSetup, the bottom-screen RRO |
| `android/cocoon/fetch.sh` | pinned 3.12 download (SHA-256 + signer pinned) or `--apk FILE`, then `apkcheck.py check` |
| `android/cocoon/apkcheck.py` | stdlib-only reader of binary AndroidManifest.xml and the v2/v3 signing block; refuses a wrong package, wrong signer, no HOME, an unusable SECONDARY_HOME, no arm64, or a privileged permission missing from the privapp xml (which would stop the boot) |
| `android/cocoon/permissions/` | privapp (PACKAGE_USAGE_STATS, BIND_APPWIDGET) and default runtime permissions (POST_NOTIFICATIONS, BLUETOOTH_CONNECT) |
| `android/cocoon/setup/` | CocoonSetup: platform-signed, no UI. Sets Cocoon's app-ops (all files, overlay, write settings, usage, install updates) once per install, only for the pinned signer; off with `persist.banana.cocoon.autogrant=false` |
| `android/cocoon/overlay/CocoonFrameworks` | `config_secondaryHomePackage=rip.moth.cocoonshell`, `config_useSystemProvidedLauncherForSecondary=true` |
| `android/navkeys/` + `android/product/gaming/navkeys.mk` | launcher-neutral, both modes: `BananaNoRecentsSystemUIOverlay` (nav bar without the dead Recents button), `BananaAppSwitchLineageSDKOverlay` (long-pressing the pad's app-switch key runs LAST_APP); priority 930, resource names disjoint from home-boot's (910) |
| `android/cocoon/tests/` | `test_apkcheck.py` (12 tests), `cocoon_mk_test.sh` (6 make cases) |
| `android/product/gaming/cocoon.mk` | everything gated on `BANANA_LAUNCHER=cocoon`; stops the build with an error if the APK is missing in that mode (unless `BANANA_COCOON_ALLOW_MISSING=true`) |
| `android/product/overlay/BananaFrameworks` | the secondary-HOME values removed (each launcher's own overlay sets them) |

## Key findings

- **Licence:** github.com/inssekt/CocoonFE has no application source and no licence, so redistribution is not
  allowed. Package `rip.moth.cocoonshell`; 3.12 is versionCode 1 (every release is), target 36, min 24, v2-signed
  only. Its native libs are stored and 16K-aligned, so they load from /product without extraction.
- **HOME activities:** HOME = `MainActivity` (singleTask). SECONDARY_HOME = `ExternalDisplayActivity`
  (singleTop), which the framework accepts on the bottom screen.
- **Recents:** `config_recentsComponentName` must not be empty (SystemUI `LauncherProxyService.java:816-819`
  would throw a NullPointerException), so the default is kept; it names an absent package, which is safe. Without
  QuickStep, Overview does nothing (`OverviewProxyRecentsImpl`). App switching comes from three places:
  - Cocoon's own sessions;
  - the ThorMenu switcher (APIs documented for agent 4);
  - LAST_APP on long-press of the app-switch key and on holding Home.
- **Cocoon's "Enhanced Device Access"** (suspend, resume and close games) uses AYN stock firmware's
  `PServerBinder` root service. LineageOS doesn't have it, so the feature is unavailable on this ROM. It is not
  replicated, for security reasons.
- **versionCode 1:** a self-updated Cocoon in /data always wins over a newer Cocoon in a later image
  (`InstallPackageHelper` compares version codes).

## Verified

- The APK was downloaded and its hash matched. The manifest was read with androguard, aapt2 and apkcheck, which
  agreed. apksigner confirmed the certificate. Zip alignment was checked.
- `apkcheck` passes against the real APK and lineage-24.0's framework manifest.
- `fetch.sh` paths were run.
- CocoonSetup was compiled with javac (API 37 + stubs) and its manifest linked with aapt2.
- The overlays were compiled with `overlay-compile.sh`.
- `check-product.sh` in Cocoon mode: 0 errors. Default mode's only error is the missing BananaLauncher (agent 6).

## Unverified / needs the owner's PC and a Thor

- A Soong build of the module (`select` on `enabled`, `skip_preprocessed_apk_checks`, `optional_uses_libs`).
- Boot into Cocoon on both screens, the HOME role at first boot, and CocoonSetup running before Cocoon's
  onboarding.
- Whether the pad has the APP_SWITCH key at all.
- Cocoon on a docked display, and Cocoon's resume and launch-display behaviour.
- RAM and timing measurements.

## Addendum: BananaLauncher's app list and switcher models (commit e277ac3)

These were written for agent 6's launcher. Agent 6 merges them into the launcher branch.

- **New files** in `android/launcher/src/main/java/org/bananaos/launcher/`:
  - `Apps.java` lists apps through LauncherApps.
    - It provides adaptive-icon drawables, and bitmaps in the system shape or a mask of our own.
    - The list is kept fresh by package-change callbacks.
  - `Switcher.java` lists recent tasks newest first, with filters.
    - `resume` tries `startActivityFromRecents`, then `moveTaskToFront`, then the launch intent. It never clears a
      live task.
    - `close` is `removeTask`.
    - The thumbnail is the low-resolution task snapshot.
    - Hidden APIs are reached by reflection, checked against lineage-24.0 frameworks/base.
  - `Lru.java` and `TaskRules.java` are the plain-Java parts.
- **Verified:**
  - `android/launcher/tests/java/run.sh` passes its 28 host checks.
  - With `ANDROID_JAR` pointing at the API 37 android.jar, it compiles Apps and Switcher with `-Werror`.
- **Unverified:**
  - Nothing has run on a device: permissions, snapshot access and resume on the docked display are untested.
  - The Gradle build (compileSdk 35) was not tried.
