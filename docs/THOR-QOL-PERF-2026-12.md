# The menu's resource use on the AYN Thor: idle wake-ups, memory during games, background scripts (2026-12)

> **Status:** measured on a PC, not on a Thor. What the Thor runs is in [THOR-STATUS.md](THOR-STATUS.md); this page
> says what changed on branch `cloud/10-qol`, how much it saved on the PC, and the command that settles each item on
> the handheld.

Scope: the sideloaded route (ROCKNIX nightly, BananaOS's menu under sway with SDL=1, `rocknix/sideload/`). PC games
(`pc-games`, `run-pc`, `pc-memory`) are guide 08's and aren't touched here. Wording and UX behaviour are guide 09's:
where an item here would change what the player sees, it is a proposal (below), not a change.

## How it was measured

`tools/perf-rig.sh` runs the menu as the Thor runs it, on a PC: banana-ui built with `SDL=1`, both screens as windows
of a headless sway with two outputs (1920x1080 and 1240x1080), the test library (`ui/tests/fixture.sh`), board `thor`,
`BANANA_ROCKNIX=1`, the default theme (Peel). A "game" is a stand-in `run-retroarch` that sleeps, started through
`/run/banana/launch`, so the menu takes its RetroArch path: the top window closed, the game panel on the bottom one.

```sh
tools/perf-rig.sh sway                                   # headless sway, left running
tools/perf-rig.sh build /tmp/old 9d398ac                 # the build before (thor/integ-pr3)
tools/perf-rig.sh build /tmp/new                         # this branch
tools/perf-rig.sh idle /tmp/old/banana-ui; tools/perf-rig.sh idle /tmp/new/banana-ui
tools/perf-rig.sh game /tmp/old/banana-ui; tools/perf-rig.sh game /tmp/new/banana-ui
tools/perf-rig.sh mem  /tmp/old/banana-ui; tools/perf-rig.sh mem  /tmp/new/banana-ui   # needs Q6's mem-report: new only
```

The PC's GL is Mesa's llvmpipe (software): its threads, its LLVM and its buffers are in every CPU and memory figure
of the whole process, so the numbers compare one build with another, never with the Thor (Turnip/freedreno does that
work on the GPU, and its buffers aren't malloc'd). Wake-ups are voluntary context switches of all the process'
threads.

**The device's commands** below assume an SSH shell in ROCKNIX's view. Two helpers, pasted first:

```sh
# wake-ups a second of a process (all its threads) over N seconds; and its CPU in % of a core
wk() { p=$(pidof "$1" | cut -d' ' -f1); s() { a=0; for t in /proc/$p/task/*/status; do v=$(sed -n 's/^voluntary_ctxt_switches:[[:space:]]*//p' $t); a=$((a + v)); done; echo $a; }
  a=$(s); sleep ${2:-60}; b=$(s); echo "$1: $(( (b - a) / ${2:-60} ))/s"; }
cpu() { p=$(pidof "$1" | cut -d' ' -f1); a=$(awk '{print $14+$15}' /proc/$p/stat); sleep ${2:-60}; b=$(awk '{print $14+$15}' /proc/$p/stat)
  echo "$1: $(( (b - a) * 100 / ${2:-60} / $(getconf CLK_TCK) )) % of a core"; }
```

The menu's environment, for the A/B switches named below: `systemctl set-environment NAME=value; systemctl restart
bananasway`, and `systemctl unset-environment NAME` after. Check `dmesg | grep -cE "frame done timeout|tx failed"`
before and after anything that touches the display (THOR-STATUS.md's rule).

## Summary

| # | What | Before (PC) | After (PC) | Risk |
|---|---|---|---|---|
| Q1 | The menu under sway at rest drew both screens in full every 3 s | 10-11 frames drawn in 30 s, 3.2 % CPU | 1 frame, 1.3 % | low |
| Q2 | `osd-watch` polled both backlights 4 times a second, for good | 7.8 processes/s (busybox), 11.4 (bash) | 0.5 | low-medium |
| Q3 | The heap "given back" and logged every 10 s for good | 15 log lines in 2.5 min | 1 | none |
| Q4 | SDL's events pumped every 50 ms, idle or not | ~20 wake-ups/s (main thread) at rest, 20 under a game's panel | ~4 at rest, 10 under the panel | low |
| Q5 | `panel-guard.py` woke for every input event | 465 wakes/s under a 500 Hz pad | 2 | low |
| Q6 | 36 MB of the backend's kept rows held through every RetroArch game | rows 36.1 MB, heap in use 121.1 MB in game | 0.0 MB, 84.9 MB | low |

All of it together (`perf-rig.sh idle` and `game`, `thor/integ-pr3` at 9d398ac against this branch, the same run):

| | 9d398ac | cloud/10-qol |
|---|---|---|
| Menu at rest (25-55 s after its start) | 31 wake-ups/s, 3.3 % CPU, 10 frames drawn | 14 wake-ups/s, 1.1 % CPU, 1 frame drawn |
| Under a RetroArch game's panel (15-45 s in) | 20 wake-ups/s, 0.3 % CPU, RSS 275 MB | 10 wake-ups/s, 0.1 % CPU, RSS 203 MB |

Not changed, proposals: P1-P6 below. Checked and found fine: startup, file descriptors and threads over 30 games,
`tune` on the sideload.

## Q1: the windows' keep-alive re-presents the frame instead of drawing it again

**Found.** `kms_sdl.cpp`'s `handleSdl` sets `exposed` after 3 quiet seconds ("a compositor that lost its picture of
the windows - an output turned off and on, a VT handed to a game and back - asks for nothing"), and the main loop
answers an expose with `be.invalidate()` and a whole frame of both screens. So an untouched menu drew both screens in
full every 3 s until its screensaver (60 s), and again from every press. On the PC each such frame was ~17 ms of
drawing and ~23 ms of handing over (llvmpipe).

**Changed.** The keep-alive sets a separate flag (`takeRefresh`); the main loop presents the canvas it already holds
with one pixel of damage, and draws nothing. SDL2's window framebuffer updates that pixel of its texture and commits
the whole window, so the compositor gets the same picture again, as before. Not while asleep, covered or dark (as
before: no frame was drawn then either). `BANANA_SDL_REFRESH_S` changes the period (3 s; 0 never), for the A/B below.

**Measured** (`perf-rig.sh idle`, 25-55 s after the start, twice each): CPU 3.2-3.3 % -> 1.3 % of a core; frames drawn
10-11 -> 1, re-presents without drawing 0 -> 10. Both screens grabbed with grim 40 s in: the same pictures but for the
clock and the OLED-care shift.

**Risk.** The re-present is the canvas as last drawn; a frame that should have changed meanwhile is drawn by its own
`dirty` as before. Low.

**On the Thor.**

```sh
cpu banana-ui 30          # untouched, 10-40 s after a press (before the 60 s screensaver); before vs after the update
systemctl set-environment BANANA_FRAME_STATS=1; systemctl restart bananasway   # then, after 40 s untouched:
grep -c 'handed over again' /storage/.config/banana-data/banana/logs/banana-ui.log     # ~1 every 3 s
```

Then the cases the keep-alive is there for: a game started and quit, the handheld asleep and awake, Steam over the
menu and closed - both screens show the menu each time.

## Q2: `osd-watch` woken by the backlights' uevents

**Found.** `system/rootfs/usr/libexec/banana/osd-watch` (started by `start_banana.sh` for the menu's whole life,
games included) read both backlights every 0.25 s through two command substitutions and a `sleep`: 7.8 processes a
second under busybox `sh`, 11.4 under bash (strace on the PC, levels unchanged).

**Changed.** A brightness written to sysfs is a kernel uevent: `backlight_device_set_brightness()` ends in
`backlight_generate_event(bd, BACKLIGHT_UPDATE_SYSFS)`, a `KOBJ_CHANGE` with `SOURCE=sysfs`. `udevadm monitor --kernel
--subsystem-match=backlight` (ROCKNIX's systemd udevadm) now feeds a reader that pokes the watcher (SIGUSR1); the
watcher reads the levels with the shell's own `read` (no process) and decides as before. It also looks every 2 s, in
case an event is missed, so a card can at worst come 2 s late. udevadm that ends is started again; after its third
end, or with no udevadm at all, the old 4-a-second poll (now without the two command substitutions).

**Measured.** At rest: 0.5 processes a second (the 2 s look's `sleep`), busybox and bash alike.
`rocknix/tests/osd.sh`: red on the old script (it never asked udevadm; 39 sleeps in 4 s), green on the new one; it
checks a card within 0.5 s of the uevent, a level with no uevent found by the 2 s look, udevadm restarted, the poll
without udevadm, and nothing left behind.

**Risk.** If the Thor's panels' backlight changes don't reach the uevent (a driver that writes the level some other
way), cards come up to 2 s late; the volume card is unchanged (pactl's events, as before).

**On the Thor.**

```sh
udevadm monitor --kernel --subsystem-match=backlight   # press the brightness keys: a "change" line each
pgrep -af 'udevadm monitor'                            # osd-watch's, while the menu runs
a=$(awk '/^processes/{print $2}' /proc/stat); sleep 60; b=$(awk '/^processes/{print $2}' /proc/stat); echo $((b - a))
# (the whole system's processes started in a minute, menu at rest: before vs after the update; ~500-700 fewer)
```

The level card still shows for the brightness keys, at once.

## Q3: the heap trimmed again only when more was freed

**Found.** At rest the loop gives the heap's free memory back (`malloc_trim`) when 16 MB or more of it is free,
looking every 10 s. A trim leaves chunks whose pages it already gave back still counted as free, so the same 22 MB was
"given back" again and logged every 10 s for good: 8640 lines a day in `banana-ui.log` on the card.

**Changed.** `ui/src/heaprest.h`: a trim again only once 8 MB more has been freed since the last one (what is reused
meanwhile lowers that mark; a game's own trim counts as one). Test: `ui/tests/heaprest-test` (run.sh), red with the
old rule.

**Measured.** "at rest" lines in 2.5 minutes of an idle menu: 15 -> 1.

**On the Thor.** `grep -c 'at rest' /storage/.config/banana-data/banana/logs/banana-ui.log` after an hour untouched:
a few, not ~360.

## Q4: SDL's events pumped every 500 ms at rest

**Found.** The windows' timer (`sdlArm`) pumped SDL's events every 50 ms whatever the menu did: 20 wake-ups a second
at rest, and the same under a RetroArch game's panel (its loop polls the display's fd). The buttons and touch don't
need it: they are evdev's, read by the menu directly.

**Changed.** Every 50 ms for half a second after a present or a window event, and while the windows are watched (20 s
after anything that can move them, as before); every 500 ms otherwise (`BANANA_SDL_PUMP_MS`, 50-999). A pending
present's end is the timer's absolute time, as before.

**Measured.** The main thread at rest ~20 -> ~4 wake-ups a second (the whole process 29 -> 14 with llvmpipe's
threads); under the game panel 20 -> 10 (the panel's own 100 ms tick remains: P1).

**Risk.** An expose or a resize seen up to 0.5 s later at rest; a Wayland client that reads its socket twice a second
is far from sway's limits.

**On the Thor.** `wk banana-ui 60` untouched in the menu, and again 30 s into a RetroArch game: before vs after.

## Q5: `panel-guard.py` looks at input once a second

**Found.** `rocknix/sideload/panel-guard.py` select()s on every `/dev/input/event*` and read each event as it came: a
held pad (its sticks; InputPlumber's virtual DualSense has a motion-sensor device too) woke it, and ran its Python
loop, for every event.

**Changed.** After an input the devices aren't watched for `PANEL_GUARD_INPUT_QUIET` s (1); then what came meanwhile
is read in one go. A dimmed bottom panel has had no input for 120 s, so the press that wakes it is seen at once.

**Measured** (the guard's loop on the PC, a stand-in device streaming 500 events a second): 465 -> 2 wakes a second;
the process 4.7 % -> 1.7 % of a core, 1.7 of it the stand-in's own writer. `rocknix/tests/panel-guard.sh`: red on the
old guard (1390 wakes in 3 s), green on the new one (at most 12).

**On the Thor.**

```sh
grep -B1 -A4 -i 'motion' /proc/bus/input/devices   # is there a motion-sensor device, and does it stream?
wk python3 30                                      # (panel-guard: the only python3 at rest) during a game, the pad held
```

## Q6: the backend's kept rows let go during games

**Found.** The software backend keeps the blended rows and scaled samples of textures drawn scaled, up to eight
screens' worth (50 MB at the Thor's 1440x1080 canvas), so redrawing them is cheap. A game's start
(`letGoForGame`) let go of the menu's pictures, boxes and texts, not of these, and the game panel's own frames made 36
MB of them, held for the whole game.

**Changed.** `letGoForGame` drops them all (`SoftBackend::letGoKept`); the game panel drops them again, with a heap
trim, once it has drawn no frame for 10 s (its next frame makes what it needs again). A panel that draws now and then
would make them and drop them each time, so the wait doubles after each drop (up to 5 minutes) and only the first is
logged. Test: `ui/tests/soft-keep-test` (red with `letGoKept` doing nothing; checks the redrawn frame is the same
pixels).

**Also new:** `touch /run/banana/mem-report` makes the running menu write the headless `mem` op's report to its log
(heap, textures, rows, layout images...): from the menu's loop through the launch file's inotify watch, and during a
game from the game panel's loop (a look at the file each 100 ms tick, beside its `panel-tap`).

**Measured** (`perf-rig.sh mem`, 14 s into each of two stand-in RetroArch games, this branch against the same build
with `letGoKept` doing nothing): rows 36.1 -> 0.0 MB in both games; heap in use 121.1 -> 84.9 MB (first game) and
160.6 -> 122.7 MB (second); the process' anonymous memory 155 -> 118 MB (first); its peak by the second game 375 ->
332 MB.

**On the Thor.** A RetroArch game, the panel untouched for 15 s:

```sh
touch /run/banana/mem-report; sleep 1; grep 'mem:' /storage/.config/banana-data/banana/logs/banana-ui.log | tail -2
grep -E 'VmRSS|VmHWM|RssAnon' /proc/$(pidof banana-ui)/status       # before vs after the update
grep -h '^drm-' /proc/$(pidof banana-ui)/fdinfo/* 2>/dev/null | sort | uniq -c   # the GPU memory the menu holds
```

## Proposals (not changed)

- **P1: the game panel's 100 ms tick.** Under a RetroArch game the panel's loop (`gamePanel`, main.cpp) wakes 10 times
  a second whatever happens: the companion's memory reads, the panel's idle dim, the battery, the test files. With
  no companion active and no animation on the panel it could wait for its next timer instead (the idle dim's, the
  clock's minute). Left alone: every feature of the panel would need checking on the device.
- **P2: Peel's idle dim fade.** 20 s untouched, the theme fades its dim over 2 s by drawing the whole theme ~45 times
  (on the PC 3.4 s of CPU with llvmpipe, every time the menu is left alone). Fewer steps (15 a second) or a dim applied
  to the frame already drawn (the engine's `be.dim`, as Settings does) would cost a tenth. What the player sees, so
  guide 09's.
- **P3: the menu's on-screen pictures during a game.** `letGoForGame` keeps the pictures on the screens so the menu
  comes back as it left (39 MB on the PC rig with Peel). A setting, or a rule for the heaviest games (PC, PS2, Switch),
  could drop them too, at the cost of covers popping in on the way back.
- **P4: the heap's high-water mark.** On the PC the menu's heap rises over the first few games and then stays (glibc's
  dynamic mmap threshold moves large buffers onto the heap, where they can't be given back from the middle).
  `GLIBC_TUNABLES=glibc.malloc.mmap_threshold=4194304` (only blocks of 4 MB and more mapped on their own) took the PC
  rig's RSS after 8 games from 438 to 390 MB, but llvmpipe's buffers are most of that there. Worth an A/B on the
  Thor with `/run/banana/mem-report` after 0, 5 and 10 games.
- **P5: the keep-alive itself.** Q1 kept its 3 s period. If the Thor never loses the windows' picture outside the
  cases that already redraw (a game's return, a wake), `BANANA_SDL_REFRESH_S=30` or `0` would stop most of the
  compositor's recompositions of an idle menu (each one a whole frame to both command-mode panels). Measure:
  `BANANA_SDL_REFRESH_S=0`, then a game, a sleep, Steam: is either screen ever left black or stale?
- **P6: SDL2's window texture.** Every present uploads the damaged span of the window's texture and redraws the whole
  window (SDL2's framebuffer path). A menu that draws its canvas into its own GL texture, or an SDL3 build with its
  partial updates, would hand the compositor less per frame. A larger change, for later.

## Checked, nothing to change

- **Startup** (PC rig): the windows open 0.25 s after the exec, the menu is interactive at ~0.72 s; the time between is
  the intended fade into the menu (strace: frames 35-40 ms apart). The Thor's boot is ROCKNIX's.
- **Long sessions** (PC rig, 30 stand-in games): file descriptors 14 and threads 17 throughout; RSS rises over the
  first 5 games, then stays within ±10 MB (P4).
- **`tune` and zram on the sideload:** only `tune boot` runs (MGLRU's `min_ttl_ms`, THP defrag, the card's scheduler);
  zram, its recompression and the swappiness are ROCKNIX's own memory manager's. Nothing polls.
- **The menu's other timers at rest:** none left that wake it more than once a second after Q1, Q3 and Q4 (the minute's
  clock, the screensaver's time, the Bshare look every 5 s).

## Coordination

- `ui/src/kms_sdl.cpp` is on guide 07's list (PR #11, touch mapping): the hunks here are `sdlArm`, `presentSdl`'s
  pacing and `handleSdl`'s keep-alive only, nothing of the touch or the fit.
- Guide 09 (UX): P2 and P3 change what the player sees; the brightness card's timing (Q2) is unchanged when the
  uevent comes.
- PC games (guide 08): untouched.

## Tests

`make test` (ui/tests/run.sh, rocknix/tests/run.sh and the rest), `system/tests/*.sh` and `rocknix/tests/*.sh`: the
same results as on `thor/integ-pr3` before these changes (the pre-existing failures: systems.history out of date in a
shallow clone, and `rocknix/tests/thor.sh`'s and `rocknix-usb-debug-test.sh`'s `usb-debug up` in this container).
One fragility seen on the way: `ui/tests/thor-apps.sh`, sourced by run.sh under `set -e`, stops the whole run (no
FAIL line) on a PC that has a `/run/banana` directory, as the rig leaves one; `tools/perf-rig.sh stop` then
`rm -rf /run/banana` before `make test`.
