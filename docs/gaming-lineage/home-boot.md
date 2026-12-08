# Boot straight into the launcher, the Home button, the first run

**Status: written and host-tested, not built, not booted.** Nothing here has run on a Thor or been through a
LineageOS build. Upstream facts were read from shallow clones of the lineage-24.0 branches on 2026-12-06:
`LineageOS/android_frameworks_base` (commit a50a09ec, sparse), `android_lineage-sdk`, `android_packages_apps_LineageParts`,
`android_packages_apps_SetupWizard`, `android_vendor_lineage`, `android_system_sepolicy`, `android_device_lineage_sepolicy`,
`android_device_ayn_odin2thor`, `android_device_ayn_qcs8550-common`, `android_hardware_ayn`, and AOSP's
`platform/packages/apps/Provision` (main; LineageOS doesn't fork it on 24.0). "fwb" below is frameworks/base.

What this part adds (all under `android/homeboot/`, pulled in by `android/product/gaming/home-boot.mk`):

| Module | What |
|---|---|
| `HypnosHomeBootFrameworksOverlay` | no keyguard from the framework side; don't wait for the wallpaper at boot |
| `HypnosHomeBootSettingsProviderOverlay` | rotation locked to landscape (provisioning is the strip's `HypnosProvisionOverlay`) |
| `HypnosHomeBootLineageSDKOverlay` | Home key: hold = last app, double tap = nothing; the pad's Home/Back keys declared |
| `HypnosHomeBootLineageSettingsOverlay` | LineageOS stats off (nobody is asked, there is no wizard) |
| `hypnos-bootanimation.zip` + `ro.product.bootanim.file` | a boot animation that stops within 100 ms of the system being ready; it overrides LineageOS's `bootanimation.zip` and `bootanimation-dark.zip`, so only ours is in /product (check-product.sh errors if both would be installed) |
| `release/` (release-config contribution) | `enable_home_delay` pinned off, read-only: Home never waits for SystemUI's theme |
| `HYPNOS_DOCK_HOME=true` (opt-in) | an external display turns on without the consent prompt (userdebug/eng), the launcher's secondary home appears on it |
| `init.hypnos-homeboot.rc` + `sepolicy/private` | `persist.hypnos.navbar`: the top screen's navigation bar, hidden by default |
| `HypnosFirstRun` (with `HYPNOS_FIRSTRUN=true`, the default) | the platform half of the first run the launcher draws after Home is up: locale, time zone, Wi-Fi, card format (section 1, "The first run's helper"; the pages themselves are in `firstrun.md`) |
| `tools/boot-markers.sh` | prints the boot's milestones from a Thor's logs (for the measurements) |
| `tests/test-homeboot.sh` | host tests for the above |

"The launcher" below is whichever HOME app the build has (`HYPNOS_LAUNCHER`, lineage_hypnos_thor.mk): HypnosLauncher
(`org.hypnos.launcher`, the default, gaming/launcher.mk) or Cocoon (`rip.moth.cocoonshell`, gaming/cocoon.mk).
Nothing in this part depends on which.

## 1. The boot path

What happens from power-on to the launcher, and what each step needs:

1. Bootloader splash, kernel, init, zygote, system_server. Our boot animation runs from SurfaceFlinger start.
2. system_server starts HOME on every display. Since user 0 has no lock credential, its storage unlocks immediately;
   until then Settings' `FallbackHome` (a blank, direct-boot-aware HOME of priority -1000) is shown for a moment
   unless the launcher itself is direct-boot aware (the launcher module's call).
3. `DEVICE_PROVISIONED` and `USER_SETUP_COMPLETE` are already 1 (seeded into the fresh settings database by
   `HypnosProvisionOverlay`), so nothing setup-related runs.
4. The launcher is the only HOME left: it opens on the top display with no chooser. The bottom display, which supports a HOME
   (`isHomeSupported="true"` in odin2thor `configs/display/display_settings.xml`), gets the launcher's `SECONDARY_HOME`.
5. WindowManager waits for the windows to draw, asks the boot animation to stop, enables the screen and input
   (`wm_boot_animation_done`), then ActivityManager sets `sys.boot_completed`.

### Boot-path audit of the merged product (every step HypnOS adds or removes)

Read from the merged tree (hypnos.mk inherits gaming/{launcher,cocoon,navkeys,strip,home-boot,thormenu,parity,perf,
gamemode,bench}.mk). "Critical" = between init and the launcher's first frame on the top panel (and the bottom panel's
SECONDARY_HOME, which starts in the same `startHomeOnAllDisplays` pass).

| # | Step | Where | When it runs | Critical? |
|---|---|---|---|---|
| 1 | `on property:persist.hypnos.navbar=*` -> `setprop qemu.hw.mainkeys` | init.hypnos-homeboot.rc | when init queues property triggers (late-init) and when the value changes; before zygote | on the path, ~0 ms (one setprop) |
| 2 | `on boot`: zram `comp_algorithm` from `ro.hypnos.perf.zram_comp`; MGLRU on `persist.hypnos.perf.mglru` | android/perf/init/init.hypnos.perf.rc | `boot` trigger | on the path, ~0 ms. Ordering risk (perf area): `comp_algorithm` can only be written before the zram device is sized; if the vendor's `swapon_all` ran earlier the write fails harmlessly and lz4 is not applied. **Unverified** |
| 3 | `hypnos-hwd` (class main, priority -4) | android/system/hwd/hypnos-hwd.rc | `class_start main`, in parallel with zygote | not waited for by anything; competes for CPU only (small) |
| 4 | `stop vendor.diag-router` | android/product/strip/vendor (only with `HYPNOS_STRIP_VENDOR`) | `sys.boot_completed=1` | after Home: no |
| 5 | Removed: LineageSetupWizard, Launcher3*, Provision (strip) | strip | - | removes the wizard and the chooser from the path |
| 6 | Provisioned by default (`HypnosProvisionOverlay`) | strip | settings DB creation on first boot | removes the "setup in progress" block on Home |
| 7 | Boot animation `hypnos-bootanimation.zip` | homeboot | from SurfaceFlinger start until WM asks it to stop | on the path; stops within one 100 ms frame instead of LineageOS's ~3.5 s `c` part |
| 8 | `enable_home_delay` DISABLED, READ_ONLY (release config) | homeboot/release | build time | removes a possible 15 s hold before the first Home |
| 9 | `config_checkWallpaperAtBoot` false, no keyguard | homeboot overlays | screen enable | removes two waits |
| 10 | FallbackHome (Settings) until user 0 unlocks | AOSP | first HOME start | on the path for one or two frames: neither launcher is `directBootAware`; with no credential the unlock follows at once |
| 11 | The launcher starts (process + first frame of both activities) | launcher / cocoon | after unlock | **the** critical step. HypnosLauncher is `android:persistent="true"` (privileged, so honoured), which also makes AMS start its process at unlock; it is not dexpreopted (`dex_preopt: enabled: false` in its Android.bp) and mostly native. Cocoon is speed-compiled (cocoon.mk and `HYPNOS_PERF_SPEED_APPS`) |
| 12 | `CocoonSetup` grants (Cocoon mode only) | android/cocoon/setup | `LOCKED_BOOT_COMPLETED`, again at `BOOT_COMPLETED` | after Home: both broadcasts are sent from `finishBooting` / unlock, after the boot animation has stopped. The first Cocoon frame can therefore run before its grants on the very first boot (Cocoon's area; its receiver comment says so) |
| 13 | `HypnosGameSetup` emulator installs | android/gaming/setup | `BOOT_COMPLETED` -> a low-priority job a minute later | after Home: no. On the first boot it installs and dexopts APKs in the background for a while, which competes with the first game launch (and with the optional first run) |
| 14 | PinnerService pins the HOME app's APK (60 MB, `config_pinnerHomePinBytes`) and ThorMenu / SystemUI (perf overlay) | AOSP + perf | async on PinnerService's thread at start / unlock | not waited for; some I/O during boot |
| 15 | ThorMenu, navkeys overlays, parity/bench | thormenu, navkeys, parity, bench | ThorMenu has no boot receiver; RROs are resolved at package scan | no |

**Blocking finding (not my area: launcher / integration).** The default `HYPNOS_LAUNCHER=hypnos` installs no HOME
app at all in the merged tree: `gaming/launcher.mk` is still the empty placeholder, and `android/launcher/Android.bp`
is renamed `Android.bp.disabled` (its README still says Cocoon is the ROM's only launcher). With Launcher3 and the
wizard stripped, a default build would boot to Settings' FallbackHome and stay there (a blank screen that waits for a
real HOME). Until launcher.mk adds `HypnosLauncher` (with its Android.bp re-enabled and the APK in `prebuilt/`), only
`HYPNOS_LAUNCHER=cocoon` boots to a launcher. `tools/gaming-lineage/check-product.sh` reports this as
"HYPNOS_LAUNCHER=hypnos needs the HOME app HypnosLauncher installed".

### First run: no wizard, and why

Decision: **no setup wizard, and nothing before Home.** (The launcher shows five pages of its own once Home is up:
`firstrun.md`. They are not part of the boot and this section's reasoning is unchanged by them.) The device is provisioned from the first boot by exactly one mechanism,
the strip's `HypnosProvisionOverlay` (`android/product/strip/provision`: `def_device_provisioned`,
`def_user_setup_complete` = true, fwb `packages/SettingsProvider/res/values/defaults.xml`, loaded by
`DatabaseHelper.loadGlobalSettings` / `loadSecureSettings`). LineageSetupWizard is removed, and AOSP's Provision does
not come back with it (the build collects overrides from the unfiltered package list, so the wizard's
`overrides: ["Provision"]` still applies; the strip's finding).

- Why provisioning matters even without a wizard: `PhoneWindowManager.startDockOrHome()` returns early with "Not going
  home because user setup is in progress" while `USER_SETUP_COMPLETE` is 0. Home would do nothing.
- Risk: the overlay is the only thing that sets these. If it ever fails to apply, Home is dead on a fresh install; the
  fix from a computer is `adb shell settings put global device_provisioned 1; adb shell settings put secure
  user_setup_complete 1`. Check both on the first boot of every new build.
- What the user loses compared with LineageOS's wizard: the guided language / Wi-Fi / time zone / theme / stats
  screens. Language, Wi-Fi and time zone stay one tap away in Settings; the launcher or the Thor menu should link to them
  (the launcher and Thor-menu parts). LineageOS's stats default is switched back off because nobody would be asked
  (`vendor/lineage` sets `def_stats_collection` true, its wizard asks; `SetupWizardUtils.handleEnableMetrics`).
- Stock parity: AYN's firmware has a first run (Google's). On the **full** edition, Google's setup wizard may come with
  the GApps package set; with `ro.setupwizard.mode=DISABLED` (hypnos.mk) and the device already provisioned it should
  step aside, and the account is added from Settings > Accounts or Play Store. **Unverified** until a full-edition
  build boots. If the owner wants a guided first run back, the switch is to keep LineageSetupWizard (drop it from
  the strip) and drop `HypnosProvisionOverlay`: the wizard
  (HOME priority 9, `packages/apps/SetupWizard/app/src/main/AndroidManifest.xml`) then runs first and ends in the launcher.

### The first run's helper (`HYPNOS_FIRSTRUN=true`, the default)

For the owner's question "can we have a first run without a wizard": yes, and since roadmap R8 it is built and on by
default. The pages, their rules and when they run are in `firstrun.md`; this section is the helper and its interface.
`HYPNOS_FIRSTRUN=false` leaves the helper out, and the launcher then shows no first run.

**Status: only the helper exists.** Neither HypnosLauncher nor ThorMenu calls `org.hypnos.firstrun` yet (no
`FIRSTRUN` permission, no `<queries>` entry, no call in either tree), so `HYPNOS_FIRSTRUN=true` today installs a
provider nothing uses and no first run appears. The pages below are the design the launcher side is to follow.

- **Shape.** No separate wizard and nothing before Home: the device is provisioned exactly as above, the launcher
  starts as usual, and once Home is up it draws its pages in its own style, driven by the pad: language,
  Wi-Fi, time zone, storage card, "You're set". Then it is the normal launcher. Boot time is unchanged; the helper process only
  starts on the launcher's first call.
- **Split.** The launcher owns the UI and the order. The settings writes that need platform permissions are in a
  tiny helper, `HypnosFirstRun` (`android/homeboot/firstrun`): a platform-signed, call()-only ContentProvider on
  /system_ext, with no activity, no boot receiver and no UI. `HYPNOS_FIRSTRUN=true` only adds that module
  (home-boot.mk). The launcher needs no build switch of its own: the helper's presence is the switch
  (`FirstRunActivity.offer` looks for the provider).
- **Why a helper, not the launcher itself.** Changing the system locale (`CHANGE_CONFIGURATION`), the time settings
  (`WRITE_SECURE_SETTINGS`) and formatting a card (`MOUNT_FORMAT_FILESYSTEMS`) are signature/privileged
  permissions, and the locale needs the hidden `LocalePicker`. Keeping them in a 300-line helper keeps them out of a
  launcher that also runs a native core and parses files from the card, and lets Cocoon use the same flow.

#### The interface HypnosLauncher calls

All calls are `ContentResolver.call(Uri.parse("content://org.hypnos.firstrun"), method, arg, extras)` from a
background thread (they are binder calls; `formatCard` and `wifiScan` return at once). Every result Bundle has
`ok` (boolean) and, if false, `error` (String). The caller needs the permission `org.hypnos.permission.FIRSTRUN`
(`signature|privileged`): add `<uses-permission android:name="org.hypnos.permission.FIRSTRUN"/>` to the launcher's
manifest. HypnosLauncher gets it from its platform signature; Cocoon would get it as a privileged app (add it to its
privapp-permissions file). For package visibility add `<queries><provider android:authorities="org.hypnos.firstrun"/></queries>`
(HypnosLauncher already has `QUERY_ALL_PACKAGES`).

| Method | arg / extras | Returns | Notes |
|---|---|---|---|
| `state` | - | `version` (int, 1), `done` (boolean) | HypnosLauncher calls it to learn whether the helper answers; whether the first run was done is the launcher's own record (`firstrun.md`, "When it runs"), and `done` here is for other callers |
| `locales` | - | `locales` (String[], BCP 47 tags the build ships), `current` (String) | The system's own list (`LocalePicker.getSupportedLocales`). Show names with `Locale.forLanguageTag(t).getDisplayName(locale)` |
| `setLocale` | arg = tag, e.g. `de-DE` | - | System locale for every app. The launcher's activity gets a configuration change (`locale` is not in HypnosLauncher's `configChanges`, so it is recreated: save the page index in `onSaveInstanceState`, or add `locale\|layoutDirection` to `configChanges` and reload strings) |
| `wifiState` | - | `enabled` (boolean), `ssid` (String, "" if none) | Poll every 1-2 s on the Wi-Fi page to show "connected" |
| `setWifiEnabled` | arg = `true`/`false` | - | |
| `wifiScan` | - | `ssid` (String[]), `security` (String[]: `open`, `psk`, `sae`, `eap`, `wep`), `level` (int[], 0-4) | Starts a scan and returns the last results; call every ~5 s. Works with location off. Results may repeat an SSID (one per access point): group by SSID, keep the best level |
| `wifiConnect` | extras: `ssid`, `security` (`open`/`psk`/`sae`), `password` | - | Saves and joins like Settings does. `eap`/`wep`: answer `unsupported security`; offer `Settings.Panel.ACTION_WIFI` instead. Then poll `wifiState` |
| `setTimeZone` | arg = Olson id, e.g. `Europe/Berlin` | - | Also turns automatic time zone off (no SIM, so it would not detect one anyway). The list to show: `TimeZone.getAvailableIDs()` or ICU's `TimeZoneNames`; suggest from the chosen locale's country |
| `setAutoTime` | arg = `true`/`false` | - | Network time is on by default; a toggle for players without Wi-Fi |
| `card` | - | `state` = `none` / `mounted` / `checking` / `unmountable` / `unsupported` / `formatting`; with a card: `diskId`, `description`, `size` (bytes); when mounted: `path`, `label`, `fsType`, `uuid` | `mounted`: show the label and free space, nothing to do. `unmountable`/`unsupported`: offer "Erase and format". `none`: "insert a card or skip" |
| `formatCard` | extras: `diskId` (from `card`), `confirm` = true | `state` = `formatting` | ERASES the card, as portable storage (exFAT/FAT, readable by a PC). Set `confirm` only after a screen that names the card (`description`, size) and needs a deliberate press. Poll `card` until `mounted` (seconds to a minute) |
| `finish` | - | - | Marks the first run done (device-protected prefs of the helper). Called last, also when the player skipped every page |

Order the launcher should use: `state` -> language (`locales`, `setLocale`) -> Wi-Fi (`wifiState`, `wifiScan`,
`wifiConnect`; skippable) -> time zone (`setTimeZone`, `setAutoTime`; preselect from the locale) -> card (`card`,
`formatCard` only on an unreadable card) -> `finish`. Every page has Skip; Back goes to the previous page. If any call
throws (helper updated away, permission missing), skip the first run rather than block the launcher.

Testing without the launcher: on a userdebug build, `adb root`, then `adb shell content call --uri
content://org.hypnos.firstrun --method state` (and `--method card`, `--method setTimeZone --arg Europe/Berlin`).
That clears the helper's own record: `adb shell pm clear org.hypnos.firstrun`; starting the launcher's pages again is in
`firstrun.md`.

**Unverified:** the helper was written against lineage-24.0's APIs and never compiled (`LocalePicker`,
`StorageManager.getDisks/getVolumes/partitionPublic`, `DiskInfo`/`VolumeInfo` hidden fields, `WifiManager.connect`).
Whether vold formats a large card as exFAT (needs exfat support in the kernel and `mkfs.exfat`, which gamemode.mk adds)
or vfat is vold's choice.

### No launcher chooser, ever

The chooser (ResolverActivity) only appears when two HOME activities tie for best match with no default. In this
image: the launcher (HypnosLauncher's HOME has priority 2, Cocoon's 0) and Settings' FallbackHome (-1000). Launcher3, Launcher3QuickStep, Launcher3QuickStepGo,
LineageSetupWizard and Provision are not installed (the strip, gaming/strip.mk). The launcher's HOME role default
is the launcher module's. Risk: any app the user installs later that declares HOME brings the chooser back, as on stock Android.

### No lock screen, sleep returns to the game

- `config_disableLockscreenByDefault` = true (fwb `core/res/res/values/config.xml:1527`): `LockPatternUtils.isLockScreenDisabled()`
  returns true for every user unless a secure credential is set, so `KeyguardViewMediator` never shows the keyguard,
  on the first boot as on every wake. The first-boot setting `def_lockscreen_disabled` (android/product/overlay)
  stays as well. A PIN/pattern/password still works if the user sets one. Lost: the insecure "Swipe" lock.
- Power: `config_shortPressOnPowerBehavior` stays 1 (go to sleep, config.xml:1231),
  `config_longPressOnPowerBehavior` stays 5 (LineageOS/AOSP default, config.xml:1165), `config_doublePressOnPowerBehavior`
  stays 0 (config.xml:1240, nothing: no 300 ms wait on a single press). On wake, WindowManager resumes the activity
  that was on top: the game. Its process was never stopped by sleep (activities pause and stop; the process stays).
- Dreams (screensavers) are off (android/product/overlay), so sleep is sleep.

### Rotation

Both panels are portrait panels turned by SurfaceFlinger (`ro.surface_flinger.primary_display_orientation` and
`secondary_display_orientation` = ORIENTATION_90, odin2thor `properties/vendor.prop`), so rotation 0 is landscape.
Rotation is locked there (`def_accelerometer_rotation` false, `def_user_rotation` 0; AOSP's defaults, stated
explicitly). A portrait-only app still turns the screen. To letterbox such apps in landscape instead:
`adb shell wm fixed-to-user-rotation enabled` (WindowManager keeps it). Not made the default: it would also letterbox
the few portrait apps (some launchers' settings, phone-style apps) people expect to rotate.

### The top screen's navigation bar

The controller has Home (102) and Back (158) keys (hardware/ayn `configs/keylayout/Vendor_045e_Product_028e_Version_1234.kl`),
and Android's gesture navigation needs Launcher3QuickStep, which is removed; so the 3-button bar on the top screen only
costs pixels. `persist.hypnos.navbar=hidden` (default) makes init set `qemu.hw.mainkeys=1` before system_server
starts, and `DisplayPolicy` then gives the default display no navigation bar (fwb `DisplayPolicy.java`, constructor:
`config_showNavigationBar`, overridden by `qemu.hw.mainkeys`). `shown` brings it back at the next boot:
`adb shell setprop persist.hypnos.navbar shown && adb reboot` (the Thor menu may offer it: the property is settable by
`platform_app`). The status bar is untouched and the immersive-mode hint is already off (vendor/lineage
`def_immersive_mode_confirmations`). The bottom screen keeps its bar (a secondary display with system decorations
always has one).

Why not a resource overlay: it couldn't be switched back by the user. Why not LineageOS's own switch
(`LineageSettings.System.FORCE_SHOW_NAVBAR`, Settings > System > Buttons): LineageParts only offers it with a
key-disabler HAL (`ButtonSettings.isKeyDisablerSupported`), which the Thor doesn't have.

Edge: in device state 2 (bottom screen only, odin2thor `display_layout_configuration.xml`) the bottom panel becomes the
default display, so the same switch applies to it.

## 2. The Home button

### Which key sends what

| Button | Linux key | Android keycode | Who handles it |
|---|---|---|---|
| Home on the controller | `KEY_HOME` (102) | `HOME` (hardware/ayn keylayout) | PhoneWindowManager: goes home (below). Apps never see it |
| AYN key under the bottom screen | `KEY_F24` (194) on `gpio-keys` | `F24` (fwb `data/keyboards/Generic.kl:216`; no device-specific `gpio-keys.kl` exists in odin2thor, qcs8550-common or hardware/ayn) | not intercepted by PhoneWindowManager: delivered to the focused app; hypnos-hwd reads the device in parallel and opens the Thor menu (the Thor menu, `android/system/hwd/PROTOCOL.md`) |
| Mode/guide on the controller | `BTN_MODE` (316) | `BUTTON_MODE` (hardware/ayn keylayout) | delivered to the game; free for an emulator's menu hotkey (RetroArch's menu toggle, the emulator defaults) |
| Back on the controller | `KEY_BACK` (158) | `BACK` | Android's Back |
| also mapped | 580 / 583 / 591 / 99 | `APP_SWITCH` / `ASSIST` / `DO_NOT_DISTURB` / `SYSRQ` (screenshot) | **unverified** whether physical buttons send these |

The system Home key is deliberately never routed into a game: that is what makes "Home always returns to the launcher"
true in every app. A game or emulator that wants a "menu" button gets `BUTTON_MODE` or `F24`.

### Short press

`DisplayHomeButtonHandler.handleHomeButton` -> `handleShortPressOnHome` -> `launchHomeFromHotKey` ->
`startDockOrHome(displayId)` -> `ActivityTaskManagerInternal.startHomeOnDisplay` (fwb `PhoneWindowManager.java`,
`RootWindowContainer.startHomeOnTaskDisplayArea`). Home is started **on the display the key event belongs to**:
the default display gets the launcher's HOME, the bottom display gets the secondary home (`resolveSecondaryHomeActivity`:
the `SECONDARY_HOME` activity in the *same package* as the current HOME first, else `config_secondaryHomePackage`;
`config_useSystemProvidedLauncherForSecondary` = true forces the config package).

Which display a controller key belongs to: the device has per-display focus (`config_perDisplayFocusEnabled` = true,
hardware/ayn DualScreenFrameworksResCommon; fwb config.xml:2813 default false), so a key without a display goes to the
display that was last touched or focused. LineageOS's AynParts has **Settings > AYN > Display focus** (Free / Primary /
Secondary, `DisplayFocusListPreference` -> `InputManager.addUniqueIdAssociationByDescriptor` for the controller):
- Free (AynParts' default): Home goes home on whichever screen was used last. Touching the launcher's bottom screen and
  pressing Home goes home on the bottom screen and leaves the top game where it is.
- Primary: the controller, Home included, always acts on the top screen. The natural choice while a game is on top.
Keep AynParts in the image (the strip) for this; the launcher can also point users to it (the launcher module).

Home in the bottom screen's own navigation bar always acts on the bottom screen.

On an external (HDMI/DP) display the Home **key** doesn't go home: `startDockOrHome` hands it to the key-gesture
controller as `KEY_GESTURE_TYPE_REJECT_HOME_ON_EXTERNAL_DISPLAY` instead of `startHomeOnDisplay`. See "Dock" below.

### Hold and double tap

On LineageOS these come from **lineage-sdk**, not from fwb: `PhoneWindowManager.updateKeyAssignments()` reads
`org.lineageos.platform.internal.R.integer.config_longPressOnHomeBehavior` / `config_doubleTapOnHomeBehavior`, then the
user's `LineageSettings.System.KEY_HOME_LONG_PRESS_ACTION` / `KEY_HOME_DOUBLE_TAP_ACTION`. fwb's own
`config_longPressOnHomeBehavior` (config.xml:1587) and `config_doubleTapOnHomeBehavior` (:1596) are defined but no
longer read anywhere in the policy code; overlaying them would do nothing.

- Hold Home = **8, LAST_APP** (lineage-sdk default 3, SEARCH = assistant). `ActionUtils.switchToLastApp` brings the most
  recent task that is not the HOME package or SystemUI to the front with `moveTaskToFront`: from the launcher, back into the
  game just left; from a game, to the app before it. No recents UI is involved (Launcher3QuickStep, the recents
  provider, is gone).
- Double tap = **0, NOTHING**, and it must stay so: with any double-tap action, every single Home press waits
  `ViewConfiguration.getDoubleTapTimeout()` (300 ms by default) before going home
  (`DisplayHomeButtonHandler`: "Delay handling home if a double-tap is possible").
- `config_deviceHardwareKeys` = 67 (Home + Back + volume; LineageOS default 64) so Settings > System > Buttons shows
  the Home options and the user can change the above. Wake keys unchanged (64): no controller key wakes the screen.

### The game stays alive behind the launcher

Home starts the launcher's existing task with `FLAG_ACTIVITY_NEW_TASK` (`startHomeOnTaskDisplayArea`); the game's activity is
paused and stopped, never finished, and its process becomes the "previous" app, which lmkd kills only after cached
apps. Resume is instant when the launcher brings the game's task back instead of starting a new one. Conditions:
- "Don't keep activities" stays off (`always_finish_activities`, default 0).
- The launcher relaunches a running game by bringing its task forward (a launch intent with `FLAG_ACTIVITY_NEW_TASK`, no
  `CLEAR_TASK`/`CLEAR_TOP`; the launcher module), and on the top display (`ActivityOptions.setLaunchDisplayId`) when launched from
  the bottom screen, else the game opens on the bottom one.
- Memory pressure is the strip and performance fragments (lmkd tuning, what runs in the background).
- A game that saves and quits in its own `onStop()` will still do so: that is the game, not the system.

### Home-return latency: the path and the budget (targets for the performance part)

The path at lineage-24.0, from the controller's Home button to the launcher's first frame (fwb sources; line
numbers at the commit read on 2026-12-06):

1. **Input.** evdev -> InputReader -> InputDispatcher -> `PhoneWindowManager.interceptKeyBeforeDispatching` ->
   `DisplayHomeButtonHandler.handleHomeButton` (PhoneWindowManager.java:2434). Home acts on **key up**, not key down:
   the time the button is held is part of what the player feels (typically 50-120 ms) and no setting changes it.
2. **Double-tap wait.** Skipped: with `config_doubleTapOnHomeBehavior` = 0 (our lineage-sdk overlay) the handler
   posts at once (:2475 "Delay handling home if a double-tap is possible" -> `postDelayed(..., getDoubleTapTimeout())`,
   300 ms, only when a double-tap action is set). A user who sets one in Settings > Buttons adds 300 ms to every Home.
3. **Policy.** `handleShortPressOnHome` (:2155; dream check, no dreams here) -> `launchHomeFromHotKey` (:4846; keyguard
   check, nothing to do without a keyguard; the Recents branch is never taken, there is no recents UI) ->
   `startDockOrHome` (:7083): `stopAppSwitches()`, `sendCloseSystemWindows("homekey")` (collapses the shade or a
   dialog), `isUserSetupComplete()` (1, provisioned), no dock intent, then
   `ActivityTaskManagerInternal.startHomeOnDisplay` for the key's display. An external display gets
   `KEY_GESTURE_TYPE_REJECT_HOME_ON_EXTERNAL_DISPLAY` instead.
4. **WindowManager.** `RootWindowContainer.startHomeOnTaskDisplayArea` (:1442): resolve the HOME activity,
   `shouldDelayHomeLaunch` (false: flag pinned off), `ActivityStartController.startHomeActivity` (:167):
   `ACTIVITY_TYPE_HOME`, fullscreen, `FLAG_ACTIVITY_NEW_TASK`. The launcher's task already exists (singleTask), so this
   is a **move to front plus `onNewIntent`**, a `TRANSIT_TO_FRONT` shell transition, not a new activity.
5. **Pause and resume.** The game's activity is paused, then stopped. HypnosLauncher's HomeActivity has
   `resumeWhilePausing="true"`, so it resumes without waiting for the game's `onPause` (otherwise up to
   `PAUSE_TIMEOUT` = 500 ms, ActivityRecord.java:411, behind a slow game). Then `onRestart`/`onStart`/`onNewIntent`/
   `onResume` in the launcher's process, which is already running (warm).
6. **First frame.** The launcher's window becomes visible; its SurfaceView gets a surface again and the core draws a
   full frame. The transition starts once the launcher's window has drawn.
7. **Animation.** Shell's DefaultTransitionHandler plays `taskToFrontEnterAnimation` = `@anim/task_open_enter`
   (styles.xml:110; TransitionAnimationHelper `type == TRANSIT_TO_FRONT`): the launcher slides in from the right
   (`translateX` 105% -> 0, 500 ms, `fast_out_extra_slow_in`), scaled by `transition_animation_scale`.

Our settings on this path:

| Setting | Where | Effect on Home |
|---|---|---|
| Double tap on Home = nothing | homeboot LineageSDK overlay | removes a 300 ms wait on every press |
| `def_window_transition_scale` = 50% (AOSP 100%), `def_window_animation_scale` = 50% | android/product/overlay/HypnosSettingsProvider | the slide-in takes 250 ms instead of 500 ms. Scale 0 (Developer options) removes it: the launcher is shown settled in its first frame |
| `config_enableAppLaunchBlur` = false | perf overlay (HypnosPerfFrameworks) | no blur rendered during app launches. Expected 0 ms on Home: the Home return is a plain task-to-front transition, not an app-launch animation. Its gain is GPU headroom while launching a game. Where exactly the flag is read was not traced (**unverified**) |
| `persist.sysui.disableBlur=true` | perf.mk | no blur behind the shade; only matters if the shade is open when Home is pressed (`sendCloseSystemWindows` collapses it) |
| Launcher kept alive | HypnosLauncher `android:persistent="true"` (privileged app); Cocoon: HOME adj, never cached | the launcher is always warm; a cold start (process killed) would add 300-800 ms |
| PinnerService pins the HOME APK (`config_pinnerHomePinBytes`, 60 MB, default) | AOSP, kept by the perf overlay | its pages never leave RAM; HypnosLauncher's `libhypnos.so` is mapped from the APK (`extractNativeLibs=false`), so the native core is pinned too |
| `ThemeHomeDelay` off | homeboot release config | affects only the first Home after boot (holds of up to 15 s), not later returns |
| `config_perDisplayFocusEnabled` / AynParts display focus | hardware/ayn, AynParts | which display's Home runs; no latency effect |

Expected budget from **key up** (estimates from the path above, for a warm launcher on SM8550 at 120 Hz; **not
measured**):

| Stage | Budget (ms) | What would break it |
|---|---|---|
| 1. Input dispatch to the policy | 1-3 | a stuck input pipeline (an app not consuming keys does not matter: Home is handled before dispatch) |
| 2. Double-tap wait | 0 | a double-tap action set by the user (+300) |
| 3. Policy to `startHomeOnDisplay` (binder, settings read, close system windows) | 2-5 | |
| 4. Start/move-to-front in WindowManager (global lock) | 3-10 | lock contention from a game starting activities |
| 5. Launcher resume (`onNewIntent`, `onResume`) | 5-15 | work done in `onNewIntent`/`onResume` on the main thread; without `resumeWhilePausing`, a slow game `onPause` (up to 500) |
| 6. First frame drawn and presented (surface back, one full core frame, SurfaceFlinger latch) | 15-35 | a full re-layout or texture upload on resume; the GPU still busy with the game's last frames |
| **Key up to first launcher frame** | **~30-70** | cold process: +300-800 |
| 7. Slide-in animation to settled (at our 50% scale) | +250 | 0 with animations off; 500 at the AOSP default |

Targets I suggest for the performance part: key up -> first launcher pixel <= 80 ms (p90), key up -> settled <=
350 ms with our animation scale. How to measure: a Perfetto trace with `input`, `wm`, `view` and `gfx` categories
(InputDispatcher's HOME key-up event to the first SurfaceFlinger frame that contains the launcher's layer), or
`adb shell getevent -lt` next to `logcat -b events` (`wm_set_resumed_activity`, `wm_on_resume_called`). A hot
task-to-front does not always produce an `ActivityTaskManager: Displayed` line, so `boot-markers.sh` is for the boot,
not for Home.

Possible further cut (not done; the performance part's call): a faster or cross-fade `task_open_enter` /
`task_open_exit` through a framework RRO (anim resources can be overlaid), or `transition_animation_scale` 0 by
default.

## 3. Boot time

| Change | Effect |
|---|---|
| Boot animation: an intro `p` part played once, then a looping `f` part that fades out over 8 frames, at 60 fps (`ro.product.bootanim.file=hypnos-bootanimation.zip`, `BootAnimation.cpp findBootAnimationFile`; property labelled `bootanim_config_prop` in system/sepolicy) | LineageOS's animation ends with a `c` part (play to completion) of 210 frames at 60 fps (`vendor/lineage/bootanimation/desc.txt`, `bootanimation.tar`): 3.5 s **after** the system is ready, during which `WindowManagerService.performEnableScreen` keeps input off (`checkBootAnimationCompleteLocked` polls until the `bootanim` service has stopped) and `sys.boot_completed` waits (`bootAnimationComplete` -> `finishBooting`). Ours stops at the next frame (`BootAnimation::playAnimation`: an endless part without fade breaks as soon as exit is pending). Expected saving: up to ~4.5 s (the `c` part plus finishing the current loop of part1) to the first usable frame. **Unmeasured.** |
| `HYPNOS_BOOTANIMATION=none` | `debug.sf.nobootanimation=1`: bootanimation exits at once (`BootAnimationUtil.cpp bootAnimationDisabled`); black screens until the launcher draws. Saves the animation's own CPU/GPU time (small) |
| `config_checkWallpaperAtBoot` = false (config.xml:2052) | WindowManager doesn't hold the first frame for a wallpaper window (`DisplayContent.shouldWaitForSystemDecorWindowsOnBoot`) |
| No setup wizard, provisioned (the strip's overlay) | the first boot goes straight to HOME |
| No keyguard | no keyguard window to draw before the screen is enabled |

The animation itself moves the way Android 17 does: Material 3 Expressive springs (the same {damping ratio,
stiffness} tokens as the launcher) and the shape morphing of Material 3's loading indicator (Compose Material 3
`LoadingIndicator.kt`: a morph every 650 ms on a (0.6, 200) spring, a quarter turn per morph, a slow turn overall).
- `part0`, once, 1 s: the mark pops in on the fast spatial spring and turns into place, its outline settling from a
  soft burst into the cookie; the spiral draws itself, the pupil pops, and the wordmark fades in and rises.
- `part1`, looped, 3.25 s: the cookie morphs through soft burst, pentagon, sunny and 4-sided cookie back to itself,
  the spiral turning with it; two whole turns a loop, so the loop has no seam.

Both parts stop at the next frame once boot completes (lineage-24.0's `BootAnimation::shouldStopPlayingPart` is
checked before every frame of a `p` or `f` part, whatever its count); the loop then fades out over 8 frames (133 ms)
instead of cutting to black. 480x480 at 60 fps, 255 frames, 16-colour palette PNGs, about 2 MB, one read from
/product. Each part has a `trim.txt`, so each frame is stored and uploaded only as large as what it draws: the loop's
textures, which BootAnimation keeps until it ends, come to about 73 MB (180 MB untrimmed), freed before Home draws.
The launcher's entrance then brings its own mark in first, where this one was, and flies it to the bar.
Only this file is in the image: the module overrides LineageOS's `bootanimation.zip` (vendor/lineage/config/common.mk)
and its `bootanimation-dark.zip` link, so they are not installed (`HYPNOS_BOOTANIMATION=lineage` leaves ours out and
theirs in). `check-product.sh` reports an error if both would be installed, or if `ro.product.bootanim.file` names a
file no installed module provides. **Unverified on a real build**: confirm with `ls /product/media` on the Thor.
`android/homeboot/bootanimation/make-bootanimation.py --hypnos` regenerates the frames from
`branding/hypnos/make-logo.py`; without `--hypnos` it still draws the plain bar (violet), and `--logo FILE` puts a
picture above it.

Orientation follows SurfaceFlinger's panel rotation (as LineageOS's landscape-shaped animation does). Whether it also
shows on the bottom panel depends on `com.android.graphics.bootanimation.flags.multidisplay`, which LineageOS enables
only when the device sets the Soong variable `bootanimation.multidisplay` (vendor/lineage
`release/aconfig/cp2a/com.android.graphics.bootanimation.flags/Android.bp`); odin2thor's `device.mk` doesn't, so expect
the top panel only. **Unverified** on the Thor: if it appears sideways, set `ro.bootanim.set_orientation_<display id>`.

### ThemeHomeDelay: what it waits for, and why it is pinned off

Android 17 can hold the first Home launch until SystemUI has applied its colour theme:

- **The hold.** `RootWindowContainer.startHomeOnTaskDisplayArea` returns without starting Home while
  `ActivityManagerInternal.shouldDelayHomeLaunch(userId)` is true. That is the case while `isHomeLaunchDelayable()` and
  the user isn't in `mThemeOverlayReadyUsers` (fwb `ActivityManagerService`).
  - `isHomeLaunchDelayable()` = `com.android.systemui.shared.enable_home_delay`, and not `android.server.enable_theme_service`,
    and not automotive, TV or watch.
  - `scheduleHomeTimeout()` releases it after `HOME_LAUNCH_TIMEOUT_MS` = 15000 ms.
- **The release.** SystemUI's `ThemeOverlayController.start()` reads the wallpaper colours on a background thread.
  - It then runs `reevaluateSystemTheme()`, then `updateThemeOverlays()`, then `ThemeOverlayApplier.applyCurrentUserOverlays()`.
  - That commits an `OverlayManager` transaction (the Monet palettes, accent, the LineageOS black theme).
  - Its completion callback calls `ActivityManager.setThemeOverlayReady(user)`, which starts Home on all displays.
- **A trap in that path.** `reevaluateSystemTheme(forceReload=false)` returns early when the seed colour equals the previous one.
  - The previous colour starts as `Color.TRANSPARENT`, and with no wallpaper colours (null) the seed is also `TRANSPARENT`.
  - `forceReload` is only true on the first boot of a new build (`shouldForceReloadForVersion`: `ro.build.date.utc` vs the stored palette version).
  - So with the wallpaper service off (`HypnosFrameworksAggressive`: `config_enableWallpaperService` = false) and the delay on,
    every later boot would never report ready and **Home would wait the full 15 s**.
- **The flag's value at lineage-24.0.**
  - The flag is declared in frameworks/libs/systemui `aconfig/systemui.aconfig` (container "system", not fixed read-only).
  - No release sets a value for it: neither build/release at `android-17.0.0_r1` (the AOSP tag in LineageOS's manifest), in any
    release directory, nor `vendor/lineage/release/aconfig/cp2a`. LineageOS builds release `cp2a` (`vendor/lineage/vars/aosp_target_release`).
  - So the flag is DISABLED but READ_WRITE: off at build time, but a device_config value in namespace `systemui` (for example
    from Google services on the full edition) could switch it on at runtime.
  - `android.server.enable_theme_service`, the replacement that skips the hold, is ENABLED only in `trunk_staging`, not in cp2a.
- **The fix (least invasive).**
  - Pin `enable_home_delay` to DISABLED, READ_ONLY, through a release-config contribution: `android/homeboot/release`,
    registered with `PRODUCT_RELEASE_CONFIG_MAPS` in home-boot.mk.
  - This is the mechanism `build/make/core/release_config.mk` offers products. It is the same layout as
    `vendor/lineage/release`, which pins other SystemUI flags the same way.
  - Effect: `isHomeLaunchDelayable()` is a constant false, Home starts as soon as the system is ready, and no runtime
    value can bring the 15 s hold back.
  - SystemUI still applies its theme, just not on Home's critical path.
  - A fixed preset colour (`THEME_CUSTOMIZATION_OVERLAY_PACKAGES`) would only shorten the hold, not remove it, and is
    not needed with the flag off.
- **Unverified.** The release-config tool must accept this contribution (two maps naming "cp2a"; LineageOS's own map
  does the same on top of AOSP's), and the build must merge the value set into `RELEASE_ACONFIG_VALUE_SETS`. Confirm
  with `printflags | grep enable_home_delay` on a build. On the Thor, `boot-markers.sh` must print
  "ThemeHomeDelay off".

### Dock (HDMI/DP): what puts the launcher on the external display

Read at lineage-24.0 (fwb `services/core/java/com/android/server/display` and `.../wm`). Release values come from
build/release at android-17.0.0_r1, cp1a, which cp2a inherits.

1. **The external display starts disabled.**
   - `ExternalDisplayPolicy.handleExternalDisplayConnectedLocked` turns it off and waits for the user to accept
     SystemUI's connected-display prompt.
   - It skips the prompt only if the display is enabled in the device-state layout, or with
     `persist.sys.display.enable_on_connect.external=true` on userdebug and eng builds (`shouldAutoEnable`).
   - The property is the opt-in `HYPNOS_DOCK_HOME=true` in home-boot.mk.
2. **Extended, not mirrored, by default.**
   - `enable_display_content_mode_management` is ENABLED and READ_ONLY in cp1a, inherited by cp2a.
   - `LocalDisplayAdapter` gives a public external display `FLAG_ALLOWS_CONTENT_MODE_SWITCH`.
     `config_localDisplaysMirrorContent` (config.xml:3543; false on the Thor through hardware/ayn) applies to internal
     displays only (`shouldOwnContentOnly`).
   - The content mode follows `Settings.Secure.mirror_built_in_display`: 0, the default, means extended
     (`DisplayManagerService`, `setCanHostTasksLocked(!mMirrorBuiltInDisplay)`).
   - `DisplayContent.updateContentMode` then calls `DisplayWindowSettings.setShouldShowSystemDecorsLocked(true)`.
     That starts system decorations and the secondary home on the display, through
     `RootWindowContainer.startSystemDecorations`.
   - The home comes from `resolveSecondaryHomeActivity`, i.e. the launcher's `SECONDARY_HOME`, so the launcher appears on the TV
     with no overlay at all.
   - `mirror_built_in_display` has no SettingsProvider default: it is `@SuppressLint("NoSettingsProvider")` in
     `Settings.java`, and 0 when unset.
3. **Settings that do NOT matter here.**
   - `config_supportsSystemDecorsOnSecondaryDisplays` (config.xml:4893, true) is not read by WindowManager's sources
     at this tag.
   - The developer option `Settings.Global.DEVELOPMENT_FORCE_DESKTOP_MODE_ON_EXTERNAL_DISPLAYS` (force desktop mode) is
     ignored while content-mode management is on (`DisplayContent.isPublicSecondaryDisplayWithDesktopModeForceEnabled`
     returns false).
   - `display_settings.xml` entries (`shouldShowSystemDecors`, `isHomeSupported`) are keyed by display unique id (EDID)
     or by port. A product copy at `/product/etc/display_settings.xml` replaces the vendor one entirely
     (`DisplayWindowSettingsProvider.getVendorSettingsFile`), so it isn't needed for this and isn't shipped.
4. **The Home key on the external display.** It is rejected (see "Short press"). In dock mode, "Home" has to be the launcher's
   own button, or the Thor menu starting the launcher's `SECONDARY_HOME` with `ActivityOptions.setLaunchDisplayId(<external id>)`.
5. **Making the TV the main display with the internal panels off.** A device-state layout can't name an arbitrary TV.
   - Layout `<display>` entries take an `<address>`, a physical display id that includes the monitor's EDID, or a
     `<port>`. For a port alone, `DeviceStateToLayoutMap` builds an address from the port number only, which its own
     comment says should not match real displays.
   - So a DOCKED state can't reliably make the external display the default display, and every layout must keep one
     internal panel as `defaultDisplay`.
   - Practical design: in DOCKED, keep the top panel as the (logical) default display but powered down, or let the
     external display be extended with the launcher's secondary home and launch games there.

### Measuring the boot (for the measurement harness)

`android/homeboot/tools/boot-markers.sh [-s SERIAL] --home <launcher package: org.hypnos.launcher or rip.moth.cocoonshell>` right after a boot prints, in ms since
the kernel started:

| Marker | Source |
|---|---|
| `boot_progress_start`, `_preload_*`, `_system_run`, `_pms_*`, `_ams_ready`, `_enable_screen` | events log (`logcat -b events`); value is uptime ms |
| `ThemeHomeDelay off / released / TIMEOUT` | main log: ActivityManagerService "not delayable" (expected with the pinned flag), SystemUI "ThemeOverlayController ready", or "not responding" (the 15 s hold happened) |
| `home first frame (<launcher>/...)` | main log `ActivityTaskManager: Displayed <component> for user 0: +...` (`ActivityMetricsLogger.logAppDisplayed`); the line's uptime stamp; the secondary home's line follows |
| `wm_boot_animation_done` | events log 31007: animation stopped, screen and input enabled. **This is "usable"** |
| `sys.boot_completed` | `bootstat -p` `boot_complete` (seconds) |

The two numbers to compare stock vs ours: `wm_boot_animation_done` (first moment a button works) and the launcher's first
`Displayed` line. A capture is saved in `./boot-<time>/` and can be re-read with `--from`.

## Verified here, and how

- Every overlaid name exists in its target at lineage-24.0, with the right type: `tests/test-homeboot.sh` with
  `UPSTREAM=<clones>` greps each name in fwb `config.xml`, SettingsProvider `defaults.xml`, lineage-sdk `config.xml` and
  LineageSettingsProvider `defaults.xml`; all XML parses.
- `boot-markers.sh` on a synthetic capture in the upstream log formats (`tests/fixture-boot`; not from a Thor).
- The boot animation: `desc.txt` grammar, no play-to-completion part, frames present, and a stored zip with
  `desc.txt` at its root (made with `zip -0`, standing in for the build's `soong_zip -L 0`).
- `persist.hypnos.navbar`'s policy uses `system_internal_prop` / `set_prop` as defined in system/sepolicy
  `public/te_macros`; `qemu.hw.mainkeys` is labelled in `private/property_contexts`; no neverallow forbids
  `platform_app` (only untrusted apps are barred from setting properties).

## Not verified (needs the build tree or a Thor)

- Nothing was built into an image: the genrule (`soong_zip -C/-f/-D`) and `prebuilt_media` with `filename` have not
  been through Soong. tools/gaming-lineage/validate does compile and link the four RROs with the SDK's aapt2, and
  compiles the product sepolicy with the whole lineage-24.0 policy and its neverallows (checkpolicy).
- On a Thor: no keyguard after power off/on; the launcher first with no chooser; the bottom panel's secondary home; Home
  hold = last app; the navigation bar switch; the animation's orientation (and whether the bottom panel shows it); the boot-time saving.
- Which controller buttons physically send 580/583/591/99.
- `HypnosFirstRun`: compiled against stand-ins only; its hidden-API calls and permissions are as read at lineage-24.0.
  The launcher's pages that call it: `firstrun.md`, "Not checked on a device".
- The Home-return budget: estimates from the code path, no trace from a device.
- The full edition's Google setup wizard stepping aside on a provisioned device.

## Agreements with other parts

- The launcher (HypnosLauncher or Cocoon, its module): `SECONDARY_HOME` activity in its own package and
  `config_secondaryHomePackage` set by its own overlay (CocoonFrameworksOverlay does this for Cocoon; HypnosLauncher
  still needs one, and gaming/launcher.mk is still empty: see the boot-path audit); relaunch running games by bringing
  their task forward; launch on the top display from the bottom screen; keep `onNewIntent`/`onResume` light (Home
  budget); optionally `directBootAware` to skip FallbackHome; with `HYPNOS_FIRSTRUN=true` (the default), the first run
  through `org.hypnos.firstrun` (interface above; done: `firstrun.md`), otherwise no first run.
- Thor menu: the AYN key (`F24`) is never intercepted by the system; the menu may offer
  `persist.hypnos.navbar` (needs `platform_app` signing) and the display-focus choice.
- Strip (gaming/strip.mk): owns provisioning (`HypnosProvisionOverlay`, the only mechanism); keep AynParts (display focus);
  LineageSetupWizard stays removed unless the guided first run is wanted.
- Measurements: the boot markers above (`boot-markers.sh`); the Home-return budget and targets in section 2.
- RetroArch defaults: bind the menu toggle to `BUTTON_MODE` (or `F24`), never to Home.
