# Thor: Android apps through Aurora Store, as part of BananaOS

Status: design, 2026-11-30, for the owner's approval. Nothing is built or deployed; the Thor was only read.
Topic `aurora-store`; the Android runtime is the `android-compat` agent's topic, and this document only says what the
store side needs from that runtime.

## Intent

The owner: "get Aurora Store (Android Play Store alternative) to work on the device and make apps run like on Android".
On the AYN Thor running BananaOS (sideloaded on ROCKNIX) the owner should be able to open a store, find an Android app,
press Install, and from then on find that app in BananaOS's menu like a game: a tile with its icon, A starts it on the
top panel, the in-game menu works over it, and quitting brings the menu back. Updates come through the same store.

## Goals

- Aurora Store (official build, verified signature) installed in the Android runtime and reachable from BananaOS.
- Installing from Aurora needs no root and no "Do you want to install this app?" dialog for every app (controller-only use).
- Every launchable Android app shows up in BananaOS automatically (added on install, removed on uninstall) with its
  icon and name, starts from there, and quits cleanly from the in-game menu.
- The Thor pad works as an Android gamepad; touch works on the panel the app is on.
- Android app data lives in `/storage` and can be backed up and restored with BananaOS's backup.
- The owner's own Android APKs (the emulators they used on Android) can be installed from a file too, not only from Play.

## Non-goals

- The Android runtime itself (container, binder, GPU, audio, input passthrough): `android-compat`.
- Google Play Services (real GApps) and Play Integrity / SafetyNet passing. Apps that need them are listed as blocked,
  not worked around.
- Any use of the owner's Google account by an agent. Signing in with one is the owner's own choice and action.
- Buying apps, paid-app licence checks, touch-to-button mapping for touch-only games (later, if the owner wants it).
- The RG DS / RG DS Plus: nothing changes there (the Android tab exists only on the Thor and only with a runtime).

## Anti-goals (a failure even if it works)

- The top panel wedges because an Android app's window was modeset, refresh-switched or moved with `swaymsg focus output`
  (THOR-STATUS: the DSI-2 wedge). Android windows are placed by sway rules, never by output focus or modesets.
- An agent or a script holds the owner's Google credentials, tokens or account e-mail.
- A store download that wasn't checked: the Aurora APK is pinned by certificate fingerprint and SHA-256.
- The Android runtime keeps running in the background eating RAM and battery while no Android app is open
  (the Thor has 7.4 GB; Steam already competes for it).
- An Android app stays on a panel as a still picture after it hangs (OLED burn-in): the menu must notice and take over.

## What exists today (found 2026-11-30)

- The Thor: ROCKNIX nightly 20261113, kernel 7.2.0 with `CONFIG_MODULES=y`, **no binder** (`CONFIG_ANDROID_BINDER_IPC`
  not set), **no KVM** (`kvm: HYP mode not available`, so a VM route like Cuttlefish/AVD is out), 4K pages,
  `CONFIG_COMPAT=y`, `/storage` 61 GB free, 7.4 GB RAM. CPUs: 3x A510 + 2x A710 (both run 32-bit code), 2x A715 + 1x X3
  (64-bit only): 32-bit Android apps would run on 5 of the 8 cores at best.
- BananaOS on the Thor already has the pieces an Android tab needs:
  - the tabs home (`ui/src/library.cpp`): every system with entries is a tab; `inApps()` systems become Apps tiles;
  - systems with their own `run` command, game.d hooks, play time, favourites, Recently played, search;
  - the background-apps tool (`system/rootfs/usr/libexec/banana/apps`, `ui/src/apps.h`): programs in a systemd scope
    with Show / Hide / Close from the quick menu (Discord through Legcord), windows moved by sway;
  - Steam nested in sway (`rocknix/sideload/start_steam_nested.sh`): the pattern for a big runtime that shares the panels.
  - `ui/src/android_*.cpp`: banana-ui's own Android port from the paused LineageOS route (the menu as an Android app);
    not used here, but its launch code shows how a menu entry maps to `am start`.
- On its stock Android the owner used: Socket (launcher), RetroArch, Azahar/AzaharPlus, Discord, Aurora Store
  (anonymous), GameNative, Syncthing-Fork, Moonlight/Artemis, and the APKs in `~/Filed/Apps/AYN-Thor-Emulatorer` (17).

### Aurora Store facts (checked, not from memory)

| | Official GitLab build | F-Droid build |
|---|---|---|
| Version | 4.8.5 (code 77, 2026-11-28) | 4.8.4 (code 76) |
| Signed by | Aurora's developer key, cert SHA-256 `4c626157ad02bda3401a7263555f68a79663fc3e13a4d4369a12570941aa280f` (matches the README) | F-Droid's key, cert SHA-256 `5c83c767...e5815f532`; the file's `.asc` verified with F-Droid's GPG key 37D2C987...1DBA2E89 |
| Updates itself | yes (in-app self-update) | through F-Droid only |
| Downloaded and verified | `/data2/thor-android/aurora/dl/AuroraStore-4.8.5.apk`, SHA-256 `8de3fee4...0424a1`, apksigner v1+v2 OK | `/data2/thor-android/aurora/dl/com.aurora.store_76.apk`, SHA-256 `fd9c75d9...db2c4d11` |

The two builds are signed differently, so one can't update the other (switching = uninstall, Aurora's settings lost; the
apps it installed stay). Needs Android 6+ (minSdk 23), ships arm64-v8a native code, no Google Play Services needed.

### PC prototype (Android 14 AOSP emulator without Google services, in `/data2/thor-android`)

What I verified by running it (screenshots in `/data2/thor-android/shots`):

1. Aurora 4.8.5 installs and opens; first run asks for the installer permission and the storage manager (for OBBs).
2. **Anonymous login works, but not through a VPN**: from the PC's Mullvad exit the answer was "Access denied! Are you
   using VPN or Tor?"; routed through the home connection (the same public IP the Thor has), it logged in and showed
   the store. If the Thor ever uses Mullvad, the Android runtime must go around it.
3. Installing Moonlight: Aurora downloaded the **split APKs** (base + `split_config.<abi>`) and installed them with
   Android's session installer; Android showed its own "Do you want to install this app?" dialog.
4. After making Aurora the **device owner** (`dpm set-device-owner com.aurora.store/.data.receiver.DeviceOwnerReceiver`,
   possible only while the Android side has no accounts, i.e. at setup), installing Steam Link was **silent**: no dialog.
   Both apps record `installer=com.aurora.store` and `updateOwner=com.aurora.store`, so later updates are silent too.
5. Moonlight and Steam Link both start without any Google services.
6. Aurora's UI can be moved with a D-pad (focus is shown) but it is a touch app at heart; on the Thor, touch on the top
   panel is the natural way, the pad the fallback.

Without root or Shizuku, Aurora offers two installers: Session (default) and Native (deprecated). Root and Shizuku
installers appear only when those exist.

## Requirements on the Android runtime (for `android-compat`)

| # | Need | Why |
|---|---|---|
| R1 | Android 13 (API 33) or newer | the owner's ARMSX2 and ARMSX3 APKs need API 33; Aurora 23 |
| R2 | arm64-v8a userspace, `ro.product.cpu.abilist` honest | Aurora asks Play for the splits of the ABIs Android reports; 32-bit optional (5 of 8 cores) |
| R3 | `pm` / PackageInstaller sessions with split APKs; `pm` and `cmd package` callable from the host (adb or a shell into the container) | Aurora's installs; BananaOS installing APK files and listing apps |
| R4 | Setup step can run `dpm set-device-owner` before any account exists | silent installs without root (verified on the PC) |
| R5 | Its own network path, not through a VPN, with DNS | Aurora's anonymous login refuses VPN exits |
| R6 | App data and shared storage in `/storage` (ext4), readable by the host while the runtime is stopped | backups, Files, space |
| R7 | A host folder mapped into Android's shared storage (e.g. `/storage/roms` -> `/sdcard/ROMs`), and one for saves | the Android emulators need the owner's ROMs |
| R8 | Vulkan 1.3 + GLES 3.2 on the Adreno 740 through Mesa Turnip/Freedreno (msm DRM) | games and emulators; apps that load their own KGSL driver through AdrenoTools will fail (no `/dev/kgsl-3d0` on this kernel) |
| R9 | One sway window per Android app, with a stable `app_id` per package (Waydroid's multi-window mode does this) | BananaOS puts an app on a panel, full screen, and closes it |
| R10 | The Thor pad as an Android gamepad (buttons, both sticks, analog triggers), touch from both panels | games and emulators |
| R11 | Audio through PipeWire | |
| R12 | Start on demand, stop or freeze when the last app quits (and on sleep) | RAM, battery |
| R13 | Optional: microG (needs signature spoofing in the image) | only if the owner wants apps that need Google services (question 2) |

## Approaches: how Android apps appear in BananaOS

**A. An "Android" system tab (recommended).** A system `android` whose entries are generated small files, one per
launchable app: `/storage/roms/android/<Label>.android` (package and activity inside), with its icon as the box art and
the name and developer in the gamelist. A helper (`banana-android sync`) rewrites them after every install, uninstall
and update (it asks the runtime for launcher activities; Aurora's installs are noticed by a package-change watcher).
The tabs home shows the Android tab with no new home code (mockup below: today's menu, unchanged, rendering such a
folder). Favourites, Recently played, play time, search and the game panel work for apps as for games. Aurora Store is
an entry too, pinned first, plus a tile in Apps. Cost: the sync helper, a `run-android` launcher, quick-menu tiles.

**B. Android apps as Apps tiles.** Each app becomes a tile in the existing Apps tab next to PokeDaisy, Artemis and
Steam. Less to build than A (same sync, no new system), but Apps already holds ~20 tiles and ROCKNIX's tools; a few dozen
Android apps would bury them, and Apps tiles don't count play time the same way.

**C. Android's own launcher as one app.** One tile "Android" opens a full Android session with a launcher (like
Waydroid's full UI). Least BananaOS work, but it's a second OS inside the first: no icons in the menu, Android's home
and navigation bar on a handheld without a touch-friendly back gesture, and quitting means leaving Android. It is what
the owner wanted to get away from ("like on Android", but inside BananaOS).

I recommend **A**, with C kept as a hidden "Android settings" entry for things only Android's Settings app can do
(permissions, storage per app).

## Approaches: installing without root or Play

| | Session installer + dialog | **Aurora as device owner (recommended)** | Shizuku | Root installer |
|---|---|---|---|---|
| Dialog per install | yes (Android's) | no | no | no |
| Needs | nothing | one `dpm` command at setup, before any Google account is added | Shizuku service started over adb at every runtime start | su inside Android |
| Risk | none | Aurora gets device-admin rights (can install/uninstall apps); can be cleared in Aurora's settings | another app to keep alive | every app can ask for root |
| Verified | PC: yes | PC: yes (silent install) | no | no |

APK files (the owner's emulators, GitHub releases) install from BananaOS's Files page: an `.apk` or `.apks`/`.xapk`
bundle on the card -> A -> "Install on Android" -> `pm install` (split APKs as one session) -> it appears in the tab.
Each file's signature is shown, and an update must match the installed app's certificate (Android enforces this anyway).

## The store and update flow

1. First start of the Android tab (one time): BananaOS starts the runtime, installs Aurora Store from the kit
   (pinned SHA-256 + certificate), runs the device-owner step, opens Aurora on the top panel. Aurora's own onboarding
   asks for login: **Anonymous** (no Google account) or **Google** (the owner signs in themselves in Aurora's own window;
   nothing passes through BananaOS).
2. Installing: Aurora's Install button; the download shows in Aurora; when Android reports the new package, the sync
   adds the tile (a notice: "Moonlight installed").
3. Updates: Aurora's Updates tab, and Aurora's automatic updates if the owner turns them on (silent as device owner).
   BananaOS may show the count Aurora reports later; first version: Aurora's own notification.
4. Aurora updates itself (GitLab build). The kit's copy is only for the first install and repairs.
5. Uninstalling: from the app's game panel (X on the tile -> "Uninstall") through `pm uninstall`, or in Aurora.

## The menu side: launch, panels, controls, quitting

- **Launch**: `run-android <entry>` makes sure the runtime is up (cold start shows the menu's launch animation and a
  "Starting Android..." line; a warm one is instant), runs `am start -n <package>/<activity>`, and waits while the app's
  window exists (`/run/banana/game.pid` points at the runtime's process for the app, so the game.d hooks and the
  coordinator's "is a game running" checks see it).
- **Panel**: the top panel (DSI-2, 1920x1080), full screen, by a sway rule on the app's `app_id`, never by output focus.
  Portrait-only apps on the top are pillarboxed (black sides). Per app, the game page can pick "Bottom screen" instead;
  the other panel shows the bottom-screen tile (as for one-screen systems) or goes dark.
- **Controls**: the pad is an Android gamepad (games with controller support just work). For touch-only apps, the stick
  can move a pointer (BananaOS's existing stick-as-mouse) and A taps. Touch on the app's panel goes to the app.
- **In-game menu** (Home button) over an Android app, tiles: Back (Android's back key), Keyboard (Android's on-screen
  keyboard), Move to other screen, Screenshot, Volume/brightness (existing), Quit. Quit = `am force-stop <package>`;
  the menu comes back on both panels.
- **Background apps**: an app marked "keep running" (Discord, a music app, Syncthing) uses the existing apps tool
  (Running tile: Show / Hide / Close) instead of blocking like a game.
- **Stopping the runtime**: after the last Android app quits and N minutes pass (default 5, setting), the runtime is
  stopped (or frozen if the runtime supports it), and always before sleep.

## App data and backups

- Android's `/data` and shared storage live in the runtime's folder under `/storage` (R6), e.g. `/storage/android/`.
  Shared storage (Downloads, screenshots, emulator folders) shows in Files as "Android".
- Backup: BananaOS's backup page gets "Android apps": per app, the APK list (package + version + installer, enough to
  reinstall from Aurora) and the app's data folder copied by the host while the runtime is stopped. Restore puts the
  data back and fixes its owner (Android app uid). Big caches are left out. Whole-runtime backup as an option.
- Android emulators' saves: in the mapped saves folder (R7), so they're in BananaOS's normal save backups and Syncthing.

## Test list (what the owner would likely use) and what can block each

| App | From | Needs | Expected blocker |
|---|---|---|---|
| Aurora Store | GitLab | network not via VPN | none (PC verified) |
| Moonlight / Artemis (Android) | Play / GitHub | gamepad, HW decode | HW video decode in the container (Artemis Linux already works natively) |
| Steam Link | Play | gamepad, decode | as above (starts without GMS, PC verified) |
| GameNative | GitHub | Vulkan, Box64/FEX inside | heavy GPU use; armeabi-v7a parts |
| ARMSX2 (PS2), ARMSX3 (PS3) | owner's APKs | API 33, Vulkan | Turnip feature level; AdrenoTools custom drivers won't load |
| Eden (Switch), Vita3K Plus, Cemu, XenDroid, hakuX | owner's APKs | Vulkan, much RAM | same; RAM (7.4 GB shared with the runtime) |
| WatermelonDS, Flycast, PPSSPP, RetroArch | owner's APKs | GLES/Vulkan | low risk, but BananaOS has native versions already |
| Discord | Play | push needs GMS (works without, no notifications) | no FCM push; Legcord already does this natively |
| Xbox app / Game Pass cloud, GeForce NOW | Play | Microsoft / NVIDIA login, decode | may need GMS / Play Integrity; may refuse an uncertified device |
| PS Remote Play | Play | | refuses rooted / uncertified devices historically |
| Android games (e.g. Stardew, Vampire Survivors, Balatro) | Play (paid needs the owner's account) | licence check (LVL) needs Play Store | paid apps: Google login + licence service; anonymous can't download paid apps |
| Online games with anti-cheat (Genshin, Pokemon GO, Roblox) | Play | Play Integrity / anti-cheat | likely refuse containers; GPS for Pokemon GO |
| Banking, Netflix/Disney+ | Play | Play Integrity, Widevine L1 | expected to fail or SD only (Widevine L3) |

The first test round is the left-most column's top rows (Aurora, Moonlight, Steam Link, ARMSX2, Eden, GameNative),
stress ROMs and homebrew first where an emulator is tested (owner rule), real games only last.

## Mockups

- `img/2026-11-30-thor-aurora-store/android-tab-top.png` and `-bottom.png`: today's BananaOS menu (headless, Thor OLED
  theme, both panels) with an `android` folder of eight app entries and icon art: the Android tab is just another tab.
  Placeholder icons, no real logos. (Today's sorting puts entries by name; pinning Aurora Store first is part of the
  build.) The top panel shows the selected app as it shows a game: name, system, plays, last played, play time.
- `img/2026-11-30-thor-aurora-store/aurora-games.png`: Aurora 4.8.5 running in the PC prototype (the store as it will
  look on the top panel, in a landscape window there).

## Owner questions (only the owner can answer)

1. **Login**: Anonymous (shared accounts, no purchases, may be rate-limited) or your own Google account (needed for
   paid/bought apps; you'd type it into Aurora yourself; small risk Google flags the login)?
2. **Google services**: none (most of your emulators and streaming apps don't need them), or microG (needed for push
   notifications, Google sign-in, maps, licence checks in some games)? Real Google Play Services aren't planned.
3. **Aurora build**: the official GitLab build (newest, updates itself) or F-Droid's (one version behind, updated by
   F-Droid)? I recommend GitLab.
4. **Silent installs**: OK to make Aurora the Android side's device owner (no install dialogs, needs to be set before
   any Google account is added)?
5. **Where apps show**: an Android tab of its own (A, recommended) or tiles in Apps (B)?
6. **First apps**: is the test list right? Which Android-only apps matter most (the PS2/PS3/Switch/Xbox emulators,
   GameNative, streaming, games)? Should your emulator APKs from the Android days be installable from Files?
7. **VPN**: will the Thor use Mullvad? Then Android traffic has to go around it for Aurora's anonymous login.
8. **Backups**: include Android app data in BananaOS's backup (can be several GB), or only the list of apps?

## Next steps after approval

1. Wait for `android-compat`'s runtime choice; adapt R-numbers to it.
2. `banana-android` helper (sync, launch, quit, install-file, runtime up/down) + PC tests with a stand-in for `pm`/`am`.
3. `android` system, `run-android`, quick-menu tiles; headless tests of the tab and the sheet (Thor only, RG DS unchanged).
4. Aurora in the kit (pinned SHA-256 + cert), first-run flow.
5. On the Thor, under the panel lock: install Aurora, anonymous login, Moonlight + one emulator, both panels screenshot,
   DSI count 0 before and after.
6. Backup/restore of one app's data; quality gate.
