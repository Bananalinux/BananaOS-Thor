# 15: banana-thermald, the Thor's fan, stick lights and clock profiles in one daemon

`system/banana-thermald/` is a small C daemon (libc only, about 1000 lines) that replaces the shell loops in
`usr/libexec/banana/handheld` (fan, battery colour, breathing) and the per-cluster writes of `banana-perf`. It is the fix
for SYS-07 (the fan fails unsafe), PERF-12 (the fan follows a diluted mean), PERF-13 (LED loops) and the
profile half of PERF-05, with verify-08's corrections applied. It runs on the Buildroot image (BR). The ROCKNIX image
(RX) is covered at the end.

Nothing here has run on a Thor. Everything was tested on the host against a made-up `/sys` that uses the Thor's
real names, and cross-compiled for aarch64.

## What changed

| File | Change |
|---|---|
| `system/banana-thermald/banana-thermald.c`, `Makefile` | new: the daemon, plus its client (`banana-thermald ctl ...`) |
| `system/banana-thermald/tests/run.sh` | new: host tests (`make -C system/banana-thermald check`) |
| `buildroot/package/banana-thermald/{Config.in,banana-thermald.mk}` | new: local-site package, same shape as bananad's |
| `system/rootfs/usr/libexec/banana/handheld` | +8 lines: `td()`, and each native fan, LED and sleep action tries the daemon first |
| `system/rootfs/etc/banana/sleep.d/30-handheld` | pre/post call `ctl sleep` / `ctl resume` and fall back to `handheld sleep` / `boot` |
| `system/rootfs/usr/bin/banana-perf` | +2 lines: `ctl perf <mode>` when the socket is there, its own writes otherwise |
| `system/rootfs/etc/init.d/rcS` | starts `banana-thermald -d` (when installed and `HW_HANDHELD=yes`) right before `handheld boot` |
| `system/rootfs/etc/banana/hw/thor.conf` | the daemon's keys written out with the Thor's values (they equal its built-in defaults) |

Not touched: `bananad`, `run-wayland`, `system/banana-wl`, `ui/`, `buildroot/Config.in`, the defconfigs. `tune` was
not taken over, because it selects no profile. Clock profiles are `banana-perf`'s job, and that is the script
hooked.

## Design

**One process, one `poll()`.** The loop waits on the control socket, plus a `NETLINK_KOBJECT_UEVENT` socket that is
open only while the lights are in battery mode. Its timeout is the earliest of at most three deadlines: the fan's
next look, the next breathing step, and the battery fallback check. A deadline exists only while something needs it.
No threads, no timerfds, no forks.

**Fan.**
- Zones: every `thermal_zone*` whose `type` matches `HW_FAN_ZONES` (`cpu* gpuss*`). From `sm8550.dtsi` plus
  the board's `qcs8550-ayn-common.dtsi`, that is `cpuss0-3`, `cpu0`, `cpu1`, `cpu2` (the A510s), `cpu3..6-top/bottom`,
  `cpu7-top/middle/bottom` (the X3) and `gpuss-0..7`. It excludes `aoss*`, `cdsp*`, `modem*`, `mem`, `video`,
  `camera*` and the battery.
- Temperature: the **hottest** zone (`HW_FAN_SOURCE=max`). `blend` is `max(mean, hottest - 10)`, PERF-12's
  "ROCKNIX feel", and `mean` is the old behaviour.
- PWM: the hwmon whose `name` is `pwmfan` (the pwm-fan driver's name), else the lowest-numbered hwmon with a `pwm1`,
  or `HW_FAN_PWM` (a path that may hold a glob). `pwm1_enable` is set to 1 (manual).
- Curves: ROCKNIX's SM8550 steps, as `handheld` had them:
  - quiet: 60/65/70/75/80/85/95 °C → 51/77/102/119/153/204/255
  - moderate: the same steps from 55
  - aggressive: the same steps from 50
  - custom: `fan_curve = T:pwm,...` in `settings.conf` (Settings doesn't offer it yet), else
    `HW_FAN_CURVE_CUSTOM`, else moderate's
  
  Every curve can be overridden with `HW_FAN_CURVE_<PROFILE>`.
- **Up at once, down slowly.** A step up happens on the look that sees it. A step down needs the temperature to be
  `HW_FAN_HYST_C` (3, the DTS trips' hysteresis) under the current step, and goes at most **one step per
  `HW_FAN_DOWN_MS`** (5 s). So the fan winds down 153 → 119 → 102 → ... instead of jumping off.
- **Fail-safe** (SYS-07):
  - No matching zone, or every zone unreadable or outside -40..150 °C: the fan runs at `HW_FAN_SAFE_PWM` (153; it
    can never be configured under 51 or to 0). The zones are looked for again on every look, so a thermal driver
    loaded late is picked up.
  - Some zones unreadable: the curve still applies, with 153 as a floor.
  - Any zone at or over `HW_FAN_CRIT_C` (95): 255.
  - When the daemon stops (SIGTERM), it leaves the fan at 153, not 0.
  - It sets its own `oom_score_adj` to -900.
- **When to look.** A look is due after the time the temperature would need to reach the next step, rising at
  `HW_FAN_RISE_C_PER_S` (3 °C/s). That time is clamped to 1..5 s (`HW_FAN_POLL_MIN_MS`, `HW_FAN_POLL_MAX_MS`).
  - A pending step down waits for its slot.
  - A rise of 2 °C or more since the last look gives 1 s.
  - A clock profile other than `ui` (a game starting) gives 1 s for the next 30 s (`HW_FAN_FAST_MS`), because the X3
    heats fast.

**Stick lights.**
- LEDs: the eight `leds-group-multicolor` LEDs `rgb:l1..l4`, `rgb:r1..r4` under `/sys/class/leds`
  (`HW_STICK_LEDS`). Channel order is `HW_LED_ORDER=bgr`, as `handheld` writes it.
- Modes:
  - `off`
  - `rgb <r> <g> <b> <0-255>`: a fixed colour. `handheld` maps both the system colour and the named colours to this.
  - `battery <0-255>`
  - `effect breathe|none` on top of a colour
- Every write is compared with the last value written to that LED and skipped if it is the same. A new
  `multi_intensity` is written only when the colour changes.
- Battery mode:
  - re-reads `capacity` and `status` on a `SUBSYSTEM=power_supply` uevent, with a fallback check every
    `HW_LED_BATTERY_POLL_MS` (60 s);
  - writes the rings only when the colour changes (green / amber when charging / red under `HW_LED_BATTERY_LOW`
    20%);
  - has no forks (the old loop ran `cat | head` and `grep` every 30 s).
- Breathing: **no pattern trigger** (verify-08 PERF-13: `CONFIG_LEDS_TRIGGER_PATTERN` is off, and its 50 ms software
  steps would double the I2C traffic). Instead, 8 levels up and 6 down at `HW_LED_BREATHE_MS` (250 ms), a 3.5 s pulse
  with all eight LEDs in phase.

**Clock profiles** (`ctl perf <name>`):
- The cpufreq policies are found under `HW_CPUFREQ` (SM8550: `policy0` = 3x A510, `policy3` = 2x A715 + 2x A710,
  `policy7` = X3, as checked in docs/THOR-TUNING.md and verify-08).
- Each profile is `<policyN|*>=<governor>[:<max %>[:<min %>]] gpu=<devfreq governor>`, from `HW_PERF_<NAME>` or the
  built-in table. A percentage resolves to the nearest available clock at or under that share of the policy's top
  clock, as banana-perf does. Writes go in the same order: floor down, ceiling, floor, governor.
- The built-in table is banana-perf's, with verify-08's corrections:
  - `ui`, `powersave`, `balanced`, `superdrastic`: unchanged.
  - `steady`: schedutil with a 55% floor on **every** cluster, the X3 included (verify PERF-05 (b): no "no floor for
    the X3").
  - `performance`: `*=performance policy0=schedutil:100:55 gpu=performance`. The A715/A710 and X3 clusters are
    pinned at the top as before. The A510s are no longer pinned: they keep schedutil with steady's floor, because an
    emulator's heavy threads are on policy3/7 (PERF-05's "over-pinned"). This is a **change to measure**.
    `HW_PERF_PERFORMANCE="*=performance gpu=performance"` in hw.conf restores the old behaviour.
- `/run/banana/perf` is written as banana-perf writes it, for run-rocknix.
- PERF-04 (the menu's ClockBoost raising policy0 only) is in `ui/src/main.cpp` and is out of this scope. Use
  verify-08's corrected struct there.

**Sleep.**
- `ctl sleep` turns the lights off (brightness 0, no breathing timer, the uevent socket closed) and sets the fan to 0.
  `ctl resume` writes the lights again from scratch (the HTR3212 may have reset) and puts the fan back on its curve
  with an immediate look.
- While "asleep", a guard reads the zones every `HW_SLEEP_GUARD_MS` (30 s). If the handheld never actually slept and
  a zone goes past `HW_FAN_SLEEP_GUARD_C` (70) or cannot be read, the fan comes back and the lights stay dark.
  In a real suspend the process is frozen, so the guard costs nothing.
- Any `fan` or `leds` command also counts as a wake.

**Control.**
- `/run/banana/thermald.sock`, mode 0600. One text line per connection, and the reply is `ok\n[key=value...]` or
  `err <why>`. A client gets 500 ms to send its line.
- Commands: `fan <profile>`, `leds off|battery <b>|rgb <r> <g> <b> <b>`, `effect none|breathe`, `perf <name>`,
  `sleep`, `resume`, `status`. `status` gives the fan's path, profile, pwm, level, fail-safe flag, zone count, hottest
  zone and its m°C, time to the next look, LED mode and effect, the LED write count, the profile, the sleep flags and
  the wake-up count.
- `banana-thermald ctl` exits 0 on `ok`, 1 on `err`, and 3 when nobody answers.
- `handheld`'s `td()` falls back to its own code **only on 3**. A running daemon that refuses something does not get
  a shell loop started beside it.
- `banana-thermald -d` binds the socket **before** it forks, so rcS's `handheld boot` that follows always finds it.
- At start the daemon kills `handheld`'s old loops from `fan.pid`, `leds-effect.pid` and `leds-battery.pid`, but only
  when the pid's cmdline still contains `handheld`. SIGHUP re-reads hw.conf.

**hw.conf keys** (all optional; the defaults are the Thor's): `HW_FAN_PWM`, `HW_FAN_HWMON`, `HW_FAN_ZONES`,
`HW_FAN_SOURCE`, `HW_FAN_SAFE_PWM`, `HW_FAN_CRIT_C`, `HW_FAN_HYST_C`, `HW_FAN_DOWN_MS`, `HW_FAN_POLL_MIN_MS`,
`HW_FAN_POLL_MAX_MS`, `HW_FAN_RISE_C_PER_S`, `HW_FAN_FAST_MS`, `HW_FAN_SLEEP_GUARD_C`, `HW_SLEEP_GUARD_MS`,
`HW_FAN_CURVE_<PROFILE>`, `HW_STICK_LEDS`, `HW_LED_ORDER`, `HW_LED_BREATHE_MS`, `HW_LED_BATTERY_POLL_MS`,
`HW_LED_BATTERY_LOW`, `HW_BATTERY`, `HW_CPUFREQ`, `HW_GPU_DEVFREQ`, `HW_PERF_<NAME>`.
- The parser reads `KEY=value` and `KEY="value"` lines and ignores shell code.
- A board opts in by installing the package and setting `HW_HANDHELD=yes`. A board with no fan or LEDs gets neither
  timer.

## Wins (host-measured unless marked)

| | Before (shell) | banana-thermald |
|---|---|---|
| Fan, settled (menu idle, ~40 °C) | a wake and a `sleep` fork+exec every 3 s (0.33 wakes/s, 0.33 processes/s) | **0 wakes in 3 s measured**: next look at 5 s (≤0.2 wakes/s), no processes |
| Fan, near a step / game starting | 3 s | 1 s |
| Fan input | mean of all CPU+GPU zones: X3 at 72 °C with the rest at 50-60 gave `pwm 0`-`77` on moderate | hottest: `pwm 119` (test) |
| Fan, no zone matched | 0 forever (SYS-07) | 153, zones rescanned every look (test) |
| Fan, daemon or loop dies | stays at last value (0 possible) | SIGTERM → 153; oom_score_adj -900 |
| Breathing | 80 group-LED writes/s (8 × 10), 10 `sleep` processes/s | **32 group writes/s measured** (320 in 10 s), 4.1 wakes/s, 0 processes |
| Breathing, I2C (from the driver: a group write = 3 channels × PWM reg + update reg = 6 transfers) | ~480 transfers/s | ~192 transfers/s (est.) |
| Battery mode | 16 group writes (~96 I2C transfers) + 3 processes every 30 s, colour unchanged or not | 0 writes while the colour holds (test); wakes on power_supply uevents + 1/min |
| Steady lights, no fan (another board) | none | 0 wakes in 2 s (test) |
| Asleep (not frozen, e.g. a failed suspend) | loops killed, fan 0, nothing watching | one guard look every 30 s, fan back over 70 °C |

Estimated, Thor: the breathing effect's CPU cost goes from one shell plus ten forks a second to four wakes a second
of a process with no forks.

## Tested on the host

`sh system/banana-thermald/tests/run.sh` passes, built normally and with `-fsanitize=address,undefined` (no
reports). It covers:
- **Curve:** the hottest zone drives the fan; the zone set excludes `aoss0` and battery; `pwm1_enable` = 1; quiet,
  moderate, aggressive and custom at 72 °C; unknown profiles are refused.
- **Hysteresis and rate limit:**
  - 69 °C after 72 °C keeps 119.
  - 66 °C after 72 °C drops to 102.
  - 40 °C steps 77 → 51 → 0, one step per `HW_FAN_DOWN_MS`.
  - 90 °C gives 255 at once.
- **Fail-safe:**
  - one unreadable zone: the 153 floor;
  - every zone reading nonsense: 153 with `fan_failsafe=1`, then recovery;
  - no `thermal` class at all: 153;
  - a zone appearing later: picked up, fan to 0;
  - the daemon stopped: 153, socket removed.
- **LEDs:**
  - a colour in BGR order;
  - the same colour again: 0 writes;
  - off;
  - battery at 12% (red) and charging (amber);
  - battery idle: 0 writes;
  - breathing: at least 5 distinct levels;
  - steady after breathing;
  - bad commands refused.
- **Profiles:**
  - `steady`: 55% floors on policy0 and policy7;
  - `powersave`: 71% caps;
  - `performance`: policy0 schedutil, policy3/7 performance, GPU performance, `run/perf`;
  - `ui`: GPU powersave;
  - unknown profile refused;
  - a `HW_PERF_PERFORMANCE` override after SIGHUP.
- **Sleep:** fan 0 and LEDs 0 at 66 °C; resume back to 102 and the colour; the guard returns the fan at 80 °C while
  the LEDs stay off.
- **Wake-ups, at the Thor's real intervals:** settled and steady ≤ 2 in 3 s (measured 0); breathing ~8 in 2 s
  (measured 9); asleep ≤ 1 in 2 s; no fan and steady 0.
- **Scripts:**
  - `handheld fan`, `leds`, `leds-effect`, `leds battery`, `leds off`, `sleep` and `boot` go to the daemon and
    start no loop;
  - the sleep hook's pre and post go to the daemon;
  - `banana-perf steady` goes to the daemon;
  - with the daemon killed, `handheld fan` starts its own loop and `banana-perf` writes itself;
  - a daemon started over a running loop stops it.

Existing suites, re-run after the change, all pass:
- `rocknix/tests/handheld.sh` (the handheld test: ROCKNIX tools and the native fallback)
- `system/tests/tune-test.sh`
- `system/tests/post-build-test.sh`
- `system/tests/{data-link,launchers,pc-games,ra-standalone,run-wayland,steam,sysstat,usb-debug}-test.sh`
- `system/bananad/tests/sleep-test.sh`
- `rocknix/tests/{perf,options,thor}.sh`

`system/tests/slot-test.sh` fails 3 checks on the Thor's BLS entry
(`ui/tests/out/slot-test/thor/boot/loader/entries/banana.conf` missing). That test and the BLS entry come from other
agents' work in progress, not from this change.

Cross-build: `aarch64-linux-gnu-gcc -O2 -mcpu=cortex-a710+nosve+nosve2`, clean. Text is 36 KB. GCC's `-fanalyzer`
reports nothing.

## Thor test checklist

1. `ls /sys/class/hwmon/*/name` contains `pwmfan`; `cat /sys/class/thermal/thermal_zone*/type` shows the names
   above. `banana-thermald ctl status` gives `fan_zones` = 26 (from the DTS: 4 cpuss, 3 A510, 8 cpu3-6 top/bottom, 3 cpu7, 8 gpuss) and `fan_failsafe=0`.
2. Menu idle for 5 min. `status`'s `wakeups` goes up by about 60 or less per 5 min. Check with
   `grep -c thermald /proc/timer_list` or `perf sched` if available.
3. Run a PS2 game for 10 min. Every 3 s, log `fan_hot_zone`, `fan_hot_mc` and `fan_pwm`, plus
   `policy7/scaling_cur_freq` against `scaling_max_freq` (LMh throttling). Expect `cpu7-*` or `gpuss-*` as the hot
   zone, and fewer throttle periods than with the shell loop (A/B by stopping the daemon:
   `kill $(pidof banana-thermald); handheld fan quiet`). Note the noise.
4. Quit the game and confirm the fan winds down one step every ~5 s, with no flapping around a step.
5. Fail-safe: `mount --bind /dev/null /sys/class/thermal/thermal_zone<hot>/temp` (or `echo 1 > .../mode` to disable
   it). `fan_pwm` should be at least 153 within 5 s.
6. Breathing: `cat /proc/interrupts | grep -i i2c` delta over 60 s, before and after. Expect about 2.5x fewer.
   The pulse should look smooth. If it steps visibly, try `HW_LED_BREATHE_MS=200`.
7. Battery mode: unplug and replug the charger and check that amber/green follows within a second (power_supply
   uevents from qcom_battmgr). If not, the 60 s fallback still catches it. Lower `HW_LED_BATTERY_POLL_MS` if needed.
8. Sleep (once M3 works): close the lid with the lights on. Check that the rings are dark and `pwm1` is 0. After
   the wake, check that the lights and fan are back. `logread | grep thermald` should not say "asleep but".
9. Profiles: in a game, `cat /sys/devices/system/cpu/cpufreq/policy*/{scaling_governor,scaling_min_freq,scaling_max_freq}`
   matches the table. For `performance`, A/B the A510 change (`HW_PERF_PERFORMANCE`) with a PS2 and a Switch-class
   title: frame times and `current_now`.
10. `kill $(pidof banana-thermald)` gives `pwm1` 153, and `handheld fan quiet` starts the shell loop again
    (the fallback works).

## Lines to add (not made here: another agent owns these files)

`buildroot/Config.in`, after the bananad line:
```
source "$BR2_EXTERNAL_BANANA_PATH/package/banana-thermald/Config.in"
```
`buildroot/configs/banana_thor_defconfig`, next to `BR2_PACKAGE_BANANAD=y`:
```
BR2_PACKAGE_BANANA_THERMALD=y
```
Until the package is in the image, nothing changes: rcS checks `-x /usr/sbin/banana-thermald`, and every script
keeps its own path when the socket is missing.

## Kernel follow-ups (not done)

- **EXTRA-1.** The 13 board zones poll every 200 ms in the kernel for passive trips with no cooling maps.
  `polling-delay = <0>` in a BananaOS DTS patch would stop that, because tsens is interrupt-driven. The daemon reads
  `temp` on its own, so it needs neither the polling nor the trips.
- **`CONFIG_THERMAL_NETLINK`** is off (`linux-rocknix.config:3796`). With it on, trip crossings could wake the daemon
  instead of the 1-5 s looks. The board's trips (50..80 every 5 °C on `cpuss*`, 70/75/80 on `cpu7-top` and
  `gpuss-*`) are too coarse to replace the looks, so this is a later refinement.

## The ROCKNIX image (RX)

What applies today, unchanged: nothing. RX ships no daemon, so every hook falls back:
- `handheld`'s ROCKNIX branch (`fancontrol` with `cooling.profile`, `ledcontrol` battery,
  `analog_sticks_ledcontrol`) never calls `td`;
- `leds-effect breathe` runs the shell loop, now gated on a socket that isn't there;
- `banana-perf` writes clusters itself.

The existing `rocknix/tests/handheld.sh` and `perf.sh` pass.

To use it on RX:
1. Build it in `rocknix/packages/ui/banana-frontend` (one `$CC` line; no dependencies) and install it at
   `/usr/sbin/banana-thermald`.
2. Add a systemd unit `banana-thermald.service` (`Type=forking`, `ExecStart=/usr/sbin/banana-thermald -d`,
   `Conflicts=fancontrol.service`, `OOMScoreAdjust=-900`). **ROCKNIX's `fancontrol` must not run beside it**: both
   would write `pwm1`. Write the hw.conf keys into `hw-thor.conf`, since `start_banana.sh` does not source hw-env and
   the daemon reads hw.conf itself.
3. In `handheld`, try `td` before the `rocknix` branch for `fan` and `leds`. Keep ROCKNIX's `cooling.profile` and
   `led.color` settings written, so ROCKNIX's own menus agree. ROCKNIX's `ledcontrol` battery service must then stay
   off.
4. Sleep: ROCKNIX doesn't run `sleep.d`. Its `quirks/platforms/SM8550/sleep.d/pre/001-led` and `post/001-led` would
   get a `banana-thermald ctl sleep|resume` line. On SM8550, ROCKNIX's sleep is "fake suspend", so the daemon's guard
   is what keeps the fan honest there.
5. Profiles: `runemu.sh` sets governors from `/run/banana/perf`. Either keep `banana-perf` doing it (as today) or
   let the daemon apply the profile and have run-rocknix pass `performance`/`schedutil` without touching cpufreq.
   Don't do both.

Until then, RX gets only PERF-13's breathing improvement if the shell loop itself is changed. That is not done here,
because the daemon replaces it on BR.
