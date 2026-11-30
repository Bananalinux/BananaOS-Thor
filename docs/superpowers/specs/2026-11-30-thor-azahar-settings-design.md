# Thor: Azahar's own settings screen (3DS), before and during a game

Status: design, 2026-11-30. First emulator of the owner's "every emulator gets its own interface" request.

## Intent

The owner wants every emulator on the AYN Thor (BananaOS sideloaded on ROCKNIX) to have its own settings screen in
BananaOS, made for the Thor's buttons and touch, so nobody has to use an emulator's own desktop menus. Azahar (3DS)
comes first. The owner wants to change **resolution** and **screen layout** most, and wants to change them **both
from Settings before playing and while a game runs**. The layout choices must be **the ones Azahar's Android app
offers** (the owner knows those from the Thor's Android side). Azahar is the pattern the other emulators follow later.

Loading games is NOT part of this: the front page already does that (owner, 2026-11-30).

## Goals

- A Nintendo 3DS page in Settings with Azahar's resolution and layout settings, named and ordered as in Azahar's
  Android app; and the same rows on a 3DS game's own page (per-game overrides, empty = follow the system's).
- The same rows reachable during a 3DS game from the in-game menu, and applied **live**: the game keeps running (no
  restart) for every row that can be applied live.
- Settings that turn out not to apply live get marked "applies on restart" with a "Restart game now" action that saves a
  state first and loads it after the restart (the owner picked live apply with restart only as the fallback).
- Layouts as in Azahar Android:
  - Main screen (top panel) layout: Large screen, Single screen, Side by side, Hybrid, Original.
  - Second display (bottom panel) layout: Other screen (default), Top screen, Bottom screen, Side by side, Original,
    Hybrid, Large screen. (Android's names; enum `SecondaryDisplayLayout` already exists in Azahar's core.)
  - Swap screens, small screen position (8 places), large screen proportion, screen gap, aspect ratio (Default, 16:9,
    4:3, 21:9, 16:10, Stretch).
  - Resolution: 1x (native) upward, as Android lists it. Today it is 1x (400x240 stretched on 1920x1080: soft).

## Non-goals

- Android's Custom layout (drag and size each screen by touch). Left out of the first version (my call: the owner
  didn't answer whether they use it; it is a separate editor). Add later if the owner misses it.
- Portrait layouts (the Thor is held in landscape).
- Other Azahar settings (shaders, CPU clock, audio...) and other emulators. They follow once Azahar's pattern works.
- Game loading or a games list inside the emulator screen.
- The full-image (Buildroot) build's `run-azahar`. This targets the sideload the Thor runs now; the image copies it later.

## Anti-goals (a failure even if it works)

- Changing a setting freezes the top panel (DSI wedge). The top panel has wedged on modesets and DSI writes before
  (memories thor-dsi-wedge, thor-survey-1129): a layout or resolution change must NOT modeset, change refresh rate or
  write DSI; it only changes what Azahar draws into its two existing windows.
- A live change loses game progress, or the in-game menu stays up over a static image long enough to burn the OLEDs.
- ROCKNIX's start script or ES quietly overwrites the owner's choice at the next launch (it does today, see below).

## How it works today (found 2026-11-30)

- The sideload launches 3DS games through ROCKNIX: `runemu.sh` -> `/usr/bin/start_azahar.sh` -> ROCKNIX's prebuilt
  `/usr/bin/azahar` (219d743, Qt, Wayland). BananaOS's own `system/rootfs/usr/libexec/banana/run-azahar` is the
  full-image path and is not used on the sideload.
- `start_azahar.sh` rewrites `/storage/.config/azahar/qt-config.ini` at every launch from ROCKNIX's `system.cfg`
  (`3ds.screen_layout`, `3ds.resolution_scale`, per game `3ds["<rom>"].<key>`): layout only 1a/1b/2/3/5 (5 = Separate
  windows, Azahar's `layout_option=4`; dual-screen default), resolution only 0-3. The Thor has `3ds.screen_layout=5`.
- BananaOS's game page already edits these ROCKNIX options through `system/rootfs/usr/libexec/banana/rocknix-options`
  (system.cfg + es_features.cfg). `emulators-extra.conf` can add an emulator to a system and make it the default.
- Azahar desktop (Qt) has no second-display layout: in "Separate windows" the second window only shows the 3DS bottom
  screen. The core already has `SecondaryDisplayLayout` and the layout code (`src/core/frontend/framebuffer_layout.cpp`);
  only the Android front end uses it.
- Azahar Qt's settings dialog applies layout changes live (`GMainWindow::OnConfigure` -> `ApplyConfiguration`,
  `UpdateSecondaryWindowVisibility`); the renderer reads `resolution_factor` in `renderer_base.cpp`. Whether a
  resolution change mid-game is clean on the Thor's GPU is NOT verified yet.
- An AzaharPlus 2126.2-A cross-build kit exists: branch thor/azaharplus (~/bl-thor-azplus, WIP commit 9e8d2d6a:
  fetch/patch/cross-build/bundle, 3 patches, linked on the PC 2026-11-23, never run on the Thor). The owner uses Azahar
  Plus on the Thor's Android side.
- The in-game menu: on the Thor, Home over a game brings up the menu over the frozen game (held) or the quick menu
  (`ui/src/input.h` HomeTap; `ui/src/settings_quick.cpp`). Settings pages are built in `ui/src/settings.cpp`
  (the DS's page and per-game page are the model).
- The 3DS stress ROM (thor/3ds-stress, ~/bl-thor-3ds) stalls on ROCKNIX's Azahar 219d743 after 4-20 frames; it runs on
  PC Azahar 2127.0.1.

## Approaches (chosen in conversation)

How to change settings during a game:

- **A. Control hook in Azahar (CHOSEN by the owner).** A small Azahar patch: BananaOS tells the running Azahar "settings
  changed", Azahar re-reads its layout/renderer settings and applies them as its own settings dialog does. Game keeps
  running. Cost: one more patch to carry, like the 3 already carried.
- B. Save state, quit, rewrite config, relaunch, load state. Works for every setting with no Azahar change, but 10-15 s
  and a visible restart per change. Kept only as the fallback for settings that don't apply live.
- C. Press Azahar's own hotkeys (swap, cycle layout) for the user. Can't set resolution or a specific layout. Rejected.

Consequence of A and of "like Android": we ship **our own patched Azahar build** on the sideload instead of ROCKNIX's
binary, and our own launch path that doesn't let `start_azahar.sh` overwrite the settings.

## Decided

Owner's decisions: Azahar first; resolution + screen layout; before playing AND during a game; layout options as in
Azahar Android; live apply (A) with restart as fallback; no game loading in it; **base = AzaharPlus** (owner,
2026-11-30).

My calls (owner to check):
1. **Base: AzaharPlus** (CONFIRMED by the owner 2026-11-30), built with the existing thor/azaharplus kit (the owner uses Azahar Plus on Android; the kit
   already cross-builds and bundles it). It is also newer than ROCKNIX's 219d743, which may fix the 3DS stress-ROM stall.
2. **Two Azahar patches** on top of the kit's 3:
   - second display layout for the Qt build: the main window draws `layout_option` (Android's landscape set), the
     second window draws `secondary_display_layout`, using the core's existing layout code;
   - the control hook: the running Azahar re-reads `qt-config.ini` and applies it, on a signal from BananaOS.
3. **Own launch path**: an `emulators-extra.conf` line makes the patched build the 3DS default (ROCKNIX's Azahar stays
   selectable as the fallback); its start script writes `qt-config.ini` from BananaOS's settings and never maps the
   ROCKNIX `screen_layout`/`resolution_scale` values over them.
4. **Per-game like the DS**: system values on Settings > Nintendo 3DS, per-game overrides on the game page.
5. **In-game**: the in-game menu (Home over a 3DS game) gets a "3DS screen" page with the same rows; a change is sent to
   Azahar at once so the owner sees it under/after the menu. While the menu covers the bottom panel the game is paused.
6. **No ROCKNIX scan-out scaling on our path** (builder check): ROCKNIX's start_azahar.sh, under runemu.sh's
   `DEVICE_SCANOUT_SCALING`/`SCANOUT_*`, changes sway's output scale, the display sharpening and overrides
   `resolution_factor` with `scanout_internal_scale`. Our start script does none of that: Azahar's windows stay at
   panel size and the GPU scales, so a resolution change never touches the output (anti-goal). Speed per factor is
   measured on this path, not ROCKNIX's numbers.
7. **In-game page lives in the quick sheet** (Home tap: bottom panel, game keeps running, top panel shows the change
   at once). The full menu (Home held, game frozen) gets the same rows; changes made there are sent when the game is
   thawed.
8. **An in-game change is saved as this game's override** by default, with the DS game page's "For" row (this game /
   all 3DS games) to make it the system's value instead.
9. **"Restart game now"** goes through the same launch path as starting any game (same panel risk as a normal
   launch, no extra modesets), after a save state.
10. **"Enable secondary display"** (Android's switch) is included; "off" blanks the bottom window's picture, it never
   hides or unmaps the window (a "Secondary" window appearing makes ROCKNIX's sway config power the bottom panel:
   wedge-suspect path).
11. **Own config folder** for our build (not ROCKNIX's /storage/.config/azahar), so ROCKNIX's Azahar as fallback can't
   overwrite it; game saves (sdmc/nand) shared with it, save states kept per build.
12. **Resolution range** offered: what Android offers, with a note on the page that above ~3x the Thor may not hold
   full speed (to be measured).

## Constraints

- Thor safety rules: never take the panels while the owner plays; DSI error count 0 before and after every KMS-touching
  test; no grim of DSI-2 while a game runs; /run/thor-panels.lock for device tests; no long static images, hourly OLED
  refresh pass; screenshots after every device step, recordings for anything moving.
- Test with stress ROMs first (the 3DS stress ROM), real games only as the last check.
- No kernel/ABL changes. Userspace + sideload update only.
- BananaOS quality gate (`make test`, `make theme-studio`) before any push; reliable-coding + systematic-bugtesting.
- GPL: Azahar is GPL-2.0; patches and the build kit are published with the sideload as the kit already is.

## Left to the builder

- The control hook's transport (signal, fifo or socket) and how Azahar re-reads only the layout/renderer sections.
- Exactly which rows apply live; measure each on the Thor and mark the rest "applies on restart".
- How "Restart game now" saves and loads the state (Azahar's save-state slots / command line).
- Where BananaOS stores the 3DS system and per-game values (settings.conf keys vs a per-game conf like the DS's).
- Row wording and help text, translations (TSV), theme look (the Thor's OLED material look).
- Resolution speed measurements per factor with the stress ROM.
