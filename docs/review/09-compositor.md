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
| `system/banana-wl/pacing.c`, `pacing.h` | wp_fifo_v1 and wp_commit_timing_v1 (phase 2). |
| `system/banana-wl/tests/pacing-probe.c` | The frame-pacing test client. |
| `rocknix/packages/wayland/banana-wl/` | The ROCKNIX package, the chooser (`sources/compositor`) and the `sway.service`/`bananasway.service` drop-ins (phase 2). |
| `rocknix/tests/banana-wl-session.sh` | The session as ROCKNIX runs it, on the host (phase 2). |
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
    is on. The same words also count as whole words in any case (`banana-ui bottom`). Otherwise the window goes to the
    output it asked for with `set_fullscreen(output)`, if any, else to the top output. Runtime rules (the control
    socket) come first.
  - `set_title` evaluates the rule again and moves the window if the answer changes.
  - Requests to fullscreen or maximize are answered with the same configure.
  - A window that draws itself smaller is centred, with black around it.
  - xdg-decoration and KDE's server-decoration both say "server side", and no decoration is drawn.
  - Popups go in their parent's tree and are unconstrained to the output.
  - X11 windows (with `--x11`) follow the same rule: configured full screen at the output's layout box.
    Override-redirect windows are placed where X puts them.
- **Focus.** Keyboard focus goes to the most recently shown window, except that a window on the bottom output does
  not take focus from one on the top output. A tap or click on a window focuses it (in session mode only a click).
  Every key goes to the client.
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
  virtual-keyboard, xdg-decoration, server-decoration, data-device, primary-selection, idle-inhibit, tearing-control,
  content-type, and (phase 2, `pacing.c`) fifo-v1 and commit-timing-v1.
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

## Session mode and fixes

This section covers two things: the fixes for the open findings of the independent review
(`docs/review/18-banana-wl-review.md`, WL-06 to WL-09), and phase 1 of the ROCKNIX plan
(`docs/review/14-rocknix-compositor.md`) as far as it does not depend on ROCKNIX's patched wlroots. The sway-IPC
bridge (A6), the ROCKNIX `package.mk`, the chooser and the `sway.service` drop-in (section 4 of that plan) are phase 2:
see "Phase 2: ROCKNIX" below.

### The review's findings (run-wayland mode)

| ID | What changed |
|---|---|
| WL-06 | run-wayland starts banana-wl as `BANANA_WL_PARENT=$$ setsid banana-wl ...`. banana-wl arms `PR_SET_PDEATHSIG` (SIGTERM) when that pid is its parent, so a SIGKILLed or OOM-killed launcher is treated as a Quit: the program is sent SIGTERM, saves, and the compositor ends after it. If the launcher is already gone it quits at once; if `setsid` had forked (the launcher led a process group), it logs that it can't watch it. The program and the keyboard helper also get `PR_SET_PDEATHSIG` (SIGTERM), so a crashed compositor does not leave them running without a display. |
| WL-07 | Every failure before the event loop runs (no backend, renderer, allocator or Wayland socket, the backend doesn't start, no output can be turned on, and in session mode no control socket) ends with **status 125** and "the compositor didn't come up" in the log. The program is never started. The early-Quit path keeps status 1. run-wayland runs banana-wl from a function, so its `set --` doesn't clobber the program's arguments. On 125, unless a Quit came, it logs `banana-wl didn't come up (125): sway` and falls through to the sway branch when sway is installed. Without sway it exits 125. |
| WL-08 | banana-wl keeps the program's process group (`child_group`) after the program has been reaped. When the compositor ends it sends `kill(-group, SIGTERM)`, so helpers the program left in the background (a launcher script's `sleep &`, `wineserver`) end too ("what the program left running was sent SIGTERM"). A program that forks the real game and exits still ends the one-program session: that is the documented contract of run-wayland. No subreaper or wait policy was added. |
| WL-09 | Layer surfaces are arranged per output (top layer first, as sway does), and each output keeps the box their exclusive zones leave (`usable`). Windows are configured to that box and centred in it. A layer surface mapping, unmapping, changing or going away re-arranges its output, and the windows when the box changed. With one panel (`--keep-bottom`, or no second output) the window therefore ends above the keyboard. With two panels the keyboard is on the bottom one and the top window keeps the whole panel. A layer surface that names no output goes to the bottom panel only when it is the keyboard (namespace `wvkbd…`, or the `--keyboard` helper's pid). Anything else (mako) goes to the top panel. |

### Session mode (`--session`)

For the ROCKNIX image, where the compositor runs for the whole session and banana-ui and the games are its clients:

- **Lifetime.** The program after `--` is optional. When it ends the session goes on ("… ended (N); the session goes
  on"). SIGTERM, SIGINT or SIGHUP end the compositor at once with status 0. Clients are disconnected, not waited
  for, and a program it started is sent SIGTERM (WL-08's path).
- **Socket.** `--socket NAME` gives the Wayland socket a fixed name (`wayland-1`, as ROCKNIX's `050-sway.conf`
  exports). A name already in use gives status 125.
- **Readiness.** Once the outputs are up and both sockets listen, banana-wl sends `READY=1` (plus `STATUS=` and
  `MAINPID=`) to `$NOTIFY_SOCKET` (systemd `Type=notify`, one `sendto`, no libsystemd). It writes the socket's name and
  a newline to `--ready-fd N` and closes that fd. `banana-wl ctl ping` answers. `NOTIFY_SOCKET` is removed from the
  environment the clients get.
- **Layout.** The top output is at 0,0 and the bottom one is centred under it, at x = (Wtop − Wbot)/2, y = Htop (plan
  A11). A scale or mode change re-centres it. The one-program mode keeps the outputs side by side.
- **Where windows go.** In order: a runtime rule (`ctl rule add`), then the second-screen title rule, then the output
  the window asked for in `xdg_toplevel.set_fullscreen(output)` (SDL's per-display full screen, BananaFront), then the
  top output. The title rule is the old case-sensitive substring list, **plus** the same words matched case-insensitively
  as whole words. So `banana-ui bottom` (which SDL may also ask to put on display 0) lands on the bottom output, while
  `Subnautica` still doesn't. A later `set_fullscreen` with another output moves the window. This applies in both modes.
- **Stacking and focus** follow section 3a of the plan, and were already the rule:
  - Per output, the window mapped most recently is on top.
  - A new window takes keyboard focus unless it is on another output than the focused window and that window is on the
    top output. The quick menu's sheet on the bottom output therefore leaves the game focused.
  - When the focused window unmaps, the newest window on the top output gets focus back (the Thor button's menu closing
    over the game).
  - Neither `set_title` nor anything else raises a window.
- **Touch** doesn't move keyboard focus in session mode (plan A8; `--touch-focus` restores it). A mouse click still
  focuses.
- **Input devices.** `--ignore-input ID` (name or sway identifier, up to 8) leaves a device out, for InputPlumber's
  keyboard (plan A9).
- **Frozen clients.** `wl_display_set_default_max_buffer_size(1 MiB)` (plan A13), in both modes.
- **Screen capture.** wlr-screencopy and ext-image-copy-capture with the output capture source are offered in session
  mode only. grim uses them for the quick menu's picture (plan A7).
- **Xwayland** with `--x11` is lazy in session mode (started by the first X client), and the program doesn't wait for it.
- **Log.** `--log FILE` appends the log to FILE (plan A17).

### The control socket

The socket is `$XDG_RUNTIME_DIR/banana-wl.sock` (`--ctl PATH` overrides it), mode 0600 (created under `umask 077`).
It exists in both modes; under run-wayland it is in `$RUN/wl`. If another live compositor answers on the path, it is
left alone: one-program mode then runs without a control socket, and session mode exits 125.

The protocol is one request per line. A reply is zero or more lines, then `ok` (perhaps followed by a word) or
`err <why>`. Lines are limited to 4 KiB.

`banana-wl ctl <words…>` sends one request and prints the reply. Its exit status is 0 for `ok`, 1 for `err` and 2 when
there is no compositor. It finds the socket from `BANANA_WL_CTL`, else `XDG_RUNTIME_DIR`.

```
ping                                     -> ok
outputs                                  -> output <name> role=<top|bottom|other> x= y= w= h= transform=<0|90|…>
                                            scale= power=<on|off> mode=<W>x<H>@<Hz> ... ok
windows                                  -> window <id> pid= app_id= output= focused=<0|1> visible=<0|1> title=<rest>
                                            ... ok   (the top of the stack first; visible: the top one on its output)
power <name|top|bottom|*> <on|off>       -> ok      (off: disabled, no frames, place and windows kept)
scale <name|top|bottom> <s>              -> ok      (0.25-8; the layout re-centred, windows re-configured)
mode <name|top|bottom> <W>x<H>[@<Hz>]    -> ok | err no such mode   (custom mode on outputs without a mode list)
touch <identifier|name> <on|off>         -> ok      (a touchscreen's touches dropped while off)
rule add <title|app_id> <regex> <top|bottom|output>   -> ok <id>   (POSIX extended regex; spaces allowed)
rule del <id>                            -> ok
rules                                    -> rule <id> <title|app_id> <target> <regex> ... ok
focus <window id>                        -> ok      (raised and focused)
watch                                    -> ok, then "event output-added|output-removed|output-changed <name>",
                                            "event window-mapped <id> <output>", "event window-unmapped <id>",
                                            "event focus <id>" until the client closes
quit                                     -> ok, then the compositor ends with status 0
```

Window ids are a counter assigned when a window first maps. They are never reused. Rules apply at once to existing
windows too, which is simpler than sway's `for_window`: rules decide where windows are. `span` (vertical-check) is not
implemented.

### How it was tested (host, x86_64, wlroots 0.19.2)

Both builds were tested: release, and ASan + UBSan (`-Db_sanitize=address,undefined -Dbuildtype=debug`, LeakSanitizer
on, `ASAN_OPTIONS`/`UBSAN_OPTIONS` `log_path` set). Both compile with no warnings, and
`BANANA_WL=<build>/banana-wl sh system/tests/banana-wl-test.sh` prints "all passed" for both, with no sanitizer
report. That run takes about 35 s. `system/tests/run-wayland-test.sh` (the sway branch) still passes.

New cases in `banana-wl-test.sh`:

- **WL-06.** run-wayland is SIGKILLed while its program runs. Within 1.5 s the program is gone, banana-wl logged
  "passed on to the program", and banana-wl is gone.
- **WL-07.** With `WLR_BACKENDS=bogus` and a stand-in sway, the run ends with the stand-in's status, sway is tried,
  and the log has both "the compositor didn't come up" and "banana-wl didn't come up (125): sway". With no sway the
  status is 125, and the program was never started.
- **WL-08.** A program leaves `sleep 60 &` behind and execs the probe. The sleep is gone after the run, and the log
  says so.
- **WL-09.** A stand-in keyboard (`probe --layer 300`) is used:
  - With `--keep-bottom`, it is `1920x300` on HEADLESS-1, and the page is `1920x780` above it.
  - With both panels, it is on HEADLESS-2, and the page keeps `1920x1080`.
- **Session mode.** Two outputs, 1920x1080 on top and 1240x1080 below:
  - Readiness through a Python `NOTIFY_SOCKET` (`READY=1`), `--ready-fd` (`wayland-1`), and `ctl ping`.
  - The bottom output at `x=340 y=1080`.
  - A stand-in menu with two windows, both asking for HEADLESS-1. `banana-ui bottom` lands on HEADLESS-2 by the
    title rule. `BananaFront@HEADLESS-2` lands on HEADLESS-2 by its request.
  - A game on top over the menu, focused. The menu reports `unfocus`. `grim` shows the game's colour on HEADLESS-1
    and the menu's panel on HEADLESS-2.
  - The quick menu's sheet over the panel: the game keeps focus, and `grim` shows the sheet. Closed, it shows the
    panel again.
  - The Thor button's menu over the game takes focus. Closed, the game gets focus back.
  - `ctl focus` both ways.
  - `power HEADLESS-1 off`: the animated game's frame count stops and the game stays on HEADLESS-1. `power top on`:
    frames resume. `power * off/on` works too.
  - `scale bottom 2`: the output is `x=650 y=1080 w=620 h=540`, and the menu's panel is re-configured to 620x540.
    `mode HEADLESS-2 1280x720`: the output is re-centred at `x=320`.
  - `rule add title '\[GAME\].*Screen 1' bottom`: such a window lands on the bottom. `rule del`: it moves back to the
    top.
  - Errors give exit 1: an unknown request, and a touchscreen that isn't there.
  - `watch` saw `window-mapped`, `focus` and `output-changed`.
  - With the menu and a game idle: no wakeups in 3 s.
  - A game exiting gives focus back to the menu. The menu exiting leaves the compositor running with no windows.
  - `ctl quit`: status 0, and both sockets are gone. `ctl` then exits 2.
  - A program that exits 3 doesn't end the session. SIGTERM: status 0, and the program's leftover `sleep` is gone.
  - A `wayland-1` whose lock is held: status 125.

**Idle cost in session mode.** The release build ran headless with pixman, the stand-in menu's two windows and a
stand-in game mapped and idle, after 3 s to settle:

- `strace -c -f -p <banana-wl>` for 10 s recorded **no syscalls at all**.
- `/proc/<pid>/schedstat`'s run count did not change over 10 s (0 wakeups). Nor did the clients' counts.
- RSS was about 22 MB, the same as in one-program mode (headless pixman swapchains included).

The control socket and the readiness code add no timers. A listening socket costs nothing while nobody connects.

**Not checked on the host:**
- Touch (`WLR_LIBINPUT_NO_DEVICES`). A8 (touch doesn't move focus) and `ctl touch` on a real device were only read,
  not run.
- `--ignore-input` on a real device.
- Output power on the DRM backend. wlroots keeps `width`/`height` and the current mode across disable. Re-enable
  passes the current mode back, or a custom mode for headless.
- Readiness under real systemd.
- ROCKNIX's patched wlroots (`0001-plane-rotation`) with banana-wl.

## Phase 2: ROCKNIX

Phase 2 of `docs/review/14-rocknix-compositor.md`: frame pacing for Vulkan clients, the sway-IPC bridge (plan A6), the
ROCKNIX package with the chooser and the `sway.service` drop-in (plan section 4), and a host test of the session as
ROCKNIX would run it. **Nothing here changes what a ROCKNIX image does by default**: the package only goes in with
`BANANA_COMPOSITOR=banana-wl tools/rocknix-banana.sh ...`, and even then ROCKNIX's setting `banana.compositor`
decides at run time, with sway as the default until the Thor checklist below has passed.

### Frame pacing: wp_fifo_v1 and wp_commit_timing_v1

`docs/review/19-gpu-stack.md` (P7) says wlroots 0.19 has managers for both. **It does not**: wlroots 0.19.2's headers
(and 0.19.3's, ROCKNIX's) have no `wlr_fifo_v1.h` or `wlr_commit_timing_v1.h`; they came with wlroots 0.20. banana-wl
therefore carries its own, `system/banana-wl/pacing.c` (about 400 lines), built on what wlroots 0.19 does have:

- A content update held back is a locked pending state (`wlr_surface_lock_pending`). wlroots caches it and applies
  it, in order, when the lock goes (`wlr_surface_unlock_cached`). The requests' double-buffered state is a
  `wlr_surface_synced`, so it travels with the commit it belongs to through wlroots' cache.
- **wp_fifo_v1**: an update with `set_barrier`, once applied, sets the surface's barrier. banana-wl clears it at the
  next refresh of the output the surface is on: `pacing_output_frame`, called from the output's frame event after
  the frame is committed (the latching point). An update with `wait_barrier` is held while there is a barrier (or an
  earlier update is held) and let go at that refresh: one update per refresh. A frame is scheduled when an update is
  held, so a client that sends nothing new to draw still gets its refresh.
- As the protocol allows, the constraint is ignored for a surface that is on no output that is on (hidden behind
  another window, or its panel off), and everything held is let go when an output is powered off or goes away. A
  client never waits on a dark panel. Updates of a synchronized subsurface are not held (the protocol says so).
- **wp_commit_timing_v1**: an update with a timestamp (CLOCK_MONOTONIC, wlroots 0.19's presentation clock) is held
  until one refresh period before it (the surface's output's period, else 60 Hz). It is drawn in the next frame and
  shown at the refresh after: at the time or just after, never before. An update already due is applied at once. One
  `wl_event_loop` timer per held update, none while nothing is held, so the idle cost stays zero.
- The protocols' errors are raised: a second fifo or timer for a surface, a second timestamp before a commit, a
  `tv_nsec` of a second or more, requests after the surface is gone.
- meson builds `pacing.c` when wayland-protocols has the two XML files (1.38 and later; Buildroot 2026.02 and
  ROCKNIX's 1.49 have them) and says so with a warning otherwise.
- When banana-wl moves to wlroots 0.20, `pacing.c` should be replaced by `wlr_fifo_manager_v1_create` and
  `wlr_commit_timing_manager_v1_create`.

Mesa's own use of the two protocols (`wsi_common_wayland.c`) was not run here: the host has no Vulkan Wayland driver.
The test client below speaks the protocols the way the WSI does (set_barrier + wait_barrier on every present).

### The sway-IPC bridge (`--sway-ipc PATH`)

banana-wl listens on PATH (ROCKNIX: `$SWAYSOCK`, `/var/run/0-runtime-dir/sway-ipc.0.sock`), mode 0600 like sway's, with
i3's framing (`i3-ipc`, the length and the type as u32 in the machine's order). The real `swaymsg` works against it,
and banana-wl sets `SWAYSOCK` for the programs it starts. It is a whitelist mapped onto the control socket's
functions; everything else answers `{"success":false,"error":"not supported by banana-wl: ..."}`, and each distinct
unsupported command is logged once (`sway IPC: not supported: ...`). That log is the list of what to add after a
ROCKNIX bump.

| sway message | banana-wl |
|---|---|
| `get_outputs` | sway's fields: `name`, `active`, `power`/`dpms`, `focused` (the focused window's output, else the top one), `rect`, `transform` (`normal`, `90`...), `scale`, `current_mode{width,height,refresh}`, `modes`, `current_workspace`, `make`/`model`/`serial`. Order: top, bottom, others |
| `get_tree` | root, an `output` node per output, one `workspace` each, a `con` per window: `id` (the control socket's window id), `pid`, `app_id`, `name`, `rect`, `focused`, `visible` (top of its output's stack), `fullscreen_mode: 1`, `shell`; Xwayland windows with `window` and `window_properties` |
| `get_workspaces` | one per output: `1` on the top output, `2` on the bottom one, `visible: true`, `output`, `focused` |
| `get_inputs`, `get_seats` | keyboards, pointers and touchscreens with sway's `identifier` (`vendor:product:name`), `type`, `libinput.send_events` |
| `get_version` | `variant: "banana-wl"`, major 1, minor 11 (banana-ui and scripts can tell the compositors apart) |
| `get_marks`, `get_binding_modes`, `get_binding_state`, `get_config`, `get_bar_config`, `send_tick` | empty answers |
| `subscribe` | `output` (any output change), `window` (`new`, `close`, `focus`, with the container), `workspace` (never sent), `shutdown`; an unknown event name: `success: false` and none subscribed, as sway does |
| `output <name\|*> power\|dpms on\|off\|toggle` | the control socket's `power` (fake suspend, start_banana.sh, the touchscreen keyboard, vertical-check) |
| `output <name> scale S` | `scale` (runemu.sh's scan-out scaling and `scanout_reset`) |
| `output <name> transform T [clockwise\|anticlockwise]` | the turn, committed (vertical-check on other devices) |
| `output <name> mode WxH[@R]` | `mode` |
| `output <name> pos X Y` | accepted when the output is already there (the Thor's `DSI-2 0 0`, `DSI-1 340 1080`); elsewhere refused: the layout is banana-wl's |
| `output ... bg/allow_tearing/max_render_time/adaptive_sync/...`, `enable` | nothing to do (enable of an output left off: refused) |
| `input <id> events enabled\|disabled` | the control socket's `touch` (a touchscreen); for a device not there yet it is kept, as sway keeps an input's configuration |
| `input <id> map_to_output <name>` | that touchscreen to that output (before `--touch-top/--touch-bottom`) |
| `[criteria] focus` | raised and focused (banana-ui's `sdlRaise`/`sdlRestore`) |
| `[criteria] fullscreen ...` | nothing to do: every window is full screen (sway_fullscreen, PortMaster) |
| `[criteria] move [window\|container] [to] output N` / `... workspace N` | the window pinned to that output (before every rule: lowerdeck's, banana-ui's handleSdl) |
| `for_window [title\|app_id\|class=...] move ... output N[, fullscreen enable]` | a rule (`ctl rule add`): start_banana.sh's, mame-gnw's; `fullscreen` alone: nothing to do |
| `focus output N`, `seat ...` (`hide_cursor`, `fallback`, `attach`, `cursor`) | nothing to do (one seat, no cursor drawn, new windows on the top output) |
| `exec CMD`, `exec_always CMD` | `/bin/sh -c CMD` in a session of its own |
| `exit` | the session ends, status 0 |
| `nop` | nothing |

Criteria: `con_id`, `pid`, `app_id`, `class`, `title`, ANDed. sway's PCRE regexes are compiled as POSIX extended
ones; a leading `(?i)` (start_banana.sh's) makes them case-blind. Commands are split on `;` (each group with its own
criteria) and `,` as sway does, except that `for_window` takes the rest of its `;` group, commas included (as in a
sway config). Each command gets its own entry in the reply, so `swaymsg` exits 2 when one of them is refused.

Not supported, so `success: false` (and the effect under banana-wl): `reload`, `workspace`, `floating`, `resize`,
`border`, `move absolute position` (vertical-check's span across both panels: vertical cores stay on the top panel),
`input ... calibration_matrix`, criteria with `con_mark`, `workspace`, `shell` and the like, and `for_window` with
anything but one title, app_id or class criterion. Seen from ROCKNIX's scripts in the plan's list, only vertical-check
loses something (the span, plan stage 4).

### ROCKNIX's patched wlroots

ROCKNIX's `projects/ROCKNIX/packages/wayland/lib/wlroots` is 0.19.3 with two patches. `0001-plane-rotation` changes
the **public** header `include/wlr/types/wlr_output.h`: `struct wlr_output_state` gets `enum wl_output_transform
buffer_transform` after `buffer_dst_box` (before `tearing_page_flip`), and `struct wlr_output` gets
`bool offload_transform_failed` after `data`. banana-wl puts `struct wlr_output_state` on its stack and reads
`tearing_page_flip`, so a banana-wl compiled against plain headers would corrupt memory on ROCKNIX's library.
`0006-scene-fullscreen-fractional-scale-hint` only changes `types/scene/surface.c`, so banana-wl gets runemu's scale
hint through wlroots' scene without doing anything.

- `meson.build` checks for the field (`cc.has_member('struct wlr_output_state', 'buffer_transform')`) and builds with
  `BANANA_WLR_PLANE_ROTATION` when it is there. The code compiles either way: with the field, the log says by how much
  the plane turns a scanned-out buffer (`direct scan-out on (the plane turns it 90)`).
- `banana-wl --version` (and the log's first line in session mode) says `built against ROCKNIX's wlroots (plane
  rotation)`. `tools/rocknix-sideload.sh` refuses a banana-wl without that string.
- The plane rotation needs `output->transform` set: ROCKNIX's patch offloads the turn sway's config asks for. So
  banana-wl must still be given the panels' turns (`--rotate-top "$WLR_CON_TRANSFORM" --rotate-bottom 90`, as the
  chooser does). (Checklist item 17 said otherwise before; it is corrected.)

### The ROCKNIX package, the chooser and the drop-ins

| File | What |
|---|---|
| `rocknix/packages/wayland/banana-wl/package.mk` | `PKG_TOOLCHAIN="meson"`, `PKG_DEPENDS_TARGET` with ROCKNIX's `wlroots` (and `grim`); `unpack` copies `sources/banana-wl` (system/banana-wl, put there by the tool); installs `/usr/bin/banana-wl` and `/usr/libexec/banana/compositor`; ROCKNIX's build installs `system.d/` |
| `rocknix/packages/wayland/banana-wl/sources/compositor` | the chooser (bash: ROCKNIX's `get_setting`) |
| `rocknix/packages/wayland/banana-wl/system.d/sway.service.d/banana-wl.conf` | `ExecStart=/usr/libexec/banana/compositor`, `ExecStopPost=-/usr/libexec/banana/compositor stopped`; sway.service's `ExecStartPre=-/usr/lib/sway/sway-config`, environment files, `XDG_RUNTIME_DIR`, `MemoryLow`, `OOMScoreAdjust` and `Restart=always` stay |
| `rocknix/packages/wayland/banana-wl/system.d/bananasway.service.d/banana-wl.conf` | `ExecStartPre=-/usr/libexec/banana/compositor wait` |

**The chooser** (`compositor`, sway.service's ExecStart):
- **banana-wl** when `banana.compositor` is `banana-wl`, the board is `thor` (`/run/banana/board`, written by
  rocknix-device; the chooser runs it when the file isn't there yet), the frontend is BananaOS's menu
  (`banana.frontend` isn't 0), banana-wl is installed, and it hasn't failed 3 times this boot. Otherwise
  `/usr/bin/sway.sh`, exactly as ROCKNIX starts it; the reason is logged (`logger -t banana-compositor`).
- It writes `/run/banana/compositor` (`banana-wl` or `sway`) for start_banana.sh's later use (plan 2c.3).
- banana-wl gets: `--session --socket wayland-1 --sway-ipc $SWAYSOCK --top $WLR_CON --bottom <the second of
  SDL_VIDEO_DISPLAY_PRIORITY> --rotate-top $WLR_CON_TRANSFORM --rotate-bottom 90 --touch-top 0:0:top_touchscreen
  --touch-bottom 0:0:bottom_touchscreen --ignore-input 4660:22136:InputPlumber_Keyboard --log /var/log/banana-wl.log`.
  These are the values ROCKNIX's `111-sway-init` uses for the Thor, from the unit's environment (095-sway).
  `HW_WL_ROTATE`, `HW_WL_TOUCH_TOP`, `HW_WL_TOUCH_BOTTOM` and `HW_WL_IGNORE_INPUT` in `/run/banana/hw.conf` override
  them. rocknix/'s `hw-thor.conf` doesn't have them yet, and the defaults are the Thor's.
- `system.display_mode` (a refresh rate) is set on the top output once it is up (`ctl mode top WxH@R`, run as the
  session's program).
- Like sway.sh it starts a session bus when `$XDG_RUNTIME_DIR/bus` is missing (mako's notifications) and exports
  `WLR_LIBINPUT_NO_DEVICES=1`, `WAYLAND_DISPLAY=wayland-1` and `SWAYSOCK`.
- **Failures** are counted by the unit's ExecStopPost (`compositor stopped`) from systemd's `SERVICE_RESULT`:
  - Anything but `success` while banana-wl was the choice counts: a crash, `kill -9`, status 125.
  - A stop that was asked for (`systemctl stop sway`, which is Steam's; `swaymsg exit`) is `success` and does not
    count.
  - The third failure in a boot (`/run/banana/compositor-fails`, on tmpfs) gives sway until the next boot.
  - Differences from the plan's sketch: no counter clearing in start_banana.sh (so start_banana.sh is unchanged), and
    every failure counts, not only one at start. Three crashes at any time in a boot fall back, which is checklist
    item 10's `kill -9` three times.
- `compositor wait` (bananasway's ExecStartPre) waits up to 10 s for `wayland-1` and, under banana-wl, for `ctl ping`.

**The tools** (small diffs, the default unchanged):
- `tools/rocknix-banana.sh`: with `BANANA_COMPOSITOR=banana-wl` it copies the package and `system/banana-wl` (without
  `build*`) to `projects/ROCKNIX/packages/wayland/banana-wl` and adds `banana-wl` to the device's
  `ADDITIONAL_PACKAGES`. Without it, it removes both if an earlier run put them there. tools/rocknix-register.py is
  untouched.
- `tools/rocknix-sideload.sh`: with `BANANA_COMPOSITOR=banana-wl BANANA_WL_BIN=<banana-wl from a ROCKNIX build>` it
  stages that binary and the chooser into `/storage/.banana/bin` (outside the overlay, so sway.service never depends
  on banana-root.service). It installs the two drop-ins in `/storage/.config/system.d` with the paths rewritten, and
  `uninstall` removes them. It refuses a binary that isn't aarch64 or wasn't built against ROCKNIX's wlroots (plan
  4a). Without the variable nothing changes, and an install removes the drop-ins an earlier one put there.

### How phase 2 was tested (host, x86_64)

Three builds, each through the whole `system/tests/banana-wl-test.sh`, which now includes the pacing, the bridge and
the ROCKNIX session: release; ASan + UBSan (no report); and release against **ROCKNIX's wlroots**, meaning wlroots
0.19.2 with ROCKNIX's two patches applied (both apply cleanly) and installed in a private prefix. meson reports the
field there (`has member buffer_transform: YES`) and `--version` says so. All three print "all passed", and `rocknix/tests/run.sh` still passes.

**A wlroots 0.19.2 bug that makes host runs crash now and then.** wlroots 0.19.2's shm allocator (the one used with
the pixman renderer and the headless backend, so only on the host) frees swapchain buffers without
`wlr_buffer_finish`, so the scene's damage ring keeps listeners on freed buffers. After an output's mode or power
changes, banana-wl can crash in `wlr_backend_destroy` at exit (seen as `status 139 after quit`, in 2 of about 10 runs here).
valgrind shows it with phase 1's code alone (`ctl mode` → swapchain reallocated). wlroots 0.19.3, ROCKNIX's version,
has the fix (`render/allocator/shm.c` calls `wlr_buffer_finish`). The runs above use 0.19.2 with that one line added
(`LD_LIBRARY_PATH` in front of the shared prefix). The Thor uses the GBM allocator, which always had it. The
Buildroot image's wlroots is 0.19.2 too, but GLES2 with GBM, so it is unaffected. With the fixed library, valgrind
reports **0 errors and 0 bytes lost** over a session with menu windows, power/scale/mode changes, grim, the bridge
(get_tree, for_window, move, subscribe, exit) and the pacing client.

New cases:

- **Pacing** (`system/banana-wl/tests/pacing-probe.c`):
  - Both globals are offered.
  - 30 FIFO updates sent at once (each with set_barrier, wait_barrier and a frame callback) go in one per refresh:
    30 updates in about 470 ms at the headless 60 Hz, at 30 different frame times. Without the requests: 1 frame,
    0 ms.
  - An update timed 300 ms ahead is drawn after about 285 ms (one refresh before, shown at about 300). One timed in
    the past is drawn at the next frame (about 16 ms).
  - The three protocol errors come with the right interface and code.
  - A build with the lock or the timer taken out fails the test.
- **The bridge**, with Ubuntu's `swaymsg` 1.9 and `jq`, for every command the plan lists:
  - start_banana.sh's three `for_window` rules (the RetroArch one with `(?i)` becomes a rule), its
    `get_outputs | jq` transform and power check, its `input ... events enabled`.
  - A game with app_id `retroarch` asking for the bottom output lands on top (the rule).
  - `sway_fullscreen`'s `[app_id=...] fullscreen enable`.
  - banana-ui's `[pid=N title="^banana-ui top$"] fullscreen enable, focus` and `[con_id=N] focus` (raise and focus
    both ways).
  - runemu.sh's `eval "$(swaymsg -t get_outputs | jq ...)"` (focused output, mode, transform, the other active
    one) and 001-functions' `scanout_output_size` jq.
  - `output X scale 1.5` (the top output becomes 1280x720 and the game is configured to it), then `scale 1`.
  - Fake suspend's `output * power off/on`.
  - rocknix-screenshot's `get_tree | jq` geometry, then `grim -g` gives a 1920x1080 PNG.
  - mako-notify's focused `app_id`.
  - vertical-check's Thor lines:
    - `output ... pos 0 0, output ... power on pos 340 1080` → `[true,true]`;
    - the window chain → `[false,true,false,true,false]` (floating, resize and move absolute refused; fullscreen
      and move to output done);
    - its `input` line.
  - Steam's `seat seat1 fallback true/false` and runemu's `seat * hide_cursor`.
  - rocknix-touchscreen-keyboard's unfocused output and `output ... power on`.
  - sway-touch's `get_inputs` and `input ... map_to_output`.
  - `get_workspaces`.
  - `[app_id=...] move container to output`, then `[con_id=...] move container to workspace "1"`.
  - mame-gnw's `for_window [title=".*\[GAME\].*Screen 1"] move window to output ..., fullscreen enable` (a later
    window lands on the bottom output).
  - `subscribe ["output"]` (an event on `ctl power`), `subscribe ["window"]` (a `close` event with the container's
    name), and `subscribe ["binding"]` refused.
  - `exec` runs.
  - `reload` refused twice and logged once.
  - `exit`: status 0, the socket gone.
- **The session as ROCKNIX runs it** (`rocknix/tests/banana-wl-session.sh`, run by banana-wl-test.sh with its
  banana-wl and test window; without them only the static part runs):
  - Static part:
    - The chooser parses.
    - The drop-ins have the lines above and no `ExecStartPre` override.
    - `tools/rocknix-banana.sh` on a made-up checkout puts the package (with `sources/banana-wl/meson.build`,
      `pacing.c`, the chooser and both drop-ins) and one `banana-wl` in `ADDITIONAL_PACKAGES` only with
      `BANANA_COMPOSITOR=banana-wl`. A second run doesn't add it twice, and a run without it takes both out again
      and leaves `banana-frontend`.
  - Session part, the chooser run as the unit runs it (095-sway's `WLR_CON`, `WLR_CON_TRANSFORM`,
    `SDL_VIDEO_DISPLAY_PRIORITY`, a fake `get_setting`, two headless outputs sized like the panels, the bottom one
    1080x1240 turned 90):
    - The setting unset starts the sway stand-in.
    - `banana.compositor=banana-wl` starts banana-wl:
      - the bottom output is `x=340 y=1080 w=1240 h=1080 transform=90`;
      - `$SWAYSOCK` is there;
      - the log has the version line;
      - InputPlumber's keyboard is left out.
    - start_banana.sh's swaymsg lines work, and the menu stand-in's two windows are on their panels.
    - runemu's scaling (`scale 1.5`) puts the game stand-in at 1280x720 on top, focused.
    - The screenshot geometry, mako, the keyboard's output and Steam's seat lines work.
    - Fake suspend works, and the game's end brings scale 1.
  - Steam's stop (SIGTERM, status 0, `SERVICE_RESULT=success`) isn't counted, and the next start is banana-wl
    again.
  - `kill -9`, `kill -9` and a banana-wl that can't come up (`WLR_BACKENDS=bogus`: status 125) count 1, 2 and 3.
    The next start is sway, logged as "banana-wl failed 3 times this boot", and sway's own end isn't counted.
  - `banana.frontend=0` and another board (`rgds`) get sway.
  - The whole part takes about 4 s.
  - A chooser with the threshold at 4 and every stop counted fails it.

**Not tested on the host** (the Thor checklist's phase 2 items, 18 to 27, at the end):
- Mesa's WSI with the pacing protocols.
- The pacing with a tearing client.
- Real systemd (ExecStopPost's variables were given by hand).
- ROCKNIX's real `sway-config`, `001-functions` and `start_banana.sh` (the scripts' swaymsg lines were run as
  written, from a copy).
- The cross build in ROCKNIX's tree (`make docker-SM8550` with `BANANA_COMPOSITOR=banana-wl`).
- The sideload with a real ROCKNIX-built binary.
- `WLR_OUTPUT_ROTATE_PLANE=1` (headless has no planes).
- The drop-ins' effect on the real units.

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
   session-lock, gamma-control and output-management. Each is a few lines with wlroots if needed. Screencopy is
   offered in session mode only.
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
    - Also run a launcher with banana-wl present but unable to start, for example with `WLR_BACKENDS=bogus` in the
      environment the menu starts it with. The log shows `the compositor didn't come up` and then, when sway is in
      the image, `banana-wl didn't come up (125): sway`. Without sway, the launcher's status is 125.
13. **A killed launcher (WL-06).** Start a game through run-wayland, then `kill -9` the `run-wayland` shell (not
    banana-wl). Within a second or two the game must have saved and ended, `pgrep banana-wl` must be empty, and the
    menu must have the panels back. The log shows `Terminated: passed on to the program`.
14. **Leftover helpers (WL-08).** Play a Wine game (run-pc) and quit it. `pgrep -f wineserver` must be empty shortly
    after, and the log shows `what the program left running was sent SIGTERM` when anything was left.
15. **The keyboard with one panel (WL-09).** Run `run-wayland --keyboard --keep-bottom -- cog <a page with a text
    field near the bottom>`. The page must end above wvkbd's 300 px, and the field must stay visible while typing.
    With both panels (`run-browser`), the page keeps the whole top panel.
16. **The control socket.** While any run-wayland program runs:
    `XDG_RUNTIME_DIR=/run/banana/wl banana-wl ctl outputs` lists both panels with `power=on` and their turned sizes,
    and `ctl windows` lists the program's windows.
17. **Session mode by hand (ahead of the ROCKNIX packaging).** On the ROCKNIX image, with sway stopped
    (`systemctl stop sway`), run:
    `XDG_RUNTIME_DIR=/var/run/0-runtime-dir banana-wl --session --socket wayland-1 --top DSI-2 --bottom DSI-1
    --rotate-bottom 90 --touch-top 0:0:top_touchscreen --touch-bottom 0:0:bottom_touchscreen
    --ignore-input 4660:22136:InputPlumber_Keyboard --log /var/log/banana-wl.log &`, plus `--rotate-top
    "$WLR_CON_TRANSFORM"` (ROCKNIX's wlroots patch only moves the turn the compositor asks for onto the display's
    plane: see "ROCKNIX's patched wlroots" in phase 2). Phase 2's chooser does all of this: item 19. Then start banana-ui with
    `BANANA_DISPLAY=sdl SDL_VIDEODRIVER=wayland WAYLAND_DISPLAY=wayland-1`. Check:
    - Both of banana-ui's windows are on their panels. `banana-ui bottom` is on DSI-1 (`ctl windows`).
    - A RetroArch game with the game panel: tapping the panel doesn't pause RetroArch, and the pad still reaches it
      (`ctl windows` keeps `focused=1` on the game).
    - BTN_BACK doesn't open RetroArch's menu (`ignored InputPlumber_Keyboard` in the log).
    - The quick menu's sheet and its picture (grim) work.
    - `banana-wl ctl power '*' off` and `on` blank and restore both panels, with the windows in place.
    - `systemctl start sway` afterwards brings the normal session back.

### Phase 2 additions (ROCKNIX: the package, the chooser, the bridge, frame pacing)

Build with `BANANA_COMPOSITOR=banana-wl tools/rocknix-banana.sh rocknix SM8550` and `make docker-SM8550`, or
sideload with `BANANA_COMPOSITOR=banana-wl BANANA_WL_BIN=<the build's install_pkg/banana-wl-*/usr/bin/banana-wl>`.
Then:

18. **The build.** `banana-wl --version` says `built against ROCKNIX's wlroots (plane rotation)` and `frame pacing`.
    With the setting unset, `cat /run/banana/compositor` says `sway` and everything is as before (no regression).
19. **Switch.** `set_setting banana.compositor banana-wl; systemctl restart sway`. Check:
    - `/run/banana/compositor` says `banana-wl`;
    - `journalctl -t banana-compositor` shows the command line;
    - `/var/log/banana-wl.log` starts with the version line, then `sway IPC on /var/run/0-runtime-dir/sway-ipc.0.sock`,
      `ignored InputPlumber_Keyboard`, and both outputs turned;
    - bananasway came up after `compositor wait`.
20. **Plane rotation.** With `DEVICE_PLANE_ROTATION` on (sway-config's `WLR_OUTPUT_ROTATE_PLANE=1` in
    `/run/sway/sway-daemon.conf`), a full-screen game logs `direct scan-out on (the plane turns it 90)` on DSI-2.
    `/sys/kernel/debug/dri/0/state` shows the plane with `rotation=rotate-90` and the client's framebuffer. If the
    panels are sideways, report the `transform` and `--rotate-*` values from the log.
21. **ROCKNIX's scripts through the bridge.** `grep 'sway IPC: not supported' /var/log/banana-wl.log` after a session
    of play: each line is a script ROCKNIX runs that banana-wl answers `false`. Report them. Expected: vertical-check's
    window chain (only with a vertical core) and nothing else.
22. **Scan-out scaling (runemu.sh).** A game with `rocknix.scaling.*` below panel size:
    - `swaymsg -t get_outputs` (through the bridge) shows the scale while it runs, and 1 after;
    - `/run/rocknix/fullscreen-scale-hint` is written;
    - the DPU state shows the plane scaling.
23. **Frame pacing.** A Vulkan game in FIFO (a PPSSPP or Dolphin game with vsync on): the overlay's frame time (or
    `MESA_VK_WSI_DEBUG`/`TU_DEBUG` traces) steady at the refresh. With `WAYLAND_DEBUG=1` on the game,
    `wp_fifo_v1@...set_barrier` and `wait_barrier` appear on its commits. Compare with sway (no fifo there):
    frame-time variance and input latency.
24. **The screenshot hotkey** in a non-RetroArch game writes `/storage/roms/screenshots/*.png` of the game's window.
    mako's toasts (brightness, volume) show on the top panel.
25. **Steam**: the tile, then quit Steam. The menu comes back under banana-wl, and `/run/banana/compositor-fails` was
    not written.
26. **Fall-back**: `kill -9 $(pidof banana-wl)` three times, waiting for the menu each time. After the third, sway
    runs, and `journalctl -t banana-compositor` says "failed 3 times this boot". A reboot brings banana-wl back.
27. **Sideload's drop-ins**: after `tools/rocknix-sideload.sh uninstall`,
    `/storage/.config/system.d/sway.service.d/banana-wl.conf` is gone and sway starts as ROCKNIX ships it.
