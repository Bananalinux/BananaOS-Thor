# 18 — Review of banana-wl (AREA WL)

Scope: `system/banana-wl/banana-wl.c`, `system/banana-wl/meson.build`, `system/banana-wl/tests/probe.c`,
`system/tests/banana-wl-test.sh`, `buildroot/package/banana-wl/*`, and the banana-wl branch of
`system/rootfs/usr/libexec/banana/run-wayland`. I read the design notes in `docs/review/09-compositor.md` and checked
the code against wlroots 0.19.2's own source (`<scratchpad>/src/wlroots-0.19.2`), not against the notes.

This task allowed me to fix clear, contained bugs directly. WL-01 to WL-05 are **fixed in the tree**. WL-06 onwards
were findings for the local agent. They have since been fixed by the compositor's owner (each one is marked below).

**Note on commits:** I committed nothing. Another agent's "builders (work in progress): snapshot" commits
(`b889db7`, `1293727`, `b7d601c`) picked up my working-tree edits to `banana-wl.c` and `run-wayland` while this review
was running. Those commits therefore contain the WL-01 to WL-05 fixes below. Review them as changes from this report,
not as that agent's work.

## How it was tested (host, x86_64)

- Builds: `meson setup <scratchpad>/wlrev-build system/banana-wl` (release) and `<scratchpad>/wlrev-asan`
  (`-Db_sanitize=address,undefined -Dbuildtype=debug -Db_lundef=false`), using the wlroots 0.19.2, wayland and pixman
  prefix. Both build with no warnings at `warning_level=2`, before and after the fixes.
- `BANANA_WL=<build>/banana-wl sh system/tests/banana-wl-test.sh` printed "all passed" for both builds, before and
  after the fixes. The ASan/UBSan run used `ASAN_OPTIONS=log_path=...` (LeakSanitizer on) and
  `UBSAN_OPTIONS=log_path=...`; nothing was reported, so there were no leaks, UAFs or UB on any of the test's paths
  (two outputs, renames, `--keep-bottom`, SIGTERM paths, early Quit, `--keyboard` with a stand-in, direct scan-out,
  and `--x11` with the host's Xwayland).
- `sh system/tests/run-wayland-test.sh` (the sway branch) still passes.
- **Idle CPU:** I ran banana-wl headless with two outputs and a window that stays mapped for 10 s, and attached
  `strace -c -f -p <pid>` from 3 s to 8 s. It recorded **zero syscalls**: no timers, frame events or frame callbacks
  while nothing changes. The frame handler only commits when `wlr_scene_output_needs_frame()` says so, and the scene
  schedules frames only on damage.
- **fd inheritance:** I ran banana-wl with fd 7 open and `BANANA_DRM_LEASE_FD=7`, with a program and a `--keyboard`
  command that list their `/proc/self/fd`. Before the WL-01 fix both inherited fd 7. After it, neither does. All of
  banana-wl's own fds (socket, epoll, signalfd, DRM through libseat) are already CLOEXEC.

What I verified by reading wlroots 0.19.2's source:
- `wlr_cursor` applies the mapped output's transform to touch down and motion (`types/wlr_cursor.c:884,897`), so
  touch on rotated panels is correct.
- libinput touch ids are **seat** slots (`backend/libinput/touch.c:36`), so the two touchscreens cannot collide on
  `touch_id`.
- `xwayland_surface_dissociate` unmaps before it dissociates (`xwayland/xwm.c:548`), so `xw_unmap` always destroys
  the X view's scene tree before `xw_destroy` frees the view. Scene nodes never point at a freed view.
- Xwayland's own `waitpid` tolerates our `waitpid(-1)` reaping its intermediate child (`xwayland/server.c:256-272`,
  ECHILD).
- Spawning the program with SIGCHLD blocked (it is read through the signalfd) cannot race: `s->child` is set before
  the loop reads the child's SIGCHLD.

---

### WL-01: The menu's DRM lease fd (master of both panels) is inherited by the program, wvkbd and Xwayland — FIXED
- Severity: medium
- Location: system/banana-wl/banana-wl.c `main()` (start) and `spawn_program()`; system/rootfs/usr/libexec/banana/run-wayland (child script)
- Problem: On a Thor with the Home button, ui/src/main.cpp:3928-3932 starts the launcher with
  `BANANA_DRM_LEASE_FD=<fd>`, `BANANA_HOME_LEASE=1` and `LD_PRELOAD=banana-leaseshim.so`. The fd is not CLOEXEC,
  because it has to survive exec. banana-wl opens the card through the shim and gets a dup of it. Then `spawn()`
  forks and execs the program and the keyboard helper with that original fd still open. The program (a Wine game,
  the browser, an emulator) therefore holds a DRM-master fd over both panels' connectors, CRTCs and planes. It could
  modeset or flip behind the compositor, and every leftover process keeps the lease open. The keyboard helper did not
  go through run-wayland's child script either, so it also kept `LD_PRELOAD=banana-leaseshim.so`.
- Evidence: Before the fix, `BANANA_DRM_LEASE_FD=7 banana-wl --keyboard='sh -c "ls -l /proc/\$\$/fd"' -- sh -c 'ls -l /proc/$$/fd' 7</dev/null`
  listed `7 -> /dev/null` in both the program and the helper. After the fix it is in neither.
- Fix (applied):
  ```c
  // main(), right after wlr_log_init
  const char *lease_fd = getenv("BANANA_DRM_LEASE_FD");
  if (lease_fd && atoi(lease_fd) > 2) fcntl(atoi(lease_fd), F_SETFD, FD_CLOEXEC);
  // spawn_program(): the keyboard helper
  snprintf(cmd, sizeof cmd, "unset LD_PRELOAD BANANA_DRM_LEASE_FD BANANA_HOME_LEASE; exec %s", opt.keyboard);
  ```
  In run-wayland's banana-wl child script, after the LD_PRELOAD line: `echo 'unset BANANA_DRM_LEASE_FD BANANA_HOME_LEASE'`.
  This is safe for the shim: banana-wl's own open() calls still dup the fd, because CLOEXEC only affects exec. libseat's
  builtin backend forks without exec, so its server child still inherits the fd.
- Verify: `system/tests/banana-wl-test.sh`. On the Thor, launch the browser from the menu, then run
  `ls -l /proc/$(pgrep -f cog)/fd | grep dri`: no card fd should be listed. The browser must still draw on the top
  panel. The sway branch has the same leak. If sway is ever used again, give it the same `unset`, or close the fd in
  the sway child script (`exec 7>&-` with the right number).
- Needs hardware: yes (the lease itself). The fd inheritance was reproduced on the host.

### WL-02: With --keep-bottom, touches on the dark bottom panel tap the window on the top panel — FIXED
- Severity: medium
- Location: system/banana-wl/banana-wl.c `map_touch()`, `touch_down()`
- Problem: `map_touch` maps the bottom touchscreen to NULL when its panel is off, with the comment "go nowhere useful,
  but somewhere harmless". wlr_cursor maps an unmapped absolute device to the whole layout. With `--keep-bottom` the
  bottom output is not in the layout, so the whole layout is the top panel. A thumb resting on the black bottom screen
  during a PC game (run-pc uses `--keep-bottom`) then taps and drags the game on the top screen, without the panel's
  rotation applied. sway did not do this: `output BOT power off` keeps the output in the layout, so its mapped
  touches land on an empty workspace.
- Evidence: `if (o && !o->on) o = NULL; wlr_cursor_map_input_to_output(s->cursor, d->dev, o ? o->wlr_output : NULL);`
  together with wlroots' `get_mapping()`, which falls back to the layout box.
- Fix (applied): `struct device` gains `bool unmapped`, and `map_touch` sets it (`d->unmapped = !o`). `touch_down`
  returns early for such a device, before it allocates a slot, so the device's motion and up events are dropped too.
  The log line says "(none: its touches are dropped)".
- Verify: On the Thor, start a PC game, or `run-wayland --keep-bottom -- foot`, and touch the bottom panel: nothing
  should happen on the top panel. The log should contain `touchscreen "..." (...) to (none: its touches are dropped)`.
- Needs hardware: yes.

### WL-03: A tearing page flip refused at commit time drops the frame, and the output stalls — FIXED
- Severity: medium
- Location: system/banana-wl/banana-wl.c `output_frame()`
- Problem: The tearing path checks `st.tearing_page_flip` with `wlr_output_test_state` and then commits, ignoring the
  result. A test can pass and the commit still fail:
  - On the legacy DRM path (`WLR_DRM_NO_ATOMIC`), the test checks nothing.
  - Drivers can refuse an async flip at commit, for example EBUSY, or a change of plane or framebuffer modifier
    between a direct-scan-out buffer and the swapchain.
  When the commit fails, the frame is lost and no new frame event is scheduled, because the scene's damage was
  consumed by `build_state`. The output then shows nothing new until a client damages it again. A game that waits
  for its own frame callback to draw would freeze.
- Fix (applied):
  ```c
  if (!wlr_output_commit_state(o->wlr_output, &st) && st.tearing_page_flip) {
      st.tearing_page_flip = false;
      wlr_output_commit_state(o->wlr_output, &st);
  }
  ```
- Verify: On the Thor, run a Vulkan program in IMMEDIATE present mode (for example `vkcube --present_mode 0`) under
  run-wayland, with `-d` added to banana-wl's command line. The picture must keep updating whether or not msm
  advertises `DRM_CAP_ATOMIC_ASYNC_PAGE_FLIP`. Repeat with `WLR_DRM_NO_ATOMIC=1`.
- Needs hardware: yes.

### WL-04: run-wayland loses a Quit that arrives between starting banana-wl and `SP=$!` — FIXED
- Severity: low
- Location: system/rootfs/usr/libexec/banana/run-wayland (banana-wl branch, after `setsid "$WL" ... &`)
- Problem: The trap's `quit()` sets `got=1`, and only sends `kill -TERM "$SP"` when `$SP` is set. If the menu's
  SIGTERM lands after `setsid ... &` but before `SP=$!`, nothing is sent to banana-wl. The wait loop then clears
  `got`, banana-wl starts the program, and the game runs although the user quit.
- Fix (applied): right after `SP=$!`, add `[ -n "$got" ] && kill -TERM "$SP" 2>/dev/null`. banana-wl already handles
  an early SIGTERM: status 1, and the program is never started.
- Verify: `system/tests/banana-wl-test.sh` and `system/tests/run-wayland-test.sh` (both pass). The race window is a
  single shell step and is not reproducible on demand.
- Needs hardware: no.

### WL-05: Popups are unconstrained against a box shifted by the window geometry's offset — FIXED
- Severity: low
- Location: system/banana-wl/banana-wl.c `popup_commit()`
- Problem: `wlr_xdg_popup_unconstrain_from_box` takes a box in the toplevel's surface coordinates. wlroots adds
  `geometry.x/y` itself in `wlr_xdg_popup_get_toplevel_coords` (wlr_xdg_popup.c:494-513). The code subtracted
  `root->geometry.x/y` a second time. For a client with client-side shadows (a GTK window, the browser's drop-downs),
  the allowed box was off by the shadow width, and a menu near an edge could be pushed off the panel by that amount.
  sway's `popup_unconstrain` gives the same result as the fixed code.
- Fix (applied): `box.x -= v->tree->node.x; box.y -= v->tree->node.y;`. The scene tree sits at the surface origin.
- Verify: On the Thor, open a `<select>` near the right edge of a page in Cog: the list should stay on the top panel.
- Needs hardware: no (it can be seen nested), but it is easiest to check on the Thor.

### WL-06: If run-wayland dies (SIGKILL, OOM), banana-wl and the program keep running and keep the display — FIXED
- Fixed (by the compositor's owner): as suggested, `BANANA_WL_PARENT=$$` plus `PR_SET_PDEATHSIG`, logging instead of quitting when `setsid` forked; the program also gets a parent-death SIGTERM. Tested in `banana-wl-test.sh` (see `09-compositor.md`, "Session mode and fixes").
- Severity: low
- Location: system/banana-wl/banana-wl.c `main()`; run-wayland `setsid "$WL" ... &`
- Problem: banana-wl runs in a session of its own, and the program in yet another, by design, so the menu's SIGTERM
  to the launcher's group doesn't end the compositor. Nothing ties banana-wl to its launcher, though. If run-wayland
  is SIGKILLed, the menu sees the launcher end while banana-wl still holds the leased panels and the program keeps
  running. The menu's `kill(-pid, SIGTERM)` never reaches either of them again.
- Fix: arm a parent-death signal, but only when the parent is the run-wayland shell. (`setsid` forks when its caller
  leads a process group, and then the parent is a process that exits at once.) In run-wayland:
  `BANANA_WL_PARENT=$$ setsid "$WL" "$@" >> "$LOG" 2>&1 &`. In banana-wl's `main()`, after the signal sources are
  added:
  ```c
  #include <sys/prctl.h>
  const char *par = getenv("BANANA_WL_PARENT");
  if (par && atoi(par) > 1) {
      prctl(PR_SET_PDEATHSIG, SIGTERM);
      if (getppid() != atoi(par)) kill(getpid(), SIGTERM);	// (already gone, or setsid forked: on_quit handles it)
  }
  unsetenv("BANANA_WL_PARENT");
  ```
  SIGTERM goes through `on_quit`: the program is told to save, then banana-wl exits after it.
- Verify: Run `run-wayland -- foot &`, then `kill -9 <run-wayland pid>`. foot and banana-wl must exit within a
  second (`pgrep banana-wl` is empty).
- Needs hardware: no.

### WL-07: A banana-wl that cannot come up is not distinguishable from the program, and sway is never tried — FIXED
- Fixed: every pre-loop failure (and "no output could be turned on") exits 125; run-wayland runs the banana-wl branch in a function and falls through to sway on 125 unless a Quit came. Tested with `WLR_BACKENDS=bogus`, with and without a stand-in sway.
- Severity: low
- Location: system/banana-wl/banana-wl.c `main()` (the `return 1` paths: no backend, renderer, allocator, socket,
  or backend start); run-wayland lines 79-124
- Problem: run-wayland uses sway only when `/usr/bin/banana-wl` is missing. If banana-wl exists but fails to start
  (a GPU or driver regression, or the lease refused), the launcher returns 1. That looks like a program failure, and
  the sway fallback the docs describe is never used, even in an image that has both.
- Fix: return a dedicated status (125) from each failure before `wl_display_run`, other than the early-Quit path,
  which must stay 1. In run-wayland, after the loop:
  ```sh
  if [ "$rc" = 125 ] && [ -x "$SWAY" ]; then say "banana-wl didn't come up: sway"; else say "ended ($rc)"; exit "$rc"; fi
  ```
  To make that possible, the sway branch needs to be reachable after the banana-wl `if` block, so turn
  `exit "$rc"` into that conditional. Document 125 in banana-wl's header comment.
- Verify: `BANANA_WL=<build> WLR_BACKENDS=bogus sh run-wayland -- true` should give 125 and fall through to sway
  where sway exists. Extend banana-wl-test.sh with that case.
- Needs hardware: no.

### WL-08: The program's other processes outlive it; a program that forks and exits ends the session at once — FIXED
- Fixed: the program's process group is kept and sent SIGTERM when the compositor ends. Fork-and-exit still ends a one-program run, by design: no subreaper or wait policy. Tested with `sh -c 'sleep 60 & exec probe'`.
- Severity: low
- Location: system/banana-wl/banana-wl.c `on_sigchld()`, the exit path in `main()`
- Problem: banana-wl ends when its direct child ends, as the sway branch did. Two things follow:
  - A launcher script that backgrounds the real program and exits ends the compositor immediately, with status 0.
  - Processes the program left behind are not signalled: helpers in its process group or session (for example
    `wineserver`, or the "sleep 30 &" in the test's own programs). They lose their display but keep running until
    the menu's cgroup handling, if any, cleans up.
- Fix (suggested; it changes behaviour, so it is not applied): in `main()` after `wl_display_run`, if the program was
  started, send `kill(-pgid, SIGTERM)` to the program's process group. Save `pgid = s.child` when spawning, because
  `s.child` is zeroed on exit. Optionally also `prctl(PR_SET_CHILD_SUBREAPER, 1)` and wait for that session to
  empty before ending. That needs a policy choice (a time limit), so leave it to the owner.
- Verify: Run a program `sh -c 'sleep 60 & exec probe x'` and check that the sleep is gone after banana-wl ends.
- Needs hardware: no.

### WL-09: Layer-shell exclusive zones are ignored (the on-screen keyboard can cover the window) — FIXED
- Fixed: a per-output `usable` box from `wlr_scene_layer_surface_v1_configure`, re-arranged on layer commit, map, unmap and destroy, and windows are configured to it. Tested with a layer-shell stand-in keyboard: `--keep-bottom` gives 1920x780 above a 300 px keyboard.
- Severity: low
- Location: system/banana-wl/banana-wl.c `layer_arrange()` (`usable = full`), `view_configure()`
- Problem: Windows are always sized to the full output. That is right while the keyboard is on the bottom panel. With
  `--keyboard --keep-bottom`, or with no second panel, wvkbd's 300 px layer covers the bottom of the top window and
  its text fields. No current caller combines those flags (run-browser uses `--keyboard` with the bottom panel on),
  so this is latent.
- Fix: Keep a per-output `usable` box from `wlr_scene_layer_surface_v1_configure`, and in `view_configure` use it in
  place of the full box when a layer on that output has an exclusive zone. Call `arrange_all` after `layer_commit`
  when the exclusive zone changes.
- Verify: `run-wayland --keyboard --keep-bottom -- cog ...`: the page must end above the keyboard.
- Needs hardware: no.

---

## Checked and found correct (no change)

- Listener lifetimes: every `wl_signal_add` has a matching `wl_list_remove`, in each destroy handler and at shutdown
  in `main()`. Outputs that never got a frame listener have `frame.link` initialised. The decoration's
  `deco_destroy` is also called from `xdg_destroy`. Layer surfaces on a destroyed output are destroyed synchronously,
  and the iteration over them is the `_safe` form. LeakSanitizer reported nothing across the whole test.
- Output destroy: views drop the output pointer and windows are re-placed. Touch is re-mapped. wlr_scene_output and
  the layout entry are destroyed by wlroots.
- Exit status: 128 plus the signal for a signalled program, 127 when exec fails, 1 for an early Quit. run-wayland's
  wait loop returns banana-wl's status even when a trap interrupts `wait`.
- SIGTERM, SIGINT and SIGHUP are forwarded as SIGTERM to `-child`, falling back to `child` before its `setsid`. A
  pending SIGTERM is seen by `sigpending()` before the program is spawned.
- Keyboard focus while the on-screen keyboard is up: layer surfaces never take keyboard focus, keys go to the focused
  window, and touches on wvkbd don't move focus. The virtual keyboard's keymap reaches clients through
  `wlr_seat_set_keyboard` on each key.
- Security: the socket is in `$RUN/wl`, which is mode 0700. `--keyboard=CMD` reaches `sh -c` but is a fixed string
  from run-wayland. The program's argv is exec'd directly, not through a shell.
- Buildroot package: dependencies match what meson.build asks for. The `have_xwayland` pkg-config variable exists in
  wlroots-0.19.pc. The Thor defconfig has no `BR2_PACKAGE_WLROOTS_XWAYLAND`, so `--x11` logs "no Xwayland"
  there, and no Thor launcher passes `--x11`.

## Summary

| ID | Severity | Title | State |
|---|---|---|---|
| WL-01 | medium | DRM lease fd (and shim) inherited by the program, wvkbd and Xwayland | fixed |
| WL-02 | medium | --keep-bottom: bottom-panel touches tap the top window | fixed |
| WL-03 | medium | Tearing flip refused at commit drops the frame, output stalls | fixed |
| WL-04 | low | run-wayland loses a Quit between `&` and `SP=$!` | fixed |
| WL-05 | low | Popup unconstrain box off by the window geometry offset | fixed |
| WL-06 | low | banana-wl and the program outlive a killed run-wayland | fixed |
| WL-07 | low | banana-wl start failure looks like the program's status; no sway fallback | fixed |
| WL-08 | low | Program's leftover processes not signalled (fork-and-exit still ends a one-program run, by design) | fixed |
| WL-09 | low | Layer-shell exclusive zone ignored | fixed |
| WL-10 | medium | Keyboard capability with no keyboard: enter/modifiers before any keymap crash SDL 2.30 (banana-ui with `--ignore-input` and no other keyboard); now the seat's keyboard is the newest one with a keymap, else banana-wl's own (default XKB keymap), so the keymap always comes first (test: no keyboard device, wvkbd coming and going, an SDL2 window) | fixed |

## Not checked

- Anything on real DRM:
  - which mode `wlr_output_preferred_mode` picks on the Thor's two DSI panels (60 or 120 Hz);
  - whether msm offers `DRM_CAP_ATOMIC_ASYNC_PAGE_FLIP`;
  - whether direct scan-out ever happens on the rotated panels. wlroots scans out only a buffer whose transform
    matches the output, and SDL, Qt and Mesa EGL clients don't set one, so on the Thor's 90° panels expect
    composition every frame;
  - adaptive sync, which banana-wl never enables. That is probably correct for DSI command or video panels, but
    unverified.
- Whether the touchscreens' libinput names really match hw.conf's `0:0:top_touchscreen` / `0:0:bottom_touchscreen`.
  banana-wl builds the identifier the way sway does (spaces become `_`). sway also handled some other characters,
  which was not compared.
- Behaviour under the menu's DRM lease, beyond fd inheritance: whether wlroots' DRM backend works on a lessee fd with
  only the leased objects, and whether the Home button's cgroup freeze and thaw resumes page flips cleanly.
- Output hotplug was checked by reading the code only. The headless backend can't unplug outputs, and no nested
  test was built.
- wvkbd itself was not installed on the host. The test's stand-in doesn't create a layer surface, so the layer path
  and the virtual keyboard were not exercised dynamically on the host. (Since WL-09 the test has a layer-shell
  stand-in, `probe --layer`, and the host used for that work had wvkbd 0.14.)
