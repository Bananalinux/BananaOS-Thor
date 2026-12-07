# The minimized base: what is in the Thor image, what goes, and why

What LineageOS 24.0 (Android 17) puts in the AYN Thor's image, package by package, and HypnOS's verdict on
each: **KEEP**, **REMOVE**, or **ASK-OWNER** (a parity question only the owner can settle against a stock Thor).

Files:

| File | What it is |
|---|---|
| `android/product/strip/Android.mk` | the removal modules (`HypnosStrip`, `HypnosStripUpdater`, `HypnosStripExtras`, `HypnosStripAggressive`, `HypnosStripAggressiveLite`, `HypnosStripGapps`), one reason per removed package |
| `android/product/strip/provision/` | `HypnosProvisionOverlay`: the device starts already set up (needed because the setup wizard goes, see below) |
| `android/product/strip/check-overrides.sh` | run after each sync: lists override names no makefile defines (a renamed module would quietly come back) |
| `android/product/strip/vendor/` | opt-in (`HYPNOS_STRIP_VENDOR=true`) init script stopping idle QTI vendor daemons; see [`vendor-services.md`](vendor-services.md) |
| `android/product/gaming/strip.mk` | the product fragment: the edition switch and which removal modules are installed. Inherited by `hypnos.mk` |

**Nothing here has been built or run.** The inventory comes from reading the lineage-24.0 makefiles (listed
below); the RAM figures are estimates from typical Android 14 to 16 devices, not measurements on a Thor. They
have to be measured on a Thor (`dumpsys meminfo`, `cat /proc/meminfo` at idle after boot) before anyone
quotes them.

## Editions and switches

| Switch | Default | Effect |
|---|---|---|
| `HYPNOS_EDITION=lite` | yes | No Google. The lightest image. **Idle RAM and in-game RAM are measured on this edition.** |
| `HYPNOS_EDITION=full` | | Adds Google Play and Play Services (MindTheGapps, see below), as on the stock Thor, which ships Google Play. `lineage_hypnos_thor.mk` then sets `WITH_GMS := true` itself (and `build-rom.sh --edition full` exports it), so LineageOS does not reserve empty /product space for a GApps zip |
| `HYPNOS_STRIP_AGGRESSIVE=true` | off | Also removes the telephony stack (the persistent `com.android.phone`), print spooler, cameraserver, work-profile setup, ... Lighter, untested |
| `HYPNOS_STRIP_EXTRAS=true` | off | Also removes calculator, clock, gallery, image editor. Saves storage only: none of them runs at idle |
| `HYPNOS_OTA_URI=https://...` | unset | Keeps LineageOS's Updater and points it at HypnOS's OTA feed (`lineage.updater.uri`). Unset: Updater is removed |

`ro.hypnos.edition` (lite or full) is set in the image so the launcher, menu and tests can tell which they are on.

The lite edition keeps LineageOS's reserved space in /product (`BoardConfigReservedSize.mk`), so an owner can
still flash a GApps zip onto a lite build later.

### Full edition: MindTheGapps

* Repository: `github.com/MindTheGapps/vendor_gapps`, branch **`cinnamonbun`** (the branch after `baklava`,
  Android 16; CinnamonBun is Android 17's codename; last commit 2026-11-27 when checked). It must be synced at
  `vendor/gapps`. That is a manifest entry for whoever owns `android/manifest/hypnos.xml`.
* Included as its README says: `vendor/gapps/arm64/arm64-vendor.mk`, which inherits
  `common/common-vendor.mk`. It adds Phonesky (Play Store), the GMS system APEX
  (`com.google.android.gmssystem.*`), GoogleServicesFramework, Google's SetupWizard (which `overrides` Provision),
  SpeechServicesByGoogle (TTS), talkback, Velvet (the Google app), Wellbeing, FamilyLinkParentalControls,
  AndroidAutoStub, GoogleRestore, calendar/contacts sync adapters and four Gms\*Overlay RROs.
* `HypnosStripGapps` drops **Velvet/VelvetTitan** (the Google app: search, Assistant, hotword; it keeps background
  services alive after boot; anyone can install it from Play) and **AndroidAutoStub** (no car use on a
  handheld). Everything else stays.
* `gaming/strip.mk` stops with an error if the full edition is asked for and `vendor/gapps` is missing.
* Unverified: that the cinnamonbun blobs match lineage-24.0's exact platform build (MindTheGapps tracks AOSP
  releases, so it is expected to), and how Google's SetupWizard behaves with the device already provisioned.
  With `HypnosProvisionOverlay` and `ro.setupwizard.mode=DISABLED` it should finish without showing anything. The
  Google account is then added from the Play Store or Settings > Accounts.

## How the removal works and two traps found in the build code

`PRODUCT_PACKAGES` only grows as products inherit each other, so a fragment can't take out what AOSP or LineageOS
added. Instead each `HypnosStrip*` module installs nothing and lists packages in `LOCAL_OVERRIDES_PACKAGES`.
`build/make/core/main.mk` (`product-installed-modules`) collects the overrides of every module in
`PRODUCT_PACKAGES` and filters those names out, and `expand-required-modules` keeps them from coming back as
REQUIRED dependencies. The filter works on names, so it removes apps, RROs and native executables alike.

1. **Removing a module does not undo its own overrides.** The overrides are collected from the *unfiltered* list.
   `LineageSetupWizard` has `overrides: ["Provision"]` (LineageOS/android_packages_apps_SetupWizard
   `app/Android.bp`). So removing the wizard does **not** bring AOSP's Provision back. With neither one installed,
   nothing sets `DEVICE_PROVISIONED` or `USER_SETUP_COMPLETE`, and Android keeps HOME, the notification shade and
   quick settings in "setup" mode. The previous `strip/Android.mk` said Provision would return. It would not have.
   Fix: `HypnosProvisionOverlay` sets SettingsProvider's `def_device_provisioned` and `def_user_setup_complete`
   to true. `DatabaseHelper` loads both when the settings database is first created (frameworks/base
   `packages/SettingsProvider`). Compiled and linked with aapt2 (tools/gaming-lineage/overlay-compile.sh, from the
   performance work). Both names exist as bools in SettingsProvider's lineage-24.0 resources: checked against a stand-in APK
   built from `packages/SettingsProvider/res/values`. A misspelt copy fails the same check.
2. **Plain variables set in an inherited fragment are read too late.** `inherit-product` only records the
   inherited file. `node_fns.mk` includes it later, depth first, after the parent and its earlier siblings. So
   `TARGET_EXCLUDES_AUDIOFX := true` in `hypnos.mk` takes effect only after `common_mobile_full.mk` has already
   tested it. That is harmless today (the product uses the "mini" config, which has no AudioFX), and `AudioFX` is
   in `HypnosStrip`'s overrides anyway. The same applies to any other `TARGET_*`/`PRODUCT_NO_*` switch a fragment
   sets for an upstream makefile: such switches belong in `lineage_hypnos_thor.mk` before the inherits, or in
   `BoardConfigHypnos.mk`.

## Where the image's contents come from (lineage-24.0, read in shallow clones)

* `device/ayn/odin2thor`: `lineage_odin2thor.mk` and `device.mk`. Our `lineage_hypnos_thor.mk` copies it, but
  inherits LineageOS's **mini** tablet wifi-only config instead of the full one.
* `device/ayn/qcs8550-common`: `common.mk` and `proprietary-files.txt` (QTI blobs from `Thor.20260112.215904`),
  `vintf/manifest_kalama.xml`.
* `hardware/ayn`: `overlay/{lineage,qssi,dualscreen}`, `packages/AynParts`, `services/`.
* `vendor/lineage` `config/`: `common_mini_tablet_wifionly.mk` → `common_mobile_mini.mk` → `common_mobile.mk` →
  `common.mk`, plus `tablet.mk` and `wifionly.mk`. The full config adds Camelot, Etar, Profiles, Recorder,
  Seedvault, Twelve, AudioFX and Aperture. **None of those is in our image.**
* `build/make` `target/product/`: `full_base.mk` → `generic_no_telephony.mk` → `handheld_{system,system_ext,
  product,vendor}.mk` → `media_*.mk` → `base_*.mk`; `core_64_bit_only.mk`, `large_screen_common.mk`,
  `emulated_storage.mk`, `virtual_ab_ota/launch_with_vendor_ramdisk.mk`, `generic_ramdisk.mk`.
  `handheld_product.mk` adds Browser2, Calendar, Camera2, Gallery2 and Music only when `LINEAGE_BUILD` is empty, so
  none of them is in a LineageOS image.
* Release flags (AOSP `build/release`, tag android-17.0.0_r1; LineageOS's `cp2a` config): NFC ships as the
  `com.android.nfcservices` APEX (`RELEASE_PACKAGE_NFC_STACK`); `RELEASE_NATIVE_OMAPI` is unset, so OMAPI is the
  Java `SecureElement` app. `virtual_camera` is installed but is `disabled` and `oneshot` in its rc (lazy), so it
  is not resident.

LineageOS's `enforce-product-packages-exist` (in `common.mk`) makes the build fail if a name in
`PRODUCT_PACKAGES` has no module. So every name taken from those lists is a real module. The
Launcher3, SetupWizard, Telephony, Updater, SecureElement, cameraserver, frameworks/base packages and MindTheGapps
names were also checked in their own `Android.bp` files (`check-overrides.sh` against extracted copies).

## Inventory

Legend: **R** = resident at idle (a persistent process, a bound service that keeps its process alive, or a native
daemon init starts at boot). **C** = started at boot but only *cached* afterwards (lmkd may reclaim it, it still
holds RAM until then). **–** = runs only when used. RAM figures are typical PSS on comparable Android 14 to 16
devices: **estimates, unmeasured**.

### Removed in every build (`HypnosStrip`)

| Package | Added by | At idle | RAM saved (est.) | Storage (est.) | Why |
|---|---|---|---|---|---|
| Launcher3QuickStep (+ Launcher3, Launcher3Go, Launcher3QuickStepGo, QuickSearchBox) | common_mobile.mk, handheld_system_ext.mk, handheld_product.mk | **R** (HOME, and SystemUI keeps its TouchInteractionService bound) | 100–200 MB, offset by HypnOS's launcher's own footprint | ~60 MB with its speed-compiled odex (it is in `PRODUCT_DEXPREOPT_SPEED_APPS`) | The only launcher is HypnOS's: HypnosLauncher, or Cocoon with `HYPNOS_LAUNCHER=cocoon`. See "Dependencies": recents |
| Launcher3Overlay, Launcher3ResCommon, DualScreenLauncher3ResCommon | vendor/lineage rro_packages; hardware/ayn overlay/lineage; overlay/dualscreen (via odin2thor device.mk) | – | idmap work at boot | < 1 MB | RROs on `com.android.launcher3`, which is gone |
| LineageSetupWizard (and Provision, which it overrides) | common.mk | – (disables itself after setup) | 0 at idle | ~15 MB | Boot lands in the launcher. `HypnosProvisionOverlay` marks the device set up. **ASK-OWNER**: the stock Thor shows a first-run wizard |
| SecureElement (`com.android.se`) | base_system.mk | **R**: `android:persistent="true"`, unconditional | 8–15 MB | ~1 MB | No secure element on the Thor: no `android.hardware.secure_element` in the vintf manifest or in either proprietary-files.txt, and no NFC |
| EmergencyInfo | wifionly.mk | – | 0 | ~5 MB | Phone emergency info, and there is no modem |
| Backgrounds, ThemePicker, LiveWallpapersPicker | common_mobile.mk, full_base.mk | – | 0 | ~25 MB | Cocoon draws its own background. Dark theme stays in Settings. Accent-colour picking goes with ThemePicker (**ASK-OWNER** if wanted) |
| QuickAccessWallet | common_mobile.mk | – | 0 | ~3 MB | NFC payments; no NFC |
| BasicDreams, PhotoTable | handheld_system.mk, full_base.mk | – | 0 (a running dream also keeps the SoC awake) | ~3 MB | Screensavers; dreams are off (overlay/HypnosFrameworks) |
| WAPPushManager, SimAppDialog | full_base.mk, handheld_system.mk | – | 0 | < 1 MB | SMS/SIM; no modem |
| DeviceAsWebcam, CameraExtensionsProxy | handheld_system.mk | – | 0 | ~2 MB | No camera (`PRODUCT_NO_CAMERA := true`, qcs8550-common) |
| MusicFX, AudioFX | handheld_system.mk; common_mobile_full.mk (not in mini) | – | 0 | ~2 MB | Equalizer panels. **ASK-OWNER** if the stock Thor has a system EQ |
| PrintRecommendationService, BuiltInPrintService | handheld_system.mk | – / C when printing UI opens | 0–10 MB | ~3 MB | Printer discovery |
| BookmarkProvider | handheld_system.mk | – | 0 | < 1 MB | AOSP browser bookmarks; Jelly keeps its own |
| EasterEgg | handheld_system.mk | – | 0 | ~2 MB | |

### Removed unless `HYPNOS_OTA_URI` is set (`HypnosStripUpdater`)

| Package | At idle | Why |
|---|---|---|
| Updater | – (daily WorkManager check) | By default it would offer LineageOS's own odin2thor builds, not HypnOS. With `HYPNOS_OTA_URI=https://...` it stays and reads HypnOS's feed (`lineage.updater.uri`; Updater substitutes `{device}`, `{type}`, `{incr}`; HTTPS only). That gives the same feature as the stock Thor's OTA updater. **ASK-OWNER**: will HypnOS host an OTA feed? |

### Kept by default, removable with `HYPNOS_STRIP_EXTRAS=true` (`HypnosStripExtras`), ASK-OWNER

None runs at idle, so removing them saves storage (~30 MB in all) and first-boot dexopt time, not RAM. They are
kept so the image keeps the capabilities a stock handheld has.

| Package | Capability lost if removed |
|---|---|
| ExactCalculator | calculator |
| DeskClock | alarms, timers, stopwatch (no other alarm UI) |
| Glimpse | viewing a screenshot from its notification, and photos in general |
| Canvas | the screenshot "Edit" action |

### Removed only with `HYPNOS_STRIP_AGGRESSIVE=true` (`HypnosStripAggressive`, `HypnosStripAggressiveLite`)

| Package | At idle | RAM saved (est.) | Risk |
|---|---|---|---|
| TeleService (`com.android.phone`), TelephonyProvider (same process), MmsService | **R**: `android:persistent="true"`, unconditional | 25–50 MB | system_server's telephony and subscription code and SystemUI's signal controllers look for the "phone" service; check Settings > Network & internet and the status bar |
| cameraserver | **R**: native, `class main` | 3–8 MB | Apps asking for cameras should get an empty list; an app that insists on `media.camera` may log errors or wait. The vendor matrix (hardware/qcom-caf/common `vendor_framework_compatibility_matrix.xml`) does not require the camera service, so the VINTF check is not affected |
| PrintSpooler | C (PrintManagerService binds it at user unlock) | 5–15 MB until reclaimed | Apps calling PrintManager get an error instead of the print dialog. **ASK-OWNER**: printing is a stock capability |
| ManagedProvisioning | – | 0 | Work profiles / device owner; full edition users with work accounts need it |
| PrivateSpace, AvatarPicker, AccessibilityMenu, WallpaperCropper, DeviceDiagnostics | – | 0 | The matching Settings entries break or vanish |
| CalendarProvider (lite only) | – | 0 | Google's calendar sync adapter (full edition) writes to it, so it is only removed in lite |

### Kept (needed for boot, Thor hardware, gaming, or parity)

| Package / service | Why it stays |
|---|---|
| SystemUI, Settings, SettingsProvider, SettingsIntelligence (Settings search), framework-res, LineageParts, LineageSettingsProvider, org.lineageos.platform | the system itself. LineageParts carries LiveDisplay and button settings |
| AynParts (`hardware/ayn/packages/AynParts`, system uid, LOCKED_BOOT_COMPLETED receiver), its idc/kl files (moorechip_gamepad_idc/kl, REQUIRED by AynParts), `vendor.lineage.livedisplay-service.sdm`, `vendor.lineage.health-service.default`, `charger_rgb` | Thor controls: stick calibration (joystick.CalibrationActivity), RGB lights (lights.RGBLightingSettingsActivity), the other AYN settings, charging control. C at boot only (its receiver runs and the process is cached) |
| Frameworks-Thor-Overlay, Settings-Thor-Overlay, DualScreenFrameworksResCommon, Ayn\*ResCommon, LineageSDKOverlayCommon, SettingsResCommon | the Thor's display, dual-screen, lid, Wi-Fi and Settings configuration |
| Bluetooth (`com.android.bt` APEX), BluetoothMidiService, CompanionDeviceManager | controllers, headsets, pairing dialogs |
| Wi-Fi (`com.android.wifi` APEX, wpa_supplicant, hostapd, wificond), NetworkStack, Tethering, CaptivePortalLogin, VpnDialogs, ProxyHandler, PacProcessor | Wi-Fi, hotspot, captive-portal sign-in (its own WebView activity, so it needs no browser), VPN |
| WfdService (QTI Wi-Fi Display, from proprietary-files) | screen casting (Miracast), a stock capability. Vendor blob, not overridable here anyway |
| Display-out: display HALs, `display_layout_configuration.xml`, DP-alt mode via the USB HAL | external display. Docking behaviour: home-boot.md and parity.md ("Dock") |
| Audio HALs, `audio.usb.default`, `audio.r_submix.default`, `audio.bluetooth.default`, SoundPicker | speakers, USB/BT audio, screen-record audio, ringtone picker |
| DocumentsUI (Files), ExternalStorageProvider, MtpService, MediaProvider APEX, DownloadProvider(+Ui), StorageManager | the file manager, USB file transfer, downloads, storage cleanup |
| Jelly | the browser. Apps open links (store logins, OAuth, help pages); without a browser those intents fail. **Kept** (the earlier strip removed it). Stock Thor ships a browser (Chrome with Google) |
| webview, HTMLViewer | WebView for apps and Cocoon; legal notices |
| LatinIME | the on-screen keyboard. R while it is the selected IME, but it is needed for any text entry. In full, MindTheGapps adds `libjni_latinimegoogle` (gesture typing) to it |
| PackageInstaller, PermissionController, IntentResolver, Shell, KeyChain, CertInstaller, CredentialManager, StatementService, InputDevices, FusedLocation, ContactsProvider, BlockedNumberProvider, UserDictionaryProvider, CalendarProvider (lite: unless aggressive), BackupRestoreConfirmation, LocalTransport, SharedStorageBackup, WallpaperBackup, ExtShared, CtsShim\*, DynamicSystemInstallationService, Telecom (runs inside system_server) | framework pieces apps and Settings rely on. None is resident except inside system_server |
| NFC (`com.android.nfcservices` APEX) | its app is `persistentWhenFeatureAvailable="android.hardware.nfc.any"` (packages/modules/Nfc `NfcNci/AndroidManifest.xml`); the Thor declares no NFC feature, so it never starts. The APEX also carries framework-nfc, which the framework loads, so it is not removed |
| `virtual_camera` | lazy (`disabled`, `oneshot`), never resident |
| update_engine, update_verifier, `otapreopt_script`, `checkpoint_gc`, backuptool | A/B OTA install path (also used by adb sideload) |
| bash, curl, htop, nano, vim, rsync, openssh (`sshd` is not started by default), ntfs-3g tools, `adb_root` | tools; storage only (a few MB). NTFS lets exFAT/NTFS cards and drives with ROMs be read |
| LineageBlackTheme, ThemesStub, fonts, textclassifier models, bootanimation | look, text selection |
| QTI vendor daemons (`proprietary-files.txt`) | not overridable from a product makefile: they are vendor blobs copied by `vendor/ayn/*`. Some may be idle weight on a modem-less handheld (`mmid` + `vendor.qti.hardware.factory`: factory test; `diag-router`; `qmipriod`; the CNE/data blocks). Turning them off belongs to the vendor tree or an init override, needs on-device testing, and is listed as future work |

### Not in the image at all (nothing to do)

Dialer, Contacts app, Messaging (`messaging`, Stk: only in vendor/lineage `telephony.mk`, which the wifi-only
config doesn't inherit), CellBroadcast, CarrierConfig app, Camera/Aperture (`PRODUCT_NO_CAMERA`), Gallery2,
Music/Twelve, Etar/Calendar, Email/Exchange (not in LineageOS at all), Eleven (gone from LineageOS), Recorder,
Seedvault, Profiles, Camelot, Browser2.

**Seedvault (backup), ASK-OWNER:** the stock Thor backs up through Google, and the full edition does the same
(GoogleRestore and GMS backup). The lite edition has only `adb backup` (LocalTransport). Seedvault is LineageOS's
Google-free backup, normally added only by the full LineageOS config. It runs no process at idle. Add
`Seedvault` to `PRODUCT_PACKAGES` in a lite build if the owner wants backup there too.

## Dependencies and side effects

* **Recents / app switching.** `config_recentsComponentName` is
  `com.android.launcher3/com.android.quickstep.RecentsActivity` (frameworks/base `core/res/res/values/config.xml`),
  and Android 17's SystemUI no longer has a RecentsActivity of its own (`packages/SystemUI/src/.../recents/` holds
  only the proxy). With Launcher3QuickStep gone, the Overview key, Alt-Tab and swipe-up recents do nothing, and
  Settings no longer offers gesture navigation (3-button navigation stays). "Switching apps" is a release
  criterion. android/navkeys (gaming/navkeys.mk) takes the dead Recents button out of the bar and makes a hold of
  the pad's app-switch key return to the previous app (LineageOS's LAST_APP action); the Thor menu's switcher is
  the other way (docs/gaming-lineage/cocoon.md, "Recents and app switching").
* **Default HOME.** With Launcher3 and the setup wizard gone, HypnOS's launcher (HypnosLauncher, or Cocoon) is
  the only HOME activity apart from Settings' FallbackHome (priority -1000), so Android picks it without asking.
  The secondary-display HOME (`config_secondaryHomePackage`) is set by the launcher's own overlay
  (android/launcher/overlay/Frameworks, android/cocoon/overlay/CocoonFrameworks).
* **Setup.** See trap 1 above. `HypnosProvisionOverlay` must be installed whenever LineageSetupWizard is removed.
  `gaming/strip.mk` installs both together.
* **Telephony (aggressive only).** Removing TeleService also removes TelephonyProvider's process
  (`com.android.phone`). Watch Settings > Network & internet and SystemUI.
* **Camera (aggressive only).** cameraserver goes. CameraManager returns an empty list.
* **Printing (aggressive only).** PrintSpooler goes, but `android.software.print` is still declared by
  `tablet_core_hardware.xml`, so apps think printing exists and fail when they try it.

## RAM: which resident processes go away

The figure that matters is what is resident at idle: persistent processes, bound services, and daemons init
starts. Apps that run only when opened cost storage, not idle RAM.

| Process | Edition / switch | Kind | Est. PSS saved | Basis |
|---|---|---|---|---|
| `com.android.launcher3` (Launcher3QuickStep) | all | HOME + bound TouchInteractionService | 100–200 MB (offset by HypnOS's launcher) | replaced, not just removed: the net effect is HypnOS's launcher vs Launcher3, to be measured |
| `com.android.se` (SecureElement) | all | persistent | 8–15 MB | manifest `persistent="true"` |
| Google app (`com.google.android.googlequicksearchbox`) | full | boot-started services | 50–150 MB | MindTheGapps Velvet, removed by HypnosStripGapps |
| `com.android.phone` (TeleService + TelephonyProvider) | aggressive | persistent | 25–50 MB | manifest `persistent="true"` |
| `cameraserver` | aggressive | native daemon, class main | 3–8 MB | `cameraserver.rc` |
| `com.android.printspooler` | aggressive | bound at user unlock, then cached | 5–15 MB until reclaimed | PrintManagerService |
| Whole Google stack (GMS core, GSF, Play Store) | lite vs full | persistent + boot services | 300–600 MB | the main difference between the editions |

Everything else on the REMOVE lists runs only when opened, so it saves storage (~150 MB in total in the default
build, more with Extras) and first-boot dexopt time, not idle RAM.

How to measure on a Thor (stock vs HypnOS, same settings, after boot plus 5 minutes idle):
`adb shell dumpsys meminfo` (the "Total PSS by process" and "Used RAM" lines), `adb shell cat /proc/meminfo`,
and `adb shell ps -A -o rss,name | sort -n` for the resident list. Compare lite with and without
`HYPNOS_STRIP_AGGRESSIVE` to put a number on each row above.

## Owner decisions (ASK-OWNER)

1. First-run wizard: none (current) or keep LineageSetupWizard, as the stock Thor has one?
2. OTA: will HypnOS host an update feed (`HYPNOS_OTA_URI`), for parity with the stock OTA updater?
3. Extras (calculator, clock, gallery, image editor): which ones does the stock Thor have? They are kept for now.
4. Equalizer (MusicFX), accent-colour picker (ThemePicker), printing (PrintSpooler, aggressive only): were they
   on the stock Thor?
5. Lite-edition backup: add Seedvault?
6. Full edition: keep Digital Wellbeing, Family Link and TalkBack (kept now) and drop the Google app (dropped
   now)? Check what the stock Thor preinstalls.
