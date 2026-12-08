# Cocoon as the only launcher

Cocoon (Cocoon Shell) is an **owner-supplied launcher option** of HypnOS's LineageOS build for the AYN Thor,
chosen with `HYPNOS_LAUNCHER=cocoon` (owner decision, 2026-12-06: Cocoon has no licence, so it cannot ship in a
public release; the default is HypnOS's own launcher, android/launcher). With the option, boot lands in Cocoon,
Home returns to it, and it is the HOME of both screens; the stock launcher (Launcher3 / Launcher3QuickStep) and
HypnosLauncher are not in the image. Without it nothing of Cocoon is built and no APK is needed
(`android/product/gaming/cocoon.mk`, tested by `android/cocoon/tests/cocoon_mk_test.sh`). This document records what Cocoon is, how it is put in the image, and how app switching works without
Launcher3QuickStep. Every claim about the platform cites the upstream file it was read from. The how-to is in
`android/cocoon/README.md`.

Upstream read for this, all branch `lineage-24.0` (shallow clones, 2026-12-06): LineageOS
`android_frameworks_base` a50a09ec6, `android_packages_apps_Launcher3` 57b629f06, `android_device_ayn_odin2thor`
ebbd45da1, `android_device_ayn_qcs8550-common` 9223cd806, `android_hardware_ayn` 3f7b4c742,
`android_vendor_lineage` 1696e9a3c, `android_packages_modules_Permission` cdbbb9428, `android_build_soong`
e25cd8c99, `android_lineage-sdk` 501bc2129. Cocoon: `inssekt/CocoonFE` tag `beta-3.12` (796824f) and `main` (509a79f).

**Status: nothing here has been built into an image or run on a Thor.** What was verified, and how, is listed at
the end.

## What Cocoon is, and what may be done with it

| | |
| --- | --- |
| Project | Cocoon Shell, "a customisable Android frontend for retro gaming handhelds". Releases at github.com/inssekt/CocoonFE |
| Source | **Not published.** The repository holds the platform/emulator definitions (`android/*.yaml`), tools for those, the update feed (`updates.json`), banners and the README. No application source. |
| Licence | **None.** No LICENSE file; the README states none; cocoon-shell.com shows only "(c) 2026 Cocoon Shell". Coverage that calls it "open source" is wrong about the app. Free of charge, no ads. |
| Redistribution | **Not permitted** by default (all rights reserved). So the ROM uses the **owner-supplies-the-APK** path: `android/cocoon/fetch.sh` downloads the developer's own release on the owner's build machine, or takes an APK the owner has. The APK is never committed, and an image containing it is for the owner's own Thor. A shareable image is built with `HYPNOS_COCOON_ALLOW_MISSING=true` and users install Cocoon themselves. Asking the developer for permission to bundle is the way to change this. |
| Pinned release | 3.12 (`beta-3.12`, 2026-11-26): `https://github.com/inssekt/CocoonFE/releases/download/beta-3.12/cocoon-312.apk`, 218 509 596 bytes, SHA-256 `dc2d5fb822d66b18204a967feb7ebbec60e5d35070833438ebb9a9f76f48bd18` (the value Cocoon's feed `updates.json` lists; downloaded and re-hashed here). The 3.1 line is what the October 2026 "3.1 beta" coverage describes. |
| Package | `rip.moth.cocoonshell`, versionName 3.12, **versionCode 1** (all releases), minSdk 24, targetSdk 36 |
| Signing | APK Signature Scheme v2 only; certificate SHA-256 `5936c7368e9f17b8087dad9b3678524a4e51b90187097b4b9dc86f4407b8e218` |
| ABIs | arm64-v8a, armeabi-v7a, x86, x86_64. Native libs **stored** (uncompressed) and 16 KiB-aligned with `extractNativeLibs="false"`, so they load straight from the APK on /product (Android does not extract the libs of a non-updated system app); dex deflated |
| HOME | `rip.moth.cocoonshell.MainActivity`: MAIN + LAUNCHER + HOME + DEFAULT, launchMode singleTask |
| SECONDARY_HOME | `rip.moth.cocoonshell.ExternalDisplayActivity`: MAIN + SECONDARY_HOME + DEFAULT, launchMode singleTop, excludeFromRecents |
| Direct boot | not direct-boot aware: until the user is unlocked (at once on the Thor, which has no lock screen by default), Settings' FallbackHome shows a black screen first |
| Also has | an input method (Cocoon Keyboard), a notification listener, a widget host, special-use foreground services (Discord presence; "enhanced tracking"), an in-app updater (REQUEST_INSTALL_PACKAGES, UPDATE_PACKAGES_WITHOUT_USER_ACTION) |

Permissions it asks for on Android 17, and what the ROM does with each (protection levels from frameworks/base
`core/res/AndroidManifest.xml`):

| permission | level | in the ROM |
| --- | --- | --- |
| PACKAGE_USAGE_STATS | signature\|privileged\|…\|appop | granted: privapp xml (Cocoon is privileged). App-op also set by CocoonSetup |
| BIND_APPWIDGET | signature\|privileged | granted: privapp xml (widgets without the bind dialog) |
| MANAGE_EXTERNAL_STORAGE | signature\|appop\|preinstalled | granted at install (preinstalled), and with the app-op at its default this already counts (`Environment.isExternalStorageManager`, Environment.java:1626-1636: MODE_DEFAULT falls back to the permission). CocoonSetup sets the app-op to allow anyway |
| WRITE_SETTINGS | signature\|preinstalled\|appop\|pre23\|role | as above: preinstalled; CocoonSetup also sets the app-op |
| SYSTEM_ALERT_WINDOW | signature\|setup\|appop\|… | **only via the app-op**: CocoonSetup sets it to allow |
| REQUEST_INSTALL_PACKAGES | signature\|appop | **only via the app-op**: CocoonSetup sets it to allow (Cocoon's own updater) |
| POST_NOTIFICATIONS, BLUETOOTH_CONNECT | dangerous | granted at first boot (default-permissions xml), revocable |
| RECORD_AUDIO | dangerous | not granted: the user's choice |
| notification listener | user setting | not granted: the user turns it on from Cocoon |
| the rest (INTERNET, REORDER_TASKS, KILL_BACKGROUND_PROCESSES, WAKE_LOCK, FOREGROUND_SERVICE_*, …) | normal | automatic |

Cocoon does **not** ask for QUERY_ALL_PACKAGES (it declares `<queries>` for MAIN and VIEW intents instead), nor for
REAL_GET_TASKS, START_ACTIVITIES_FROM_BACKGROUND, or anything else privileged. Android grants a privileged
permission only to an app that asks for it, so the ROM cannot give Cocoon more than this.

## How it is installed (android/cocoon/Android.bp)

- `android_app_import` **Cocoon**: `presigned` + `preprocessed`, so the APK goes in byte for byte with the
  developer's signature. build/soong `scripts/check_prebuilt_presigned_apk.py` refuses a presigned APK with
  targetSdk >= 30 that is not preprocessed, because re-zipping would break a v2 signature. Keeping that signature is
  also what lets Cocoon's own updater install new releases over the image's copy.
- `privileged: true` on **/product** (`/product/priv-app/Cocoon`). That gives the two privileged permissions above;
  its privapp xml goes to /product/etc/permissions.
- `skip_preprocessed_apk_checks: true`: the same script wants a privileged prebuilt's dex stored uncompressed
  (`--uncompress-priv-app-dex`, from java/app_import.go `validatePresignedApk`). Cocoon's dex is deflated, and
  uncompressing it would change the signed file. Cost: the dex is extracted at preopt time instead of mapped from
  the APK. If the product ever sets `DONT_UNCOMPRESS_PRIV_APPS_DEXS=true`, remove this property: the script then
  finds no issue and refuses a pointless skip.
- No `overrides`. HypnosStrip (android/product/strip/Android.mk) removes the stock launchers in both launcher
  modes: Launcher3, Launcher3QuickStep, Launcher3Go and Launcher3QuickStepGo, which are the only launcher modules
  in packages/apps/Launcher3's Android.bp on lineage-24.0. There is **no Trebuchet module** on this branch, and
  vendor/lineage `config/common_mobile.mk` adds `Launcher3QuickStep`. HypnosStrip also removes the launcher-only
  overlays Launcher3Overlay, Launcher3ResCommon and DualScreenLauncher3ResCommon. HypnosLauncher is installed only
  in the default mode (gaming/launcher.mk).
- `enabled` only when the soong config variable `hypnos_cocoon.have_apk` is true, which
  `android/product/gaming/cocoon.mk` sets only when `prebuilt/Cocoon.apk` exists. A missing prebuilt source is an
  error for an *enabled* module only (build/soong `android/prebuilt.go` `SingleSourcePathFromSupplier`, reached from
  `GenerateAndroidBuildActions`), so the tree parses without the APK.
- `optional_uses_libs`: androidx.window.extensions and androidx.window.sidecar, as in Cocoon's manifest (both are
  modules in frameworks/base `libs/WindowManager/Jetpack/Android.bp`).
- `PRODUCT_DEXPREOPT_SPEED_APPS += Cocoon` (cocoon.mk): compiled with the "speed" filter, as LineageOS does for
  its own launcher, because the HOME starts at every boot and every Home press.

## The only HOME, with no chooser

Android 17 picks the HOME through the HOME role. The role has no `defaultHolders` (PermissionController
`res/xml/roles.xml:455-475`). When it has no holder, `RoleControllerServiceImpl.grantDefaultRoles` (lines 149-200)
asks `HomeRoleBehavior.getFallbackHolderAsUser` (HomeRoleBehavior.java:82-116). That method takes the single
highest-priority MAIN/HOME activity that is not Settings' FallbackHome, and none if two tie. So the rule is
simply **one HOME app in the image**: in Cocoon mode HypnosStrip and the launcher switch leave only Cocoon (agent 1's product checker fails the build if two HOME apps are installed). A holder that stops qualifying
is removed and the fallback chosen again (lines 149-170). So AOSP's Provision, whose HOME has a higher priority,
can hold the role during setup, and Cocoon takes over once Provision disables itself. Agent 8 owns provisioning.

Anything else that declares a HOME activity (an emulator, a second frontend installed by the user) makes
Android ask once. That is the stock behaviour, and the user's choice is then remembered.

## Both screens

The bottom panel is a second display with `isHomeSupported` and `shouldShowSystemDecors` (device/ayn/odin2thor
`configs/display/display_settings.xml`). `RootWindowContainer.resolveSecondaryHomeActivity` (lines 1539-1606)
looks for a SECONDARY_HOME activity **in the primary HOME's package first**. That is Cocoon's
`ExternalDisplayActivity`, singleTop, which `canStartHomeOnDisplayArea` accepts (lines 1758-1759 refuse only
singleTask and singleInstance). `ActivityTaskManagerService.getSecondaryHomeIntent` (lines 6263-6280) uses
`config_secondaryHomePackage` instead whenever `config_useSystemProvidedLauncherForSecondary` is true. The Cocoon
overlay sets both: `rip.moth.cocoonshell` and true. The bottom screen is then Cocoon's even if a user picks another
primary HOME, and never Launcher3's (the framework default is `com.android.launcher3`, config.xml:5722). The shared
HypnosFrameworksOverlay no longer sets them: each launcher's own overlay does, installed only in its mode.

hardware/ayn's dual-screen overlay (`overlay/dualscreen`, inherited by the device) sets per-display focus, no
mirroring of the default display, and presentations allowed on internal displays. This is what Cocoon's
two-screen layout expects. Its `DualScreenLauncher3ResCommon` only styles Launcher3 and is overridden.

Which screen the pad's Home goes to follows AYN's "Display focus" setting (AynParts), as on stock (agent 8).

**Docked (external display):** an external display gets a HOME only once it shows system decorations
(`DisplayWindowSettings.isHomeSupportedLocked`, lines 299-310, falls back to `shouldShowSystemDecorsLocked`,
false for a non-default display without a setting). The dock mode (agent 5) turns decorations on for the external
display (`IWindowManager.setShouldShowSystemDecors`, or the desktop "extend" mode). Cocoon's SECONDARY_HOME then
opens there by the same resolution, and Cocoon says it adapts its layout to a docked display. **Unverified**: no
display was attached.

## Recents and app switching

**What breaks without Launcher3QuickStep.** On Android 17 the Overview screen is part of the launcher:

- SystemUI's recents implementation is `OverviewProxyRecentsImpl` (SystemUI `res/values/config.xml:26`,
  `RecentsModule.provideRecentsImpl`). Every call (`toggleRecentApps`, `showRecentApps`, lines 61-109) forwards
  to the launcher's proxy and does nothing when there is none. SystemUI has no recents UI of its own any more.
- The proxy is `LauncherProxyService`. It binds `android.intent.action.QUICKSTEP_SERVICE` in the package of
  `config_recentsComponentName` (lines 816-819, 1076) and is enabled only if that service resolves (lines
  1374-1377).
- Gesture navigation's swipe-up is handled by that same launcher service. Settings offers gesture navigation only
  when the QUICKSTEP service resolves, so it stays on three buttons. The Thor's default is three buttons too: no
  gestural overlay is enabled by the device, `config_showNavigationBar` true in hardware/ayn's
  AynFrameworksResCommon.

**`config_recentsComponentName` stays at its default** (`com.android.launcher3/com.android.quickstep.RecentsActivity`,
frameworks/base `core/res/res/values/config.xml:3961`), on purpose:

- **It must never be empty.** `LauncherProxyService`'s constructor does
  `ComponentName.unflattenFromString(context.getString(config_recentsComponentName))` and then
  `.getPackageName()` on the result (LauncherProxyService.java:816-819). For an empty string `unflattenFromString`
  returns null, so SystemUI would crash at start, over and over.
- The default names a package that is not installed, and both readers handle that.
  `RecentTasks.loadRecentsComponent` (RecentTasks.java:422-445) finds no ApplicationInfo and leaves the recents
  component unset. `LauncherProxyService` resolves no service and stays disabled.
- Pointing it at Cocoon would give Cocoon nothing useful: it asks for none of the "recents"-level permissions, and
  its HOME activity is typed HOME before RECENTS anyway. Pointing it at the Thor menu would make SystemUI try to
  bind a QUICKSTEP service there. The Thor menu is platform-signed, so it holds every permission a switcher needs
  without being the recents component (below).
- The recent-task list itself stays on (`config_hasRecents`, default true). The switchers below read it.

**No dead Overview key.**

- Nav bar: `HypnosNoRecentsSystemUIOverlay` (android/navkeys, installed in both launcher modes by gaming/navkeys.mk) replaces the Recents button with empty space. `config_navBarLayout` is
  `left[.5W],back[1WC];home;space[1WC],right[.5W]`. `NavigationBarInflaterView.getDefaultLayout` (lines 159-166)
  uses that string when the proxy is disabled and the bar is not gestural; `space` is one of its button types
  (line 63).
- The pad's app-switch key (hardware/ayn `configs/keylayout/Vendor_045e_Product_028e_Version_1234.kl:31`,
  `key 580 APP_SWITCH`; that the Thor's pad has this physical key is **unverified**) goes to
  PhoneWindowManager's `AppSwitchKeyRule` (registered unconditionally, line 3341).
  - Its **long press** reads lineage-sdk `config_longPressOnAppSwitchBehavior` (PhoneWindowManager.java:3373-3375).
    `HypnosAppSwitchLineageSDKOverlay` (android/navkeys, both modes) sets it to 8 = `LAST_APP`. `performKeyAction` (lines 2350-2351) then calls lineage-sdk
    `ActionUtils.switchToLastApp` (ActionUtils.java:84-134). That reads the recent tasks and moves the newest one
    that is neither the HOME package nor SystemUI to the front. It runs in system_server and needs no launcher.
  - Its **short press** stays `Action.APP_SWITCH` = toggleRecentApps, a no-op here. The Lineage setting for it is
    read only when `config_deviceHardwareKeys` has the app-switch bit (lines 3350, 3404-3407), and the ROM's
    value (67 = Home, Back, volume; android/homeboot's overlay) does not. Setting that bit would also change LineageOS's hardware-key and navigation-bar settings, so it is not done.
    The short press is for the Thor menu's switcher (below).
  - **Both presses are ThorMenu's now:** its key handler in system_server (`KeyHandler.appSwitch`,
    docs/gaming-lineage/thormenu.md) consumes `KEYCODE_APP_SWITCH` before PhoneWindowManager's rules: a tap opens
    its switcher, a hold goes to the last app. The long-press overlay above only acts where that handler doesn't
    load.
- Holding the AYN Home key is LAST_APP and double-tap Home is off (agent 8). Nothing here adds a double-tap
  action: one would delay every Home press by the double-tap timeout.

**Where app switching comes from instead:**

1. **Cocoon itself.** It shows the running game as a session. 3.1 added "suspend running games, return to Cocoon
   and resume them directly from the home screen" and "close games … without leaving the frontend". Home during a
   game returns to Cocoon, where the game shows as suspended. **Limit found in the APK:** that "Enhanced Device
   Access" runs a helper (`assets/enhanced-access/classes.dex`, started as
   `CLASSPATH=… /system/bin/app_process /system/bin rip.moth.cocoonshell.domain.deviceaccess.AynTaskHelper`). The
   helper calls `IActivityTaskManager`/`IActivityManager` (`removeTask`, `forceStopPackage`,
   `moveRootTaskToDisplay`), and Cocoon gets the elevated shell for it from the vendor firmware. On the Thor that
   is AYN's stock **`PServerBinder`** system service (strings `AYN_PSERVER`, `PServerBinder`, `AYN service is
   unavailable.`). AYANEO's `/product/bin/xsu` and `/system/bin/ytsu` are the other paths. LineageOS's AYN trees
   ship no such service (searched device/ayn/odin2thor, qcs8550-common, hardware/ayn), so **on this ROM Cocoon
   runs without Enhanced Device Access**. Basic play tracking still works through usage stats, which is granted. Not
   replicated on purpose: AYN's service runs commands as root for its callers, its protocol is AYN's and
   unpublished, and a lookalike would be a root shell for any app that finds it. The way forward is to ask the
   Cocoon developer to support a narrow, documented interface (for example a HypnOS service, guarded by a
   permission that only the signed Cocoon is given, offering "list game tasks / bring to front / close"), or the
   permissions Cocoon would then request (REAL_GET_TASKS; the ROM can grant those as privileged). Until then,
   switcher 2 covers suspend, resume and close.
2. **The Thor menu's switcher (agent 4).** A platform-signed system app holds what an Overview needs without being
   the recents component:
   - list: `ActivityTaskManager.getService().getRecentTasks(n, RECENT_IGNORE_UNAVAILABLE, userId)`, or
     `ActivityManager.getRecentTasks`. Needs REAL_GET_TASKS (signature|privileged; see
     `ActivityTaskManagerService.isGetTasksAllowed`, lines 3815-3830). Skip the HOME package
     (`rip.moth.cocoonshell`), SystemUI and the menu itself, as ActionUtils.getLastTask does.
   - thumbnails: `ActivityTaskManager.getTaskSnapshot`, needs READ_FRAME_BUFFER (signature|recents).
   - resume a game exactly as Overview does, even if its process was killed:
     `ActivityTaskManager.getService().startActivityFromRecents(taskId, options)`. Needs START_TASKS_FROM_RECENTS
     (signature|privileged|recents). `ActivityManager.moveTaskToFront` (REORDER_TASKS) works only while the task is
     alive.
   - close: `ActivityTaskManager.getService().removeTask(taskId)`, needs REMOVE_TASKS (signature|recents|role).
   - opened by a tap of the pad's app-switch key: done in ThorMenu's key handler in system_server (not through
     hypnos-hwd, as first planned here), which also takes the hold (the last app).
3. **LAST_APP** on the long press of the app-switch key and on holding Home (above): the one-button way back
   to the game.

**Resuming play from Cocoon.** Whether Cocoon brings a running game's task forward or restarts it depends on the
intent flags it uses for each emulator. Cocoon is closed, so the ROM cannot change them. The strings show that it
sets a launch display (`ActivityOptions.setLaunchDisplayId`), and with Enhanced Device Access it detects a running
emulator and offers to close it first. Unverified on device: what a launch from the bottom screen does, and
whether launching the running game resumes it. If it restarts, switchers 2 and 3 are the way back. Report it to
the developer.

## CocoonSetup (android/cocoon/setup)

A platform-signed app on /system_ext with no UI. At LOCKED_BOOT_COMPLETED and BOOT_COMPLETED it sets Cocoon's
app-ops to allowed: manage_external_storage (also the uid mode, which is what Settings' switch sets),
system_alert_window, write_settings, get_usage_stats, request_install_packages. It uses
`AppOpsManager.setMode`/`setUidMode` (@SystemApi, AppOpsManager.java:9051, 9112; MANAGE_APP_OPS_MODES is
signature|installer|verifier|role, so it needs the platform key, not privileged).

- Only if Cocoon is signed by Cocoon's release key (`PackageManager.hasSigningCertificate`, SHA-256 pinned in
  Grants.java and fetch.sh), so another app installed under that name gets nothing.
- Each access once per install (keyed by Cocoon's firstInstallTime and the app-op, in device-protected storage). If
  the user turns an access off, it stays off, across reboots and Cocoon updates (app-op modes survive updates). One
  that could not be set (the app-op service not ready at LOCKED_BOOT_COMPLETED) is tried again at BOOT_COMPLETED or
  the next boot, alone.
- Off with `persist.hypnos.cocoon.autogrant=false`.
- Covers a Cocoon the owner installs by hand too, at the next boot.

Notification access, the microphone and accessibility are never granted.

## Memory and speed notes

- Cocoon is a large app (`largeHeap="true"`, ~218 MB APK with 4 ABIs of native code, of which only arm64-v8a is
  used). As HOME it is kept at HOME priority by the memory killer: killed before visible apps, after cached ones.
  Its RAM at idle and in play is a release-criteria measurement **still to be taken on a Thor**, against stock with
  Cocoon installed.
- Preopted with "speed" (cocoon.mk). A self-updated copy is compiled on the device by the background dexopt job.
- Cocoon's Discord presence and "enhanced tracking" foreground services run only if enabled in Cocoon.

## Verified here, and how

- Cocoon's licence and source status: repository cloned at beta-3.12 (no source, no licence), its README and site
  read.
- The pinned APK was downloaded and its SHA-256 matched Cocoon's feed. The manifest was read three ways (androguard,
  Android SDK aapt2 37, and `apkcheck.py`) with identical results. The signature was verified with apksigner
  (v2 only, certificate as pinned). Zip alignment was checked. The APK was deleted afterwards.
- The privapp xml was checked against Cocoon 3.12 and lineage-24.0's framework manifest with `apkcheck.py check`:
  no privileged permission is missing.
- `python3 -I android/cocoon/tests/test_apkcheck.py`: 17 tests. Synthetic APKs (hand-built binary XML and v2/v3
  signing blocks) cover each refusal, the v3 signer before v2, an unsigned APK, a large APK read by its tail and the
  command line's errors (an unreadable APK or xml); with `COCOON_APK` set, also the real 3.12.
- `fetch.sh --apk` with the real APK accepted it and installed it; a non-APK was refused; the "already here" path ran.
- CocoonSetup compiled with javac against the API 37 android.jar, with stubs for the two @SystemApi methods and
  SystemProperties (now kept as `android/cocoon/tests/setup_compile.sh`, `-Xlint:all -Werror`). The manifest was
  linked with aapt2.
- The three overlays and HypnosFrameworks were compiled and linked with tools/gaming-lineage/overlay-compile.sh. The
  framework names were checked against android.jar. The SystemUI and lineage-sdk names were checked by reading
  their `res/values/config.xml`.

**Not verified (needs the owner's PC with a lineage-24.0 tree, and a Thor):** that Soong accepts the module as
written (`select` on `enabled`, `skip_preprocessed_apk_checks`, `optional_uses_libs`); boot into Cocoon on both screens; the HOME role at first boot; CocoonSetup's
grants landing before Cocoon's first-run screen asks for them; the app-switch key; the dock display; RAM and
launch-time measurements.
