# 09 — banana-wl: a compositor of BananaOS's own in place of sway

The AYN Thor's image started sway (package `sway-lite`) around every program that draws through Wayland: the
standalone emulators with a window of their own (Azahar, Dolphin, PPSSPP, Flycast, xemu, Vita3K, ARMSX2, ScummVM),
the browser (Cog/WPE), Wine through Box64, and the PC games' terminal (foot). `usr/libexec/banana/run-wayland` wrote a
sway configuration for each run, started the program from it with `exec`, and ended sway with `swaymsg exit`.

`banana-wl` does the same job with that configuration built in and nothing else. It is wlroots 0.19's scene graph,
about 2,300 lines of C including comments, and an 89 KB stripped binary that links only wlroots, libwayland-server,
libxkbcommon, libinput and libc. It has no configuration file, bar, cursor theme, key bindings or window
decorations, and only a small line-based control socket (see "Session mode and fixes" below). It starts the program
itself and exits with the program's status. With `--session` it can also run for a whole session, as the ROCKNIX
image's compositor in place of sway (`docs/review/14-rocknix-compositor.md`).

## Files

| Path | What |
|---|---|
| `system/banana-wl/banana-wl.c` | The compositor. |
| `system/banana-wl/meson.build` | Its build: wlroots-0.19 and the server headers of xdg-shell, tearing-control, content-type and wlr-layer-shell. |
| `system/banana-wl/protocol/wlr-layer-shell-unstable-v1.xml` | The layer-shell protocol (wlroots' copy). wayland-protocols does not ship it. |
| `system/banana-wl/tests/probe.c` | The test client. It prints the size it was configured to, whether it is full screen, and which `wl_output` it entered. It can rename itself after it is shown, or draw its buffer turned (`PROBE_BUFFER_TRANSFORM`). `--multi` opens several long-lived windows (each may ask for an output, SDL-style), reports keyboard focus and its colours, and can animate (`PROBE_ANIMATE`); `--layer H` is an on-screen-keyboard stand-in with an exclusive zone. |
| `system/tests/banana-wl-test.sh` | The host test: run-wayland → banana-wl, headless, at the Thor's panel sizes, then session mode with several clients and the control socket. It skips cleanly without wlroots 0.19. |
| `buildroot/package/banana-wl/{Config.in,banana-wl.mk}` | The Buildroot package: a `meson-package` with the local site `system/banana-wl`. |
| `buildroot/Config.in` | Sources the new package, next to sway-lite. |
| `buildroot/configs/banana_thor_defconfig` | `BR2_PACKAGE_BANANA_WL=y` and `# BR2_PACKAGE_SWAY_LITE is not set`. |
| `system/rootfs/usr/libexec/banana/run-wayland` | Uses banana-wl when `/usr/bin/banana-wl` is there and falls back to sway otherwise. |
| `system/tests/run-wayland-test.sh` | Sets `BANANA_WL=/nonexistent` so it still tests the sway fallback. |

**Why `system/banana-wl/`:** it is a system program and not part of the menu. It sits beside `system/bananad`, the
other C program BananaOS builds for the image with its own Buildroot package, and that package is local-site like
`package/bananad`. `ui/` is banana-ui and its helpers.

## Design

- **The process model.** `run-wayland` writes a small `$RUN/wl/child` script that sets the toolkits' environment
  (`SDL_VIDEODRIVER`, `QT_QPA_PLATFORM`, `SDL_VIDEO_DISPLAY_PRIORITY` and the rest), drops the menu's lease shim from
  `LD_PRELOAD`, and runs `exec "$@"`.
  - It runs `setsid banana-wl <options> -- $RUN/wl/child <program...>` and passes SIGTERM, SIGINT and SIGHUP on to
    banana-wl.
  - banana-wl brings up its outputs, then (and after Xwayland is ready, with `--x11`) forks the program with
    `setsid` and with the event loop's blocked signal mask cleared. It sets `WAYLAND_DISPLAY`, `BANANA_WL_TOP` and
    `BANANA_WL_BOTTOM`, and sets `DISPLAY` only with `--x11`.
  - When the program ends (SIGCHLD through the event loop), banana-wl exits with its status, or 128 plus the signal
    if a signal ended it.
  - The swaymsg/status-file/pid-file handshake is gone.
- **Quit.** A SIGTERM goes to the program's process group, and the compositor stays until the program has saved and
  exited.
  - A SIGTERM before the program is started does two things. While Xwayland is still coming up, it ends banana-wl
    with status 1. If it is already pending when the program would be started (`sigpending()` in an idle callback),
    the program is never started.
  - `run-wayland` waits on banana-wl in a loop that a trap can cut short, so the status it returns is the
    program's.
- **The outputs.** Once the backend has made its outputs, roles are assigned: `--top NAME` (else the first output)
  and `--bottom NAME` (else the first other output).
  - The top output is placed at 0,0 of the layout and the bottom one beside it.
  - Each output gets its preferred mode, or `--mode NAME=WxH` for the host test's headless outputs.
  - Each output is turned by `--rotate-top` / `--rotate-bottom` (run-wayland passes `HW_WL_ROTATE` or fbcon's
    word, exactly as it did for sway). Otherwise it is turned by the DRM connector's panel orientation
    (`wlr_drm_connector_get_panel_orientation`), which is what sway 1.11 does when no transform is configured.
  - `--keep-bottom` commits the bottom output disabled and leaves it out of the layout.
  - An output plugged in later takes a free role, or it is left on with nothing on it.
- **Windows.**
  - An xdg-shell toplevel gets one configure, on its initial commit: full screen and sized to its output's logical
    size.
  - The output is the bottom one when the title contains `Secondary`, `[w2]`, `Sub`, `Bottom`, `Screen 2` or
    `GamePad`. This is the same substring rule as the old sway regex, and it applies only while the bottom output
    is on. Otherwise the window goes to the top output.
  - `set_title` evaluates the rule again and moves the window if the answer changes.
  - Requests to fullscreen or maximize are answered with the same configure.
  - A window that draws itself smaller is centred, with black around it.
  - xdg-decoration and KDE's server-decoration both say "server side", and no decoration is drawn.
  - Popups go in their parent's tree and are unconstrained to the output.
  - X11 windows (with `--x11`) follow the same rule: configured full screen at the output's layout box.
    Override-redirect windows are placed where X puts them.
- **Focus.** Keyboard focus goes to the most recently shown window, except that a window on the bottom output does
  not take focus from one on the top output. A tap or click on a window focuses it. Every key goes to the client.
- **The on-screen keyboard.** `--keyboard[=CMD]` starts `wvkbd-mobintl -L 300` before the program.
  - A layer surface that names no output goes on the bottom output, or on the top one when the bottom one is off.
    sway's approach (focusing the bottom output, starting wvkbd, sleeping a second, focusing the top output again)
    is no longer needed.
  - Layer surfaces in the background and bottom layers go under the windows, and those in the top and overlay layers
    go over them.
  - The keyboard's keys come in through virtual-keyboard-unstable-v1, as a keyboard of the seat.
  - The helper process is killed when the program ends.
- **Touch.** Each touchscreen is attached to a `wlr_cursor` and mapped to an output, in this order:
  `--touch-top` / `--touch-bottom` (libinput's name, or sway's `vendor:product:name` identifier, as hw.conf's
  `HW_WL_TOUCH_*` are written), then udev's `WL_OUTPUT`, then the top output.
  - wlr_cursor turns the point with the output's transform, as sway's `map_to_output` does.
  - Down, motion and up go to the surface under the first touch, and the point stays with that surface.
- **The cursor.** A mouse works, but no cursor image is ever set. Nothing is put on a cursor plane and there is no
  software cursor, so `wlr_output_is_direct_scanout_allowed` is never refused because of a cursor.
  `WLR_NO_HARDWARE_CURSORS` is no longer needed on this path.
- **Direct scan-out.** The scene contains only client surfaces: no background rectangle (wlroots clears to black,
  and an opaque black rectangle would be culled anyway), no borders and no overlays. When one buffer covers an
  output, wlroots' scene hands that buffer to the display as it is.
  - banana-wl detects this per frame: the state's buffer is not one of the output's swapchain buffers. It logs
    `output X: direct scan-out on/off` at each change.
  - dmabuf feedback is wired (`wlr_scene_set_linux_dmabuf_v1`), so clients are steered to formats that can be
    scanned out.
- **Protocols.** wl_compositor 6, subcompositor, wl_shm, linux-dmabuf v5 and wl_drm (only when the renderer has
  dmabuf formats), linux-drm-syncobj (explicit sync, when both the renderer and the backend support timelines),
  presentation-time 2, viewporter, fractional-scale, single-pixel-buffer, xdg-output, xdg-shell 6, layer-shell 4,
  virtual-keyboard, xdg-decoration, server-decoration, data-device, primary-selection, idle-inhibit, tearing-control
  and content-type.
  - Idle-inhibit is accepted. There is no idle in the compositor to inhibit, which is the same as before (sway had
    no idle configured).
  - Tearing-control: when the focused window on an output asks for `async` presentation (for example Mesa's Vulkan
    WSI in IMMEDIATE mode, DXVK or VKD3D), the frame is committed with `tearing_page_flip` if
    `wlr_output_test_state` accepts it, and without it otherwise. `--no-tearing` turns this off.
  - Content-type is logged when a window maps. Nothing else uses it yet.
- **The log.** banana-wl's own lines and wlroots' errors (everything with `-d`) go to stderr, which is
  `/data/banana/logs/run-wayland.log`. The callback drops wlroots' debug messages itself rather than raising
  wlroots' verbosity, which would turn on EGL's info-level debug callbacks.

### Command line

```
banana-wl [--top NAME] [--bottom NAME] [--keep-bottom] [--rotate-top T] [--rotate-bottom T]
          [--touch-top ID] [--touch-bottom ID] [--keyboard[=CMD]] [--x11] [--two-screens]
          [--mode NAME=WxH] [--no-tearing] [--socket NAME] [--ready-fd N] [--ctl PATH]
          [--ignore-input ID] [--log FILE] [-d] -- <command> [arguments...]
banana-wl --session [--touch-focus] [the options above] [-- <command> [arguments...]]
banana-wl ctl <request...>
```

T is one of `normal`, `0`, `90`, `180`, `270`, `flipped`, `flipped-90`, `flipped-180` or `flipped-270`.
`run-wayland` maps its own flags to these one for one. The host-test variables are `BANANA_WL` (the binary),
`BANANA_SWAY`, `BANANA_WL_OUTPUTS`, `BANANA_FBCON_ROTATE` and `BANANA_WL_MODES="NAME=WxH ..."`; all of them are
honoured.

### Switching back to sway

In `buildroot/configs/banana_thor_defconfig`, set `BR2_PACKAGE_SWAY_LITE=y` and remove the `BR2_PACKAGE_BANANA_WL=y`
line. If both packages are built, banana-wl is used. To make an image with both use sway, delete
`/usr/bin/banana-wl`, or point `BANANA_WL` at nothing in the environment the menu starts launchers with. Either way,
run-wayland's sway branch is unchanged and still covered by `system/tests/run-wayland-test.sh`.

## What was verified on the host (Ubuntu 24.04, x86_64)

Ubuntu 24.04 ships wlroots 0.17, so the versions Buildroot 2026.02.3 uses were built into a prefix in the scratch
area:

- `wlroots 0.19.2`: confirmed as Buildroot 2026.02.3's from its `package/wlroots/wlroots.mk`, which is consistent
  with sway-lite 1.11. It was built with the drm and libinput backends, gles2 and xwayland.
- wayland 1.23.1 and pixman 0.44.2, which wlroots 0.19 needs.

`banana-wl` builds with `-Wall -Wextra` and no warnings. The test runs it as
`PKG_CONFIG_PATH=<prefix>/lib/x86_64-linux-gnu/pkgconfig LD_LIBRARY_PATH=<prefix>/lib/x86_64-linux-gnu sh system/tests/banana-wl-test.sh`,
and it passes ("banana-wl: all passed", about 20 s). The checks run through `run-wayland` with a headless backend and
the pixman renderer, on two outputs sized like the Thor's panels (HEADLESS-1 1080x1920 as the top, HEADLESS-2
1080x1240 as the bottom):

- **Geometry with `HW_WL_ROTATE=90`.** A window is 1920x1080, full screen, on HEADLESS-1. A window titled
  "Azahar - Secondary" is 1240x1080, full screen, on HEADLESS-2.
- **Late title.** A window titled "late" and renamed "Screen 2" after it is shown is configured again and moves to
  HEADLESS-2 at 1240x1080.
- **Rotation.** `HW_WL_ROTATE=270,180` gives the top 1920x1080 and leaves the bottom portrait at 1080x1240. With
  nothing known, no turn is passed and the top stays 1080x1920. fbcon's `1` gives a quarter turn.
- **`--keep-bottom`.** The bottom output is "kept off" and a "Bottom" window goes to the top at 1920x1080.
- **The program's environment.** `WAYLAND_DISPLAY`, `SDL_VIDEODRIVER`, `QT_QPA_PLATFORM`, `BANANA_WL_TOP` and
  `BANANA_WL_BOTTOM` are set, `DISPLAY` is unset, and quoted arguments arrive intact. The lease shim is dropped from
  `LD_PRELOAD`, and another preload is kept.
- **Exit status.** The status passes through (7).
- **SIGTERM.** A SIGTERM to run-wayland reaches the program's trap, and its status (3) comes back. A SIGTERM to the
  launcher's whole process group returns "3 saved": the program saved first, and banana-wl was not in the group.
- **Early Quit.** A SIGTERM that is already pending when banana-wl would start the program gives status 1, and the
  program is never started.
- **`--keyboard`, with the real wvkbd 0.14.3.** It is started, its layer surface lands on HEADLESS-2 (the bottom
  output), it registers a virtual keyboard, and it is gone afterwards.
- **`--x11`, with Ubuntu's Xwayland.** `DISPLAY=:N` is set. `xmessage -title main` becomes 1920x1080+0+0, and
  `-title "Screen 2"` becomes 1240x1080+1920+0 (checked with `xwininfo`).
- **Direct scan-out.**
  - On unturned outputs, a full-screen shm window is scanned out: "output HEADLESS-1: direct scan-out on".
  - On turned (90) outputs, the same window is not scanned out.
  - A client that draws its buffer turned (`wl_surface.set_buffer_transform(90)`) is scanned out on the turned
    output. See the limitation below.
- **The compositor is gone after every run.** With no compositor at all, run-wayland exits 127.
- **The test can fail.** A build with the late-title re-evaluation and the SIGTERM forwarding removed makes the test
  report both, along with the knock-on failures.
- **Sanitizers.** An AddressSanitizer + UBSan build passes the whole test. A run with `--keyboard --x11` and leak
  checking found only the event loop's signal sources, which are now removed; it then reports nothing.
- **foot.** Under banana-wl, foot (the PC games' terminal) opens full screen and is scanned out, and its exit status
  passes through.
- **The sway fallback.** `system/tests/run-wayland-test.sh` passes against Ubuntu's sway 1.9, as does
  `system/tests/post-build-test.sh`.
- **The defconfig.** Buildroot 2026.02.3 with BananaOS's buildroot-patches applied makes the Thor's `.config` from it
  with every option kept (the same check CI runs): `BR2_PACKAGE_BANANA_WL=y`, `# BR2_PACKAGE_SWAY_LITE is not set`,
  and `XKEYBOARD_CONFIG` selected.

### Compared with sway

The sway measured here is Ubuntu's sway 1.9 on wlroots 0.17, not the image's sway 1.11 on wlroots 0.19, so these
numbers are indicative only. Both ran headless with pixman, two outputs at 1920x1080 and 1240x1080, eight runs each:

| | banana-wl | sway 1.9 |
|---|---|---|
| Binary, stripped (x86_64) | 63.7 KB | 600 KB |
| Direct libraries | 5 (wlroots, wayland-server, xkbcommon, libinput, libc) | 18 (adds cairo, pango, pangocairo, glib, gobject, json-c, pcre2, xcb, ...) |
| Libraries loaded (ldd) | 45 | 77 |
| Buildroot packages only it needs | none beyond wlroots' | json-c, pcre2, cairo, pango (and their font stack), unless something else in the image pulls them |
| Compositor start to program start | 21–45 ms (median about 29) | 45–87 ms (median about 56) |
| RSS while running | about 21.8 MB | about 30.7 MB |

Both RSS figures include the headless pixman swapchains. On the Thor, the GPU buffers are not counted the same way.
On top of that, banana-wl removes the extra round trips sway's path made:

- the config file and its write;
- the `exec` child shell;
- the `swaymsg` calls to the IPC socket;
- wvkbd's one-second `sleep` and focus switching;
- the status and pid files.

## Limitations and things to watch

1. **Direct scan-out on the Thor's turned panels.** wlroots only scans out a buffer whose `wl_surface` buffer
   transform matches the output's transform (`scene_entry_try_direct_scanout` checks
   `buffer->transform != data->transform`). The Thor's panels are portrait panels turned 90°.
   - SDL2/SDL3, Qt, GTK, Mesa's EGL and Mesa's Wayland Vulkan WSI all draw landscape buffers with the normal
     transform, so on the Thor they are composited: one GLES blit per frame per output. That is the same as under
     sway; banana-wl only removes the other obstacles.
   - Real scan-out there needs either clients that render turned and call `set_buffer_transform`, or a KMS plane
     that can rotate 90°. The msm DPU generally offers only 0/180 and reflection on its planes, which is to be
     checked with `modetest -p` (see the checklist).
   - Unturned outputs, such as an external display, and 180° turns with clients that set the matching transform, do
     get scan-out.
   - The log line `direct scan-out on/off` shows which case applies on the device.
2. **`--x11` in the Thor image.** The Thor's defconfig has no X.org, so wlroots is built without Xwayland
   (`BR2_PACKAGE_WLROOTS_XWAYLAND` needs `BR2_PACKAGE_XORG7`). `--x11` is therefore accepted, logged as "this wlroots
   has no Xwayland", and the program starts without `DISPLAY`. That is the same effect as sway's `xwayland enable`
   on the same wlroots. Wine draws through its Wayland driver (`run-pc` passes no `--x11`).
3. **Touch mapping is not checked on hardware.** A touchscreen that matches neither name and has no `WL_OUTPUT` goes
   to the top panel. sway would have spread it over the whole layout, so a wrong `HW_WL_TOUCH_*` shows as the bottom
   panel's touches landing on the top. The log line `touchscreen "<name>" (<vendor:product:name>) to <output>` gives
   the identifiers to put in hw.conf.
4. **Tearing on msm.** Asynchronous page flips with atomic KMS need kernel support for the driver and plane. If
   `wlr_output_test_state` refuses them, frames silently fall back to vsync.
5. **Not done (sway did not do them either).** Relative-pointer and pointer-constraints for mouse-look in PC games,
   session-lock, gamma-control, screencopy and output-management. Each is a few lines with wlroots if needed.
6. **Not updated here.** `docs/THOR-OS.md:218`, `docs/BUILD-THOR-IMAGE.md:57` and `docs/THOR-EMULATORS.md:175` still
   list sway-lite among the image's packages. The THOR-EMULATORS table says "built", which banana-wl has not been
   yet. `.github/workflows/ci.yml` does not run `banana-wl-test.sh` (it would skip there anyway without wlroots
   0.19).

## Not verified (needs the Buildroot build or the Thor)

- The cross build in Buildroot (`make banana-wl-thor`): meson finds wlroots-0.19, wayland-scanner (host) and
  wayland-protocols' pkgdatadir (staging) the way sway's own meson.build does, but this has not been run.
- The DRM backend, libseat's builtin backend as root, the GLES2 renderer on the Adreno 740, the lease shim path
  (`LD_PRELOAD` banana-leaseshim.so with `BANANA_DRM_LEASE_FD` when Home is enabled), real touchscreens, linux-dmabuf
  from Turnip/freedreno clients, explicit sync, and tearing.

## Checklist for the local agent on a real Thor

Build and install: `make thor` (or `make banana-wl-thor` and copy `output/thor/target/usr/bin/banana-wl`). Then on the
handheld, after each step, look at `/data/banana/logs/run-wayland.log`:

1. **Both panels come up.** Start any windowed emulator (for example `run-ppsspp`). The log should show
   `output DSI-2: top, 1080x1920@… turned 90 (asked), 1920x1080 at 0,0` and the bottom output on DSI-1 (its name
   comes from the connector scan). Check that the top output really is the top panel (`HW_TOP`).
2. **Rotation.** The picture is upright on both panels.
   - Then remove `HW_WL_ROTATE` from hw.conf. The log should say `(panel orientation)`, and the panels should still
     be upright if the device tree's `rotation = <90>` reaches the connector property (`modetest -c`, look for
     `panel orientation`).
   - Try `HW_WL_ROTATE=90,270` if the bottom panel's picture is upside down.
3. **Touch mapping.**
   - Read the two `touchscreen "…" (v:p:name) to …` lines and correct `HW_WL_TOUCH_TOP` / `HW_WL_TOUCH_BOTTOM` if
     they do not match.
   - In Azahar's two-window mode, tap the bottom panel's corners. The 3DS touch must land under the finger, not
     mirrored or turned. If it is turned, the panel's touch axes differ from its scan-out. Fix that in the device
     tree (`touchscreen-swapped-x-y` / `-inverted-*`) rather than in banana-wl.
4. **Two-screen emulators.** `run-azahar` with its separate-windows layout: the "Secondary"/"[w2]" window goes full
   screen on the bottom panel, the main window on the top panel. Melon/DS-style "Bottom" titles behave the same.
   Check a window that gets its title after it appears: the log shows `window "…" to the bottom output`.
5. **Single-screen emulators.** `run-dolphin`, `run-ppsspp`, `run-flycast`, `run-xemu`, `run-vita3k`, `run-armsx2`
   and `run-scummvm` each start full screen on the top panel. Check each one's exit status and save-on-Quit: press
   Quit in the menu, the game saves, and the log shows `<prog> ended (N)` then `run-wayland: ended (N)`.
6. **The browser with wvkbd (`run-browser`).** The keyboard is on the bottom panel (`layer surface "…" on DSI-1
   (bottom)`), the page is on the top panel, and typing on the keyboard reaches the page (`a virtual keyboard` in
   the log). After closing the browser, `pgrep wvkbd` shows nothing.
7. **PC games.** For `run-pc` (Wine through Box64 on the Wayland driver), the setup terminal is foot under
   `--keep-bottom`: the bottom AMOLED stays off (`bottom, kept off`) and the game is on the top panel. Tearing: if a
   DXVK or VKD3D game in IMMEDIATE present mode asks for it, watch for tearing. If the frame rate is capped where it
   was not under sway, run with `--no-tearing` to compare.
8. **Xwayland/Wine via X11.** Only if an image is built with X.org and `BR2_PACKAGE_WLROOTS_XWAYLAND=y`: run a
   launcher with `--x11`. The log shows `Xwayland ready on :N` and `window "…" (X11) on DSI-2 (top)`.
9. **Direct scan-out.**
   - Watch for `output DSI-2: direct scan-out on` while a game runs. Expect `off` on the turned panels for ordinary
     clients (limitation 1).
   - Confirm independently with `echo 0x1e > /sys/module/drm/parameters/debug` (atomic and KMS messages) and check
     `dmesg` for the plane's FB changing to the client's buffer, or run with `WLR_SCENE_DEBUG_DAMAGE=highlight`
     (which disables scan-out: compare GPU load in `cat /sys/class/kgsl/*/gpu_busy_percentage` or
     `/sys/kernel/debug/dri/0/…`).
   - `modetest -p` lists the planes' `rotation` property values. If `rotate-90` is offered on a primary or overlay
     plane, scan-out on the turned panels could be added (open an issue).
10. **Home button and leases.** With the Home button (`HW_HOME=yes`), the menu hands the game a lease and preloads
    the lease shim into the compositor. Check that banana-wl comes up on the leased connectors, that pressing Home
    brings the menu back, and that pressing it again resumes the game.
11. **Memory.** Check banana-wl's RSS against sway's from an older log or image (`grep VmRSS /proc/$(pidof
    banana-wl)/status`), and start time (the log's first line to `started …`).
12. **Fallback.** Temporarily `mv /usr/bin/banana-wl /tmp/`. If the image still carries sway-lite, run-wayland uses
    sway. If it does not, the run fails with "no compositor in this image" (status 127).
