# Boot straight into Cocoon, the Home button, the first run

**Status: written and host-tested, not built, not booted.** Nothing here has run on a Thor or been through a
LineageOS build. Upstream facts were read from shallow clones of the lineage-24.0 branches on 2026-12-06:
`LineageOS/android_frameworks_base` (commit a50a09ec, sparse), `android_lineage-sdk`, `android_packages_apps_LineageParts`,
`android_packages_apps_SetupWizard`, `android_vendor_lineage`, `android_system_sepolicy`, `android_device_lineage_sepolicy`,
`android_device_ayn_odin2thor`, `android_device_ayn_qcs8550-common`, `android_hardware_ayn`, and AOSP's
`platform/packages/apps/Provision` (main; LineageOS doesn't fork it on 24.0). "fwb" below is frameworks/base.

What this part adds (all under `android/homeboot/`, pulled in by `android/product/gaming/home-boot.mk`):

| Module | What |
|---|---|
| `BananaHomeBootFrameworksOverlay` | no keyguard from the framework side; don't wait for the wallpaper at boot |
| `BananaHomeBootSettingsProviderOverlay` | rotation locked to landscape (provisioning is the strip's `BananaProvisionOverlay`) |
| `BananaHomeBootLineageSDKOverlay` | Home key: hold = last app, double tap = nothing; the pad's Home/Back keys declared |
| `BananaHomeBootLineageSettingsOverlay` | LineageOS stats off (nobody is asked, there is no wizard) |
| `banana-bootanimation.zip` + `ro.product.bootanim.file` | a boot animation that stops within 100 ms of the system being ready |
| `release/` (release-config contribution) | `enable_home_delay` pinned off, read-only: Home never waits for SystemUI's theme |
| `BANANA_DOCK_HOME=true` (opt-in) | an external display turns on without the consent prompt (userdebug/eng), Cocoon's secondary home appears on it |
| `init.banana-homeboot.rc` + `sepolicy/private` | `persist.banana.navbar`: the top screen's navigation bar, hidden by default |
| `tools/boot-markers.sh` | prints the boot's milestones from a Thor's logs (for the measurements) |
| `tests/test-homeboot.sh` | host tests for the above |

## 1. The boot path

What happens from power-on to Cocoon, and what each step needs:

1. Bootloader splash, kernel, init, zygote, system_server. Our boot animation runs from SurfaceFlinger start.
2. system_server starts HOME on every display. Since user 0 has no lock credential, its storage unlocks immediately;
   until then Settings' `FallbackHome` (a blank, direct-boot-aware HOME of priority -1000) is shown for a moment
   unless Cocoon itself is direct-boot aware (the Cocoon module's call).
3. `DEVICE_PROVISIONED` and `USER_SETUP_COMPLETE` are already 1 (seeded into the fresh settings database by
   `BananaProvisionOverlay`), so nothing setup-related runs.
4. Cocoon is the only HOME left: it opens on the top display with no chooser. The bottom display, which supports a HOME
   (`isHomeSupported="true"` in odin2thor `configs/display/display_settings.xml`), gets Cocoon's `SECONDARY_HOME`.
5. WindowManager waits for the windows to draw, asks the boot animation to stop, enables the screen and input
   (`wm_boot_animation_done`), then ActivityManager sets `sys.boot_completed`.

### First run: none, and why

Decision: **no first-run screens.** The device is provisioned from the first boot by exactly one mechanism,
the strip's `BananaProvisionOverlay` (`android/product/strip/provision`: `def_device_provisioned`,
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
  screens. Language, Wi-Fi and time zone stay one tap away in Settings; Cocoon or the Thor menu should link to them
  (the Cocoon and Thor-menu parts). LineageOS's stats default is switched back off because nobody would be asked
  (`vendor/lineage` sets `def_stats_collection` true, its wizard asks; `SetupWizardUtils.handleEnableMetrics`).
- Stock parity: AYN's firmware has a first run (Google's). On the **full** edition, Google's setup wizard may come with
  the GApps package set; with `ro.setupwizard.mode=DISABLED` (banana.mk) and the device already provisioned it should
  step aside, and the account is added from Settings > Accounts or Play Store. **Unverified** until a full-edition
  build boots. If the owner wants a guided first run back, the switch is to keep LineageSetupWizard (drop it from
  the strip) and drop `BananaProvisionOverlay`: the wizard
  (HOME priority 9, `packages/apps/SetupWizard/app/src/main/AndroidManifest.xml`) then runs first and ends in Cocoon.

### No launcher chooser, ever

The chooser (ResolverActivity) only appears when two HOME activities tie for best match with no default. In this
image: Cocoon (priority 0) and Settings' FallbackHome (-1000). Launcher3, Launcher3QuickStep, Launcher3QuickStepGo,
LineageSetupWizard and Provision are not installed (the strip, gaming/strip.mk). Cocoon's HOME role default
is the Cocoon module's. Risk: any app the user installs later that declares HOME brings the chooser back, as on stock Android.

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
costs pixels. `persist.banana.navbar=hidden` (default) makes init set `qemu.hw.mainkeys=1` before system_server
starts, and `DisplayPolicy` then gives the default display no navigation bar (fwb `DisplayPolicy.java`, constructor:
`config_showNavigationBar`, overridden by `qemu.hw.mainkeys`). `shown` brings it back at the next boot:
`adb shell setprop persist.banana.navbar shown && adb reboot` (the Thor menu may offer it: the property is settable by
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
| AYN key under the bottom screen | `KEY_F24` (194) on `gpio-keys` | `F24` (fwb `data/keyboards/Generic.kl:216`; no device-specific `gpio-keys.kl` exists in odin2thor, qcs8550-common or hardware/ayn) | not intercepted by PhoneWindowManager: delivered to the focused app; banana-hwd reads the device in parallel and opens the Thor menu (the Thor menu, `android/system/hwd/PROTOCOL.md`) |
| Mode/guide on the controller | `BTN_MODE` (316) | `BUTTON_MODE` (hardware/ayn keylayout) | delivered to the game; free for an emulator's menu hotkey (RetroArch's menu toggle, the emulator defaults) |
| Back on the controller | `KEY_BACK` (158) | `BACK` | Android's Back |
| also mapped | 580 / 583 / 591 / 99 | `APP_SWITCH` / `ASSIST` / `DO_NOT_DISTURB` / `SYSRQ` (screenshot) | **unverified** whether physical buttons send these |

The system Home key is deliberately never routed into a game: that is what makes "Home always returns to Cocoon"
true in every app. A game or emulator that wants a "menu" button gets `BUTTON_MODE` or `F24`.

### Short press

`DisplayHomeButtonHandler.handleHomeButton` -> `handleShortPressOnHome` -> `launchHomeFromHotKey` ->
`startDockOrHome(displayId)` -> `ActivityTaskManagerInternal.startHomeOnDisplay` (fwb `PhoneWindowManager.java`,
`RootWindowContainer.startHomeOnTaskDisplayArea`). Home is started **on the display the key event belongs to**:
the default display gets Cocoon's HOME, the bottom display gets the secondary home (`resolveSecondaryHomeActivity`:
the `SECONDARY_HOME` activity in the *same package* as the current HOME first, else `config_secondaryHomePackage`;
`config_useSystemProvidedLauncherForSecondary` = true forces the config package).

Which display a controller key belongs to: the device has per-display focus (`config_perDisplayFocusEnabled` = true,
hardware/ayn DualScreenFrameworksResCommon; fwb config.xml:2813 default false), so a key without a display goes to the
display that was last touched or focused. LineageOS's AynParts has **Settings > AYN > Display focus** (Free / Primary /
Secondary, `DisplayFocusListPreference` -> `InputManager.addUniqueIdAssociationByDescriptor` for the controller):
- Free (AynParts' default): Home goes home on whichever screen was used last. Touching Cocoon's bottom screen and
  pressing Home goes home on the bottom screen and leaves the top game where it is.
- Primary: the controller, Home included, always acts on the top screen. The natural choice while a game is on top.
Keep AynParts in the image (the strip) for this; Cocoon can also point users to it (the Cocoon module).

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
  recent task that is not the HOME package or SystemUI to the front with `moveTaskToFront`: from Cocoon, back into the
  game just left; from a game, to the app before it. No recents UI is involved (Launcher3QuickStep, the recents
  provider, is gone).
- Double tap = **0, NOTHING**, and it must stay so: with any double-tap action, every single Home press waits
  `ViewConfiguration.getDoubleTapTimeout()` (300 ms by default) before going home
  (`DisplayHomeButtonHandler`: "Delay handling home if a double-tap is possible").
- `config_deviceHardwareKeys` = 67 (Home + Back + volume; LineageOS default 64) so Settings > System > Buttons shows
  the Home options and the user can change the above. Wake keys unchanged (64): no controller key wakes the screen.

### The game stays alive behind Cocoon

Home starts Cocoon's existing task with `FLAG_ACTIVITY_NEW_TASK` (`startHomeOnTaskDisplayArea`); the game's activity is
paused and stopped, never finished, and its process becomes the "previous" app, which lmkd kills only after cached
apps. Resume is instant when Cocoon brings the game's task back instead of starting a new one. Conditions:
- "Don't keep activities" stays off (`always_finish_activities`, default 0).
- Cocoon relaunches a running game by bringing its task forward (a launch intent with `FLAG_ACTIVITY_NEW_TASK`, no
  `CLEAR_TASK`/`CLEAR_TOP`; the Cocoon module), and on the top display (`ActivityOptions.setLaunchDisplayId`) when launched from
  the bottom screen, else the game opens on the bottom one.
- Memory pressure is the strip and performance fragments (lmkd tuning, what runs in the background).
- A game that saves and quits in its own `onStop()` will still do so: that is the game, not the system.

## 3. Boot time

| Change | Effect |
|---|---|
| Boot animation: one looping `p` part at 10 fps (`ro.product.bootanim.file=banana-bootanimation.zip`, `BootAnimation.cpp findBootAnimationFile`; property labelled `bootanim_config_prop` in system/sepolicy) | LineageOS's animation ends with a `c` part (play to completion) of 210 frames at 60 fps (`vendor/lineage/bootanimation/desc.txt`, `bootanimation.tar`): 3.5 s **after** the system is ready, during which `WindowManagerService.performEnableScreen` keeps input off (`checkBootAnimationCompleteLocked` polls until the `bootanim` service has stopped) and `sys.boot_completed` waits (`bootAnimationComplete` -> `finishBooting`). Ours stops at the next frame (`BootAnimation::playAnimation`: an endless part without fade breaks as soon as exit is pending). Expected saving: up to ~4.5 s (the `c` part plus finishing the current loop of part1) to the first usable frame. **Unmeasured.** |
| `BANANA_BOOTANIMATION=none` | `debug.sf.nobootanimation=1`: bootanimation exits at once (`BootAnimationUtil.cpp bootAnimationDisabled`); black screens until Cocoon draws. Saves the animation's own CPU/GPU time (small) |
| `config_checkWallpaperAtBoot` = false (config.xml:2052) | WindowManager doesn't hold the first frame for a wallpaper window (`DisplayContent.shouldWaitForSystemDecorWindowsOnBoot`) |
| No setup wizard, provisioned (the strip's overlay) | the first boot goes straight to HOME |
| No keyguard | no keyguard window to draw before the screen is enabled |

The animation itself: the BANANAOS wordmark (`ui/assets/overrides/logo@1.6x.png`, scaled 3x) with a sweeping bar,
720x160, 10 frames, 10 KB in all (`android/homeboot/bootanimation/make-bootanimation.py` regenerates them).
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
  - So with the wallpaper service off (`BananaFrameworksAggressive`: `config_enableWallpaperService` = false) and the delay on,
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

### Dock (HDMI/DP): what puts Cocoon on the external display

Read at lineage-24.0 (fwb `services/core/java/com/android/server/display` and `.../wm`). Release values come from
build/release at android-17.0.0_r1, cp1a, which cp2a inherits.

1. **The external display starts disabled.**
   - `ExternalDisplayPolicy.handleExternalDisplayConnectedLocked` turns it off and waits for the user to accept
     SystemUI's connected-display prompt.
   - It skips the prompt only if the display is enabled in the device-state layout, or with
     `persist.sys.display.enable_on_connect.external=true` on userdebug and eng builds (`shouldAutoEnable`).
   - The property is the opt-in `BANANA_DOCK_HOME=true` in home-boot.mk.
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
   - The home comes from `resolveSecondaryHomeActivity`, i.e. Cocoon's `SECONDARY_HOME`, so Cocoon appears on the TV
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
4. **The Home key on the external display.** It is rejected (see "Short press"). In dock mode, "Home" has to be Cocoon's
   own button, or the Thor menu starting Cocoon's `SECONDARY_HOME` with `ActivityOptions.setLaunchDisplayId(<external id>)`.
5. **Making the TV the main display with the internal panels off.** A device-state layout can't name an arbitrary TV.
   - Layout `<display>` entries take an `<address>`, a physical display id that includes the monitor's EDID, or a
     `<port>`. For a port alone, `DeviceStateToLayoutMap` builds an address from the port number only, which its own
     comment says should not match real displays.
   - So a DOCKED state can't reliably make the external display the default display, and every layout must keep one
     internal panel as `defaultDisplay`.
   - Practical design: in DOCKED, keep the top panel as the (logical) default display but powered down, or let the
     external display be extended with Cocoon's secondary home and launch games there.

### Measuring the boot (for the measurement harness)

`android/homeboot/tools/boot-markers.sh [-s SERIAL] --home <cocoon package>` right after a boot prints, in ms since
the kernel started:

| Marker | Source |
|---|---|
| `boot_progress_start`, `_preload_*`, `_system_run`, `_pms_*`, `_ams_ready`, `_enable_screen` | events log (`logcat -b events`); value is uptime ms |
| `ThemeHomeDelay off / released / TIMEOUT` | main log: ActivityManagerService "not delayable" (expected with the pinned flag), SystemUI "ThemeOverlayController ready", or "not responding" (the 15 s hold happened) |
| `home first frame (<cocoon>/...)` | main log `ActivityTaskManager: Displayed <component> for user 0: +...` (`ActivityMetricsLogger.logAppDisplayed`); the line's uptime stamp; the secondary home's line follows |
| `wm_boot_animation_done` | events log 31007: animation stopped, screen and input enabled. **This is "usable"** |
| `sys.boot_completed` | `bootstat -p` `boot_complete` (seconds) |

The two numbers to compare stock vs ours: `wm_boot_animation_done` (first moment a button works) and Cocoon's first
`Displayed` line. A capture is saved in `./boot-<time>/` and can be re-read with `--from`.

## Verified here, and how

- Every overlaid name exists in its target at lineage-24.0, with the right type: `tests/test-homeboot.sh` with
  `UPSTREAM=<clones>` greps each name in fwb `config.xml`, SettingsProvider `defaults.xml`, lineage-sdk `config.xml` and
  LineageSettingsProvider `defaults.xml`; all XML parses.
- `boot-markers.sh` on a synthetic capture in the upstream log formats (`tests/fixture-boot`; not from a Thor).
- The boot animation: `desc.txt` grammar, no play-to-completion part, frames present, and a stored zip with
  `desc.txt` at its root (made with `zip -0`, standing in for the build's `soong_zip -L 0`).
- `persist.banana.navbar`'s policy uses `system_internal_prop` / `set_prop` as defined in system/sepolicy
  `public/te_macros`; `qemu.hw.mainkeys` is labelled in `private/property_contexts`; no neverallow forbids
  `platform_app` (only untrusted apps are barred from setting properties).

## Not verified (needs the build tree or a Thor)

- Nothing was built: the four RROs, the genrule (`soong_zip -C/-f/-D`), `prebuilt_media` with `filename`, and the
  product sepolicy (types declared in `PRODUCT_PRIVATE_SEPOLICY_DIRS`) have not been through Soong or the policy
  compiler. aapt2 was not run.
- On a Thor: no keyguard after power off/on; Cocoon first with no chooser; the bottom panel's secondary home; Home
  hold = last app; the navigation bar switch; the animation's orientation (and whether the bottom panel shows it); the boot-time saving.
- Which controller buttons physically send 580/583/591/99.
- The full edition's Google setup wizard stepping aside on a provisioned device.

## Agreements with other parts

- Cocoon (its module): `SECONDARY_HOME` activity in Cocoon's own package; `config_secondaryHomePackage` = Cocoon's package
  (the existing BananaFrameworks overlay still has a placeholder); relaunch running games by bringing their task
  forward; launch on the top display from the bottom screen; optionally `directBootAware` to skip FallbackHome;
  links to Settings' language / Wi-Fi / date screens for the first run.
- Thor menu: the AYN key (`F24`) is never intercepted by the system; the menu may offer
  `persist.banana.navbar` (needs `platform_app` signing) and the display-focus choice.
- Strip (gaming/strip.mk): owns provisioning (`BananaProvisionOverlay`, the only mechanism); keep AynParts (display focus);
  LineageSetupWizard stays removed unless the guided first run is wanted.
- Measurements: the markers above; `boot-markers.sh`.
- RetroArch defaults: bind the menu toggle to `BUTTON_MODE` (or `F24`), never to Home.
