# Release criteria: stock Thor firmware vs ours, and how to measure them

A release of the gaming LineageOS for the AYN Thor ships when, **on the same Thor**, against AYN's stock Android 13
firmware:

1. **no feature regresses** (every `parity` row of the checklist that works on stock works on ours),
2. **system RAM** at idle and in play is lower by the amounts below,
3. **launching games, switching apps, returning to Home and resuming play** are as fast or faster, as below,
4. **frame pacing** scrolling the launcher and opening the Thor menu is no worse than stock.

The harness that measures all of it is `tools/gaming-lineage/bench/` (POSIX sh + Python 3 standard library, adb).
It runs the same protocol on both firmwares and writes a stock-vs-ours report with a verdict. **None of it has run
on a Thor yet**: it was written and tested on a PC against outputs synthesized from the Android sources that
print them (see "What was checked"). Every target below is a **proposal**; the owner sets the final numbers in
`tools/gaming-lineage/bench/configs/targets.ini`.

**To run it:** [`tools/gaming-lineage/bench/QUICKSTART.md`](../../tools/gaming-lineage/bench/QUICKSTART.md), the
command sequence for stock, then ours, on one screen.

## Proposed targets

Two kinds: a **limit** fails the release; a **goal** is what we aim for and is reported as met or not met.
"Median" is over the runs (5 boots for RAM, 10 runs for timings, 5 for frame pacing; see "Runs and
statistics"). 1 MB = 1024 kB.

### RAM

From the estimated idle-RAM model (`docs/gaming-lineage/ram-budget.md`): **derived from estimates, not from
measurements**, to be revisited after the first real runs. "Used RAM" is `dumpsys meminfo`'s (used PSS + kernel).

| Criterion (metric) | Goal | Limit |
|---|---|---|
| Idle Used RAM, lite vs stock (`ram.idle.dumpsys_used_ram_kb`) | ≥ 600 MB lower | ≥ 350 MB lower |
| Idle Used RAM, full vs stock | ≥ 300 MB lower | not above stock |
| Idle Used RAM, lite, absolute, 12 GB Thor | ≤ 2.0 GB | ≤ 2.4 GB |
| In-game system overhead = Used RAM − the game's PSS, 10 min in (`ram.play.system_overhead_kb`) | lite ≥ 450 MB lower | not above stock (any edition) |
| Foreground game killed during the 10-minute play test (`ram.play.game_killed`), in any run | 0 | 0 |
| Launcher PSS, both panels, idle (`ram.idle.pss.launcher_kb`) | ≤ 150 MB | ≤ 250 MB |
| SystemUI PSS, idle | ≤ 180 MB | ≤ 250 MB |
| system_server PSS, idle | ≤ 260 MB | ≤ 320 MB |
| MemTotal − MemAvailable, idle (`ram.idle.used_kb`, the kernel's view, a cross-check) | 25 % lower | - |

Every RAM snapshot must also have both panels on (`ram.*.screens_on`, in every run), or the run is not the protocol's.
On a 16 GB Thor, Android keeps more of everything; compare with stock on the same variant, not with the absolute line
(the harness applies the absolute targets only when ours measures as a 12 GB Thor). Reported without a verdict: HAL PSS
(not more than stock + 5 %: we keep every HAL), cached-process PSS, Lost RAM, swap in use.

### Timings

| Criterion (metric) | Limit |
|---|---|
| Cold game launch, `am start -W` TotalTime (`timing.launch_cold.am_total_ms`) | median ≥ 15 % faster |
| Warm game launch (game process alive), same (`timing.launch_warm.am_total_ms`) | median ≥ 15 % faster |
| Launch to the emulator's first frame (`timing.launch_*.first_surface_frame_ms`) | not slower |
| A press in the launcher to the game's first frame (`timing.tap_to_game.frame_ms`) | median ≥ 15 % faster |
| Home key to the launcher's first new frame (`timing.home.frame_ms`) | p90 ≤ 80 ms (estimate) and median not slower than stock |
| Home key to the end of the launcher's transition (`timing.home.settled_ms`) | ≤ 350 ms (estimate) |
| Home to the game drawing again (`timing.resume.frame_ms`) | ≤ 250 ms and not slower |
| Switch to another running app by intent (`timing.switch_intent.am_total_ms`) | median ≥ 15 % faster |
| Switch through the Thor menu, from the select press (`timing.switch_menu.frame_ms`) | not slower |
| Thor menu's first frame after its button (`timing.menu_open.frame_ms`) | ≤ 120 ms and not slower |

The two Home thresholds come from the code-path estimate in `docs/gaming-lineage/home-boot.md` ("Home-return
latency": about 30-70 ms from the key to the launcher's first frame on a warm return, plus a 250 ms slide-in at our
50 % transition scale). They are **estimates, not measurements**: confirm them against stock's first run before
they gate a release. The harness's t0 is the key-down event (the press and release are injected together).

### Frame pacing

For the launcher on each panel (top 120 Hz, bottom 60 Hz) while scrolling, and the Thor menu while it opens:

| Criterion (metric) | Limit |
|---|---|
| Janky frames, hwui and SurfaceFlinger (`frames.*.janky_pct`) | not above stock |
| 90th-percentile frame time (`frames.*.p90_ms`) | at most 10 % above stock |
| 99th percentile, missed vsyncs | reported |

### Features

Every `parity` row of `tools/gaming-lineage/bench/parity.tsv` that passes on stock must pass on ours. A row that
passes on stock but is pending, skipped or an error on ours, or that is pending or an error on stock while ours does
not pass, keeps the verdict at INCOMPLETE until someone answers it. A row skipped on stock (nothing to check there)
is not compared. `addition` rows (ours only) and `info` rows are reported, never regressions.

### Verdict

**PASS** when every limit holds and there is no feature regression; **FAIL** when a limit fails or a feature regresses;
**INCOMPLETE** when a limit has no data on a side, a parity row is open, a side was measured with `--quick`, one side's
results directories come from different builds or editions, both sides come from the same build or from Thors of
different RAM, or ours' edition is not known (an edition's limits would be left out). Every value, key and section name
in targets.ini is checked when it is read, so a misspelt `gate`, `edition`, `variant_gb`, key or `[target ...]` stops
the report instead of dropping a limit (and a file with no limit at all is an error, not a PASS). The report also lists
goals not met, limits that passed but are not separable from run-to-run noise (exact Mann-Whitney U, p ≥ 0.05; tied
values keep their mid-ranks and the exact p counts every split of the pooled runs), and metrics with too few runs to
detect any difference.

### Runs and statistics

Every measurement with a target runs **at least 5 times per side** by default (`ram_runs = 5`, `timing_runs = 10`,
`frame_runs = 5` in `configs/common.ini`). The reason: an exact two-sided Mann-Whitney test of n against m runs
cannot give a p below 2 / C(n+m, n). With 3 against 3 that floor is 0.100, so no difference, however large, can
count as real at 0.05; with 5 against 5 it is 0.008; with 10 against 10, 0.00001.

The report states, for every metric, the **smallest difference these runs could detect** (column *detectable*):
(t(0.975, df) + t(0.80, df)) × √(s₁²/n₁ + s₂²/n₂), df = n₁ + n₂ − 2, from each side's own standard deviation
(two-sided 0.05 with 80 % power; the rank test needs slightly more, so read it as a lower bound). Example: launch
times of 1000 ± 8 ms over 5 runs per side can show a change of about 16 ms (2 %), so a 15 % target is well inside
what the runs settle; a RAM figure that varies by ±40 MB between boots can show about 80 MB at 5 boots, so a
350 MB target is settled, a 50 MB one is not. When *detectable* is "-", the counts cannot reach 0.05 at all.

`--quick` on any measuring command runs 3 of everything instead: a first look (about 40 % of the time for RAM),
never a release verdict; `meta.json` records it, the report says so at the top and its verdict is at best INCOMPLETE.

## The protocol

**Same everything but the firmware.** The same Thor (same RAM variant), the same microSD card and games, the
same emulator APKs at the same versions (`android/system/emulators/fetch.sh`'s, installed on stock too), the same
emulator settings, the same Wi-Fi network, brightness and volume. Battery above 50 % and the charger
disconnected (charging heats the SoC and moves the fan); let the Thor cool to room temperature between firmwares.
Ours is measured in the **lite** edition (no Google apps), the RAM-minimum build the targets are set for; a
second run of the **full** edition (`label = ours-full`, `edition = full`) is the one comparable with stock's
Google Play, and has its own RAM targets.

**RAM** (`bench ram`), per run: reboot; wait until the new boot (a new kernel boot id) reports `sys.boot_completed`;
wake, dismiss the keyguard, keep the screens on (`svc power stayon true`), Wi-Fi and Bluetooth on; Home; 5 minutes on
Home; `am kill-all` (drops cached background apps so neither side is judged by its app cache), 30 s; then
`/proc/meminfo` and `dumpsys meminfo`. Then the game (cold start), 10 minutes, the same two dumps, and whether the
game's process survived (same pid, no lmkd or ActivityManager kill line naming it in logcat; a game that was not
running 3 s after its start gives no value, so the report says INCOMPLETE rather than "killed"). 5 runs, median.

**Timings** (`bench timing`), 10 runs each:

| Scenario | Start (t0) | End |
|---|---|---|
| cold launch | the `START u0` line ActivityManager logs (`am start -W -S`, process killed first) | am's TotalTime / the Displayed line / the game's first new SurfaceFlinger frame, its SurfaceView's first frame |
| warm launch | same, with the game in the background (started, then Home) | same |
| tap to game | the configured press in the launcher (e.g. A on the game's tile) | the game's first frame |
| Home | the Home key | the first frame of the top panel's HOME activity, and the last frame of that burst (settled) |
| resume | the resume action (default: the game's intent again) | the game's first frame |
| switch by intent | `am start -W` of the second app | am's TotalTime; its first frame |
| switch by the Thor menu | the last press of the menu sequence (open, move, select) | the second app's first frame |
| menu open | the menu button | the menu's first frame |

**Frame pacing** (`bench frames`), 5 runs: the launcher's scroll action on each panel (one scenario per panel's
action; both panels' frames are measured in each), and the menu opening over a running game.

**Boot** (`bench boot`, reported only): the milestones of `android/homeboot/tools/boot-markers.sh` over K boots
(`ram_runs`, 5): boot_progress_*, `wm_boot_animation_done`, the launcher's first frame on each panel,
`sys.boot_completed`.

### How time is measured

- **t0 of a button press is exact.** The harness presses buttons with `sendevent` on the real input device
  (the pad, gpio-keys for the AYN key, a touchscreen), so the event takes the same path as a finger on the
  button, and `getevent -t`, running during the action, prints the event's kernel timestamp in
  `CLOCK_MONOTONIC` (toolbox's getevent sets `EVIOCSCLOCKID` to it). A `manual:` step lets a person press the real
  button instead; getevent times that too.
- **The end is a present time**, in `CLOCK_MONOTONIC`, the same clock, from one of two sources (see "Frame
  sources"): on stock's Android 13, `dumpsys SurfaceFlinger --latency <layer>`, polled every 0.3 s during the
  scenario (a layer keeps only its last 127 frames, about 1 s at 120 Hz) and merged; on ours, a perfetto
  frame-timeline trace around the action. "First frame" is the first present after t0 on a layer of the target
  app that presented nothing in the 300 ms before t0 (so a window already on screen, such as the bottom panel's
  launcher, doesn't count); for Home, the top panel's HOME activity's layer only.
- **When there is no input event** (an `am` or `input keyevent` step), t0 is the device's wall clock right before
  the step, mapped to `CLOCK_MONOTONIC` with the offset read from `dumpsys alarm` (`nowRTC`, `nowELAPSED`) and a
  dump header (`Uptime`, `Realtime`): ±2 ms, but it includes the start-up of the `am`/`input` tool (an
  app_process, about 100-300 ms), so it is an upper bound and each record says `t0_source: wall`. Launch timings
  avoid this by starting at ActivityManager's own `START u0` log line.
- **Frame pacing** from two independent sources: hwui's `framestats` (per window: frame time = FrameCompleted −
  IntendedVsync; janky = completed after FrameDeadline, or over one vsync period on releases without it; missed
  vsyncs = vsyncs each frame overran) and SurfaceFlinger's present times (intervals between presents; janky =
  an interval over 1.5 periods; missed vsyncs = round(interval / period) − 1). Each window and layer is put on its
  panel by its activity's class name (`.HomeActivity` top, `.BottomActivity` bottom for HypnosLauncher, whatever
  `SECONDARY_HOME` resolves to elsewhere) and judged against that panel's period. With `perfetto = yes` the
  harness also records SurfaceFlinger's frame timeline (`configs/perfetto-frametimeline.pbtxt`) and, when
  `trace_processor_shell` is on the PC, adds `frames.*.ft.*` from its jank and present types (on Android 14+
  this comes from the trace every timed action records anyway).

### Frame sources

`dumpsys SurfaceFlinger --latency <layer>` is not the same thing on the two firmwares (read in
`frameworks/native` at AOSP `android-13.0.0_r1` and at LineageOS `lineage-24.0`):

- **Android 13 (stock):** each layer has its own `FrameTracker`; `--latency` prints its 127 most recent frames
  (desired, actual present, ready), zeros where unused and INT64_MAX while a fence is pending. Polling it works.
- **lineage-24.0 (ours):** `--latency` still exists, but `Layer::getFrameStats` now asks
  `FrameTimeline::generateFrameStats`, which walks the frame timeline's display frames **oldest first** (64 kept
  by default, about half a second at 120 Hz) and stops after as many display frames as the layer has latched
  buffers since `--latency-clear`, printing only that layer's presented frames among them. A window that has
  just appeared has latched few buffers, so the walk ends inside older display frames that don't contain it: its
  first frames can be missing. Not usable for "first frame".

So `[protocol] frame_source = auto` (the default) uses `--latency` on SDK 33 and below, and on SDK 34 and up
records a perfetto trace around each timed action (`configs/perfetto-frames.pbtxt`: SurfaceFlinger's frame
timeline only, so the tracing itself costs little; `primary_trace_clock` set to MONOTONIC, because SurfaceFlinger
stamps these packets in BOOTTIME and trace_processor converts them with the trace's clock snapshots). Each app
frame's actual-timeline slice ends at its present, so ts + dur is the present time; dropped frames are left out.
This needs `trace_processor_shell` on the PC (`bench doctor` checks; put it on PATH or set `TRACE_PROCESSOR`):
without it the frame timings are recorded empty with the reason. With no new layer to wait for (the launcher
coming back), each trace runs `frame_window_s` (4 s) past the action. `frame_source = latency` or `perfetto`
forces one. SDK 34 to 36 were not checked; auto treats them like 17. hwui's `framestats` (used for frame pacing)
is unaffected: it is the app's own record, the same on both (columns differ, and are read from the header).

## Running it

On the PC: adb (platform-tools) and Python 3. On each Thor: USB debugging on and the PC's key accepted.

```sh
B=tools/gaming-lineage/bench/bench
$B test                                          # the host tests (no device)
$B discover --profile tools/gaming-lineage/bench/configs/stock.ini   # HOME, SECONDARY_HOME, input devices, displays
$B doctor   --profile tools/gaming-lineage/bench/configs/stock.ini   # what works on this firmware
$B all      --profile tools/gaming-lineage/bench/configs/stock.ini   # ram, timing, frames, parity (hours: RAM is 5 x ~17 min; --quick: 3 runs)
# flash ours, set it up the same way, then:
$B all      --profile tools/gaming-lineage/bench/configs/ours.ini
$B boot     --profile ...                        # optional, each firmware
$B report --stock tools/gaming-lineage/bench/results/stock-* --ours tools/gaming-lineage/bench/results/ours-* \
          -o release-report.md --html release-report.html   # exit 0 PASS, 1 FAIL, 2 INCOMPLETE
```

`--html` writes one self-contained page (inline SVG, no network): system RAM and PSS by process as paired bars,
the timings as median and range per side, the frame-time distribution of each panel in each scenario (share of
frames at or under each frame time, vsync marked), then the tables. `python3 tests/make_sample.py DIR` makes a
sample of it from the test fixtures, marked "SAMPLE DATA FROM FIXTURES, NOT MEASUREMENTS" on the page.

Each command writes `results/<label>-<time>/`: `metrics.jsonl` (one value per line, with its run and how it was
taken), `meta.json` (build fingerprint, edition, packages), `raw/` (every dump the figures came from), and
`parity-results.tsv`. Several result directories per side may be given to `report`: their runs are pooled, and a
parity row of a later directory replaces the same row of an earlier one (a `parity --only` re-run settles a few rows).
A parity check that names a profile value the profile leaves unset or empty (stock.ini's `menu =` until AYN's
package is found) is not run: the row is `skip` with "no value in the profile for ${packages.menu}", and on the
stock side the report counts it as not established (unknown) unless ours passes, never as a fail or regression.
Single parts: `ram`, `timing --only home,resume`, `frames --only scroll,scroll_bottom,menu`, `parity --only 'menu.*'`.

### Profiles

`configs/common.ini` holds what both sides share (the game and its intent, the second app, the panels' periods,
run counts, durations); `configs/stock.ini` and `configs/ours.ini` hold the differences: the launcher (`auto`:
resolved on the device for `HOME` and `SECONDARY_HOME`; a component may be given), the Thor menu's package (ours:
`org.hypnos.thormenu`; stock: AYN's, to find with `discover`), regexes naming the input devices, and the
**actions**: one-line recipes, e.g.

```
home = key:KEY_HOME@pad
menu_open = key:KEY_F24@gpio
menu_switch_to_b = key:KEY_F24@gpio; sleep:0.6; hat:down@pad*2/0.2; !key:BTN_A@pad
tap_game_prepare = keyevent:KEYCODE_HOME; sleep:1; hat:right@pad*3/0.2
tap_game = key:BTN_A@pad
```

Steps: `key`, `hold`, `hat`, `tap` (sendevent; exact t0), `keyevent`, `input`, `am`, `sh`, `sleep`, `manual`;
`*N/G` repeats; `!` marks the step t0 is taken from (else the first). `benchlib/actions.py` documents them.
Things to set on the stock Thor before its first run, all marked "confirm" in `stock.ini`: AYN's menu package and
which button opens it, a home-screen shortcut for the game (stock's launcher has no game tiles), the input
device names.

### The parity checklist

`tools/gaming-lineage/bench/parity.tsv`, tab-separated, header
`id scope area feature mode check expect note`:

- `id` stable, `[a-z0-9_.-]+`; `docs/gaming-lineage/parity.md` refers to rows by it.
- `scope`: `parity` (stock has it; ours must keep it), `addition` (ours only), `info`.
- `mode`: `adb` (the check decides), `manual` (a person answers y/n/skip at the prompt), `both`.
- `check`: a device shell command; `${section.key}` is a profile value, `${launcher}` the resolved HOME package.
- `expect`: `rc0` (default), `nonempty`, `contains:T`, `equals:T`, `regex:R`, `lines>=N`, each negatable with
  `not:`.

`bench check-parity` validates the file. The shipped rows are a **seed** written without a Thor: rows whose note
says "confirm" describe what AYN's firmware is believed to have; settle them on the stock Thor first, and add a
row for every control of AYN's menu and settings that is missing.

## What was checked, and what wasn't

Checked on a PC (no Thor):

- every dump format the parsers read, in the source that prints it, at lineage-24.0 and again at AOSP
  android-13.0.0_r1 (stock's base; AYN's changes to it are not public): `dumpsys meminfo` and the
  `Uptime/Realtime` header (`ActivityManagerService`), `am start -W` (`ActivityManagerShellCommand`), the
  Displayed line (`ActivityMetricsLogger`), `dumpsys alarm`'s `nowRTC/nowELAPSED` (`AlarmManagerService`),
  framestats and the gfxinfo summary (`libs/hwui` `FrameInfo`, `JankTracker`, `ProfileData`; columns are read
  from the header line because Android 13 has fewer), SurfaceFlinger's `--latency`, `--latency-clear` and
  `--list` (`SurfaceFlinger.cpp`, `FrameTracker.cpp`, `FrameTimeline.cpp`, `RequestedLayerState::getDebugString`),
  getevent's clock (`toolbox/getevent.c`). Differences between the two, all handled: no "for user" in Displayed
  on 13; framestats 23 columns on 13 (FrameInterval before FrameStartTime) and 25 on 17; the same meminfo
  summary apart from lines not parsed (13: ION; 17: Global Mapped Bitmaps, Kernel CMA); `--list` a bare
  `name#seq` per line on 13; `--latency` as in "Frame sources". The comparison caught one fixture error (the
  13 framestats column order, which had been written from memory);
- host tests (`bench test`, about a hundred, a few seconds: the protocol runs on a virtual clock): the parsers against
  fixtures in those formats (`tests/gen_fixtures.py` makes them; they are synthesized, not recorded), the statistics
  (the exact rank test against a brute-force enumeration), the real `Adb` class against a scripted adb (the reboot wait,
  a lost device or a timeout is an error, never output or a status), the action compiler (generated device scripts pass
  `dash -n`), the parity runner, targets (every value checked) and report (each way to INCOMPLETE, a "|" inside a cell),
  the protocol steps against a scripted device (`FakeAdb`), and the command line end to end through the sh entry point
  with `tests/fake-adb`;
- `boot-markers.sh` run on sample logs, and its output parsed.

Not checked (needs a Thor, on both firmwares):

- that `getevent`/`sendevent` work for the shell user under each firmware's SELinux policy (`bench doctor`
  says; without them t0 falls back to the wall clock and the report shows `t0_source: wall`);
- that AYN's menu reacts to an injected `KEY_F24` (or which key it listens to);
- the layer names each launcher, emulator and menu gets, and so the first-frame matching; the 300 ms "newly shown"
  rule for launchers that animate while hidden;
- the perfetto path on a device: `--background` printing its pid, both configs accepted, `primary_trace_clock`
  honoured, the SQL against a real trace, and the actual-timeline slice ending at the present (perfetto's
  documentation says so; no `trace_processor_shell` or trace here). The first run of ours should compare one
  timed action's trace with `--latency` on a window that has been on screen for a while;
- what AYN changed in stock's SurfaceFlinger, hwui and ActivityManager (stock was checked against AOSP 13);
- the targets themselves: the RAM ones and the Home ones come from estimates, the other timing ones from
  judgement.
