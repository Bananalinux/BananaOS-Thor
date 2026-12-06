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
- `android/product/gaming/thormenu.mk`: `PRODUCT_PACKAGES += ThorMenu`.
- `docs/gaming-lineage/thormenu.md`: the stock menu (sources S1–S8), the control → backend table, key capture,
  frame pacing, hwd commands, permissions, the dock state, and a checked/unchecked list.

## Checked here, and how

- `android/thormenu/tests/build.sh`, run against the API 37 SDK `android.jar` and build-tools 37:
  - Every source compiles with `javac -Xlint:all -Werror`. Hidden classes are compile-only stubs in `tests/stubs`
    and are never packaged.
  - **83/83 host checks pass** (`tests/host`).
  - An APK is built with aapt2, d8, zipalign and apksigner (throwaway key): **49,565 bytes**, `classes.dex` 78,448
    bytes, unshrunk.
  - Both RROs link.
- Host preview of the real `MenuView.onDraw`:
  - Drawn through Java2D stand-ins for Canvas/Paint at 1240x1080, density 2 (320 dpi, from odin2thor's display
    config).
  - Liberation Sans in place of Roboto; sample values.
  - It is **not a device screenshot**. The PNGs are outside the repo (scratchpad `shots/thormenu-*.png`).
  - It found three overlaps (stats over tabs, footer label overflow, slider label vs track), all fixed.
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
- Frame pacing under load: designed for (persistent process, no inflation, hardware-layer slide-in, worker thread,
  coalesced writes, stats only while open) but never measured. Measure it with `dumpsys gfxinfo
  org.bananaos.thormenu` and the game's frame times while the menu is open.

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

## Needs the owner's PC or Thor

- Building the ROM with `thormenu.mk` included, with BananaLauncher not in the same image (the lead handles that).
- On the Thor:
  - `logcat | grep -i -E "thormenu|device key handler"`
  - Press, hold and APP_SWITCH while a game runs on the top screen.
  - Every row once.
  - `dumpsys gfxinfo` for frame pacing.
  - A screenshot of each tab to replace the preview.
