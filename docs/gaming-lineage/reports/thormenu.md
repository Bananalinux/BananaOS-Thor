# Report: the Thor button menu (agent 4)

The full design, the stock-menu research with sources and the control table are in
[../thormenu.md](../thormenu.md). This report covers what was made, what was checked and how, and what still needs a
Thor.

## What was made

- `android/thormenu/`: **ThorMenu**, a privileged, platform-signed Java app on `/system_ext` (`Android.bp`, R8).
  - `KeyHandler.java`: a LineageOS `DeviceKeyHandler` loaded into system_server. It consumes `KEYCODE_F24` (the Thor
    key, gpio-keys scancode 194) and the pad's `APP_SWITCH`, and sends each key edge to ThorMenu as a broadcast that
    only `INJECT_EVENTS` holders can send. With the screen off, the Thor key wakes the screen.
  - `overlay/lineage`: an RRO on `lineageos.platform` that adds this handler in front of LineageParts' gesture
    handler. It appends rather than replaces, so the existing handler keeps working.
  - `ThorKey.java`: decides tap (open or close the menu) vs hold (2 s: bottom screen off, or both screens on again).
    banana-hwd's `EVENT home` is the fallback key source, with no double presses.
  - Two hosts for the menu, depending on where the game is:
    - Game on the other screen (the usual case): `MenuActivity` on the bottom display. Multi-resume keeps the game
      running, and `moveTaskToFront` gives it the pad back.
    - Game on the same screen: a `TYPE_APPLICATION_OVERLAY` window.
  - The view: `MenuView`, a single canvas-drawn view that allocates nothing in `onDraw`.
  - Three tabs, in stock order:
    - **Mode**: screen mode via device states, per-display brightness via DisplayManager, volume.
    - **Task**: a switcher with recents, where each app runs, and Clean memory.
    - **Settings**: performance, fan, handle style, L2/R2, auto-lock, direct power supply, vibration, ambient LED and
      its level, force landscape, frame rate, Wi-Fi, Bluetooth, USB, Clean memory.
  - Bar: Return to game, Home, Screenshot, Close game (asks for a second press to confirm).
  - Backends: banana-hwd for PERF/GPUBOOST/FAN/LED/PAD/TOUCH/BYPASS/stats/PROFILE; framework APIs for everything else.
    ThorMenu writes no sysfs node.
  - `Foreground.java`: a TaskStackListener that sends `PROFILE FOREGROUND` to hwd. No polling.
  - `Profiles.java`: applies per-game fps and DND, and restores the user's own values afterwards.
  - `PerfTile.java`: a Quick Settings tile for the performance mode.
  - `overlay/framework`: grants DND access at first boot.
- Follow-up work (second round):
  - **Look**: restyled to the launcher's Material 3 (Android 17) style. All tokens (dark color roles from
    `android.R.color.system_*_dark`, shapes, focus, type, springs) are in
    **`android/thormenu/src/org/bananaos/thormenu/Theme17.java`**, with the same values as agent 6's `Tokens.java`;
    `Palette.java` reads the colors on open and on a configuration change.
  - **Where it opens**: always a lit display (`Options.menuDisplay`): the top panel when the bottom one is off, the
    TV when docked. The panels are identified by physical address, because in "Only bottom screen" the bottom panel
    is display 0. Before this, brightness and the switcher's labels would have used the wrong panel in that state.
  - **Dock** (parity.md's list, `Dock.java`, `DockActivity.java`): the DOCKED state; the top panel darkened
    (brightness 0, a black activity, touch off); SECONDARY_HOME and games on the TV; undone on leaving or unplug.
  - **Screen recording** (`Recorder.java`): no prompt, through CAPTURE_VIDEO_OUTPUT and an auto-mirroring virtual
    display into MediaRecorder; video only; an ongoing notification with Stop.
  - **Deep sleep** (`DeepSleep.java`): opt-in, off by default, marked risky; deviceidle force-idle/unforce at
    screen off/on through a binder shell-command transaction.
  - **Frame pacing**: an allocation check of `onDraw` in the build, overlay window flags that can't move the game's
    window, and the focus handed back to the game before the close animation.
- `android/product/gaming/thormenu.mk`: `PRODUCT_PACKAGES += ThorMenu`.
- `docs/gaming-lineage/thormenu.md`: the stock menu (sources S1–S8), the control → backend table, key capture,
  frame pacing, hwd commands, permissions, the dock state, and a checked/unchecked list.

## Checked here, and how

- `android/thormenu/tests/build.sh`, run against the API 37 SDK `android.jar` and build-tools 37:
  - Every source compiles with `javac -Xlint:all -Werror`. Hidden classes are compile-only stubs in `tests/stubs`
    and are never packaged.
  - **111/111 host checks pass** (`tests/host`).
  - **`onDraw` allocates 0 bytes** over 320 frames with every spring moving, counted per frame under `-Xint`
    (`tests/preview`, Java2D stand-ins). A control run with allocating text measuring reports ~700 KB, so the check
    does see allocations. The view also stops asking for frames once its springs settle.
  - An APK is built with aapt2, d8, zipalign and apksigner (throwaway key): **65,949 bytes**, `classes.dex` 108,172
    bytes, unshrunk.
  - Both RROs link.
- Host preview renders of the real `MenuView.onDraw` (`tests/build.sh` with `PREVIEW_OUT`):
  - 1240x1080, density 2 (320 dpi, from odin2thor's display config).
  - Theme17's host fallback colors (then the launcher's warm yellow seed; since the HypnOS violet); Roboto from Debian's fonts-roboto-unhinted
    (host only); sample values.
  - They are **not device screenshots**. The PNGs are outside the repo (scratchpad `shots/thormenu17-*.png`; the
    older `thormenu-*.png` show the first style).
  - The first round's previews found three overlaps (stats over tabs, footer label overflow, slider label vs
    track), all fixed.
- Sources read for every API, permission and protection level:
  - frameworks/base lineage-24.0, lineage-sdk and LineageParts
  - device/ayn/odin2thor and qcs8550-common (device states, display configs, keylayout)
  - hardware/ayn
  - agents 5 and 9's hwd command shapes
- From the lead, not checked by me: agent 10 checked the compiled SELinux policy and found that `platform_app` may
  connect to the hwd socket and `system_server` may read `ThorMenu.apk`.

## Not checked (needs the ROM build and/or a Thor)

- A Soong build: `platform_apis`, R8 with `proguard.flags` keeping `KeyHandler`.
- That system_server loads the handler from the APK. If not, the log shows "Could not instantiate device key
  handler", and the hwd fallback still opens the menu.
- That the bottom-display activity leaves the top game resumed, and that "Return to game" moves pad focus back.
- That `requestBaseStateOverride` really turns a panel off on this hardware.
- Per-panel brightness independence.
- Force landscape's rotation choice.
- The menu as it really looks on the panel.
- The hold time and the stock details that only reviews give (marked S7 in the doc).
- The DOCKED device state: it only appears once agent 5's state exists. ThorMenu looks it up by name.
- Frame pacing under load on the device: no allocation per frame is checked on the host, but frame times aren't
  measured. Measure with `dumpsys gfxinfo org.bananaos.thormenu` and the game's frame times while the menu is open,
  plus the time from the key press to the first frame (the bottom-screen activity path pays an activity start).
- The system palette's real colors on the menu.
- Dock end to end (agent 5's state, a TV, the launcher's SECONDARY_HOME); that `startActivityFromRecents` with a
  launch display moves a task to the TV.
- Recording: that the hidden `setDisplayIdToMirror` takes, and the file plays.
- Deep sleep: SELinux must allow system_server `fd use` and `fifo_file write` on `platform_app` (ThorMenu's pipe).
  If it doesn't, the command fails and is logged. Asked of agent 10.

## Open risks

- **The APP_SWITCH key is now always ThorMenu's while the screen is on.** If BananaLauncher expects to receive it
  during play, it won't. Per the lead, its own switcher stays reachable from inside it.
- **Hidden APIs are used through reflection**: `TaskInfo.displayId`, input↔display association,
  `freezeDisplayRotation`, USB functions, `PowerManager.wakeUp`, LineageSettings via `call`. A LineageOS update that
  renames one makes that control show "—" or fail quietly. It does not crash.
- **Brightness**: `DisplayManager.setBrightness` on the secondary panel depends on the device's brightness mapping.
  An older LineageOS needed a module for this (S5).
- **Bypass fallback**: when hwd has no BYPASS, LineageOS charging control is used instead. That is not true
  bypass: it stops charging at a limit.
- **Recording has no system privacy indicator** (the CAPTURE_VIDEO_OUTPUT path isn't MediaProjection). ThorMenu's
  own ongoing notification is the indicator; recording only starts from the menu, by the user.
- **Deep sleep** holds messages, alarms and downloads of non-exempt apps while the screen is off. That is why it is
  off by default and labelled risky.
- **Dock without agent 5's optional framework patch**: the top panel stays logically on (dark, black activity). Apps
  that pick the default display may still open there.

## Needs the owner's PC or Thor

- Building the ROM with `thormenu.mk` included, with BananaLauncher not in the same image (the lead handles that).
- On the Thor:
  - `logcat | grep -i -E "thormenu|device key handler"`
  - Press, hold and APP_SWITCH while a game runs on the top screen.
  - Every row once.
  - `dumpsys gfxinfo` for frame pacing.
  - A screenshot of each tab to replace the previews.
  - Dock with a TV; a recording; deep sleep on, screen off for a while, then `dumpsys deviceidle`.
