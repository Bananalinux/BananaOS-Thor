# CORE-01: banana-ui under a compositor sleeps when idle

Patch: `CORE-01-sdl-idle.patch` (one commit on `d96a7e0`; touches `ui/src/kms_sdl.cpp`, `ui/src/kms.h`, `ui/src/main.cpp`).
It implements the corrected fix in `docs/review/verify-01.md` and the output part of plan 2c.1 in
`docs/review/14-rocknix-compositor.md`.

## What changed

- **No fixed pump.** `Display::pollFds()` returns the display's fds:
  - the timerfd, now used only to pace a pending present;
  - SDL's own Wayland fd (from `SDL_GetWindowWMInfo`);
  - a private Wayland connection that tracks the outputs (`wl_output` v4 and `xdg-output`);
  - under sway only, a persistent IPC subscription to `output`, `workspace` and `window` events.

  The menu's main loop and the game panel's loop sleep on all of them and call `handleEvents()` once when any is
  readable or hung up. When every source is there, the idle timer is disarmed. A 1 s pump is left only in two cases:
  there is no Wayland fd (SDL on X11), or recovery is running.
- **libwayland-client is opened with `dlopen()` at run time.** SDL's Wayland driver has already loaded the same
  library. The two xdg-output interfaces are written out in `kms_sdl.cpp` the way wayland-scanner would write them.
  No Wayland headers, libraries or `package.mk` changes are needed.
- **Recovery is gated on real events** (verify-01). The 3-quiet-seconds re-commit (`SDL_UpdateWindowSurface`: the
  same pixels, nothing drawn, where before it was a full redraw) and sway's window check (`GET_TREE`) run every 3 s.
  They run for 15 s after either of these:
  - one of the menu's own hand-overs: open, borrow, giveBack, sheetOpen, sheetClose;
  - any compositor event: an output came, went or changed (Wayland); a sway event; an SDL display event or window
    expose, resize or display change.

  With no event source, they run all the time, as before. A window the check moves is now drawn whole
  (`exposed = true`). Under banana-wl the check is skipped, because banana-wl puts windows back on their outputs
  itself. banana-wl is recognised by `get_version`'s `variant`.
- **Outputs come from xdg-output.** The names and places are matched to SDL's display bounds. A disabled output has
  no `wl_output`, so it can't be matched. The fallback is sway's `GET_OUTPUTS`, and there only `active` outputs are
  matched now (verify-01's side finding). The window check doesn't move a window to an output that isn't on. An
  output change also updates `sdlRect`.
- **The KMS path (RG DS, Buildroot Thor) is unchanged.** There `pollFds()` returns only `pollFd()`, and the main loop
  handles it exactly as before.

## Measured (host, headless outputs 1920x1080 + 1240x1080, menu idle on home)

Setup:
- Script: scratchpad `core01/measure.sh`.
- 20 s to settle, then 10 s of `/proc/<pid>/task/*/schedstat`, then 10 s under `strace -c -f`.
- `/run/banana` was a private tmpfs (`unshare -m`).
- banana-wl was `p2/rel` with the `p2/wlrfix` wlroots, in `--session` mode with the sway-IPC bridge.

| build | compositor | wakeups / 10 s (main thread; all threads) | CPU / 10 s | poll() / 10 s | sway IPC connects | compositor wakeups |
|---|---|---|---|---|---|---|
| before | sway | 746; 2305 | 214 ms | 399 | 4 | 842 |
| after | sway | 2; 2 | 0.8 ms | 10 | 0 | 622 (headless sway's own frame clock) |
| before | banana-wl | 733; 2248 | 229 ms | 397 | 4 | 21 |
| after | banana-wl | 2; 2 | 0.8 ms | 1 | 0 | 0 |

The remaining 2 wakeups are the menu's own timers: a 5 s check of `bsNotice` and the minute clock. Screenshots after
the run match before and after (grim means 0.2254 and 0.1689).

## Recovery, tested under sway and banana-wl

Script: scratchpad `core01/recover.sh`, with 25 s of idle first so that the start-up recovery window had ended.
- `swaymsg output HEADLESS-2 disable` for 3 s, then `enable`:
  - Logged: `the outputs changed (HEADLESS-1 1920x1080 at 0,0): the windows looked after for 15 s`.
  - Logged: `screen 1's window was hidden on HEADLESS-1: back to HEADLESS-2 workspace 3`.
  - Both windows ended fullscreen and visible on their own outputs, and both screens were drawn.
- `output HEADLESS-2 power off` for 3 s, then `on`: both screens were drawn afterwards.
- 15 s later the menu was back to 2 wakeups / 10 s.
- Under banana-wl, the bridge refuses `disable`/`enable`. Power off and on worked, and the pictures stayed.

## Tests

- `ui/tests/run.sh` was run in `unshare -m` with a tmpfs `/run/banana` and OUT in the scratchpad, against a
  baseline run of the unpatched `d96a7e0` built the same way (`make host SDL=1`).
  - **No new failures.** The set of FAIL lines is identical.
  - Pre-existing failures in both runs: `systems.history` out of date; every `home-sway.sh` check (the stand-in
    game's taps land in a different order on this host, with the same log in both runs); setup-flow `setupstate`;
    ota `nodns`; the recorder.
- `ui/tests/sway-test.sh` passes (through run.sh).
- `rocknix/tests/gamepanel-sway.sh` passes before and after.
- `rocknix/tests/bananads-sway.sh` was skipped (no BananaDS binary).
- Syntax checks of `main.cpp`, `kms.cpp` and `kms_sdl.cpp` without `BANANA_SDL` (the KMS-only build) pass.

## Side finding (not fixed here): SDL 2.30 crashes under a headless banana-wl

banana-ui (before and after this patch) dies with SIGSEGV under headless banana-wl:
- The crash is in `xkb_state_update_mask` from SDL's `wl_keyboard.modifiers` handler.
- banana-wl always advertises `WL_SEAT_CAPABILITY_KEYBOARD` (`update_caps`). With no keyboard it sends an enter or
  modifiers with no keymap, and SDL has no xkb state.

For the measurements here a small virtual keyboard was added (scratchpad `core01/vk/vkbd`). On the Thor there are
real keyboards, but `--ignore-input` removes InputPlumber's. If no other keyboard is left, the menu would crash. Fix
in banana-wl: advertise the keyboard capability only when a keyboard exists, or always send a keymap.

## Needs the Thor (ROCKNIX image)

- Idle wakeups: `perf stat -e 'syscalls:sys_enter_ppoll,syscalls:sys_enter_poll' -p $(pidof banana-ui) -- sleep 30`,
  or schedstat. Expect about 6 per 30 s, against about 600 before.
- `top`: banana-ui and sway near 0%.
- `banana-ui.log` should say `an idle menu wakes on its events only (SDL's, the outputs', sway's)` and give the
  outputs as `DSI-2`/`DSI-1` (names from xdg-output).
- After a lid close and open, after start_banana.sh's power cycle of the second output, and after BananaDS (the VT
  switch): both windows come back on their panels and are drawn.
- Real button presses reach the menu with no added latency: input is evdev's, but sway also sends key events to the
  focused window, and those now wake SDL's fd.
- The Thor button: borrow, giveBack and the quick menu's sheet under sway. home-sway.sh fails on this host before and
  after the patch, so these paths are not proven here.
