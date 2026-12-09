# Gaming on the stripped LineageOS for the AYN Thor

The ROM is LineageOS 24 (Android 17) for the Thor (odin2thor), stripped down, then rebuilt for games. This page covers
the gaming half: what the strip must leave alone, what comes back or is added (`android/product/gaming/gamemode.mk`), the
emulators, RetroArch's settings, and per-game hardware profiles (`android/gaming/`).

None of this has run on a Thor. Everything below was checked against the LineageOS lineage-24.0 sources (named per
claim), host-compiled and host-tested where code is involved, or downloaded and inspected (APKs). The last section
lists what still needs a Thor.

## What a gaming Thor needs, and where it comes from

| Capability | Stock Thor (Android 13) | Here | State |
|---|---|---|---|
| Game mode (GameManager) | AOSP's | AOSP's GameManagerService, untouched: a `CATEGORY_GAME` app on top sets the power HAL's `Mode.GAME`, and games get a 120 Hz default frame rate | already there |
| Game Dashboard | none (Google's lives in Play Games on Pixels) | none in AOSP: `config_systemGameService` is empty (frameworks/base core/res/res/values/config.xml). The Thor menu is the in-game overlay | nothing to add |
| Per-game performance | AYN's per-app settings | per-game profiles in hypnos-hwd (below) | **done here**, host-tested |
| GPU driver | Qualcomm's Adreno blobs | the same blobs (LineageOS extracts them); emulators load Turnip themselves | already there |
| Vulkan | Adreno 740 | declared 1.1 by the device; 1.3 on request (below) | switch, **unverified** |
| Pads over USB and Bluetooth | yes | kernel drivers and key layouts present (below) | already there |
| USB host / OTG | yes | `android.hardware.usb.host.xml` (qcs8550-common common.mk) | already there |
| exFAT cards | yes | kernel has it; vold's tools added here | **added** |
| Emulators reaching ROM folders | owner grants per app | all-files access for the frontend and shipped emulators, by signer | **done here** |
| Low-latency audio | yes | low_latency and pro features, AAudio MMAP on (qcs8550-common) | already there |
| Wi-Fi low latency | as Android | as Android (apps ask for it) | as Android |
| Do Not Disturb while playing | AYN's game assistant | a per-game `dnd` key the Thor menu applies; the DND tile | **needs menu** |
| Screen recording | yes | SystemUI's Screen record tile | already there (see tiles) |
| Emulators preinstalled | none | RetroArch, set up for the pad (default); the full set on request | **done here** |

### Game mode, frame rate, ANGLE

Read in frameworks/base (LineageOS lineage-24.0) `services/core/java/com/android/server/app/GameManagerService.java`:
its `MyUidObserver` turns the power HAL's `Mode.GAME` on while an app whose `ApplicationInfo.category` is
`CATEGORY_GAME` is the top app, and gives it the default frame rate
`ro.surface_flinger.game_default_frame_rate_override`, which the device already sets to 120
(device/ayn/odin2thor `properties/vendor.prop`). The emulators shipped here are games to Android: their manifests
(read from the APKs) have `appCategory="game"` (ARMSX2, Azahar, Dolphin, Flycast, GameNative, PPSSPP, ScummVM,
Vita3K) or `isGame="true"` (RetroArch, ARMSX2, GameNative, Vita3K). Nothing is set here: the property is the device's.

ANGLE stays as AOSP has it: in the image (build/make `target/product/base_system.mk`: `libEGL_angle` ...) but not the
default driver (`config_angleForGamesEnabled` false; `angle_default.mk` not inherited). Emulators run faster on the
Adreno driver; a game mode configuration can still switch one app to ANGLE.

### GPU driver

The updatable-driver mechanism (`ro.gfx.driver.0`, a driver APK) needs a driver package Qualcomm publishes for the
device; there is none for the Thor, so nothing is set. Emulators that want Mesa Turnip (Dolphin, Azahar, ARMSX2,
Vita3K, GameNative, Winlator) load it themselves through their own driver pickers; the ROM needs to allow nothing.

### Vulkan

device/ayn/qcs8550-common `common.mk` declares `android.hardware.vulkan.version-1_1`, `level-1`, `compute-0` and
dEQP level 2020-03-01. The Adreno 740 is a Vulkan 1.3 GPU. Some games check the declared feature rather than the
driver. `HYPNOS_VULKAN_1_3=true` copies `frameworks/native/data/etc/android.hardware.vulkan.version-1_3.xml` to
`/product/etc/permissions/`; frameworks/base `SystemConfig.java` (`addFeature`: keeps the highest version) and its
product permission flags allow that. It is off by default because a declaration the driver doesn't back breaks the
games that trust it: first check on a Thor running this build that `adb shell cmd gpu vkjson` reports an
`apiVersion` of 4206592 (1.3.0) or more, then turn it on. The dEQP level is left alone (it is a test claim).

### Pads

Kernel (kernel/ayn/qcs8550, `gki_defconfig` + `vendor/kalama_GKI.config`): `JOYSTICK_XPAD`, `HID_MICROSOFT`,
`HID_PLAYSTATION`, `HID_SONY`, `HID_NINTENDO`, `HID_STEAM`, `HID_WIIMOTE`, `UHID`, `BT_HIDP`, `USB_HIDDEV`, all `=y`.
Key layouts in frameworks/base `data/keyboards`: Xbox (`Vendor_045e_*`), DualShock 4 and DualSense (`Vendor_054c_*`),
Switch Pro (`Vendor_057e_Product_2009`), Steam (`Vendor_28de_Product_1102`), 8BitDo (`Vendor_2dc8_Product_6101`),
plus the generic layout. These come with the framework; the strip must not touch `data/keyboards` (it can't: they are
not packages).

### exFAT

system/vold `fs/Exfat.cpp` mounts exFAT only if `/system/bin/mkfs.exfat` and `/system/bin/fsck.exfat` exist. Neither
build/make `target/product/base_system.mk` nor vendor/lineage `config/common.mk` adds them (LineageOS adds only the
NTFS tools), although LineageOS carries `external/exfatprogs` (manifest `snippets/lineage.xml`) and the sepolicy
labels `fsck.exfat`. Without them a factory-formatted 256 GB or larger card (exFAT) is offered for formatting.
gamemode.mk adds `fsck.exfat` and `mkfs.exfat` (module names read in LineageOS android_external_exfatprogs
`fsck/Android.bp`, `mkfs/Android.bp`).

fsck on a large card can take longer than vold's 45 s fsck timeout; android/patches/system_vold gives exFAT's check
180 s (docs/gaming-lineage/parity.md, `storage.sdcard`).

### Storage for the frontend and the emulators

- A preinstalled system app that asks for `MANAGE_EXTERNAL_STORAGE` has it without a prompt: the permission is
  `signature|appop|preinstalled` (frameworks/base `core/res/AndroidManifest.xml`), and
  `services/permission/.../AppIdPermissionPolicy.kt` grants `isPreInstalled && packageState.isSystem`;
  `Environment.isExternalStorageManager` falls back to the grant when the app-op is default. Cocoon, if preinstalled,
  is covered by this.
- The emulators are installed at first boot as ordinary apps (next section), so they are not "preinstalled".
  HypnosGameSetup gives all-files access (app-op `android:manage_external_storage`, MODE_ALLOWED) and, where an app
  still asks for them, `READ/WRITE_EXTERNAL_STORAGE`, to the apps in `/product/etc/hypnos/gaming/storage-allowlist.conf`
  only, and only when the installed app is signed by a certificate listed there (SHA-256 of each pinned APK's signer,
  read 2026-12-06). Another app taking a listed package name gets nothing. Emulators the owner installs from elsewhere
  ask once, as on any phone.
- Not done: relaxing scoped storage for every app; Android/data stays private to each app (no app can write another's
  since Android 11, system apps included).

### Audio, Wi-Fi, notifications, screen recording

- Audio: qcs8550-common declares `android.hardware.audio.low_latency` and `.pro`, and its vendor.prop enables AAudio
  MMAP (`aaudio.mmap_policy=2`, `aaudio.mmap_exclusive_policy=2`). Nothing to add; setting them again would be a
  duplicate property.
- Wi-Fi low latency: Android enables it for an app holding a `WIFI_MODE_FULL_LOW_LATENCY` lock while it is in front
  (netplay emulators and streaming apps do). Nothing for the ROM to do.
- Do Not Disturb during play: a per-game profile can carry `dnd=on`; hypnos-hwd passes it on in `EVENT profile`, the
  Thor menu applies it with `NotificationManager.setInterruptionFilter` and restores it on `EVENT profile
  none`. The `dnd` tile is in the default tiles.
- Screen recording: SystemUI's Screen record tile. The default tiles (`overlay/HypnosSystemUI`, not owned here) are
  `internet,bt,dnd,rotation,battery`; adding `screenrecord` there is recommended to its owner. The tile is always
  available from the tile editor.

## Emulators

### Which, and how they get on the Thor

The stock Thor ships no emulator (setup guides: it comes with stock Android's apps; owners install emulators,
usually with Obtainium). Cocoon starts installed emulators; its player lists (Cocoon's `android/*.yaml`) include every
one pinned here: RetroArch (`com.retroarch.aarch64`, all its cores), Dolphin, PPSSPP, Flycast, Azahar
(`org.azahar_emu.azahar`), melonDS, Vita3K, ARMSX2, ScummVM, GameNative and Winlator.

`HYPNOS_EMULATORS` (environment, before `breakfast`):

| Value | In the image | Space (on /product, and again on /data once installed) |
|---|---|---|
| `core` (default) | RetroArch, with HypnOS's settings | about 0.18 GB |
| `all` | the eleven below | about 1.3 GB |
| `none` | nothing (as the stock Thor) | 0 |

`HYPNOS_AURORA_STORE=true` adds Aurora Store (for the lite edition, which has no Play Store).

### Why not system apps

Ten of the twelve APKs (all but melonDS and Aurora Store) keep their native libraries compressed
(`extractNativeLibs=true`; checked by reading each zip). Android never extracts the libraries of a bundled system
app: frameworks/base `services/core/java/com/android/server/pm/PackageAbiHelperImpl.java`, `shouldExtractLibs`
returns false for `isSystemApp && !isUpdatedSystemApp`. So such an APK on /product can't load its native code. The
build can store them uncompressed only by rewriting the zip (build/soong `java/app_import.go`,
`uncompressEmbeddedJniLibs`), which drops the APK signing block; RetroArch's and GameNative's v1 signatures say
`X-Android-APK-Signed: 2`, so the stripped APK is rejected. `preprocessed: true` copies the APK untouched, libraries
still compressed (and build/soong `scripts/check_prebuilt_presigned_apk.py` refuses it).

So the image carries the APK files (`/product/etc/hypnos/apks/<name>.apk`, prebuilt_etc) and **HypnosGameSetup**
(`android/gaming/setup`, platform-signed, not privileged) installs them as ordinary apps:

- when: a JobScheduler job, low priority, at least 60 s after `BOOT_COMPLETED` (Home and the first launcher frames
  come first), storage not low; one thread at background priority. Again after each boot and after an image update
  of itself; a run with nothing to do reads a few manifests.
- what, per APK (`Plan.decide`): install if absent and never installed by it; upgrade if the installed version code
  is lower and the signer is the same; keep if the same or newer (updated from its own channel: never downgraded);
  never reinstall what the owner uninstalled (its record of what it installed); leave alone an app signed by someone
  else. A reboot part way is fine: the decision needs only what is installed.
- how: a PackageInstaller session (`INSTALL_REASON_DEVICE_SETUP`, no user action, restricted permissions
  allowlisted as a store would), then the storage grants above.
- progress for the launcher and the menu: `content://org.hypnos.gamesetup.status` (rows `package, state`:
  `installing`, `installed`, `failed`, `owner_removed`, `foreign_signer`; row `@running` 1/0) and the broadcast
  `org.hypnos.gamesetup.STATUS` (extras `package`, `state`; `state=done` at the end), both behind the signature
  permission `org.hypnos.gamesetup.permission.READ_STATUS`. A frontend starting a game whose emulator is
  `installing` waits for `installed` or says "installing".
- its permissions, all from the platform certificate (no privapp-permissions entry, as it is not privileged; SELinux
  domain `platform_app`): `INSTALL_PACKAGES` (signature|privileged), `MANAGE_APP_OPS_MODES`
  (signature|installer|verifier|role), `GRANT_RUNTIME_PERMISSIONS` (signature|installer|verifier),
  `QUERY_ALL_PACKAGES`, `RECEIVE_BOOT_COMPLETED`.
- the apps it installs are the owner's to update or uninstall like any other.

### Building without the APKs

The APKs are not in git (`android/system/emulators/fetch.sh` fetches and checks them). Soong reports a missing
source file at analysis (build/soong `android/paths.go`, "module source path ... does not exist") for every module,
installed or not; `ALLOW_MISSING_DEPENDENCIES` would hide it but is a global switch, not used. Instead each
`prebuilt_etc` in `android/system/emulators/Android.bp` has `enabled:` and `src:` chosen by a soong config bool
(namespace `hypnos_apks`, one per APK) that gamemode.mk sets only when the file is there (`$(wildcard)`), and the
phonies (`hypnos_emulators`, `hypnos_emulators_core`, `hypnos_emulators_extra`, `hypnos_aurora_store`) require only
the enabled ones (`select(...) + select(...)`; the syntax is the one in build/soong `android/selects_test.go`). A
wanted APK that was not fetched is a build warning naming the fetch command. `gen-android-bp.py` writes Android.bp;
its list and fetch.sh's must match.

**For the integration owner**: hypnos.mk lists `hypnos_emulators` in PRODUCT_PACKAGES. That line should go:
gamemode.mk picks the set (`HYPNOS_EMULATORS`). Left in, every fetched APK ships.

### Pins (re-checked 2026-12-06)

Each newer stable release was downloaded, hashed, its manifest read (package, versions, signer, libraries) and the
file deleted afterwards. Releases were found with `git ls-remote --tags` and the projects' release pages.

| App | Pin | Change | targetSdk | Notes |
|---|---|---|---|---|
| RetroArch | 1.22.2 | same (latest stable on buildbot) | 28 | |
| Dolphin | 2609b | same (latest release tag) | 37 | |
| PPSSPP | 1.20.4 | same | 36 | |
| ScummVM | 2026.4.1 | was 2026.3.0 | 37 | release 2026.4.0's Android build; hash equals the published .sha256 |
| Flycast | 2.7 | same | 35 | |
| Azahar | 2127.1 | was 2126.2 | 37 | |
| melonDS | 1.10.0 beta | same | 35 | |
| Vita3K | build 4539 | was 4338 | 37 | |
| ARMSX2 | 3.0.2 | was 2.9.3 | 37 | marked Latest on 2026-12-05, after 3.0 and 3.0.1 that week: a young major release, watch it |
| GameNative | 1.4.1 | was 1.4.0 | 28 | |
| Winlator | 11.2 | same | 28 | v2 signature only |
| Aurora Store | 4.8.4 (F-Droid, code 76) | new | 37 | 4.8.5 is F-Droid's beta |

`docs/THOR-LINEAGE-PARITY.md`'s emulator table still shows the older versions (not owned here).

## RetroArch's settings

`android/gaming/retroarch/retroarch-hypnos.cfg`, installed as `/product/etc/hypnos/retroarch/retroarch-hypnos.cfg`.
Only these keys; RetroArch fills in the rest. Every key name was checked in RetroArch v1.22.2's `configuration.c`
(and the combo numbers in `input/input_defines.h`).

The Thor's buttons: Home (`KEY_HOME`) is handled by Android and never reaches a game; the AYN key (`KEY_F24`) opens the
Thor menu; the pad's MODE button (`BTN_MODE`, Android `KEYCODE_BUTTON_MODE` = 110) reaches games. So:

| Press | Does |
|---|---|
| MODE, or L3+R3 | RetroArch's menu |
| hold MODE + R1 / L1 | save state / load state |
| hold MODE + Start | save state and quit (the state is written as the game closes; RetroArch asks once) |
| hold MODE + R2 / L2 | fast-forward / rewind while held (rewind is off until enabled per game) |
| hold MODE + Select | screenshot |

Also: auto save state on close and auto load on start (quit and relaunch from Cocoon continues the game), pause when
RetroArch loses focus (the Thor menu, Home), threaded video off, automatic frame delay, run-ahead off, autoconfig on.
RetroArch's network commands stay off: 1.22.2 binds them to every interface (`command.c`), so anyone on the Wi-Fi
could drive it; RetroArch's master branch has `network_cmd_bind_address` (127.0.0.1 would let the Thor menu send
SAVE_STATE/QUIT), not yet in a stable release.

Putting it in place: RetroArch reads the file the frontend names (Cocoon and launch.conf pass
`/storage/emulated/0/Android/data/com.retroarch.aarch64/files/retroarch.cfg`), in RetroArch's private Android/data,
which no app can write. So once, from a PC:
`adb shell sh /product/etc/hypnos/retroarch/seed-retroarch.sh` (copies it if RetroArch has no settings yet;
`--merge` adds the missing keys to existing ones and keeps a backup). Unverified: that the Thor pad reports MODE as
110 under Android (check with `getevent -l` and RetroArch's input test).

## Emulator settings

Every emulator in `core` and `all` gets the Thor's controls and screens wherever it can be set up without root.
"Without root" means: a settings file the emulator reads from shared storage (its Android/data folder or a folder the
owner picked), written once from a PC over adb (`seed-emulators.sh`). No app can write another app's Android/data,
system apps included, and none of these emulators imports settings through an intent. So settings kept in an app's
private storage (`/data/data`: SharedPreferences, files under filesDir) can't be set from outside.

The pad (hardware/ayn `configs/keylayout/Vendor_045e_Product_028e_Version_1234.kl`) reports Android keycodes:

- A 96, B 97, X 99, Y 100 (Xbox layout by default; AynParts can switch it to Nintendo)
- L1 102, R1 103, L2 104, R2 105, L3 106, R3 107
- Start 108, Select 109, MODE 110
- sticks as axes X/Y and Z/RZ, analog triggers LTRIGGER/RTRIGGER, the d-pad as HAT_X/HAT_Y

The face buttons are mapped by position everywhere: the bottom button confirms, as the stock firmware's layout.

| Emulator | Set up | How | Pad | MODE hotkeys | Picture |
|---|---|---|---|---|---|
| RetroArch | yes | `retroarch/retroarch-hypnos.cfg` | autoconfig | see above | as RetroArch |
| PPSSPP | yes | `emulators/ppsspp/controls.ini`, `ppsspp.ini` | all buttons, sticks, hat | MODE+R1 save, MODE+L1 load, MODE+Select screenshot, MODE+Start quit; L2 or L3+R3 menu, R2 fast-forward | Vulkan, 4x (1920x1088), no touch buttons |
| Dolphin | yes | `emulators/dolphin/GCPadNew.ini`, `Dolphin.ini`, `GFX.ini` | GameCube pad on port 1 | none: Dolphin's Android build has no hotkeys (its menu is the Back key) | Vulkan, 3x, asynchronous ubershaders |
| Flycast | yes | `emulators/flycast/emu.cfg` | Flycast's own default (any Android pad; Select opens its menu) | none (Flycast has none on Android) | Vulkan, 1440 lines, state saved on exit and loaded on start |
| Azahar | yes | `emulators/azahar/config.ini` | all buttons, sticks, hat | hold MODE: R1 save, L1 load, Start close, Select pause, L3 swap screens, R3 cycle layout | Vulkan, 3x, top screen on the top panel, bottom screen on the bottom panel |
| melonDS | no | its mapping is `controller_config.json` in its private filesDir, its layout in SharedPreferences | map once in melonDS (Settings, Input) | in melonDS | its default landscape layout, both screens side by side |
| Vita3K | no | not checked against its source | SDL's controller database knows 045e:028e (Xbox 360), so the pad should work without mapping (unverified) | none needed (Vita3K has no save states) | as Vita3K |
| ARMSX2 | no need | its Android mapping defaults to the matching Android keycodes (`platforms/android/.../input/ControllerMappings.kt`): Cross is A, and so on | works as is | in ARMSX2 | in ARMSX2 |
| ScummVM | no | its scummvm.ini is in private storage (`ScummVMActivity.java`: getFilesDir) | ScummVM's own gamepad defaults | n/a | n/a |
| GameNative, Winlator | no | settings and containers in private storage | Xbox-style pads go to Windows games as XInput controllers, through each app's own handling (not checked) | n/a | per container |

Notes on the choices, read in each emulator's source at the pinned version:

- **PPSSPP:**
  - A `controls.ini` that names a button replaces PPSSPP's default for it (`Core/KeyMap.cpp` LoadFromIni), so the
    file lists every button.
  - Combos use PPSSPP's `a:b` multi-key mappings.
  - MODE alone is not bound, so a MODE combo doesn't also open the menu.
  - Unverified: whether R1 also reaches the game for a moment during MODE+R1.
  - PPSSPP asks where its memory stick is at first start (Android 11 and later, `UI/NativeApp.cpp`). Choose its app
    storage; the script writes there, or to `/sdcard/PSP` if that exists, or to `HYPNOS_PPSSPP_DIR`.
- **Dolphin:**
  - Its controller device is "Android/0/<the pad's name>". The pad's input name comes from the kernel driver and
    isn't in the device tree.
  - The script reads it from `dumpsys input` (the device with vendor 045e, product 028e) or from `HYPNOS_PAD_NAME`.
    If it finds neither, it skips the pad file and says so.
  - Dolphin's Android build has no hotkeys at all (no HotkeyManager in `Source/Android`). Save states are in its
    menu, which the Back key opens.
- **Azahar:**
  - With `hotkey_enable` bound, a hotkey's button goes to the game unless MODE is held
    (`features/input/GamepadEventHandler.kt`).
  - Its user folder is the one the owner picks at first start. The script finds it by its `config/config.ini` next
    to `sdmc` or `nand`, or uses `HYPNOS_AZAHAR_DIR`.
- **Merging:** with `--merge` the script adds our keys to an existing file and fills keys that exist but are empty.
  It never changes a value the owner set, and it keeps a copy of the file as it was before the first merge
  (`<file>.before-hypnos`; a later merge leaves that copy alone).
- **Tests:** `sh android/gaming/emulators/tests/seed-test.sh` runs 31 checks, under dash and under mksh (Android's
  shell, `SEED_SHELL=mksh`).
- **Unverified:** that adb's shell may still write to Android/data on Android 17, as it has since Android 11.

### 120 Hz and 60 Hz

GameManager sets games to 120 Hz on this device (`game_default_frame_rate_override`, above). Every emulator here
targets about 60 frames a second, which divides 120 evenly: each frame is shown for exactly two refreshes, so
pacing is as even as at 60 Hz. A late frame then waits 8.3 ms instead of 16.7 ms. So the default stays 120 Hz.

- PAL games at 50 frames judder at 120 Hz and at 60 Hz alike.
- To save power, a game's profile can say `fps = 60` (the Thor menu applies it). Not measured.
- Emulator-side vsync is left as each emulator has it, except Dolphin's (off, its Android default), so it doesn't add
  latency at 120 Hz.

### DS and 3DS on the two screens

- **3DS (Azahar 2127.1):** yes, both screens.
  - Azahar draws a 3DS screen on any second display that takes an Android Presentation
    (`src/android/.../display/SecondaryDisplay.kt`). It uses the first presentation display that isn't its own,
    skipping a hidden virtual display of its own.
  - The Thor's bottom panel accepts one: device/ayn/odin2thor `device.mk` inherits hardware/ayn's
    `overlay/dualscreen`, which sets `config_allowPresentationOnInternalDisplay`. frameworks/base
    `LocalDisplayAdapter.java` then gives internal displays `FLAG_PRESENTATION`.
  - Azahar's defaults turn the feature on and show there the screen the main window doesn't. The seeded
    `layout_option = 1` makes the main window the top screen alone, so the top panel has the top screen and the
    bottom panel has the bottom screen with touch.
  - `launch.conf`'s `[3ds]` (already Azahar) now says so. The launcher starts Azahar on the top panel, as for every
    game.
  - Unverified on a Thor: that Android 17 lets an app's Presentation cover the bottom panel while the launcher is
    Home there. If it doesn't, Azahar falls back to its hidden virtual display and the bottom screen isn't shown; the
    fallback is then `layout_option = 2` (large top screen with a small bottom screen) in Azahar's settings.
- **DS (melonDS 1.10.0):** no. melonDS draws both screens in one window and uses no Presentation or DisplayManager
  at all. Its best single-screen layout on the 1920x1080 top panel is its default landscape layout: the two 4:3
  screens side by side across the width, touch on the right one. melonDS keeps layouts and mappings in private
  storage, so the owner sets them once. RetroArch's DS cores also have no second-display support. `[nds]` stays
  melonDS, with the reason noted in launch.conf.
- **Aside:** GameNative 1.4.1 has its own second-display support (`app/.../externaldisplay/`). Not studied here.

## Per-game hardware profiles

A profile is keyed by package and says what the Thor's hardware does while that app is in front. hypnos-hwd applies
it and puts the owner's own settings back when the app leaves. Code: `android/gaming/profiles` (C, no Android
dependency), linked into hypnos-hwd.

### File

`/system_ext/etc/hypnos/game-profiles.conf` (shipped, `android/gaming/profiles/game-profiles.conf`), then
`/data/misc/hypnos/game-profiles.conf` (the owner's, written by hypnos-hwd from the first change on; from then on it
is the whole list):

```
[@settings]
poll_ms = 0                 # the fallback poller (below); 0 = off
restore_delay_ms = 1500     # how long after a game leaves before the owner's settings return

[org.vita3k.emulator]
perf = performance          # balanced | performance | superdrastic | powersave (the menu's names)
gpuboost = on               # on | off
fan = moderate              # stock | quiet | moderate | aggressive | max
system = psvita             # a systems.conf id: the stick lights' colour in LEDS mode "system"
fps = 120                   # 30-144: the menu asks the framework for this refresh rate
dnd = on                    # Do Not Disturb while playing (the menu applies it)
```

A key left out leaves that piece of hardware as the owner set it. A bad line is skipped and logged, never fatal. The
shipped values are starting points (heavy emulators `performance`), **not measured**.

### Protocol (hypnos-hwd's socket, PROTOCOL.md's line format)

| Request | Reply |
|---|---|
| `PROFILE FOREGROUND <pkg> [<pkg>...]` | `OK active=<pkg>\|none`: the resumed apps, top screen first; the first with a profile wins. No package: nothing resumed |
| `PROFILE` or `PROFILE ACTIVE` | `OK active=<pkg>\|none [<keys>]` |
| `PROFILE GET <pkg>` | `OK pkg=<pkg> <keys>` or `OK pkg=<pkg> none` |
| `PROFILE SET <pkg> <key>=<value> [...]` | `OK pkg=<pkg> <keys>`; `<value>` `default` removes a key; all checked before any is kept; written at once |
| `PROFILE CLEAR <pkg>` | `OK` |
| `PROFILE LIST [<from>]` | `OK <pkg> <pkg> ... [next=<n>]` (pages) |

Errors: `ERR badarg profile`, `ERR failed profile` (the file could not be written; nothing was changed). Subscribers get
`EVENT profile <pkg> <keys>` when a profile is applied and `EVENT profile none` when the owner's settings are back.

Behaviour: applied at once when the game comes in front (only what differs is written); the owner's settings come
back `restore_delay_ms` after it leaves, so a trip to the Thor menu and back writes nothing; going straight from one
game to another applies the second over the owner's baseline. The settings kept across boots are always the owner's
(`gameprof_hwd_state_save`), never a game's. A global setting changed while a profile is applied (`PERF SET`,
`FAN MODE`, `GPUBOOST`, `LEDS SYSTEM` from the menu) is treated by whether the game's profile sets that key:
- a key the profile leaves unset is the owner's: the change is kept across boots at once, stays when the game leaves
  (nothing is written back), and carries over when one game follows another (the saved settings take the
  hardware's value for every key the applied profile leaves unset, `absorb` in gameprof.c);
- a key the profile sets is the game's: the change lasts only while the game plays, and the owner's setting from
  before the game comes back (and is what is kept). To change it for good, edit the game's profile
  (`PROFILE SET <active> perf=...`), which is why the menu should do that while a profiled game is active (below).
No Thor menu change is needed for this: hypnos-hwd works it out from its own state.
The launcher's `GAME START <system> <perf>` and `GAME END` are not owner changes: for a key the applied profile sets
(`perf`, `system`) they never override the profile and are kept for when the game leaves instead (`gp_session_set`).
ThorMenu's `PROFILE FOREGROUND` and the launcher's `GAME START` arrive in either order, and `GAME END` usually comes
before the restore delay is over; either way the game plays on its profile's clocks and the menu is back on `ui`
afterwards (before this, GAME START's perf came back after every profiled game and was kept across reboots).

### Who reports the foreground: the Thor menu

Event-driven, no polling: the Thor menu (ThorMenu, a privileged app) listens to task changes (a TaskStackListener or
the UsageStats event stream) and sends `PROFILE FOREGROUND` with the resumed packages on every change. Suggested menu
behaviour: while a profiled game is active, its performance control edits that game's profile
(`PROFILE SET <active> perf=...`); otherwise it is the global `PERF SET`. "Save for this game" is `PROFILE SET`.

The fallback, `poll_ms > 0` (off by default): hypnos-hwd reads `/dev/cpuset/top-app/cgroup.procs` and each pid's
`/proc/<pid>/cmdline` (never while the screens are off). For bring-up and builds without the menu. It needs, besides
the integration below: `group ... readproc` in hypnos-hwd.rc (proc is mounted hidepid with gid readproc), and in
sepolicy `allow hypnos_hwd cgroup:dir r_dir_perms; allow hypnos_hwd cgroup:file r_file_perms;` and
`r_dir_file(hypnos_hwd, appdomain)` (system/sepolicy grants the same to surfaceflinger).

### Integration into hypnos-hwd

Done in android/system/hwd (the former `hwd-integration.patch`, now removed): `hypnos-hwd.c` includes
`gameprof_hwd.h`, answers `PROFILE` in `command()`, runs the timer in its poll loop, keeps the owner's settings
through `gameprof_hwd_state_save` in `save()`, calls `gameprof_hwd_init` after `hwd_apply_all` and
`gameprof_hwd_restore_now` at exit. `hypnos-hwd` links `libhypnos-gameprof` (`android/gaming/Android.bp`).
`tests/hwd-test.sh` has the PROFILE checks, and its fuzzer (`tests/hwd-fuzz.py`) sends every PROFILE sub-command.

### Tests

- `sh android/gaming/profiles/tests/run.sh`: the logic (175 checks) and the glue against stand-ins for hw.c
  (34), with AddressSanitizer and UBSan, gcc and clang; and the shipped file parses without a skipped line.
- `ANDROID_JAR=... sh android/gaming/setup/tests/run-tests.sh`: HypnosGameSetup compiled against the Android 37 SDK
  (system calls stood in), and its decisions and the shipped allowlist (26 checks).
- `sh android/product/gaming/tests/gamemode-test.sh`: gamemode.mk evaluated by GNU make for each switch (15 checks).

## Build switches (for the integration owner)

All read from the environment by gamemode.mk only: `HYPNOS_EMULATORS` (core|all|none), `HYPNOS_AURORA_STORE`
(true), `HYPNOS_VULKAN_1_3` (true). No `TARGET_*`/`WITH_*` switch is needed. No system property is set by
gamemode.mk.

## Measuring (with a Thor)

- profiles: `adb shell hypnos-hwc PROFILE ACTIVE` while playing; `PERF` shows the clocks; compare frame pacing
  (`dumpsys gfxinfo <pkg> framestats` or the emulators' own counters) per profile, then fix the shipped values.
- first boot: `adb logcat -s HypnosGameSetup` (one line per APK) and `adb shell pm list packages -3` (the installed
  emulators); the status provider needs its signature permission, which the shell does not hold, so the log is the
  tool from a PC.
- RAM: HypnosGameSetup runs only as a job and exits; nothing gaming-related is a persistent process.

## Needs a Thor (unverified)

- The whole Android build: the Android.bp files are parsed with Blueprint's own parser and checked against Soong's
  module types by tools/gaming-lineage/validate, but not built by Soong (selects resolved, include_dirs found), and
  gamemode.mk was evaluated by GNU make with stand-ins, not by the build's Kati.
- HypnosGameSetup at runtime: session installs, grants, the job's timing, the status provider.
- Vulkan 1.3 from the vendor driver (before `HYPNOS_VULKAN_1_3=true`).
- The pad's MODE button as keycode 110 in RetroArch; RetroArch's hotkeys.
- exFAT mounts with the tools in place (and android/patches/system_vold's fsck time).
- That `Mode.GAME` and hypnos-hwd's clock caps don't fight (Qualcomm's power HAL boosts vs PERF profiles).
- The shipped per-game values.
