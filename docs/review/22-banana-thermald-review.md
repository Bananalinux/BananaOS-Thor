# 22: banana-thermald review (AREA TH)

Scope: `system/banana-thermald/{banana-thermald.c,Makefile,tests/run.sh}`, `buildroot/package/banana-thermald/*`, and
the integration in `usr/libexec/banana/handheld`, `etc/banana/sleep.d/30-handheld`, `usr/bin/banana-perf`,
`etc/init.d/rcS` (the `banana-thermald -d` line) and `etc/banana/hw/thor.conf` (the `HW_FAN_*`, `HW_STICK_LEDS`,
`HW_LED_ORDER` and `HW_GPU_DEVFREQ` keys). I checked the design notes (15-banana-thermald.md) against the code rather
than assuming they were right. Background I read: 08/verify-08 (PERF-05, PERF-12, PERF-13, EXTRA-1), 05 SYS-07,
`buildroot/board/thor/dts/qcs8550-ayn-common.dtsi` (the pwm-fan node, `cooling-levels`, thermal zones with passive
trips and no cooling maps), `linux-thor.fragment` (pwm-fan, HTR3212 and leds-group-multicolor are built in) and
`linux-rocknix.config` (devfreq performance and powersave governors are present).

This brief allowed fixes for clear, contained bugs. The fixes I made are marked **FIXED** below and listed under
"Changes made". Anything larger or open to debate is left as a finding with a proposed fix.

Builds, in a scratch directory: `gcc -O2` with the Makefile's warnings, `-fsanitize=address,undefined`, and
`aarch64-linux-gnu-gcc -O2`. All three are clean, with no warnings.

Tests run after the changes:
- `tests/run.sh` passes with both host builds. It has 9 new checks, and all 9 fail on the original code (checked).
- Also passing: `system/tests/tune-test.sh` (37/37), `system/tests/post-build-test.sh`, `rocknix/tests/handheld.sh`
  and `rocknix/tests/perf.sh`.
- There is no `system/tests` handheld suite. The handheld tests are `rocknix/tests/handheld.sh` and the script
  section of `tests/run.sh`.

Overall the daemon is careful. It has a fail-safe speed and never configures 0. It handles zones that disappear or
appear late, sanitises millidegrees, rate-limits steps down with hysteresis, writes a safe speed on SIGTERM and sets
`oom_score_adj` to -900. Most real problems are on the edges: a client that can hang, a daemon that dies with
nothing to restart it, and inputs that could leave the fan off while the SoC is hot.

---

### TH-01: `banana-thermald ctl` hangs forever against a daemon that is alive but stuck (handheld, the sleep hook and suspend hang with it) — FIXED
- Severity: high
- Location: system/banana-thermald/banana-thermald.c:877-895 (`ctl()`), listen backlog at :1001
- Problem: the client's `connect()` on a blocking AF_UNIX stream socket waits with no limit when the listener's
  backlog is full (backlog 8). The daemon is single-threaded and serves clients one at a time. If it is stuck, for
  example in an uninterruptible sysfs write to an I2C LED chip or a PMIC, or if it is stopped, the 3-second poll only
  bounds the first nine callers. Every later `ctl` blocks in `connect()` for good. This includes `handheld` (`td()`),
  `30-handheld pre` (run in the foreground by bananad before `/sys/power/state`, bananad.c:916) and `banana-perf`. So
  the handheld would never suspend, and every game start (banana-perf) would hang.
- Evidence: the daemon was SIGSTOPped and 14 `ctl status` were run in parallel under `timeout 20`. 9 returned `3`
  after 3.02 s and **5 were killed by the timeout after 20 s**. With the fix, all 14 return `3` within 2.0-3.0 s.
- Fix (made): set `SO_SNDTIMEO` and `SO_RCVTIMEO` of 2 s on the client socket before `connect()`. AF_UNIX
  `connect()` honours the send timeout and fails with EAGAIN, so the result is the existing "no answer" exit 3.
- Verify: `tests/run.sh`, "a daemon alive but stuck, its backlog full" (SIGSTOP, 12 parallel ctl, all must answer 3).
- Needs hardware: no.

### TH-02: a daemon that dies (SIGKILL, OOM, crash) leaves the fan where it was, and nothing restarts it — FIXED
- Severity: high (when cool, the fan is often at 0, and the next game then heats with the fan off)
- Location: banana-thermald.c:940-955 (new `on_fatal`), rcS:141; there is no respawn anywhere
- Problem:
  - SIGTERM is handled: the fan goes to the safe 153. A crash was not handled. SIGSEGV, SIGBUS or SIGABRT (glibc's
    abort on heap corruption) killed the process with the PWM at its last value, often 0 at menu idle.
  - SIGKILL cannot be caught. That covers the OOM killer (-900 makes it unlikely, not impossible), `killall -9` and
    a bad update.
  - In all of these cases nothing restarts the daemon. The scripts fall back to their shell loop only when they are
    *called*: the stale socket gives ECONNREFUSED, then exit 3. Until the user changes a setting or the handheld
    sleeps, the fan stays at whatever value it had. This is SYS-07 again.
- Evidence: original build, `kill -SEGV` with the fan at 0 left `pwm1` at 0 (new test). There is no
  `banana-thermald` in `/etc/inittab`, and rcS starts it once with `-d`.
- Fix:
  - Made: handlers for SIGSEGV, SIGBUS, SIGILL, SIGFPE and SIGABRT write the safe PWM with `open`/`write`/`close`
    (async-signal-safe), then re-raise with the default action.
  - Still to do (larger, so not made): supervision. The cleanest form keeps the socket alive across restarts. With
    `-d`, the forked process becomes a tiny supervisor that keeps the bound listening fd and forks the worker. On a
    worker death that is not a clean exit, it (a) writes `HW_FAN_SAFE_PWM` to the fan, (b) logs, (c) waits 1 s and
    forks a new worker that inherits the same `ls`. Clients never see ECONNREFUSED, so no shell loop starts beside
    it. The new worker already re-reads `settings.conf`'s `fan` (fan_setup). For the lights, have the supervisor run
    `/usr/libexec/banana/handheld boot` after a restart, or have the worker keep its LED mode in `/run/banana/thermald.state`.
    A cheaper alternative: `::respawn:/usr/sbin/banana-thermald` in inittab, with rcS's `-d` start removed and
    `handheld boot` waiting for the socket. That needs care with the ordering against rcS's background block.
- **FIXED (follow-up):** `-d` is now a supervisor (oom_score_adj -1000, no allocation in its loop) plus a worker (-900).
  The supervisor holds the lock and the bound socket; when the worker dies for any reason it writes the safe PWM, then
  forks a new worker after a backoff (250 ms doubling to 30 s), which puts its state back from `/run/banana/thermald.state`.
  Clients queue in the backlog meanwhile (never exit 3). Design in 15-banana-thermald.md, "Supervision".
- Verify: `tests/run.sh`, "crashed (SIGSEGV)" and the TH-02 block (SIGKILL, SEGV and SIGTERM of the worker, clients
  during the restart, state put back, SIGTERM and SIGKILL of the supervisor, OOM scores). On the Thor: `kill -9 <pid=
  from ctl status>`, then
  within about 2 s `pwm1` must be ≥153 and `banana-thermald ctl status` must answer again.
- Needs hardware: no (the supervision change can be tested on the host the same way).

### TH-03: a custom curve whose speed falls as it gets hotter was accepted ("40:255 80:0" stops the fan at 85 °C) — FIXED
- Severity: medium (the `fan_curve` setting isn't offered in Settings yet, but `settings.conf` and `HW_FAN_CURVE_*`
  are read as they are)
- Location: banana-thermald.c:245-258 (`parse_curve`)
- Problem: only the temperatures had to rise. A curve whose PWM drops at higher temperatures passed the check and
  turned the fan off when hot. Only `HW_FAN_CRIT_C` (95 °C) would bring it back.
- Evidence: original build, `fan_curve = 40:255,80:0`, zone at 85 °C → `pwm1 = 0`.
- Fix (made): `if (n && (a <= t[n - 1] || b < v[n - 1])) return -1;`. An unreadable curve already falls back to
  moderate's.
- Verify: `tests/run.sh`, "custom curve falling with the heat" (now 204, moderate's at 85).
- Needs hardware: no.

### TH-04: a failed `scaling_max_freq`/`scaling_min_freq` write was reported as "ok" (a cluster left capped at the last profile) — FIXED
- Severity: medium
- Location: banana-thermald.c:690-708 (`cluster()`), 765-775 (`perf_apply`)
- Problem: `cluster()` writes the floor down, then the ceiling, then the floor, then the governor. It returned only
  the governor write's result. If the ceiling write failed (EBUSY or EINVAL from a kernel QoS clamp, or an
  offline-policy quirk), the cluster kept the previous profile's cap, for example powersave's 71%, and `ctl perf`
  still said `ok`. So `banana-perf` did not retry. Also, a partial failure returned before `fast_until` was set, so
  the fan's 1 s looks for a starting game were lost.
- Evidence: original build, `policy7/scaling_max_freq` made unwritable, `ctl perf balanced` → exit 0.
- Fix (made): OR all four writes into the result. Move the `fast_until`/`fan.next` lines above the error returns.
- Verify: `tests/run.sh`, "perf with policy7's scaling_max_freq unwritable" (exit 1).
- Needs hardware: no.

### TH-05: banana-perf falls back on *any* daemon error and then applies a different profile table — FIXED
- Severity: medium
- Location: system/rootfs/usr/bin/banana-perf:22
- Problem: `ctl perf "$1" ... && exit 0` falls through to banana-perf's own writes on exit 1 (the daemon answered and
  refused, or a cluster write failed, see TH-04), and not only on exit 3 (no daemon). banana-perf's table differs from
  the daemon's on purpose. Its `performance` pins policy0, while the daemon keeps it on schedutil with a 55% floor
  (PERF-05). So one failed write on one cluster silently changes the profile of all three. `handheld` falls back only
  on exit 3. The two disagree.
- Fix: `if [ -S "$sock" ]; then "$THERMALD" ctl perf "$1" >/dev/null 2>&1; rc=$?; [ $rc -ne 3 ] && exit $rc; fi`.
  Debatable: a fallback that re-writes after a partial failure is also a retry. The point is that the two tables
  must not mix. If the retry is wanted, give banana-perf the daemon's `performance` row for policy0, or retry with
  `ctl perf` once instead.
- **FIXED:** where the binary is installed (and `HW_THERMALD` isn't `no`) banana-perf uses only the daemon's table: `ctl perf`,
  or, with no daemon (exit 3), `banana-thermald perf <name>`, which applies the same table (hw.conf's `HW_PERF_<NAME>`
  included) in one shot. Exit 1 or 4 is reported and the clocks are left alone. The shell table (boards without the
  daemon) now has the daemon's `performance` row for policy0 too.
- Verify: make one cluster's `scaling_max_freq` unwritable in the `tests/run.sh` fixture and run `banana-perf performance`.
  policy0 must stay on schedutil, and the exit code must be 1.
- Needs hardware: no.

### TH-06: a daemon that is alive but slow or stuck gets handheld's shell loops started beside it (two fan writers) — FIXED
- Severity: medium
- Location: handheld:32 (`td`), 30-handheld:9, banana-thermald.c:877-912
- Problem: "no answer within 3 s" (exit 3) is treated the same as "no daemon". If the daemon is merely blocked, for
  example in a slow I2C transfer to the HTR3212 or a stuck sysfs write, then `handheld fan` starts `fan_loop` and
  `handheld leds-effect` starts its breathing loop. When the daemon recovers, both processes write `pwm1`. The daemon
  never rewrites a value it thinks is current (`fan_write` skips `v == pwm_now`), so the shell loop can hold the fan
  at its mean-based value (PERF-12) indefinitely. The daemon only kills the loops at its *start*
  (`stop_shell_loops`).
- Fix (pick one):
  - (a) In `td()`, start a loop only if the socket is gone or refuses: have `ctl` return 4 for "connected but no
    answer", and treat 4 as handled (log it).
  - (b) Have the daemon run `stop_shell_loops()` on every look while it is not asleep (cheap: three `read_long` calls
    on missing files), and reset `fan.pwm_now = -1` when it finds one.
  - (b) is self-healing and contained.
- **FIXED (both, and more):** `ctl` exits 4 ("busy") when something holds the socket but doesn't answer; `handheld`'s
  `td()` decides by "installed and on", treats 0/1/4 as the daemon's, starts the daemon on 3, and uses its loops only if
  that fails and no lock is held. Each loop refuses to start while the lock is held (`banana-thermald running`, plus the
  lock file's pids, checked with shell builtins on every turn). The daemon stops stray loops on every fan look and
  every command, and rewrites the PWM. The sleep hook falls back only on 3.
- Verify: SIGSTOP the daemon, run `handheld fan quiet`, SIGCONT. Within one look, `run/fan.pid` must be gone and the
  daemon must have written `pwm1`.
- Needs hardware: no.

### TH-07: SIGTERM/SIGHUP arriving just before `poll()` wait out its timeout (forever on a board with no fan) — FIXED
- Severity: low
- Location: banana-thermald.c:1025-1066 (main loop)
- Problem: this is the classic check-then-poll race. The `!stop_sig` check passes, the signal arrives, then `poll()`
  blocks for up to 5 s (30 s while asleep), or with no timeout when there is no fan and no LED timer. Busybox's
  shutdown sends SIGTERM and then SIGKILL after a short delay, so the safe-speed write could be lost.
- Fix (made): block SIGTERM, SIGINT and SIGHUP, and wait in `ppoll()` with the old mask.
- Verify: `tests/run.sh` ("stopped: the fan left at ..."). By inspection, signals are now delivered only inside
  `ppoll`.
- Needs hardware: no.

### TH-08: in battery mode the uevent socket stayed open while "asleep" (a wake-up on every kernel uevent while dark) — FIXED
- Severity: low
- Location: banana-thermald.c:617 (`leds_apply`)
- Problem: `do_sleep()` says "no battery events", but `leds_apply()` closed the netlink socket only when the mode
  wasn't battery. In bananad's "dark while charging" state (awake for hours, with frequent power_supply uevents) the
  daemon woke on every kernel uevent for nothing.
- Evidence: original build, `leds battery 64; sleep` → `status battery_events=1`.
- Fix (made): `if (led.mode != L_BATTERY || asleep) uevent_close();`. Resume reopens it.
- Verify: `tests/run.sh` ("asleep in battery mode", "resumed in battery mode").
- Needs hardware: no.

### TH-09: a fan that appears after the daemon starts is never driven (and handheld doesn't fall back either) — FIXED (partly)
- Severity: low (pwm-fan and its PMIC PWM are built in on the Thor, so only a late deferred probe would hit this)
- Location: banana-thermald.c:811 (`command` "fan"), `fan_setup`
- Problem: the fan is looked for only once. With `fan.present = 0`, `fan <profile>` answers `err no fan` (exit 1).
  `handheld`'s `td` treats exit 1 as handled, so no shell loop starts either, and the fan stays at the driver's probe
  value. That is full speed, if I remember upstream pwm-fan's probe correctly.
- Fix (made): the `fan` command runs `fan_setup()` again when no fan is present. `handheld boot` (rcS) and every
  Settings change send `fan`.
- Still open (optional): one more look about 10 s after start.
- Verify: `tests/run.sh`, "a fan that appears after the daemon started".
- Needs hardware: no.

### TH-10: one zone that is always unreadable pins the fan at ≥153 for good, with no trace of which zone it is — diagnostics FIXED
- Severity: low (safe but loud; needs hardware to know whether any SM8550 `cpu*`/`gpuss*` zone returns errors)
- Location: banana-thermald.c:350-360, 412-417
- Problem: `errors && v < safe_pwm` makes 153 the floor whenever any matched zone fails to read. That is right as a
  fail-safe. But a disabled tsens channel that always fails would keep the fan at 60% at menu idle, and neither the
  log nor `status` named the zone.
- Fix (made): `status` now has `fan_zone_errors=<n>`, and a single log line names the last zone that failed.
- Still open: if one appears on the Thor, exclude it in `HW_FAN_ZONES` (it takes a list of fnmatch patterns), rather
  than weakening the floor.
- Verify: Thor checklist step 1 (15-banana-thermald.md) plus `fan_zone_errors=0`. Host: `tests/run.sh`
  ("fan_zone_errors").
- Needs hardware: yes (to see whether it happens).

### TH-11: the next look ignored `HW_FAN_CRIT_C` (a custom curve topping out under 255 waited up to `HW_FAN_POLL_MAX_MS`) — FIXED
- Severity: low
- Location: banana-thermald.c:431-437
- Problem: at the curve's top step, `margin` was 1000 °C, so the wait was `poll_max` (5 s) even at 94 °C. The
  built-in curves top at 255, so this mattered only for custom curves.
- Fix (made): the margin is also bounded by `crit_c*1000 - t`.
- Verify: by inspection, and `tests/run.sh` still passes.
- Needs hardware: no.

### TH-12: `HW_SLEEP_GUARD_MS=0` or `HW_LED_BATTERY_POLL_MS=0` made a busy loop — FIXED
- Severity: low
- Location: banana-thermald.c:463-464, 523-524
- Fix (made): the guard is clamped to ≥ `HW_FAN_POLL_MIN_MS`, and the battery poll to ≥ 100 ms.
- Needs hardware: no.

### TH-13: the "already running" check can be beaten (two daemons, one without a socket) — FIXED
- Severity: low
- Location: banana-thermald.c:996-1001
- Problem: two simultaneous starts can both see ECONNREFUSED, then both `unlink` and `bind`. The second takes the
  path, and the first keeps driving the fan with no socket. Separately, against a live daemon with a full backlog
  (see TH-01), the non-blocking `connect()` returns EAGAIN, not 0, so the new instance unlinks the live socket and
  takes over beside it. rcS starts it once, so this needs a manual start.
- Fix: take `flock(LOCK_EX|LOCK_NB)` on `$RUN/thermald.lock` (kept open, CLOEXEC) before touching the socket. If the
  lock is held, report "already running" and exit 1. Treat `EAGAIN` from the probe `connect()` as running too.
- **FIXED:** an open-file-description lock (`F_OFD_SETLK`, so it is inherited by the worker and can be tested without
  taking it) on `$RUN/thermald.lock`, before the socket. EAGAIN from the probe `connect()` also counts as running.
- Verify: start two in parallel on the test tree. Exactly one must survive.
- Needs hardware: no.

### TH-14: the daemon starts late in rcS; the fan is at the driver's probe value until then — FIXED
- Severity: low (fails loud, not hot)
- Location: system/rootfs/etc/init.d/rcS:141
- Problem: `banana-thermald -d` runs inside the background block, after `hwclock -s`, `tune zram`, `tune protect`
  and `modprobe -a ...`. Until then nothing drives the fan. The pwm-fan probe leaves it at full speed (as I recall
  upstream), so this costs noise for a few seconds of boot. `tune protect` also runs before the daemon exists, which
  doesn't matter because the daemon sets -900 itself.
- Fix: move the `[ "$HW_HANDHELD" = yes ] && [ -x /usr/sbin/banana-thermald ] && /usr/sbin/banana-thermald -d` line
  to the top of the `( ... ) &` block, or before it. It returns as soon as the socket is bound, which takes
  milliseconds. Leave `handheld boot &` where it is.
- **FIXED:** rcS starts it right after syslogd (after /sys, /run), before udev, the card and the background block. `-d`
  returns once the first worker is up, or after `HW_THERMALD_READY_MS` (1 s, capped at 5 s) whatever happens. `leds`
  now rescans for LEDs that probe late, as `fan` already did.
- Verify: on the Thor, `logread | grep -m1 thermald` relative to boot. The fan should settle earlier.
- Needs hardware: yes (for the timing).

### TH-15: the sleep guard leaves the fan off for up to 30 s at up to 70 °C in states that aren't real sleep — FIXED
- Severity: low
- Location: banana-thermald.c:395-401, defaults `HW_FAN_SLEEP_GUARD_C=70`, `HW_SLEEP_GUARD_MS=30000`
- Problem: bananad runs the `pre` hooks for its "dark while charging" state (bananad.c:940-966), where the SoC stays
  awake for hours with the game SIGSTOPped. A failed suspend falls back the same way. The guard is the only fan
  control there. Under quiet's curve the fan would already be at 102 at 70 °C, and a check every 30 s lets an
  unpaused load (a game that ignored SIGSTOP, a shader compile, Wine) overshoot.
- Fix: guard at 60 °C every 10 s (`HW_FAN_SLEEP_GUARD_C=60`, `HW_SLEEP_GUARD_MS=10000`), or simply keep the curve
  running while asleep with `fan_asleep` holding only a cap. In a real suspend the process is frozen either way, so
  this costs nothing.
- **FIXED:** the defaults are now 60 °C every 10 s (`status` shows `fan_guard_c`, `fan_guard_ms`).
- Verify: on the Thor, take the dark-while-charging path (sleep on a charger) and watch `banana-thermald ctl status`.
- Needs hardware: yes.

### TH-16: the PWM fallback picks "the lowest-numbered" hwmon by string order, and any hwmon with a `pwm1` — FIXED
- Severity: low (the Thor's pwm-fan is found by name, `pwmfan`)
- Location: banana-thermald.c:291-309 (`fan_find`)
- Problem: `strcmp` sorts `hwmon10` before `hwmon2`. On a board without a `pwmfan`, any hwmon exposing `pwm1` (a
  PMIC or a charger) would get 0/255 written to it.
- Fix: compare `atoi(d_name + 5)`. Better, use the fallback only when `HW_FAN_HWMON` is not set at all, and make the
  next board set `HW_FAN_PWM` or `HW_FAN_HWMON` explicitly.
- **FIXED:** no "any pwm1" fallback. `HW_FAN_PWM` (must match exactly one file), else the hwmon named `HW_FAN_HWMON`,
  else the device tree's fan (name `pwmfan` or `device/of_node/compatible` listing `pwm-fan`); ties by number.
- Needs hardware: no.

### TH-17: the tests ran whatever binary was lying in the source directory — FIXED
- Severity: low
- Location: system/banana-thermald/tests/run.sh:9-12
- Problem: `[ -x "$B" ] || make` skipped the rebuild whenever an old binary existed. There was one: a gitignored,
  stale `system/banana-thermald/banana-thermald`. So `sh tests/run.sh` could pass against old code. It also could not
  run an ASan build without overwriting the in-tree binary.
- Fix (made): when `BANANA_THERMALD_BIN` is set, the tests use that binary. Otherwise they always `make` the in-tree
  binary, which rebuilds when the source is newer.
- Verify: `BANANA_THERMALD_BIN=/path/to/asan-build sh system/banana-thermald/tests/run.sh`.
- Needs hardware: no.

Minor, fixed along the way: `fan_write` logged "can't write" on every look (every 1-5 s) while the PWM write was
failing. It now logs once per failure streak, with `strerror`.

---

## Checked and fine
- Startup before the first read: `fan_setup` sets `next = now`, so the first look happens on the first loop
  iteration.
- A zone that disappears is an error; all zones gone gives the fail-safe and a rescan on every look.
- Millidegrees are parsed with `strtol` and range-checked to -40..150 °C. Zones sum to a `long`.
- Hysteresis: a step down needs `t <= ct[level] - hyst`, at one step per `HW_FAN_DOWN_MS`. A step up resets the
  rate-limit clock.
- Profile writes: the floor is lowered first, so a lower ceiling is never under the floor, and min > max is clamped.
  Specific `policyN=` tokens beat `*=` in either order, and `policy1` vs `policy10` is matched exactly.
- The GPU devfreq governor names exist in the kernel config.
- Control socket: 0700 root (umask 077 at bind). banana-ui, bananad and rcS all run as root. 255-byte input with NUL
  termination, 500 ms per client, a reply of at most 8 KB to a blocking client fd. A client that never sends holds
  the daemon at most 500 ms.
- The netlink uevent parse is bounded. Kernel-only multicast group 1.
- No fd leaks on any path I traced: dirs, globs, strdup'd policy names, the uevent socket across HUP and mode
  changes, `close(open(...))`.
- Idle wake-ups: the settled fan wakes at most every 5 s, steady lights add none, and a board with no fan has no
  timer. CLOCK_MONOTONIC throughout, and `long` is 64-bit on both boards.
- The `-d` handshake can't hang boot: the parent returns right after `bind`/`listen`, or with an error.
- With no daemon (socket missing or refusing), the scripts' fallbacks work: `rocknix/tests/handheld.sh` and the script
  section of `tests/run.sh`.
- The DTS has `cooling-levels` on pwm-fan but no `cooling-maps`, so the kernel never writes the PWM behind the
  daemon's back. `pwm1_enable=1` on pwm-fan means "PWM on, regulator kept on at 0". That is harmless, though it isn't
  "manual" as the code comment says.

## Changes made (not committed by me; a background "snapshot" process in this checkout commits the tree every minute)
- `system/banana-thermald/banana-thermald.c`:
  - ctl connect/receive timeouts (TH-01)
  - a fatal-signal handler that writes the safe PWM (TH-02)
  - curve speeds must not fall (TH-03)
  - `cluster()` reports every failed write, and `fast_until` is set before the error returns (TH-04)
  - `ppoll` with the signals blocked (TH-07)
  - the uevent socket is closed while asleep (TH-08)
  - `fan` looks for a late fan (TH-09)
  - `fan_zone_errors` in `status`, plus a log line (TH-10)
  - the crit margin in the next-look time (TH-11)
  - guard and battery-poll clamps (TH-12)
  - `fan_write` logs once per failure streak
  - `#include <sys/time.h>`
- `system/banana-thermald/tests/run.sh`:
  - `BANANA_THERMALD_BIN` override, and always `make` otherwise (TH-17)
  - a new section, "docs/review/22", with 9 checks: falling curve, `fan_zone_errors`, uevent asleep and resumed,
    unwritable `scaling_max_freq`, SIGSEGV gives 153, late fan, and stuck daemon with 12 parallel ctl. All 9 fail
    on the original code.
- Not changed: Makefile, the buildroot package, handheld, 30-handheld, banana-perf, rcS and thor.conf. Their issues
  are findings TH-05, TH-06, TH-13 and TH-14.

## Follow-up: the open findings fixed (TH-02, -05, -06, -13, -14, -15, -16)
- Code: `banana-thermald.c` (supervisor, lock, `ctl` exit 4, `running`, `perf <name>` with no daemon, state file, fan
  lookup, guard defaults, stray-loop stop on every look), `handheld`, `30-handheld`, `banana-perf`, rcS (the start moved
  after syslogd), `rocknix/tests/perf.sh` (policy0 in `performance` now as the daemon's table).
- Tests: `tests/run.sh` has a new block, one or more checks per finding; it passes with `gcc -O2` and with
  `-fsanitize=address,undefined` (no reports, the `-d` daemons' logs included). The OOM-score check is skipped where
  the container can't lower `oom_score_adj` (this one can't). Also passing: `system/tests/{tune,post-build,usb-debug,
  sysstat,launchers}-test.sh`, `system/bananad/tests/sleep-test.sh`, `rocknix/tests/{handheld,perf,thor}.sh`. The aarch64
  cross-build (`-mcpu=cortex-a710+nosve+nosve2`) and `-fanalyzer` are clean.
- New hw.conf keys: `HW_THERMALD=no` (off switch), `HW_THERMALD_READY_MS` (default 1000, at most 5000).
- Left as is: `handheld`'s own fan loop still takes the first `hwmon*/pwm1`. It runs only where the daemon isn't
  installed (no board with a fan today).

## Summary

| ID | Severity | Title |
|---|---|---|
| TH-01 | high | `ctl` hangs forever on a stuck daemon (handheld, sleep hook, suspend) — FIXED |
| TH-02 | high | a dead daemon leaves the fan as it was, with no restart — FIXED (supervisor) |
| TH-03 | medium | a custom curve that falls with heat was accepted — FIXED |
| TH-04 | medium | failed cpufreq min/max writes reported "ok" — FIXED |
| TH-05 | medium | banana-perf falls back on any daemon error, mixing two profile tables — FIXED |
| TH-06 | medium | a slow daemon gets shell loops started beside it (two fan writers) — FIXED |
| TH-07 | low | signal-before-poll race (late or no SIGTERM handling) — FIXED |
| TH-08 | low | uevent socket open while asleep in battery mode — FIXED |
| TH-09 | low | a late fan is never driven — FIXED (partly) |
| TH-10 | low | an always-failing zone pins 153 with no trace — diagnostics FIXED |
| TH-11 | low | next look ignored the crit temperature — FIXED |
| TH-12 | low | 0 ms guard/poll settings busy-loop — FIXED |
| TH-13 | low | "already running" check can be beaten (two daemons) — FIXED |
| TH-14 | low | daemon starts late in rcS — FIXED |
| TH-15 | low | the sleep guard is coarse for dark-while-charging — FIXED |
| TH-16 | low | the PWM fallback's string order and "any pwm1" — FIXED |
| TH-17 | low | the tests used a stale in-tree binary — FIXED |

## Not checked
- Anything on a real Thor:
  - zone names and count (26 expected)
  - whether any zone returns read errors (TH-10)
  - pwm-fan's probe-time duty cycle (TH-09, TH-14)
  - HTR3212 I2C latency under breathing
  - qcom_battmgr uevent frequency
  - real suspend and resume with the guard
- EXTRA-1 (DTS `polling-delay`) and `CONFIG_THERMAL_NETLINK`: kernel side, out of this daemon's code.
- The ROCKNIX-image integration (15-banana-thermald.md "The ROCKNIX image"): not wired today, nothing to review.
- The buildroot package builds only by inspection (same shape as bananad's; `-B` forces a rebuild). I did no
  Buildroot build. The aarch64 cross-compile of the source is clean.
- `ui/` ClockBoost (PERF-04) writing policy0 behind the daemon's profile.
