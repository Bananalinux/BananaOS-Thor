# 14: banana-wl instead of sway on the ROCKNIX image (AYN Thor)

Scope: an engineering plan for running BananaOS's own compositor, banana-wl (`system/banana-wl/banana-wl.c`, a
work in progress), in place of sway on the Thor's ROCKNIX image. On that image, sway runs for the whole session.
banana-ui itself is a client (`BANANA_DISPLAY=sdl`), the games are clients, and ROCKNIX's own scripts drive sway
over its IPC socket. On the Buildroot image, by contrast, banana-wl only runs around one program
(`usr/libexec/banana/run-wayland`). That mode belongs to another agent and is not changed here.

Sources read:
- This tree.
- banana-wl as it is now: 1531 lines, `meson.build` against wlroots 0.19, `buildroot/package/banana-wl`.
- ROCKNIX at the pin in `rocknix/ROCKNIX` (`4fc79d7c6fec6629f1d49a844aaba63f57a7c797`), sparse checkout of
  `projects/ROCKNIX/packages` and `devices/SM8550`. Paths below that start with `ROCKNIX:` are relative to
  `projects/ROCKNIX/packages/` at that commit.

Nothing was built or run for this plan. Line numbers are from the trees at the time of writing.

## Status (phases 1 and 2, host-tested; nothing on a Thor yet)

What was built and how it was tested is in `docs/review/09-compositor.md` ("Session mode and fixes" for phase 1,
"Phase 2: ROCKNIX" for phase 2).

| Plan item | Status |
|---|---|
| A1 requested output, A2 `--session`/`--socket`, A3 readiness, A4 control socket, A5 power and scale, A7 screencopy, A8 touch keeps focus, A9 `--ignore-input`, A11 stacked layout, A13 buffer headroom, A14 layer surfaces with no output, A17 `--log` | **done** (phase 1) |
| A10 runtime rules | **done** without `span` (vertical-check's window across both panels: stage 4) |
| A12 mode selection | **done** as `ctl mode WxH@Hz` / the bridge's `output X mode`; the chooser sets `system.display_mode`'s rate on the top output |
| A15 lazy Xwayland | **done** for `--x11` in session mode; the chooser doesn't pass `--x11` (nothing on the frontend path uses X) |
| A16 re-commit outputs after a VT/session change | **not done** |
| **A6 sway-IPC bridge** (3e) | **done** (phase 2): `--sway-ipc $SWAYSOCK`, the whitelist in 09's table, tested with the real swaymsg for every script in 1c |
| P7 of `19-gpu-stack.md`: wp_fifo_v1, wp_commit_timing_v1 | **done** (phase 2), in banana-wl's own `pacing.c`: wlroots 0.19 has **no** managers for them (19 is wrong there; they are wlroots 0.20's) |
| 4a the package | **done**: `rocknix/packages/wayland/banana-wl/package.mk`, built against ROCKNIX's wlroots; meson detects 0001-plane-rotation's field in `struct wlr_output_state` (`BANANA_WLR_PLANE_ROTATION`, `banana-wl --version`) |
| 4a tools | **done** behind `BANANA_COMPOSITOR=banana-wl` (default unchanged): `tools/rocknix-banana.sh` adds the package and `ADDITIONAL_PACKAGES`; `tools/rocknix-sideload.sh` takes a ROCKNIX-built banana-wl only (refuses others). `rocknix-register.py` untouched |
| 4b chooser and drop-ins | **done**: `usr/libexec/banana/compositor` (in the banana-wl package), `sway.service.d/banana-wl.conf` (ExecStart, ExecStopPost counting failures), `bananasway.service.d/banana-wl.conf` (`compositor wait`). Differences: failures are counted from systemd's `SERVICE_RESULT` (any failure, not only at start; Steam's stop isn't one), so `start_banana.sh` is unchanged; the Thor's values are defaults the hardware profile's `HW_WL_*` can override |
| 4b `start_banana.sh`/`run-rocknix`/`run-pc`/`start_mamegnw.sh` behind `COMP` (2c.3-2c.5) | **not done** (not banana-wl's files): under banana-wl their swaymsg calls go through the bridge and work |
| 2c.1/2c.2 banana-ui reads outputs from Wayland, no sway IPC under banana-wl | **not done** (banana-ui): its sway calls work through the bridge |
| 5a.1 host session test | **done**: `system/tests/banana-wl-test.sh` (session mode, pacing, the bridge) and `rocknix/tests/banana-wl-session.sh` (the chooser as sway.service runs it, ROCKNIX's scripts' swaymsg calls, Steam's stop, the fall-back) |
| 5a.2 sway tests run under both compositors, 5a.3 CORE-01 wakeups, 5a.4 the real image under qemu, 5a.5 package checks in `thor.sh` | 5a.5 is in `banana-wl-session.sh` instead; the others **not done** |
| 5b the Thor checklist | **to do**: 09's items 17-27 |
| Stage | stage 1 and most of stage 2 are ready to try (opt-in); stage 3 (default on the Thor) waits for the checklist |

---

## 0. Summary

- **Where things stand.** banana-wl already does the hard, performance-relevant part: wlroots' scene graph,
  everything full screen, direct scan-out, tearing, dmabuf feedback, explicit sync, no cursor, no decorations, and
  touch mapped per panel. It is missing everything a *session* compositor needs:
  - a mode that persists without a child program;
  - several clients placed by what they ask for, not only by title;
  - a control socket;
  - output power and scale;
  - screencopy;
  - readiness for systemd;
  - input routing that matches ROCKNIX's seat1 split.
- **Integration: replace sway inside its own unit.** Do it with a `sway.service` drop-in whose ExecStart is a small
  chooser (`usr/libexec/banana/compositor`). Do not add a new unit. Everything in ROCKNIX that names `sway.service`
  keeps working with no ROCKNIX patch:
  - `start_steam.sh` stops it and starts essway again.
  - essway and bananasway `Requires=` it.
  - `UI_SERVICE="sway.service bananasway.service"` names it, as do the `grep sway` checks in runemu.sh and 001-functions.
  - Its `ExecStartPre` writes the plane-rotation and scale-hint variables that ROCKNIX's patched wlroots reads.
- **Control.**
  - Banana's code uses a minimal native text protocol on `$XDG_RUNTIME_DIR/banana-wl.sock`.
  - ROCKNIX's own scripts use a small, whitelisted sway-IPC (i3-ipc) bridge on `$SWAYSOCK`, so they work unchanged:
    `swaymsg output * power`, `output X scale`, `get_outputs`, `get_tree` for the screenshot, and the no-op seat and
    cursor commands.
  - banana-ui stops polling sway. It reads output names and geometry from `wl_output`/`xdg-output` on its own Wayland
    connection and reacts to output events. That fixes CORE-01 parts 2 and 3 on both compositors.
- **Rollout.** ROCKNIX's setting `banana.compositor` (`sway` | `banana-wl`) chooses, and sway stays in the image as
  the fallback. Stage 1 is opt-in. Stage 3 makes banana-wl the default on the Thor. The chooser falls back to sway on
  its own after 3 failed starts in a boot.

---

## 1. Every sway feature the ROCKNIX image uses today

### 1a. sway's configuration (written by ROCKNIX, read once at sway's start)

`ROCKNIX:wayland/compositor/sway/autostart/111-sway-init` copies `config.kiosk` and appends lines.
`sway.service` runs `sway-config` (ExecStartPre) and then `sway.sh`.

| What | Where | Used in the Banana session? |
|---|---|---|
| `seat * hide_cursor 1000`, `default_border none`, `exec_always mako` | `ROCKNIX:wayland/compositor/sway/config/config.kiosk:1-3` | cursor and border: yes (cosmetic). mako: notifications from `mako-notify` (input_sense's brightness/volume toasts) |
| top output `transform <fbcon rotate>`, `WLR_CON`, `WLR_CON_TRANSFORM` into `095-sway` | `111-sway-init:67-93` | yes: `start_banana.sh:166` `BANANA_TOP=${WLR_CON}` |
| `mode …@RR` from `system.display_mode` | `111-sway-init:98-109` | yes when the owner set it (PERF-07's 120 Hz otherwise) |
| `swaybg_command -`, `allow_tearing yes`, `max_render_time off` on the top output | `111-sway-init:112-114` | yes |
| `exec /usr/bin/output_monitor` when a DP/HDMI connector exists | `111-sway-init:147-152` | only with an external display (USB-C DP) |
| `SDL_VIDEO_DISPLAY_PRIORITY=top,bottom` into `095-sway` | `111-sway-init:171` | yes: `start_banana.sh:126`, `start_mamegnw.sh:27` |
| `for_window [title=".*(Secondary\|\[w2\]\|Sub\|Bottom\|Screen 2\|GamePad).*"] move window to output <second>` | `111-sway-init:172` | yes: BananaDS, the Store, Döda Kvarter, Activity, mame-gnw's patterns |
| `for_window [title="RetroArch.*"] exec /usr/bin/vertical-check` | `111-sway-init:173` | yes (see 1c) |
| lowerdeck rules (`floating`, `fullscreen`, `move`, `no_focus`) | `111-sway-init:175-176` | no: `start_banana.sh:30-31` sets `rocknix.bottomscreen.type=banana` |
| virtual keyboard on seat0 and seat1 | `111-sway-init:178-179` | wvkbd |
| **Thor:** second output `power off`, then an `exec` that does `power on; transform 90; power off` | `111-sway-init:184-185` | yes. `start_banana.sh:124-149` waits for it and fights it |
| **Thor:** second-screen titles power the second output on and enable the bottom touchscreen | `111-sway-init:186-187` | yes |
| **Thor:** `top_touchscreen` mapped to DSI-2, `bottom_touchscreen` mapped to DSI-1, bottom touch `events disabled` | `111-sway-init:191-193` | yes. `start_banana.sh:150` enables it again |
| **Thor:** `top_touchscreen`, `bottom_touchscreen` and `InputPlumber_Keyboard` attached to **seat1** | `111-sway-init:194-196` | yes: touches and InputPlumber's keys never move or reach seat0's keyboard focus (see 3c) |
| EmulationStation-only lines (`reload`, a fake `cursor press`, `focus output`) | `111-sway-init:188-190` | no |
| `WLR_OUTPUT_ROTATE_PLANE=1`, `…_MAX_HEIGHT=1088` (output rotation on the DPU plane: ROCKNIX's wlroots patch `0001-plane-rotation`) | `ROCKNIX:wayland/compositor/sway/scripts/sway-config:50-54`, `ROCKNIX:hardware/quirks/platforms/SM8550/075-scanout-offload:42` | yes, by every frame |
| `WLR_FULLSCREEN_SCALE_HINT_FILE=/run/rocknix/fullscreen-scale-hint` (wlroots patch `0006-scene-fullscreen-fractional-scale-hint`) | `sway-config:58` | yes, with runemu's scanout scaling |
| unit environment: `XDG_RUNTIME_DIR=/var/run/0-runtime-dir`, `WLR_BACKENDS=drm,libinput`, `EnvironmentFile=095-sway, sway-daemon.conf, /run/sway/sway-daemon.conf`, `MemoryLow=96M`, `OOMScoreAdjust=-500`, `Restart=always` | `ROCKNIX:wayland/compositor/sway/system.d/sway.service:8-20` | yes |
| profile: `WAYLAND_DISPLAY=wayland-1`, `SWAYSOCK=$XDG_RUNTIME_DIR/sway-ipc.0.sock` (a fixed name: sway patch `sway-100.01-static-ipc-socket`), `SDL_VIDEODRIVER=wayland`, `XKB_CONFIG_ROOT` | `ROCKNIX:wayland/compositor/sway/profile.d/050-sway.conf:4-11` | yes: every client finds the compositor by these |
| Xwayland (sway is built with it: `sway/package.mk` depends on `xwayland`) | `ROCKNIX:wayland/compositor/sway/package.mk:7` | effectively no: nothing on the frontend path exports `DISPLAY` (grep of the pin: no `DISPLAY=:`). Wine is set to `wayland,x11` (`pc-games:196`) |

### 1b. Banana's own uses (this tree)

| What | Where |
|---|---|
| `for_window [title="^(BananaDS\|BananaFront\|Activity\|Store\|Döda Kvarter)( Bottom)?$"] fullscreen enable` | `rocknix/packages/ui/banana-frontend/sources/start_banana.sh:112` |
| `for_window [app_id="(?i)retroarch"] move window to output $WLR_CON` (the game panel keeps the bottom) | `start_banana.sh:114` |
| `for_window [app_id="(?i)(.*\.exe\|foot)$"] move window to output $WLR_CON, fullscreen enable` | `start_banana.sh:122` |
| `get_outputs` (the second output's name, its `transform`, its `power`), a 10 s loop turning it on again, `output <second> power on` | `start_banana.sh:126-149` |
| `input "0:0:bottom_touchscreen" events enabled` | `start_banana.sh:150` |
| `SWAYSOCK` found by glob | `start_banana.sh:161` |
| `BANANA_DISPLAY=sdl SDL_VIDEODRIVER=wayland`, `BANANA_TOP=$WLR_CON`, `BANANA_BOTTOM_OUTPUT` | `start_banana.sh:151,165-166` |
| `es_settings` and `scanout_reset_stale` (a `swaymsg output X scale 1` through 001-functions) | `start_banana.sh:8-11` |
| Steam launcher: `systemd-run … start_steam.sh` (stops sway; essway restarts the menu) | `start_banana.sh:58-73` |
| `swaymsg focus output $BANANA_TOP` before RetroArch with the game panel | `system/rootfs/usr/libexec/banana/run-rocknix:91` |
| `swaymsg focus output $BANANA_TOP` before a PC game | `system/rootfs/usr/libexec/banana/run-pc:20` |
| mame-gnw two-screen games: `for_window [title=".*\[GAME\].*Screen 1"] move window to output <second>, fullscreen enable` | `rocknix/packages/emulators/standalone/mame-gnw/scripts/start_mamegnw.sh:26-29` |
| BananaDS: two SDL windows, `"BananaDS"` and `"BananaDS Bottom"`, both `SDL_WINDOWPOS_CENTERED` + `FULLSCREEN_DESKTOP` (the title rule places the bottom one) | `rocknix/packages/emulators/standalone/bananads-sa/patches/0001-sdl-two-windows-and-pads.patch:42-50`; `start_bananads.sh:22` |
| Store, Döda Kvarter: `"<title>"` and `"<title> Bottom"`, the same way | `rocknix/packages/apps/banana-apps/patches/0010-sdl-two-windows.patch:56-59` |
| BananaFront: one window, `SDL_WINDOWPOS_CENTERED_DISPLAY(disp)` (asks for an output by display index) | `rocknix/packages/emulators/standalone/bananafront-sa/patches/0001-sdl-video.patch:81-83` |
| `grim` in the package's dependencies, for the quick menu's picture | `rocknix/packages/ui/banana-frontend/package.mk:12-13` |
| bananasway: `Requires=/After=sway.service`, `Conflicts=essway.service`, `Delegate=yes` | `rocknix/packages/ui/banana-frontend/system.d/bananasway.service:5-7,18`; sideload `rocknix/sideload/bananasway.service:5-7` |
| `UI_SERVICE="sway.service bananasway.service"` | `sources/099-banana-frontend:14`, `package.mk:74`, `rocknix/sideload/099-banana:13` |

**banana-ui's sway IPC** (`ui/src/kms_sdl.cpp`; the i3-ipc client is `swayAsk` at :61-104, message types at :105):
- **openSdl** (:144-154): `GET_OUTPUTS` (type 3). Each SDL display's sway name, matched by the output rect's x,y. The
  names are logged at :188-193 and used for `grim -o` and `move window to output`.
- **sdlRemember** (:235-247): `GET_TREE` (4). The game's view and the focused view, by pid, output and
  fullscreen_mode.
- **sdlRaise** (:251-256): `[pid=… title="^banana-ui top|bottom$"] fullscreen enable, focus`.
- **sdlRestore** (:259-267): `[con_id=…] fullscreen enable` and `[con_id=…] focus`.
- **handleSdl**, every 3 s with no game (:446-471): `GET_TREE`, then `GET_WORKSPACES` (type 1, :461), then
  `move window to output` or `move container to workspace … , fullscreen enable` (:467). This is CORE-01 part 3
  (`docs/review/01-ui-core.md:21-80`, confirmed in `verify-01.md`).
- **sheetUnder** (:346-366): `grim -t ppm -o '<output>' -` (needs wlr-screencopy).
- Callers in `ui/src/main.cpp`:
  - `homeMenu` (:3244-3266): `sheetUnder` at :3251, `sheetOpen` at :3253, `borrow` at :3266, `giveBack` at :3360.
  - `leaseBoth` at :3874.
  - The lease hand-off is skipped under a compositor at :3927.
  - The exposed redraw is at :4582.

(`ui/src/arrival.cpp` has no sway use. Its `sway` is an animation field, `arrival.h:57`.)

### 1c. ROCKNIX's own scripts that run in the Banana session and call sway

| Script | Calls | Effect if they fail |
|---|---|---|
| `ROCKNIX:rocknix/sources/scripts/runemu.sh:453-460,708` | `seat * hide_cursor 1000/0` (only when `UI_SERVICE` contains `sway`) | none (banana-wl draws no cursor) |
| `runemu.sh:489-605,634` + `ROCKNIX:rocknix/profile.d/001-functions:248-305` (`scanout_output_size`, `scanout_set_render`, `scanout_reset`, `scanout_reset_stale`) | `swaymsg -t get_outputs` (focused output's `current_mode`, `transform`, `name`; the other active one), `swaymsg output X scale S` | **performance**: on SM8550 `DEVICE_SCANOUT_SCALING=true` (`075-scanout-offload:44`), so every game launch renders below panel size and lets the DPU plane scale. Without it games render at full panel resolution |
| `runemu.sh:648-657` | `wlr-randr --output … --preferred` (per-game display mode restore) | the mode a game set stays |
| `001-functions:153-205` `sway_fullscreen` (PortMaster, several standalone start scripts) | `[app_id=…] fullscreen enable` | none (always full screen) |
| `ROCKNIX:rocknix/sources/scripts/vertical-check` (exec'd by the RetroArch rule) `:60-71` for the Thor | `output DSI-2 pos 0 0, output DSI-1 power on pos 340 1080`, then the RetroArch window `floating, resize 1240x2160, move absolute` **across both panels**; `input bottom_touchscreen events enabled` | vertical cores in RetroArch (melonDS/DeSmuME/vecx, vertical arcade) show on the top panel only |
| `vertical-check:140-190` (lowerdeck) | output power, `get_tree`, move lowerdeck | not used: `bottomscreen.type=banana` |
| `ROCKNIX:rocknix/sources/scripts/rocknix-fake-suspend:84-121` | `swaymsg "output * power off/on"` **only if** `system.suspend.dpms=1` **and** `pgrep sway` (`:89,109,403-404`); otherwise `bl_power` | the DPMS branch is not taken. The backlight branch still works |
| `ROCKNIX:apps/rocknix-screenshot/sources/rocknix-screenshot:33-40` (hotkey: `ROCKNIX:sysutils/system-utils/sources/scripts/input_sense:520-525`) | `get_tree` focused con's rect, `grim -g` | no screenshot (skipped anyway while RetroArch runs, `:16-20`) |
| `ROCKNIX:apps/mako-notify/sources/mako-notify.cpp:48,57` | `makoctl reload`, `swaymsg -t get_tree` focused app_id | no toast |
| `ROCKNIX:apps/rocknix-touchscreen-keyboard/sources/rocknix-touchscreen-keyboard:20-42` | `get_outputs` (the unfocused one), `output … power on`, starts `wvkbd-mobintl --output <second>` (layer shell); toggled by `kill -34` from input_sense `:517` | no on-screen keyboard from ROCKNIX's hotkey (banana-ui has its own, `ui/src/vkbd.cpp`) |
| `ROCKNIX:emulators/standalone/steam/scripts/start_steam.sh:162,169` | `seat seat1 fallback true/false` | none |
| `start_steam.sh:221-223,253,264` | `systemctl stop sway`, gamescope `--backend drm`, then `systemctl start essway` | **must keep working**: the menu's Steam tile depends on it |
| `ROCKNIX:sysutils/system-utils/sources/scripts/output_monitor:22-107`, `ROCKNIX:rocknix/sources/scripts/handle-hdmi-hotplug:10-43` | `wlr-randr`, `swaymsg -t subscribe '["output"]'` | external display (not a Thor goal) |
| `ROCKNIX:rocknix/sources/scripts/run:21` | `foot -F` when `UI_SERVICE` has sway | none |

**Not compositor features, but they interact with the compositor:**
- **The hotkey daemon** (`input_sense`, evdev) and **rocknix-hotkey/gptokeyb** (`ROCKNIX:apps/rocknix-hotkey/package.mk`,
  uinput) only need the compositor to pass a new uinput keyboard's keys to the focused window. banana-wl does
  (`new_input` :1019, `keyboard_key` :928).
- **InputPlumber's virtual keyboard** emits the AYN key as `KEY_HOME` and BTN_BACK as `KEY_F1`. See the comment in
  `rocknix/packages/ui/banana-frontend/sources/hw-thor.conf` above `HW_HOME_KEY`. sway keeps those keys away from games
  by putting that keyboard on seat1.
- **gamescope** is only used by Steam and Heroic, with sway stopped (`start_steam.sh:221-223`). It never runs nested
  in the Banana session.

---

## 2. What banana-wl covers, what it needs, what should be simpler

Line numbers are in `system/banana-wl/banana-wl.c`.

### 2a. Already covered

| sway feature | banana-wl |
|---|---|
| everything full screen, no borders or decorations, no bar or wallpaper | `view_configure` :314-336, `xdg_request_fullscreen`/`maximize` :455-463, decorations forced server-side and drawn by nobody :465-531 |
| the second-screen title rule (same words as `111-sway-init:172`) | `title_wants_bottom` :272-278, re-applied on retitle `xdg_set_title` :448-452 |
| output transform from the connector's panel orientation or `--rotate-top/--rotate-bottom` | `output_setup` :856-863 |
| touchscreen to panel mapping by sway identifier (`0:0:top_touchscreen`) | `map_touch` :986-1001, ident built in `new_input` :1030-1038 |
| no cursor drawn (`hide_cursor`) | never sets one (header :28-30, `pointer_moved` :1075-1082) |
| tearing (`allow_tearing yes`), render on the frame event (`max_render_time off`) | `output_frame` :772-799 |
| direct scan-out of a full-screen buffer, dmabuf feedback, explicit sync, presentation-time, fractional-scale, viewporter, single-pixel, content-type | `main` :1365-1392, `output_frame` :780-786 |
| xdg-output (clients learn the outputs' names and logical geometry) | `wlr_xdg_output_manager_v1_create` :1391 |
| layer shell (wvkbd, mako) and virtual keyboard | `new_layer_surface` :605-635, `new_virtual_keyboard` :1055-1061 |
| popups kept on their window's output | `popup_commit` :535-560 |
| Xwayland (eager; opt-in `--x11`) | :1466-1482, `xw_*` :637-757 |
| idle-inhibit accepted (there is no idle in either compositor here) | :1386 |
| hot-plugged outputs get a free role and windows are re-placed | `new_output` :905-925, `output_destroy` :810-830, `arrange_all` :356-365 |
| **stacking that fits banana-ui's hand-off**: the newest mapped window is raised (:408). Focus goes to a new window on the top output (:409-410). When the focused window unmaps, focus falls back to the newest top-output window (`refocus` :388-401) | this already does what `sdlRaise`/`sdlRestore` ask sway for. Under banana-wl those IPC round-trips become unnecessary (2c) |
| custom modes for headless tests (`--mode NAME=WxH`) | `parse_args` :1316-1329 |

### 2b. Needs adding (in priority order; the size is a rough guess at new C)

| # | What | Why (file:line of the user) | How |
|---|---|---|---|
| A1 | **Honour the output a client asks for** in `xdg_toplevel.set_fullscreen(output)` | banana-ui's windows are titled `"banana-ui top"`/`"banana-ui bottom"` (`kms_sdl.cpp:222`). They rely on SDL's per-display fullscreen request. `title_wants_bottom` is case-sensitive (`"Bottom"`), so **today both banana-ui windows land on the top output** (`view_target` :296-304 ignores the request; `xdg_request_fullscreen` :455-458 only re-sends the configure). BananaFront asks for a display too (`0001-sdl-video.patch:82`) | in `view_target`, after the rules and title rule: `v->xdg->requested.fullscreen_output` (wlroots 0.19 `struct wlr_xdg_toplevel_requested`), mapped to our `struct output`. Order (sway's: the request, then `for_window` overrides it): runtime rule > title rule > requested output > top. ~25 lines |
| A2 | **Session mode**: `--session` (no program; persist; SIGTERM ends with status 0; `on_sigchld` :1249 then only reaps). `--socket NAME` (fixed `wayland-1`, as `050-sway.conf:4` exports; `wl_display_add_socket` instead of `_auto` at :1447) | the compositor outlives every client. banana-ui and games come and go | gate `wl_display_terminate` in `on_sigchld`/`on_quit` and `spawn_idle` :1245 on `!opt.session`. ~40 lines |
| A3 | **Readiness**: write `READY=1` to `$NOTIFY_SOCKET` (no libsystemd: one `sendto`), and answer `ping` on the control socket, once the outputs are set up | `start_banana.sh:124-149`'s waiting exists because sway's start races the menu | ~20 lines |
| A4 | **Control socket** (section 3d) and `banana-wl ctl …` client mode in the same binary | replaces swaymsg for Banana's code | ~300 lines |
| A5 | **Output power on/off** (DPMS) and **output scale**, as control commands | `rocknix-fake-suspend:91,111` (through A6), runemu's scanout scaling (`001-functions:271,286`), `start_banana.sh:141` (goes away) | `wlr_output_state_set_enabled` (keep the layout entry; skip frames while off), `wlr_output_state_set_scale` + `arrange_all`. ~60 lines |
| A6 | **sway-IPC bridge** on `$SWAYSOCK`: a whitelist (3e) | ROCKNIX's scripts in 1c, unchanged | ~350 lines incl. JSON writers (`get_tree` minimal) |
| A7 | **Screencopy**: `wlr_screencopy_manager_v1_create` (grim ≤1.4) plus `wlr_ext_image_copy_capture_manager_v1_create` + `wlr_ext_output_image_capture_source_manager_v1_create` (grim ≥1.5) | `kms_sdl.cpp:350` (the quick menu's picture), `rocknix-screenshot:40`, every host test's `grim` | 3 calls. A copy is a GPU readback, only on request |
| A8 | **Touch never moves keyboard focus** (session mode default; `--touch-focus` to restore) | ROCKNIX puts both touchscreens on seat1 (`111-sway-init:194-195`) for this reason. Today `touch_down` :1142 and `cursor_button` :1105 call `focus_view`. A touch on the menu's game panel would take focus from RetroArch on the top panel (RetroArch pauses on focus loss when `pause_nonactive` is on, and gptokeyb's keys would go to the menu) | drop the `focus_view` on touch in session mode. ~5 lines |
| A9 | **Ignore list for input devices**: `--ignore-input ID` (repeatable; Thor: `4660:22136:InputPlumber_Keyboard`) | InputPlumber's keyboard carries the AYN key as `KEY_HOME` and BTN_BACK as `KEY_F1` (`hw-thor.conf` `HW_HOME_KEY` comment). On a single seat F1 reaches RetroArch (its menu key). sway sends it to seat1 (`111-sway-init:196`) | in `new_input`, skip a matching device (do not attach the keyboard). ~15 lines |
| A10 | **Runtime window rules** (`rule` command): title/app_id POSIX regex → top / bottom / output name / `span` | `start_mamegnw.sh:29` ("Screen 1"); `vertical-check` (`span`); spares the hard-coded list | a list consulted first in `view_target`; built-in second-screen rule is rule 0. ~80 lines (`span` placement: +40, needs A11) |
| A11 | **Stacked layout**: bottom output below the top one, centred (x = (Wtop−Wbot)/2, y = Htop) | `wlr_output_layout_add_auto` (:876) puts the outputs side by side. Every sway test config (`ui/tests/sway-test.sh:22-23`, `home-sway.sh:73`) and vertical-check's numbers (`:63,70`, 340/1080) assume stacked | `wlr_output_layout_add` with computed x,y once both roles are known. ~20 lines |
| A12 | **Mode selection**: `--mode-hz` / `mode NAME WxH@Hz` | `111-sway-init:98-109` (`system.display_mode`); PERF-07 (`docs/review/08-thor-performance.md:288-297`): top panel at 120 Hz in the menu | pick the matching `wlr_output_mode`. ~30 lines |
| A13 | **libwayland buffer headroom for frozen clients**: `wl_display_set_default_max_buffer_size(display, 1 << 20)` | the Thor button freezes a game's cgroup for minutes (`main.cpp:3190-3236`). A frozen client doesn't read its socket. Keyboard enter/leave, configures and output events queue up, and libwayland disconnects a client whose buffer fills. sway has the same exposure today | 1 line (wlroots 0.19 needs libwayland ≥1.23) |
| A14 | **Layer surfaces with no output**: only the keyboard (namespace starts with `wvkbd`, or `--keyboard`'s) goes to the bottom panel; others (mako's `notifications`) go to the top | `new_layer_surface` :612-615 sends every output-less surface to the bottom | ~5 lines |
| A15 | **Lazy Xwayland** in session mode (`wlr_xwayland_create(…, true)` instead of `false` at :1469), `DISPLAY` written to `$XDG_RUNTIME_DIR/banana-wl.env` | parity with sway (built with Xwayland). Nothing on the frontend path uses it today | ~10 lines. Off by default; turn on if a PortMaster port needs it |
| A16 | **Session (VT) changes**: on `session->events.active` true, re-commit each output's saved state (power, transform, mode, scale) | gamescope never runs alongside banana-wl (Steam stops the unit). A VT switch or libseat pause/resume is still possible (`kms_sdl.cpp:441-445` handled sway's version of it) | ~30 lines; verify on the Thor |
| A17 | **Log file**: `--log FILE` (`/var/log/banana-wl.log`, as `sway.sh` logs to `/var/log/sway.log`) | `journalctl -u sway` + log for bring-up | ~10 lines |

**Deferred (sway fallback covers these until they are done):**
- wlr-output-management-v1 (`wlr-randr`: `runemu.sh:652-655`, panel calibration, `handle-hdmi-hotplug`).
- `output_monitor` (external display).
- vertical-check's span (A10 `span` + A11).
- EmulationStation (`banana.frontend=0` always uses sway: section 4).

### 2c. Replace with something simpler

1. **banana-ui reads the outputs from Wayland, not from sway's tree.** This is the CORE-01 fix for both compositors.
   - New file: `ui/src/wl_outputs.{h,cpp}`, built only with `SDL=1`.
     - Make a second, private `wl_display_connect(NULL)`. Bind `wl_output` v4 (`name`, `description`, `mode`, `done`)
       and `zxdg_output_manager_v1` (`logical_position`, `logical_size`, `name`).
     - The xdg-output client header and code come from wayland-scanner at build time.
       `ui/Makefile` adds `pkg-config wayland-client` and wayland-protocols' `xdg-output-unstable-v1.xml` when
       `SDL=1`. ROCKNIX's `package.mk:13` adds `wayland wayland-protocols`.
     - The table it keeps: `{name, x, y, w, h, transform}`. It exposes the connection's fd
       (`wl_display_get_fd`) and a `changed` flag, set on `global`/`global_remove` of a `wl_output` and on its `done`.
   - `Display::openSdl` (`kms_sdl.cpp:144-154`): the names come from this table, matched by x,y exactly as now. Drop
     `swayAsk(SWAY_OUTPUTS)`. `sdlOut[s]` is always a connector name (`DSI-2`), so `grim -o` (:350) works on both
     compositors and on headless outputs (`HEADLESS-1`).
   - `Display::pollFds()` returns `{sdlTimer, wlOutputsFd}`, the second as a fallback. In `main.cpp`'s loop next to
     :4579, readable means `wl_display_dispatch`. A change sets `sdlRecoverUntil = now + 15 s` (CORE-01 fix part 2,
     the "real trigger" that `verify-01.md` asks for).
   - `handleSdl` (:446-471): run the window check only while `monoNs() < sdlRecoverUntil`, and only under sway.
     Under banana-wl, skip it: banana-wl re-places windows itself when an output returns (`arrange_all`). The
     3-quiet-seconds re-expose at :440 likewise runs only inside that window, and re-commits the surfaces instead of
     invalidating (CORE-01 fix part 2 as written in `01-ui-core.md:61-75`).
   - CORE-01 part 1 (the 50 ms pump, `sdlArm` :49-57) is banana-ui's own. Do it as written in `01-ui-core.md:46-60`,
     with the SDL Wayland fd as the real wake-up. It is independent of the compositor.
2. **Under banana-wl, `sdlRemember`/`sdlRaise`/`sdlRestore` become no-ops.**
   - Add `enum { COMP_NONE, COMP_SWAY, COMP_BANANA_WL } comp` to `Display`. Set it in `openSdl`: `banana-wl` when
     `$XDG_RUNTIME_DIR/banana-wl.sock` answers `ping`, else `sway` when `swayAsk(GET_VERSION=7)` answers.
   - Under banana-wl, a window opened later is on top and focused when it is on the top output (A1, :408-410).
     When the menu's windows close, focus returns to the newest top-output window, which is the game's (:388-401).
   - Every window is always full screen, so there is no "one fullscreen per workspace" to restore. `borrowSdl`,
     `giveBackSdl`, `sheetOpenSdl` and `sheetCloseSdl` keep their window opening and closing and lose all IPC.
   - Under sway the code stays as it is (the fallback).
3. **`start_banana.sh:110-152` shrinks to nothing under banana-wl:**
   - The fullscreen rules (:112, :122) are banana-wl's default.
   - RetroArch and `.exe`/`foot` go to the top output by default (:114, :122).
   - The bottom output's power, transform and touch dance (:124-150) is replaced by banana-wl's command line
     (`--rotate-bottom 90 --touch-bottom 0:0:bottom_touchscreen`, bottom on from the start, A3's readiness).
   - `SWAYSOCK` (:161) is not needed by banana-ui.
   - The block becomes `if [ "$COMP" = sway ]; then …as now…; fi`, with `COMP` from `/run/banana/compositor` (written
     by the chooser, section 4).
4. **`run-rocknix:91` and `run-pc:20`** (`swaymsg focus output`) are unnecessary under banana-wl: new windows open on
   the top output. Guard them with the same `COMP` test so they don't call into the bridge for nothing.
5. **mame-gnw** (`start_mamegnw.sh:29`): under banana-wl, use `banana-wl ctl rule add title '\[GAME\].*Screen 1'
   bottom`. Alternatively, keep the `swaymsg for_window …` line and let the bridge translate it to the same rule
   (3e). The script is Banana's, so do the native call behind the `COMP` test.

---

## 3. Multi-client needs (absent in the one-program Buildroot mode)

### 3a. Clients in a normal session

| Phase | Top output | Bottom output | Keyboard focus |
|---|---|---|---|
| menu | `banana-ui top` | `banana-ui bottom` | banana-ui top (it reads evdev itself. Focus only matters for SDL's activation state) |
| game with the game panel (RetroArch/BananaFront; `leaseSdl` :371-378 closes the top window) | game | `banana-ui bottom` (the panel) | game. **A8 is what keeps a touch on the panel from taking it** |
| game on both (`leaseBothSdl` :271-277 closes both) | game | game's "… Bottom" window (title rule) or its second requested output | game's top window (:409: a new bottom window doesn't take focus from the top one) |
| Thor button tap: menu over the frozen game (`borrowSdl` :281-303) | new `banana-ui top` over the game's | new `banana-ui bottom` over the game's | banana-ui (newest on top output) |
| tap again (`giveBackSdl` :305-313) | game's window uncovered | game's | game (refocus :388-401) |
| quick-menu sheet over a running game (`sheetOpenSdl` :317-333) | game, still running | new `banana-ui bottom` over the game's bottom | **game keeps it** (new window not on top output, :409). Under sway `sdlRaise` (:254) gives the sheet focus. That doesn't matter, because banana-ui grabs evdev (`input.grab(true)`, `main.cpp:3262`) |
| Steam | (compositor stopped by `start_steam.sh:223`; gamescope on DRM) | | |

**Stacking rule to keep (it is already the code): per output, the most recently mapped window is on top.** banana-ui
relies on opening new windows to cover the game and closing them to uncover it. Every output's windows are full
screen, so lower windows are occluded and wlroots' scene neither draws them nor sends them frame callbacks.

**Things banana-wl must not do in session mode:**
- raise a window on `set_title` or `request_activate` (xdg-activation is not offered; `xw_request_activate` :693-696
  only focuses an X11 window that is already mapped, which is acceptable);
- move a window to a new output because the other output was turned off for sleep (A5). Keep `v->output` and leave
  the layout entry in place while an output is powered off.

### 3b. The quick menu overlay

Keep the current design: a second xdg toplevel of banana-ui's on the bottom output, raised by being newer.

The alternative, a `zwlr_layer_shell` overlay surface (cheaper, never focused, and banana-wl already has the overlay
tree :1400-1404), needs banana-ui to speak layer-shell on a raw Wayland connection. SDL2 can't do that. Revisit only
if banana-ui gets its own Wayland backend.

The picture under the sheet (`sheetUnder`, `kms_sdl.cpp:346-366`) keeps using `grim -o <name>` once A7 is in.

Possible later improvement: `banana-wl ctl shot NAME` writes a PPM of the output's last committed buffer into a memfd
and hands it back over SCM_RIGHTS. That avoids grim's fork and exec plus its second Wayland connection, about
30-60 ms on the Thor.

### 3c. Input routing (what seat1 does under sway)

banana-ui reads every evdev device itself and grabs them while it owns the screen over a game. banana-wl only needs to
route for the clients:
- Touches go to the surface under the finger (`touch_down` :1134-1146), without changing keyboard focus (A8).
- Pointer clicks may still focus (a mouse on a USB-C hub).
- Keyboards go to the focused window. InputPlumber's keyboard is ignored (A9).

Do this with one seat. Don't copy sway's seat0/seat1 split: two `wl_seat` globals confuse SDL (it binds one) and
cost more code than A8 + A9.

### 3d. The control protocol (native)

The socket is `$XDG_RUNTIME_DIR/banana-wl.sock` (ROCKNIX: `/var/run/0-runtime-dir/banana-wl.sock`), mode 0600, so
only root can use it, as with sway's socket. The protocol is UTF-8 lines:
- Each request is one line.
- Each reply is zero or more data lines followed by `ok` or `err <reason>`.
- A connection may stay open for more requests.

`banana-wl ctl <words…>` is the client: it sends one line, prints the reply, and exits 0 on `ok`, 1 on `err` and
2 when there is no compositor. Scripts use that, so there is no socat dependency.

```
ping                                   -> ok
outputs                                -> output <name> role=<top|bottom|other> x= y= w= h= transform=<0|90|…>
                                          scale=<s> power=<on|off> mode=<WxH@Hz> ; ok
windows                                -> window <id> pid= app_id=<…> output=<name> focused=<0|1> title=<rest of line> ; ok
power <name|top|bottom|*> <on|off>     -> ok
scale <name|top|bottom> <s>            -> ok              (A5; runemu's scanout scaling through the bridge)
mode <name|top|bottom> <WxH>[@Hz]      -> ok | err no such mode
touch <identifier> <on|off>            -> ok              (events enabled/disabled)
rule add <title|app_id> <regex> <top|bottom|span|output-name>  -> ok <rule id>
rule del <rule id>                     -> ok
focus <window id>                      -> ok
watch                                  -> then, until the client closes: event output-added <name> / output-removed
                                          <name> / output-changed <name> / window-mapped <id> <output> /
                                          window-unmapped <id> / focus <id>
quit                                   -> ok, then the compositor ends (clients disconnected, status 0)
```

- **Window ids** are a counter assigned at map. They are never reused while the compositor runs.
- **Implementation**: a `wl_event_loop_add_fd` listening socket. Each client gets a `wl_event_source` and a line
  buffer (cap 4 KiB per line; an over-long line gets `err too long` and the connection is closed).
- **What it is for:**
  - **banana-ui** uses only `ping` (to detect the compositor). The `watch` subscription is optional, because
    wl_output events already carry what it needs.
  - **start_banana.sh** uses only `ping`.
  - **mame-gnw** and **run-rocknix** use `rule add`/`del`.
  - The bridge maps onto the same functions.

### 3e. The sway-IPC bridge (for ROCKNIX's scripts only)

banana-wl listens on `$SWAYSOCK` (`/var/run/0-runtime-dir/sway-ipc.0.sock`) and speaks i3-ipc framing ("i3-ipc", a
u32 length, a u32 type, then the payload, the format `kms_sdl.cpp:84-100` already implements). The real `swaymsg`
binary works against it.

| i3-ipc message | Supported as |
|---|---|
| `GET_OUTPUTS` (3) | `name`, `active`, `power`, `focused` (output of the focused window, else top), `rect`, `transform` (`"normal"`/`"90"`…), `scale`, `current_mode{width,height,refresh}` (the fields `runemu.sh:495-499`, `001-functions:253-258`, `rocknix-touchscreen-keyboard:24`, `start_banana.sh:128-147` read) |
| `GET_TREE` (4) | root → one `output` node per output → one `workspace` → `con` per mapped toplevel with `id`, `pid`, `app_id`, `name`, `rect`, `focused`, `visible`, `fullscreen_mode:1`, `type:"con"` (what `rocknix-screenshot:33-37`, `mako-notify.cpp:57`, `kms_sdl.cpp:114-127` and the tests' `wins()` read) |
| `GET_WORKSPACES` (1) | one per output, `name` = output's index, `visible:true`, `output` |
| `GET_INPUTS` (2) | `identifier`, `type` (`touch`/`keyboard`/`pointer`) |
| `GET_VERSION` (7) | `{"human_readable":"banana-wl …","variant":"banana-wl"}` (lets banana-ui and the tests tell the compositors apart) |
| `RUN_COMMAND` (0) | parsed with a small tokenizer (`;` and `,` separated, optional `[criteria]` prefix with `con_id`, `pid`, `app_id`, `title` regex). Supported: `output <n\|*> power on\|off`, `output <n> scale <s>`, `output <n> transform <t>` (accepted; logs if it differs), `input <id> events enabled\|disabled`, `input <id> map_to_output <n>`, `[…] fullscreen enable\|disable` (ok, no-op), `[…] focus`, `focus output <n>` (ok, no-op), `[…] move window\|container to output <n>`, `for_window [title\|app_id=…] move window to output <n>[, fullscreen enable]` (becomes a rule), `seat … hide_cursor\|fallback\|attach …` (ok, no-op). Everything else: `{"success":false,"error":"not supported by banana-wl"}`, logged once per distinct command |
| `SUBSCRIBE` (2) | `["output"]` only (for `output_monitor`, if ever enabled); others get `success:false` |

The bridge is on only when `--sway-ipc PATH` is given, which the chooser does on ROCKNIX. It is never used on the
Buildroot image.

Because `rocknix-fake-suspend:89,109` gates its DPMS branch on `pgrep "sway"`, that branch stays inactive. With the
default `system.suspend.dpms` unset it uses `bl_power` (`:403-404`), which works without any compositor. If the
owner sets DPMS on, carry a one-line ROCKNIX patch (`pgrep -x "sway|banana-wl"`) in `rocknix/patches/rocknix/`, which
`tools/rocknix-banana.sh` copies the way it copies `rocknix/patches/retroarch` (:76-80). That is a stage 3 item.

### 3f. Lifetime

banana-wl persists for the whole session, because it is the `sway.service` process (section 4).
- **banana-ui crashes**: bananasway restarts it (`Restart=always`, `bananasway.service:15-16`) against the same
  compositor.
- **banana-wl crashes**:
  - Every client loses its connection. bananasway (`Requires=sway.service`) is stopped, then started again when
    sway.service restarts (`Restart=always RestartSec=5`, `sway.service:19-20`).
  - The chooser counts these restarts (section 4). It does not count clean stops, such as Steam's `systemctl stop sway`.
- **SIGTERM** (`systemctl stop sway`, Steam, shutdown): close every client's connection, release DRM, exit 0. Don't
  wait for clients. A game started by the menu runs in ROCKNIX's `games.slice` scope and ends with its own unit
  (`runemu.sh:117`).
- **A game mid-flight when Steam stops the compositor**: impossible, because the menu only starts Steam with no game
  running.

---

## 4. Packaging on ROCKNIX and the staged rollout

### 4a. The package

Add `rocknix/packages/wayland/banana-wl/package.mk` (new; tools/rocknix-banana.sh installs it into the checkout as
`projects/ROCKNIX/packages/wayland/banana-wl`):

```make
# SPDX-License-Identifier: MIT
# banana-wl: BananaOS's Wayland compositor (system/banana-wl), the session compositor of the Banana frontend on
# two-screen handhelds in place of sway (chosen by usr/libexec/banana/compositor; sway stays as the fallback).
PKG_NAME="banana-wl"
PKG_VERSION="local"
PKG_LICENSE="MIT"
PKG_SITE="https://github.com/JorreFog/BananaLinux"
PKG_URL=""
# (ROCKNIX's wlroots: 0.19.3 with its plane-rotation and scale-hint patches, which change wlr_output.h, so
# banana-wl must be built against these headers, never Buildroot's; xcb because that wlroots has Xwayland)
PKG_DEPENDS_TARGET="toolchain wlroots wayland wayland-protocols libxkbcommon libinput libdrm pixman libxcb grim"
PKG_LONGDESC="BananaOS's Wayland compositor for the dual-screen frontend"
PKG_TOOLCHAIN="meson"

unpack() {
  mkdir -p ${PKG_BUILD}
  cp -a ${PKG_DIR}/sources/banana-wl/. ${PKG_BUILD}/
}
```

- **tools/rocknix-banana.sh**: add a section after "Banana's emulators and apps" (:51-70). It copies
  `system/banana-wl` without `build*/` or test binaries into `$PK/wayland/banana-wl/sources/banana-wl`, then copies
  `rocknix/packages/wayland/banana-wl/package.mk`.
- **tools/rocknix-register.py**: append `'banana-wl'` to `PACKAGES` (:42), so it lands in `ADDITIONAL_PACKAGES`.
- **ABI**: ROCKNIX's wlroots patch `0001-plane-rotation` edits `include/wlr/types/wlr_output.h`. A banana-wl built
  by Buildroot (`buildroot/package/banana-wl`) must therefore **not** be put on a ROCKNIX image.
  `tools/rocknix-sideload.sh` stays on sway until it can cross-build against a ROCKNIX build's sysroot. Make
  `stage()` refuse to copy a banana-wl.

### 4b. The chooser and the units

**`rocknix/packages/ui/banana-frontend/system.d/sway.service.d/banana.conf`** (new; the package installs it like
essway's drop-in):
```ini
[Service]
ExecStart=
ExecStart=/usr/libexec/banana/compositor
```
The unit keeps its name, `ExecStartPre=-/usr/lib/sway/sway-config` (which still writes `/run/sway/sway-daemon.conf`
with `WLR_OUTPUT_ROTATE_PLANE*` and `WLR_FULLSCREEN_SCALE_HINT_FILE`), its three `EnvironmentFile`s,
`XDG_RUNTIME_DIR`, `MemoryLow`, `OOMScoreAdjust` and `Restart`.

`Type=simple` stays, so the sway path is unchanged. Readiness for bananasway comes from an `ExecStartPre` on
bananasway instead (below).

**`rocknix/packages/ui/banana-frontend/sources/compositor`** (new, installed to `/usr/libexec/banana/compositor`):
```sh
#!/bin/sh
# sway.service's ExecStart (its drop-in): banana-wl or sway, by ROCKNIX's setting banana.compositor; sway when the
# frontend is EmulationStation, when banana-wl isn't installed, or after it failed 3 times this boot.
#   compositor          (the unit's start)      compositor wait     (bananasway's ExecStartPre: up to 10 s)
. /etc/profile.d/001-functions 2>/dev/null
R=/run/banana; mkdir -p $R
if [ "$1" = wait ]; then
  i=0; while [ $i -lt 100 ]; do
    [ -S "$XDG_RUNTIME_DIR/${WAYLAND_DISPLAY:-wayland-1}" ] &&
      { [ "$(cat $R/compositor 2>/dev/null)" != banana-wl ] || /usr/bin/banana-wl ctl ping >/dev/null 2>&1; } && exit 0
    sleep 0.1; i=$((i + 1)); done
  exit 0
fi
c=$(get_setting banana.compositor 2>/dev/null)
[ "$(get_setting banana.frontend 2>/dev/null)" = 0 ] && c=sway
[ -x /usr/bin/banana-wl ] || c=sway
n=$(cat $R/compositor-fails 2>/dev/null || echo 0)
[ "$c" = banana-wl ] && [ "$n" -ge 3 ] && { logger -t banana "banana-wl failed $n times: sway"; c=sway; }
echo "${c:-sway}" > $R/compositor
[ "$c" = banana-wl ] || exec /usr/bin/sway.sh
second=${SDL_VIDEO_DISPLAY_PRIORITY#*,}
echo $((n + 1)) > $R/compositor-fails   # (cleared by start_banana.sh once the menu is up)
export WAYLAND_DISPLAY=wayland-1
exec /usr/bin/banana-wl --session --socket wayland-1 --sway-ipc "${SWAYSOCK:-$XDG_RUNTIME_DIR/sway-ipc.0.sock}" \
  --top "${WLR_CON}" ${second:+--bottom "$second"} --rotate-top "${WLR_CON_TRANSFORM:-0}" --rotate-bottom 90 \
  --touch-top 0:0:top_touchscreen --touch-bottom 0:0:bottom_touchscreen \
  --ignore-input 4660:22136:InputPlumber_Keyboard --log /var/log/banana-wl.log
```

About the chooser:
- **The Thor literals** (`--rotate-bottom 90`, the touchscreen names, the InputPlumber id) are the ones ROCKNIX's
  own `111-sway-init:185,191-196` uses.
- **Where they belong**: following `banana-board-port`'s "reuse, don't fork", they move into
  `sources/hw-thor.conf` as `HW_WL_ROTATE` (`"top,bottom"`, here `0,90`: the top is already turned by ROCKNIX's
  `WLR_CON_TRANSFORM`), `HW_WL_TOUCH_TOP`, `HW_WL_TOUCH_BOTTOM` and a new `HW_WL_IGNORE_INPUT`. The first three are
  the keys `etc/banana/hw/thor.conf:42-44` already has for the Buildroot image. The chooser reads them from
  `/run/banana/hw.conf`. `099-banana-frontend` runs `rocknix-device` before `UI_SERVICE` starts
  (`099-banana-frontend:19`).
- **Device check**: banana-wl is only chosen when `/run/banana/board` is `thor`. Other ROCKNIX dual-screen devices
  keep sway.

**Other unit and script changes:**
- `bananasway.service`: add `ExecStartPre=/usr/libexec/banana/compositor wait`. The sideload's copy needs the
  `banana-ns` path in front.
- `start_banana.sh`, after `banana-ui` has logged `the menu at` (or just before its `exec`, in a background
  subshell that waits for that log line): `rm -f /run/banana/compositor-fails`. Also export
  `COMP=$(cat /run/banana/compositor)` for section 2c.3.
- `package.mk`: install `compositor`. Keep `grim` in `PKG_DEPENDS_TARGET`.

### 4c. Stages

| Stage | What ships | Default | Exit criterion |
|---|---|---|---|
| 0 (no image change) | banana-wl A1-A9, A11, A13, A14, A17; host tests (5a); banana-ui 2c.1 + 2c.2 (compositor detection, wl_outputs, CORE-01). banana-ui works under both compositors | sway | `ui/tests/sway-test.sh`, `rocknix/tests/home-sway.sh`, `gamepanel-sway.sh` pass with `COMPOSITOR=sway` **and** `COMPOSITOR=banana-wl` |
| 1 (opt-in) | the package (4a), chooser and drop-in (4b), `start_banana.sh`/`run-rocknix`/`run-pc`/`start_mamegnw.sh` behind `COMP` | sway. `set_setting banana.compositor banana-wl; systemctl restart sway` to try | the Thor checklist (5b) passes on the owner's device. No regression with the setting at sway |
| 2 | the bridge A6, A5 scale (runemu's scanout scaling), A7 screencopy, A12 modes, A16 | sway | screenshot hotkey, scanout scaling (`/run/rocknix/fullscreen-scale-hint` written, DPU plane scaling seen in `/sys/kernel/debug/dri/0/state`) and the quick menu's picture all work under banana-wl. Measurements in 5b show banana-wl ≤ sway on idle power, memory and frame time |
| 3 (default on the Thor) | `banana.compositor` unset counts as `banana-wl` when the board is `thor`; a Settings row (Settings > System > Display server: "BananaOS (faster)" / "sway (compatibility)") writes it through `rocknix-options` and restarts the unit; optional fake-suspend patch | banana-wl | a week of daily use with no fallback logged (`/run/banana/compositor-fails`, `journalctl -u sway`) |
| 4 (later) | A10 `span` (vertical-check), A15 lazy Xwayland, wlr-output-management (wlr-randr), external display | banana-wl | per feature |

**Fallback at every stage:**
- **One setting**: `set_setting banana.compositor sway`, then `systemctl restart sway` or a reboot.
- **Automatically**: after 3 failed starts in a boot.
- **With `banana.frontend=0`**: EmulationStation always gets sway.
- sway, swaymsg, its config and `111-sway-init` stay in the image untouched, and `111-sway-init` keeps writing
  `095-sway`, which the chooser reads.
- banana-ui keeps its sway path (`comp == COMP_SWAY`) as long as sway can be chosen.

---

## 5. Test plan

### 5a. On the host (headless wlroots, no Thor)

All tests run as root, like the existing sway tests. They are skipped if wlroots 0.19, meson, grim or SDL2 are
missing, in the manner of `system/tests/banana-wl-test.sh:19-30`.

1. **`system/tests/banana-wl-session-test.sh`** (new; reuses `system/banana-wl/tests/probe.c`). It runs
   `WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_HEADLESS_OUTPUTS=2 banana-wl --session --socket wayland-1 --mode
   HEADLESS-1=1920x1080 --mode HEADLESS-2=1240x1080 --top HEADLESS-1 --bottom HEADLESS-2 --sway-ipc $RT/sway-ipc.0.sock`
   and checks:
   - readiness: a Python `AF_UNIX` datagram socket as `NOTIFY_SOCKET` receives `READY=1`, and `banana-wl ctl ping`
     answers `ok`;
   - **A1**: a probe that requests fullscreen on the second `wl_output` lands on HEADLESS-2 (needs a
     `PROBE_FULLSCREEN_OUTPUT=<index>` option in `probe.c`), and a "… Bottom" title still wins over a request for
     output 0;
   - A11: `ctl outputs` shows HEADLESS-2 at `x=340 y=1080`;
   - **stacking**:
     - two probes on the top output: the second is on top. `grim -o HEADLESS-1` shows its colour.
     - Unmap it: the first is shown and focused again (`ctl windows`).
   - **A8**: with probe A focused on the top output and probe B on the bottom, a touch on B (injected with
     `WLR_LIBINPUT_NO_DEVICES` replaced by a uinput touchscreen where `/dev/uinput` exists; skipped otherwise) leaves
     A focused;
   - A5: `ctl power HEADLESS-2 off` makes `ctl outputs` say `power=off`, the probe's frame callbacks on HEADLESS-2
     stop, and the window stays on HEADLESS-2 after `power … on`;
   - **A13**: SIGSTOP a probe, generate 2000 focus changes (`ctl focus` alternating), SIGCONT it: the probe is still
     connected;
   - A6 with the real `swaymsg` binary (when installed):
     - `swaymsg -t get_outputs | jq` has the fields the 1c scripts read;
     - `swaymsg -t get_tree` has the probes;
     - `swaymsg 'output * power off'` turns both off;
     - `swaymsg 'for_window [title="X Screen 1"] move window to output HEADLESS-2'` makes a later "X Screen 1" probe
       land on the bottom output;
     - `swaymsg reload` returns `success:false`;
   - A7: `grim -o HEADLESS-2` returns a 1240x1080 PNG;
   - SIGTERM: exit status 0 and the socket is gone.
2. **The existing sway tests, parametrised.**
   - Factor their compositor start into a helper, `rocknix/tests/compositor.sh`, with `start_compositor`, `shot`,
     `wins` and `stop_compositor`. Under `COMPOSITOR=banana-wl`, `wins` is `banana-wl ctl windows`. Under sway it is
     today's `swaymsg -t get_tree` walk (`home-sway.sh:105-119`).
   - The tests to change: `ui/tests/sway-test.sh:20-30`, `rocknix/tests/home-sway.sh:73-80`,
     `rocknix/tests/gamepanel-sway.sh` and `rocknix/tests/bananads-sway.sh:16-24`.
   - `rocknix/tests/run.sh` runs each twice. They check the same things (window per output, frames counting and
     freezing, the sheet over a running game, the game panel's bottom window kept) under both compositors.
   - home-sway.sh's "the menu's windows at the start" (:121) and "over the game" (:145) checks are exactly the
     section 3a table.
3. **CORE-01 on the host**: under each compositor, start `ui/banana-ui` (SDL=1) on the fixture and leave it idle for
   30 s. Read `/proc/<pid>/schedstat`'s third field (the wakeup count) before and after. The bar is under 40 wakeups
   per 30 s, against about 600 today (`verify-01.md`'s numbers: 21 Hz to 1 Hz). Also there must be no `GET_TREE` in
   the bridge's log under banana-wl.
4. **ROCKNIX's image under qemu**: add a `BANANA_REAL_WL=1` variant beside `rocknix/tests/real-image.sh:372-412`'s
   `BANANA_REAL_SWAY=1`. It runs the image's own `banana-wl` through the chooser, with `WLR_BACKENDS=headless`, the
   real `start_banana.sh`, and outputs `HEADLESS-1` 1920x1080 and `HEADLESS-2` 1080x1240 with `--rotate-bottom 90`.
   It checks:
   - `ctl outputs` gives `HEADLESS-2 … w=1240 h=1080 transform=90 power=on`;
   - banana-ui's windows are full screen at `0,0 1920x1080` and `340,1080 1240x1080`;
   - `/run/banana/compositor` says `banana-wl` and `compositor-fails` is cleared.

   Also static checks in `real-image.sh`'s style (:84-100):
   - `sway.service` still has `ExecStartPre=-/usr/lib/sway/sway-config`;
   - `050-sway.conf` still exports `WAYLAND_DISPLAY=wayland-1` and `SWAYSOCK`;
   - `start_steam.sh` still does `systemctl stop sway` and `systemctl start essway`;
   - `rocknix-fake-suspend` still gates on `pgrep "sway"`;
   - wlroots' patches still read `WLR_OUTPUT_ROTATE_PLANE` and `WLR_FULLSCREEN_SCALE_HINT_FILE`.

   A ROCKNIX bump that changes any of these fails here.
5. **Package checks** in `rocknix/tests/thor.sh`, next to its unit checks at :141-142:
   - the drop-in exists;
   - `compositor` passes `sh -n`;
   - `bananasway.service` has the `wait` ExecStartPre;
   - `tools/rocknix-banana.sh` on the made-up checkout produces `packages/wayland/banana-wl/sources/banana-wl/meson.build`;
   - `rocknix-register.py` lists banana-wl in `ADDITIONAL_PACKAGES`.

### 5b. On the Thor (ROCKNIX image built with stage 1 or 2)

**Before.** With sway (setting unset), record the baseline. All of it is in
`docs/review/08-thor-performance.md:515-527`'s table plus:
- `grep -E '^(Rss|Pss)' /proc/$(pidof sway)/smaps_rollup`;
- idle CPU over 60 s on the home screen (`top -b -d 60 -n 2`);
- battery drain over 30 min idle on the menu (`/sys/class/power_supply/*/power_now` sampled every 10 s);
- `cat /sys/kernel/debug/dri/0/state` with a RetroArch game and with a BananaDS game: the plane, fb owner, rotation
  and scaling.

**Switch.** `set_setting banana.compositor banana-wl; systemctl restart sway`. Then check:
- `journalctl -u sway -b` and `/var/log/banana-wl.log`: the `output DSI-2: top, …turned …` and `output DSI-1: bottom …
  turned 90` lines, the touchscreen mapping lines, and `ignored InputPlumber_Keyboard`.
- `/storage/.config/banana-data/banana/logs/banana-ui.log`: `display (SDL wayland): screen 0 on display … 1920x1080`
  and `screen 1 … 1240x1080`, with real connector names.

**Checklist.** Each item is pass or fail, with a photo when the result is visual:
1. Both screens are upright and filled at boot, with no bottom-panel blackout in the first 10 s (the race
   `start_banana.sh:142-149` worked around).
2. Touch works on both menus, at the right spot on each panel.
3. **RetroArch GBA game with the game panel**:
   - the game is on the top and the panel on the bottom;
   - tapping the panel does not pause RetroArch and the game keeps getting the pad (A8);
   - BTN_BACK does not open RetroArch's menu (A9).
4. BananaDS (two windows): the bottom window gets the stylus. The Thor button's tap, tap-again and hold (quick menu)
   behave as in `home-sway.sh` (frozen under the menu, running under the sheet, the picture under the sheet correct:
   A7).
5. Game & Watch two-screen game (mame-gnw rule); the Store and Döda Kvarter (title rule); BananaFront.
6. **Steam**: the tile opens Big Picture under gamescope (the compositor is stopped). Quitting Steam returns to the
   menu under banana-wl (`systemctl start essway` → `Requires=sway` → the chooser).
7. Fake suspend: lid close and open, and the power button, with `system.suspend.dpms` unset. Repeat with it set to 1
   if the patch is in (stage 3).
8. Hotkeys: brightness and volume (input_sense), and the screenshot hotkey in a non-RetroArch game, which writes
   `/storage/roms/screenshots/*.png` (stage 2).
9. **Scanout scaling** (stage 2): a game whose `rocknix.scaling.*` renders below panel size.
   `/run/rocknix/fullscreen-scale-hint` is written; `swaymsg -t get_outputs` (through the bridge) shows the scale;
   the DPU state shows the plane scaling the client's buffer. After the game the scale is back to 1
   (`scanout_reset`).
10. Fallback:
    - `kill -9 $(pidof banana-wl)` three times: the third restart comes up as sway, and banana-ui is back on both
      screens.
    - `set_setting banana.compositor sway`, then reboot: sway.
    - `banana.frontend=0`: EmulationStation under sway, with lowerdeck.
11. Soak: two hours of mixed play. There must be no `banana-wl ended`, no client disconnect in banana-ui.log, and
    RSS must stay flat.

**After.** Repeat the baseline numbers. Stage 3 needs banana-wl at most equal to sway on idle CPU and power, and lower
on memory. With CORE-01's banana-ui side fixed, compare both compositors with the fixed menu, so that the comparison
measures the compositor alone.

---

## 6. Risks and open questions

- **SDL's display order and names under banana-wl**:
  - Which SDL ROCKNIX ships (SDL2 or sdl2-compat over SDL3) decides whether `SDL_VIDEO_DISPLAY_PRIORITY` reorders
    displays and what `SDL_GetDisplayName` returns.
  - 2c.1 removes banana-ui's dependence on SDL's names. A1's precedence (title rule before requested output) keeps
    BananaDS, the Store and Döda Kvarter right whichever display SDL calls 0.
  - Check on the Thor: item 4 of 5b.
- **ROCKNIX's wlroots patches with a different compositor.** `0001-plane-rotation` touches
  `types/scene/wlr_scene.c` and the output render path, which banana-wl uses as sway does. banana-wl's own scan-out
  detection (`output_frame` :780-786) may log "off" while the plane rotates. That is cosmetic, but verify it with the
  DPU state (5b baseline).
- **The bridge is a compatibility debt.** Keep it to the whitelist in 3e. Log every unsupported command once. Check
  that log after each ROCKNIX bump (`rocknix-sync`), and add a command only with a script that needs it.
- **vertical-check's span** is the one ROCKNIX dual-screen feature with no banana-wl answer before stage 4. Vertical
  cores in RetroArch show on the top panel only, until A10 `span` exists or the owner switches to sway. BananaDS, the
  Banana NDS emulator, is unaffected.
- **docs/review/09-compositor.md** (referenced by `system/tests/banana-wl-test.sh:16` for the Buildroot side) is not
  in the tree at the time of writing. The Buildroot mode's flags (`--keep-bottom`, `--keyboard`, the one-program
  exit) must keep working when `--session` is added. `system/tests/banana-wl-test.sh` guards that.
