# Review 08: BananaOS on the AYN Thor, performance and battery (AREA: PERF)

Scope: a review across the whole Thor image (SM8550, a 1080x1920 top panel shown as 1920x1080 and a 1080x1240 bottom
panel). It covers the boot to the menu (`rcS`, `hw-env`, `tune`, `sound-server`, `data-layout`), the menu's own loop,
the hand-over of the panels to a game and back (`ui/src/main.cpp`, `kms.cpp`, `panelfit.cpp`, `sound.cpp`, `soft.cpp`),
`banana-perf`, `handheld` (the fan and the LEDs), `bananad` (dim, sleep, lid, the charger) and `run-wayland`.
Docs read first: THOR-OS, THOR-PORT, THOR-TUNING, THOR-EMULATORS, PERFORMANCE-0.5.0 and the thor-bringup skill.

Nothing here was measured on a Thor. Every finding comes from reading the code. The expected wins are estimates and
say so. Each finding names the measurement that settles it on the handheld.

**A common way to measure power on the Thor.** It is used by several findings below. Check the supply's name first
with `ls /sys/class/power_supply` (ROCKNIX patch 0503 renames battmgr's supply to `battery`):

```sh
# mean battery power in mW over N seconds (on battery, not on the charger)
pw() { n=${1:-60}; s=0; i=0; while [ $i -lt $n ]; do
  c=$(cat /sys/class/power_supply/battery/current_now); v=$(cat /sys/class/power_supply/battery/voltage_now)
  s=$(( s + (c<0?-c:c) / 1000 * (v / 1000) / 1000 )); i=$((i+1)); sleep 1; done; echo "$((s / n)) mW"; }
# wake-ups of a process (all its threads) over 60 s
wk() { p=$(pidof "$1"); a=0; for t in /proc/$p/task/*/status; do a=$((a + $(sed -n 's/^voluntary_ctxt_switches:\t*//p' $t))); done
  sleep 60; b=0; for t in /proc/$p/task/*/status; do b=$((b + $(sed -n 's/^voluntary_ctxt_switches:\t*//p' $t))); done; echo "$1: $(( (b - a) / 60 ))/s"; }
```

---

### PERF-01: The Thor's screensaver redraws both panels in full at 30 fps for minutes, and holds the A510 cluster at its top clock throughout
- Severity: high
- Location: ui/src/main.cpp:2823-2839 (the saver's Thor default, 60 s); ui/src/main.cpp:4416-4424 (`boost.frame` on every
  frame that flips); ui/src/layout.cpp:2291 (`nextWake` at the theme's `fps`, 30 by default, layout.cpp:188);
  system/rootfs/usr/share/banana/themes/thor-oled.json:150-170 and :374 (60 animated logos)
- Problem: After 60 s without input the Thor's menu shows the theme's `saver.top` and `saver.bottom`. These draw 40 and
  20 alpha-blended, scaled bananas that move every frame over a full-screen black rect (`logorain`). Because
  `saverTime` is used, `LayoutMenu::nextWake` asks for a frame every 1000/30 ms. Every frame:
  - The soft backend redraws the dirty tiles of both 1440x1080 canvases. The logos are spread over the whole canvas,
    so that is nearly all of it.
  - `PanelFit::blit` turns and scales ~2.7 Mpixel onto the write-combined dumb buffers (1440x1080 on the top,
    1240x930 on the bottom). This runs on one thread, reading the canvas column-wise.
  - Two page flips follow.

  Each flipped frame also calls `boost.frame(t0)`, which writes `scaling_min_freq = scaling_max_freq` on policy0. On the
  Thor that is the three A510s at their top clock (see PERF-04) for the whole time the saver runs.

  It runs from 60 s of idle until bananad's auto-sleep at 10 min (`autosleep_minutes = 10`). That is 9 minutes of
  continuous rendering every time the handheld is put down in the menu. It runs **forever on the charger**, because
  bananad never auto-sleeps while charging (bananad.c:2262), and through the dim at 2 min. On the RG DS the saver
  default is 0 (off), so this cost is new to the Thor.
- Evidence:
  ```cpp
  // main.cpp:4421
  if (!flipped) quietUntil = t0 + 1000.0 / 60;
  else boost.frame(t0);	// moving: the clock stays up (frames that change nothing don't keep it)
  // layout.cpp:2291
  if (d->usedTime) { int t = std::max(0, (int)(d->lastFrame + 1000.0 / d->fps - monoMs())); ... }
  ```
  ```json
  "saver": { "top": [ { "use": "logorain", "with": { "n": 40, "seed": 0 } } ], "bottom": [ { "use": "logorain", "with": { "n": 20, "seed": 100 } } ] }
  ```
- Fix: make these three changes. Each one helps on its own.
  1. No clock boost for saver frames, in main.cpp at the present:
     ```cpp
     else if (!saver.on) boost.frame(t0);	// (the screensaver is no reason to hold the clocks up)
     ```
     Also release the boost when the saver comes on: in the block that sets `saver.on = true` (main.cpp ~4388), call
     `boost.release();`.
  2. A low frame rate for the saver. In `LayoutMenu` (layout.cpp), read an optional `"saverFps"` from the theme's
     `behavior`, next to `fps` (default 10), keep it in `d->saverFps`, and use it in `nextWake`:
     ```cpp
     if (d->usedTime) { double f = d->saver ? d->saverFps : d->fps; int t = std::max(0, (int)(d->lastFrame + 1000.0 / f - monoMs())); ... }
     ```
     Set `"saverFps": 8` in thor-oled.json's `behavior`. The motion stays smooth enough for burn-in protection.
  3. Turn the panels off once the saver has run long enough. This only needs to happen once bananad has dimmed
     (`/run/banana/dim` exists) and the saver has been on for `screensaver_off_seconds` (new setting, default 300 on
     the Thor). Then black both canvases, present once, stop scheduling frames (`nextWake` returns -1 while
     `saverBlank`), and write `4` to both `bl_power` files the way bananad's `backlights_power(0)` does. The first
     press undoes it, through the existing saver-off path. Black pixels on AMOLED draw almost nothing, and stopping
     the frames is the big win.
- Verify: on the Thor, idle in the menu for 90 s, then:
  - `top -b -n 3 -d 5 | grep banana-ui` (CPU %);
  - `cat /sys/devices/system/cpu/cpufreq/policy0/scaling_min_freq` (should be cpuinfo_min_freq after the fix, not max);
  - `BANANA_FRAME_STATS=1` frames per second in banana-ui.log;
  - `pw 120` with the saver on, before and after the fix.

  Expected: banana-ui drops from roughly 30-60% of a core to under 10% at 8 fps, and to ~0 when blanked. Expect a few
  hundred mW less at menu idle; measure it. Host: `ui/tests/run.sh` must still pass the saver tests (`saver on`).
- Needs hardware: yes (for the numbers; the change itself builds and tests on the host)

### PERF-02: On the charger the Thor never suspends, an RG DS charging-LED rule (lid shut or the power button: dark and awake for hours)
- Severity: high
- Location: system/bananad/bananad.c:930-975 (`suspend_now`, the `charger_online()` branch); bananad.c:2262 (no
  auto-sleep while charging)
- Problem: `suspend_now` keeps the handheld **awake and dark** whenever a charger is online, "so the charging light
  stays on (it is a PWM LED, and the PWM stops in suspend)". That is the RG DS's rk817 PWM LED. The Thor has no such
  LED: its device tree has only the two HTR3212 rings. The rings' battery colour is also switched off by the sleep
  hook (`handheld sleep` stops `leds-battery`) before this loop is reached, so on the Thor nothing shows charging
  anyway.

  The result: with the lid shut (or the power button pressed) on a charger, the SoC stays out of suspend for the whole
  charge, often all night. During that time:
  - the DPU keeps scanning out both panels (`backlights_power(0)` only writes `bl_power`, and the CRTCs stay active,
    the top one at 120 Hz; see PERF-07);
  - bananad loops every 500 ms (`power_pressed(500)`) and runs `leds_update()` every 10 s;
  - the menu keeps its 5 s and 1 min wakes (PERF-06).

  The sleep hooks' `pre` has already stopped the fan (`handheld sleep`), so the charging battery and the awake SoC
  heat up with the fan off. The menu also never auto-sleeps on the charger (line 2262), so with PERF-01 the screensaver
  runs for as long as the cable is in.
- Evidence:
  ```c
  /* charging: no suspend, which turns the charging light off (it is a PWM LED, and the PWM stops in suspend). */
  if (charger_online()) { ... if (!dark) { dark = 1; ...; backlights_power(0); inputs_grab(1); ... }
      ...
      if (power_pressed(500)) { ... }
      continue; }
  ```
  The Thor DTS has no `pwm-leds` and no LED with a charging function, only `multi-led[lr][1-4]` on the HTR3212.
- Fix: make the rule a hardware-profile property.
  - `system/rootfs/etc/banana/hw/thor.conf`: add
    `HW_CHARGE_AWAKE=no   # no charging LED that a suspend would put out: sleep on the charger as off it`
    (the RG DS profiles leave it unset, meaning yes).
  - `usr/libexec/banana/hw-env`: `[ -n "$HW_CHARGE_AWAKE" ] && export BANANA_CHARGE_AWAKE=${BANANA_CHARGE_AWAKE:-$HW_CHARGE_AWAKE}`.
  - bananad.c:
    ```c
    static int charge_awake(void) { static int v = -1; if (v < 0) { const char *e = getenv("BANANA_CHARGE_AWAKE"); v = !(e && !strcmp(e, "no")); } return v; }
    ...
    if (charge_awake() && charger_online()) {      /* line 937 */
    ...
    if (cfg.autosleep_min > 0 && !game && now - last_input >= cfg.autosleep_min * 60.0 && !(charge_awake() && charger_online()) &&   /* line 2262 */
    ```
  - Make sure the `handheld boot` that runs at wake (sleep.d/30-handheld post) brings the battery colour back. It
    already does.
  - Also add an `HW_CHARGE_AWAKE` line to `.claude/skills/banana-board-port` so the next board decides it explicitly.
- Verify: on the Thor, plug in the charger and close the lid. Expect `/data/banana/logs/sleep.log` to show a real
  sleep (not "while charging: dark and awake") and `cat /sys/power/suspend_stats/success` to go up. Next, charge from
  20% to 80% with the lid shut, once before and once after. Note the time taken and
  `cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1` at the end. Expected: a faster, cooler charge.
  Measure that charging continues in suspend (`capacity` rises overnight). Host: `system/bananad/tests` (add a case
  with `BANANA_CHARGE_AWAKE=no`).
- Needs hardware: yes

### PERF-03: The menu's sound keeps the PipeWire stream (and the AudioReach DSP and both amplifiers) running for 20 s after every click
- Severity: medium
- Location: ui/src/sound.cpp:139-146 (QUIET = 20 s), :233, :250-260 (10 ms silence writes)
- Problem: `Sound::run` keeps the ALSA device open and writes 10 ms blocks of silence until 20 s after the last sound.
  The reason is RG DS Plus-specific: the aw88166 amplifiers needed a running I2S clock to retry. On the Thor, ALSA's
  `default` is PipeWire (bananad's server mode). An open stream that keeps writing silence keeps the PipeWire graph
  RUNNING, and with it the AudioReach DSP graph, the WCD938x and both AW88166. WirePlumber's 5 s suspend-on-idle can
  never start. While someone browses the menu, the whole audio path is therefore always on. Banana Pocket measured the
  same DSP's running graph at roughly 8-13 mA of extra draw (sleep.d/20-sound's comment). The silence loop also wakes
  banana-ui's sound thread about 100 times a second.
- Evidence:
  ```cpp
  const auto QUIET = std::chrono::seconds(20);
  ...
  else if (!cur && !under && now - lastSound >= QUIET) { closeDev(); continue; }
  ```
- Fix: use a short quiet time when a sound server owns the device. PipeWire keeps the sink warm by itself for 5 s, so
  reopening it within that window is cheap:
  ```cpp
  const char* srv = getenv("BANANA_SOUND");
  const auto QUIET = srv && !strcmp(srv, "pipewire") ? std::chrono::milliseconds(1500) : std::chrono::milliseconds(20000);
  ```
  Leave the RG DS behaviour unchanged.
- Verify: on the Thor, scroll once in the menu, then run `pw-top`. The `banana-ui` (alsa-plugin) node should leave
  RUNNING about 1.5 s later, and the sink should be suspended ~5 s after that (`wpctl status`). Also run
  `wk banana-ui` over a minute of occasional scrolling, and `pw 60` in the menu with one scroll every 10 s, before and
  after. Listen for a clipped first click after 5+ s of silence. If there is one, raise WirePlumber's
  `session.suspend-timeout-seconds` for the sink rather than going back to 20 s.
- Needs hardware: yes

### PERF-04: The menu's clock boost raises policy0 only, which is the slowest cluster (the A510s) on the Thor
- Severity: medium
- Location: ui/src/main.cpp:2378-2404 (`ClockBoost`, `dir = ".../policy0"`)
- Problem: `ClockBoost` was written for the RG DS's single cluster. It raises `scaling_min_freq` of policy0 to its max
  on a press and while frames change. On the SM8550, policy0 is CPU0-2 (A510, ~2.0 GHz). The menu's render thread and
  its 3 `Pool` helpers are placed by EAS, and under a burst they move to policy3 (A715/A710). policy3 then ramps up
  through schedutil's normal path, which is the slow start this boost was written to avoid (the comment on it cites
  "first frames drawn at 408 MHz"). Meanwhile the A510s sit at their top clock for nothing. It also checks
  `scaling_governor` on policy0 only.
- Evidence:
  ```cpp
  struct ClockBoost { const char* dir = "/sys/devices/system/cpu/cpufreq/policy0"; ...
  ```
  banana-perf's own header: "the AYN Thor's A510 x3, A715/A710 x4 and X3, policy0, 3 and 7".
- Fix: boost every policy except a single-CPU prime cluster. The X3 isn't needed for a 2-D menu and costs the most
  energy. Replace the struct's single `dir` and `low` with vectors:
  ```cpp
  struct ClockBoost {
      struct P { std::string dir, low; }; std::vector<P> ps; bool on = false, scanned = false; double lastFrame = 0;
      void scan() { scanned = true; for (int c = 0; c < 16; c++) { std::string d = "/sys/devices/system/cpu/cpufreq/policy" + std::to_string(c);
          std::ifstream rc(d + "/related_cpus"); std::string l; if (!std::getline(rc, l)) continue;
          int n = 0; std::stringstream s(l); std::string x; while (s >> x) n++;
          if (n == 1 && c > 0) continue;   // (the prime core alone)
          ps.push_back({ d, "" }); } }
      ... frame(): for each p: if governor != schedutil return; p.low = read(min); write(min, read(max));
      ... release(): for each p: write(min, p.low);
  };
  ```
  On the RG DS this gives exactly policy0 as before.
- Verify: on the Thor, run with `BANANA_FRAME_STATS=1` and scroll a shelf quickly for 10 s. Compare the late frames
  ("gaps") in banana-ui.log before and after. During the scroll, run
  `ps -eLo tid,psr,comm | grep banana` (cores used) and `cat /sys/devices/system/cpu/cpufreq/policy3/scaling_cur_freq`.
  Expected: fewer late frames on the first 100-200 ms of a scroll. Host: `ui/tests/run.sh`.
- Needs hardware: yes

### PERF-05: "performance" pins all three clusters and the GPU at their top clocks for light systems (Game & Watch, Dreamcast, Saturn, N64, arcade...)
- Severity: medium
- Location: buildroot/board/thor/systems.conf (perf lines for `gameandwatch` :140, `n64`, `saturn`, `dreamcast`,
  `naomi`, `atomiswave`, `atarijaguar`, `cdi`, `ports`; `psx` = steady); system/rootfs/usr/bin/banana-perf:39-47
- Problem: On a multi-cluster SoC, `banana-perf performance` sets the `performance` governor on policy0, 3 **and 7**:
  - the X3 at ~3.2 GHz;
  - the four mid cores at ~2.8 GHz;
  - the GPU devfreq at `performance` (680 MHz).

  The emulator's busy threads then run every cycle at the top voltage instead of at the lowest clock that holds 60 fps.
  The energy per cycle at the top OPP of an X3 is several times that at its mid OPPs. The Thor's list carries this over
  from RG DS tuning, where a 4x A55 needed it, to systems that an SM8550 runs at a fraction of its capacity: MAME's
  Game & Watch, Flycast, YabaSanshiro, Mupen64Plus GLES, Virtual Jaguar, SAME_CDI and ports. `steady` (PSX) puts a 55%
  floor on every cluster, the X3 included (~1.75 GHz), for a PlayStation.

  Expected effect, an estimate to be measured: watts, not milliwatts, while these games run. Expect more heat and fan
  noise, and more LMh throttling in long sessions, which then hurts the systems that really need the clocks.
- Evidence:
  ```sh
  performance|superdrastic) cluster "$c" performance 100 ;;   # for every policy
  case $mode in ui) gpu powersave ;; performance) gpu performance ;; ...
  ```
  `awk` over the Thor's systems.conf: n64, gamecube, wii, nds(superdrastic), 3ds, gameandwatch, psx(steady), ps2, psp,
  psvita, saturn, dreamcast, atarijaguar, naomi, atomiswave, cdi, pc and ports use performance, superdrastic or steady.
- Fix:
  1. In buildroot/board/thor/systems.conf set `perf = balanced` for gameandwatch, saturn, dreamcast, naomi,
     atomiswave, atarijaguar, cdi and ports, and `perf = balanced` for psx. Keep the systems that really are heavy as
     they are (ps2, psvita, 3ds, gamecube, wii, pc), and also n64 and psp until measured. A game that needs more keeps
     the per-game Performance row.
  2. In banana-perf, make `steady` floor only the clusters that run the emulator's main thread, not the prime core:
     ```sh
     steady)  if [ "$(cat "$c/related_cpus" | wc -w)" = 1 ] && [ "${c##*policy}" != 0 ]; then cluster "$c" schedutil 100; else cluster "$c" schedutil 100 55; fi ;;
     ```
  3. Check that `systems.history` lists the old values (`performance` for these systems), so cards that carry a copy of
     the old list pick up the new defaults through systems-merge.
- Verify: on the Thor, play the same Dreamcast and Saturn scene for 5 minutes with each profile:
  - `pw 300` for the mean power;
  - `cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1` for the hottest zone at the end;
  - RetroArch's frame counter, or Flycast's own, for frames lost (expect 0 with both profiles).

  Also `cat /sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq` during play. Host:
  `system/tests/systems-merge-test.sh` (if present) and `system/tests/*perf*`.
- Needs hardware: yes

### PERF-06: The idle menu wakes every 5 s to read Bshare's files, and every timeout rebuilds the frame
- Severity: medium
- Location: ui/src/main.cpp:4476-4479 (the 5 s look); main.cpp:4497 (`if (n == 0 && !want) dirty = true;`);
  main.cpp:560-600 (`BshareNotice::check` reads 3 files)
- Problem: The main loop's poll timeout is capped at `bsNotice.lookedAt + 5000`. The menu therefore never sleeps
  longer than 5 s, even with Bshare off. Every poll timeout then sets `dirty = true`, so each 5 s wake also runs a
  full `ui->render()`: the layout's whole display list is evaluated and diffed for both screens. The soft backend
  usually composes nothing, but the layout evaluation is still the menu's biggest CPU cost per frame. With a dimmed
  menu on the charger (PERF-02), this goes on indefinitely: 12 wakes and 12 renders a minute, on top of the 1-minute
  clock redraw. The comment says "the menu idle isn't woken more", but `dirty = true` on every timeout contradicts it.
- Evidence:
  ```cpp
  { int left = (int)(bsNotice.lookedAt + 5000 - now) + 1; if (left > 0 && (timeout < 0 || left < timeout)) timeout = left; }
  ...
  int n = poll(fds, nf, timeout);
  if (n == 0 && !want) dirty = true;	// the engine's next step is due
  ```
- Fix:
  1. Only treat a timeout as "the engine is due" when the engine's own wake was the earliest. Record it where the
     timeout is first computed:
     ```cpp
     int engineWake = timeout;   // right after `timeout = want || drawn ? -1 : (... nextWake ...)`
     ...
     if (n == 0 && !want && engineWake >= 0 && engineWake <= timeout) dirty = true;
     ```
     The minute's clock already sets `dirty` through `lastMinute`, and notices set it in their own `check`.
  2. Replace the 5 s file look with an inotify watch (IN_CLOSE_WRITE | IN_MOVED_TO) on `/run/banana` for
     `bshare-request`, `bshare-receive` and `bshare-send`. Add its fd to the poll set and call `bsNotice.check` when it
     fires. If inotify can't be set up, keep the 5 s look as the fallback. Alternatively, only look while
     `Settings::bshareReceiving()` or a send is running.
- Verify: on the Thor (or the host with `make -C ui host` and the KMS-less test runner), idle the menu with the saver
  off (`screensaver_seconds = 0`) and `BANANA_FRAME_STATS=1`:
  - `wk banana-ui`: expect ~0.2/s (the 1 min clock, the 1 s workers) instead of >0.2/s plus renders;
  - `grep -c draw /data/banana/logs/banana-ui.log` over 5 min.

  Also check that a Bshare request from another handheld still shows its banner within 1 s.
- Needs hardware: no (the wake count can be checked on the host with strace -c -p)

### PERF-07: The top panel runs at 120 Hz in the menu and under sway; RetroArch switches it to 60 Hz and back on every game
- Severity: medium
- Location: ui/src/kms.cpp:216-221 (preferred mode, then USERDEF); buildroot/board/thor/linux-patches/2-linux-0057_Chipone-ICNA35XX-panel.patch:287-310 and :445-447
  (`icna3520_modes[0]` is 120 Hz and is marked PREFERRED); system/rootfs/usr/libexec/banana/run-wayland:71-98 (no `mode` line)
- Problem: The ICNA3520 driver lists 120 Hz first and marks it preferred. `Display::open` takes the preferred mode, so
  the top panel's DSI link (DSC), the DPU and the panel's DDIC run at 120 Hz the whole time the menu is up. The menu
  gains nothing from this: it presents only when both panels have flipped, and the bottom panel is 60 Hz, so menu
  frames are paced at 60 fps at most.

  sway also picks the preferred mode, so every Wayland emulator gets a 120 Hz output.

  RetroArch's KMS context picks the mode of the requested size whose refresh is closest to `video_refresh_rate`
  (60 Hz). Every RetroArch start therefore does a full modeset of the DSC panel 120→60 Hz, and the menu's
  `disp.open()` at game end does 60→120 Hz. Each of those is a panel mode switch (the driver's 120/60 Hz paths send
  DCS commands) and adds time and a possible blank to the launch and the return.

  Expected, an estimate: AMOLED phones show tens to ~100+ mW between 60 and 120 Hz at a static image. Removing the
  switch also saves time on every launch and return.
- Evidence:
  ```c
  if (i == 0) mode->type |= DRM_MODE_TYPE_PREFERRED;     /* icna3520_modes[0]: ... * 120 / 1000 */
  ```
  ```cpp
  for (int m = 0; m < c->count_modes; m++) if (c->modes[m].type & DRM_MODE_TYPE_PREFERRED) { mode = c->modes[m]; break; }
  ```
- Fix:
  1. kms.cpp, after picking the preferred mode and before the USERDEF override: among modes with the same
     hdisplay/vdisplay, take the one whose `vrefresh` is closest to 60 (or to `BANANA_REFRESH` if set):
     ```cpp
     int want = getenv("BANANA_REFRESH") ? atoi(getenv("BANANA_REFRESH")) : 60;
     for (int m = 0; m < c->count_modes; m++)
         if (c->modes[m].hdisplay == mode.hdisplay && c->modes[m].vdisplay == mode.vdisplay &&
             abs((int)c->modes[m].vrefresh - want) < abs((int)mode.vrefresh - want)) mode = c->modes[m];
     ```
     A `video=` mode on the command line still wins, because the USERDEF loop follows.
  2. run-wayland: write `output $TOP mode ${HW_WL_TOP_MODE:-1080x1920@60Hz}` into the configuration. Add
     `HW_WL_TOP_MODE` to thor.conf, so a program that wants 120 Hz can set it.
- Verify: on the Thor:
  - `cat /sys/kernel/debug/dri/0/state | grep -E 'crtc\[|mode:'` in the menu (expect 60 Hz for both after the fix);
  - `pw 120` at menu idle with the saver off, before and after (A/B without a rebuild: `video=DSI-2:1080x1920@60` on
    the kernel command line, which kms.cpp honours as USERDEF);
  - the "game start: the menu let go in" and "game end: the menu back in" lines in banana-ui.log for a RetroArch
    game, before and after.
- Needs hardware: yes

### PERF-08: banana-ui wakes on every stick movement and every touch during a game, though it needs only the Home key
- Severity: medium
- Location: ui/src/main.cpp:3401-3446 (`homeWait`: both panels leased); main.cpp:3557-3600 (`gamePanel`, 100 ms
  timeout); ui/src/input.cpp:187-198 (mask: keys, hat, left stick)
- Problem: While a game runs, the menu keeps every input device open and polls them:
  - In `homeWait` it only acts on the Home key (`tap.event`).
  - In `gamePanel` it acts on keys and on touches of the panel screen.

  The devices keep the menu's own mask: EV_KEY plus ABS_HAT0 and ABS_X/Y on pads, and everything on touchscreens.
  Every left-stick report from the RSInput pad and every touch report from both edt-ft5x06 screens (stylus play in
  DS/3DS games) wakes banana-ui. That can be hundreds of wakes a second. Each wake is a poll return, a read and the
  event parsing on whatever core it lands on, and it competes with the emulator. `gamePanel` also polls with a 100 ms
  timeout and calls `access("/run/banana/panel-tap")` every loop.
- Evidence:
  ```cpp
  if (poll(fds, nf, tap.down > 0 ? 50 : 1000) <= 0) continue;
  for (int i = 0; i < ni; i++) if (fds[i].revents & POLLIN) input.read(fds[i].fd, [&](const InputEvent& ev) { tap.event(ev); });
  ```
- Fix: add `Input::gameMask(bool homeOnly, int panelScreen)`. For each open evdev fd it calls EVIOCSMASK:
  - EV_ABS: nothing for pads; for touchscreens, nothing when `homeOnly`, else only the touchscreen of `panelScreen`.
  - EV_KEY: when `homeOnly`, only the `homeCodes`; otherwise all keys.

  Call `input.gameMask(true, -1)` at the start of `homeWait` and `input.gameMask(false, panelScreen)` at the start of
  `gamePanel`. Nothing needs restoring: the menu calls `openInput()` after the game ends, which reopens the devices
  with the menu's own mask. Also re-apply it after `openInput()` inside homeWait (the pad-rescan path). In `gamePanel`,
  raise the 100 ms timeout to 250 ms when `!compLink.waiting()`.
- Verify: on the Thor, start a both-panel game (for example a 3DS game under sway) and move the left stick
  continuously for 60 s while running `wk banana-ui` (expect a drop from hundreds/s to ~1/s). Also do it with
  RetroArch and its game panel (expect ~4/s). Check that Home still opens the menu, and that a touch on the game panel
  still works.
- Needs hardware: yes (the mask itself can be checked on the host with uinput in ui/tests if there is a harness)

### PERF-09: bananad wakes 5 times a second for as long as the menu is dimmed
- Severity: low
- Location: system/bananad/bananad.c:2183-2188 (`if ((recst.on || dimmed) && nquiet && wait > 0.2) wait = 0.2;`)
- Problem: The quiet touch and stick descriptors are not polled, because their motion would wake bananad 60-200 times
  a second. To still undim on a touch, the loop polls every 0.2 s while dimmed. On the charger the menu stays dimmed
  indefinitely, so that is 5 wakes a second forever, plus `game_held()`'s stat and up to 3 `pid_of` file reads each
  time.
- Fix: while dimmed (and not recording), add the quiet fds to the poll set instead of the 0.2 s cap. A touch or a
  stick push is exactly what should wake it, and in the dimmed menu nobody is moving the stick, so they don't fire:
  ```c
  int q_at = -1;
  if (dimmed && !recst.on) { q_at = n; for (int i = 0; i < nquiet; i++) pf[n++] = (struct pollfd){ quiet[i].fd, POLLIN, 0 }; }
  ...
  if ((recst.on) && nquiet && wait > 0.2) wait = 0.2;      /* the dimmed case no longer needs it */
  ```
  `pf` must grow to `MAXDEV * 2 + 3`. `quiet_scan()` already drains them after the poll.
- Verify: `wk bananad` while dimmed in the menu (expect ~5/s before, ~0 after); then touch the bottom screen while
  dimmed and check that it undims immediately. Host: `system/bananad/tests` (the touch-undim case with
  `BANANAD_TEST_TOUCH`).
- Needs hardware: no

### PERF-10: The sleep hook kills PipeWire: it adds up to 2 s to sleep entry, and a paused game's audio stream is cut
- Severity: medium (needs verification first)
- Location: system/rootfs/etc/banana/sleep.d/20-sound; system/rootfs/usr/libexec/banana/sound-server:43-49
- Problem: `sleep.d/20-sound pre` runs `sound-server down`, which pkills wireplumber and pipewire and waits up to 2 s
  for pipewire to exit. `hooks("pre", 0)` runs synchronously, so this adds to the time between the lid closing and the
  suspend (logged as "N ms to suspend"). At wake the server is started again in the background, which costs ~1 s and
  a UCM re-probe.

  A game paused by SIGSTOP holds an ALSA PCM through pipewire-alsa. When the server it was connected to exits, that
  PCM's connection is gone. Whether RetroArch's ALSA driver or BananaDS recover from it (snd_pcm_recover on a
  disconnected ioplug) is not visible in this repo, and needs a test. The menu reopens for every sound, so it recovers.
  The Pocket port, where this hook comes from, was about sleep current. It measured 37-42 mA with the server up and
  29 mA without.
- Fix (in two steps):
  1. Measure first, with the test below. If games keep their sound after a wake, keep the hook, but make `down` faster:
     `pkill -x wireplumber; pkill -x pipewire` and wait at most 0.5 s (the DSP teardown can finish while the kernel
     suspends devices).
  2. If games lose sound, replace the kill with a suspend of the nodes, which keeps the clients connected:
     `pw-cli s <sink-id> Suspend` is not a public command, so the robust way is
     `wpctl set-profile <card-id> 0` (the card's "off" profile) in pre, and restoring the saved profile in post.
     The DSP graph closes, but the server and its clients stay up. Re-measure the sleep current both ways
     (`sleep.log` battery drop overnight).
- Verify: on the Thor, start a RetroArch game with sound, close the lid for 30 s and open it. Is there sound? Check
  `pw-top` for the retroarch node. Do the same with BananaDS. Compare "ms to suspend" in sleep.log before and after.
- Needs hardware: yes

### PERF-11: The first boot step that writes to the card does ~60 forks (one `mkdir -p` per system) and systems-merge runs twice
- Severity: low
- Location: system/rootfs/usr/libexec/banana/data-layout:12-13; system/rootfs/usr/bin/banana-ui-session:21;
  system/rootfs/etc/init.d/rcS (data-layout before `mark "rcS: data partition ready"` and before bananad)
- Problem: `data-layout` sits on rcS's critical path, before bananad and the menu. It runs `systems-merge`, an awk
  pass, and then a `while read; mkdir -p` that forks one busybox `mkdir` for each of the Thor's 63 systems, each of
  which stats the exFAT card. It also does 3 `cmp`s. Then `banana-ui-session` runs `systems-merge` again (same inputs,
  same output). Expected, an estimate: 60-120 ms of boot on the critical path. Read the real figure from boot-times.
- Fix:
  - Pass all folders to one `mkdir -p`. awk prints them and the shell builds the list:
    ```sh
    dirs=$(awk '...same program...' "$SYSTEMS" | while read -r f; do case $f in /*) ;; *) printf '%s\n' "$D/roms/$f" ;; esac; done)
    ( IFS='
    '; mkdir -p $dirs )
    ```
  - In banana-ui-session, skip `systems-merge` when `/run/banana/systems.conf` is newer than both
    `/etc/banana/systems.conf` and `/data/banana/systems.conf` (`[ /run/banana/systems.conf -nt ... ]`). It still runs
    after a menu restart that follows a card edit.
- Verify: `cat /run/banana/boot-times`: the gap between "rcS: slot a booted" and "rcS: data partition ready", before
  and after (expect tens of ms less). Host: `system/tests/data-layout*` / `post-build-test.sh` if they cover it, plus
  a run on a scratch dir (`D=/tmp/x`).
- Needs hardware: no (the fork count shows on the host: `strace -f -c -e trace=execve sh data-layout`)

### PERF-12: The fan follows the mean of ~all CPU and GPU zones, so a hot X3 or GPU is diluted
- Severity: low
- Location: system/rootfs/usr/libexec/banana/handheld:83-106
- Problem: `fan_loop` averages every `cpu*` and `gpuss*` thermal zone, as ROCKNIX's fancontrol does. On SM8550 that is
  roughly two dozen zones (cpu0-7 top and bottom, cpuss, gpuss0-7). Under a single-thread-bound emulator (the X3 near
  its 95-100°C LMh limit) the mean can sit 15-25°C lower. The "quiet" curve then keeps the fan at 0-51/255 while the
  hot core throttles. The device tree maps no zone to the fan, so this loop is the only fan control. Fixing it is
  mainly about keeping the clocks (fewer LMh throttle events), and it is a trade against noise.
- Fix: drive the curve from the maximum zone instead (one line in the loop), or from `max(mean, hottest - 10)` to keep
  ROCKNIX's feel:
  ```sh
  m=0; for f in $zones; do read -r c < "$f" 2>/dev/null && [ "${c:-0}" -gt "$m" ] && m=$c; done
  t=$(( n > 0 ? (s / n > m - 10000 ? s / n : m - 10000) / 1000 : 0 ))
  ```
  Keep the existing curve.
- Verify: on the Thor, run a PS2 game for 10 min and log `max zone`, `mean zone` and `pwm1` every 3 s. Count LMh
  throttling by comparing `cat /sys/devices/system/cpu/cpufreq/policy7/scaling_cur_freq` against
  `scaling_max_freq` (the kernel's thermal pressure,
  `/sys/devices/system/cpu/cpu7/cpu_capacity`, also drops). Expected: fewer and shorter throttle periods, at the cost
  of earlier fan.
  Host: `system/tests/handheld-test.sh` with the fake /sys.
- Needs hardware: yes

### PERF-13: The stick lights' "breathe" effect and battery mode are shell loops that write I2C LEDs 80 times a second (and 16 times every 30 s)
- Severity: low
- Location: system/rootfs/usr/libexec/banana/handheld:175-191 (`leds-effect breathe`), :57-71 (`battery_loop`)
- Problem: `breathe` steps 20 levels at 0.1 s and writes 8 `brightness` files each step. That is 80 sysfs writes a
  second, each one or more I2C transfers to an HTR3212, plus a `sleep` each step. It runs through every game.
  `battery_loop` rewrites all 8 LEDs' `multi_intensity` and `brightness` every 30 s even when nothing changed, and
  forks `cat | head` and `grep` each time. It is opt-in (`leds_effect` is not set by default), hence low.
- Fix: in `battery_loop`, keep the last colour and write the rings only when it changes. For `breathe`, step every
  0.25 s with 8 levels (still smooth on a slow pulse), or better, enable `CONFIG_LEDS_TRIGGER_PATTERN` in
  `buildroot/board/thor/linux-thor.fragment` and set the `pattern` trigger once per LED
  (`echo pattern > trigger; echo "0 1000 255 1000" > pattern`). The kernel then drives it with no userspace wake-ups.
- Verify: `wk handheld` (the loop's sh) with breathe on: about 10/s before, 0 with the trigger. `cat /proc/interrupts | grep i2c` delta
  over 60 s.
- Needs hardware: yes

### PERF-14: ROCKNIX's cpu0/state1 quirk keeps the CPU cluster out of its power-collapse at menu idle, where the GPU isn't used
- Severity: low (an experiment, speculative)
- Location: system/rootfs/etc/banana/hw/thor.conf (`HW_CPUIDLE_OFF="cpu0/state1"`); usr/libexec/banana/tune:56,73
- Problem: With cpu0's core power-collapse state disabled, the PSCI OSI cluster domain (all CPUs of the cluster in
  power collapse) can never be entered while the handheld is awake. The CPU subsystem then never reaches its deeper
  idle at the menu, and cpu0 takes interrupts (`irqaffinity=0-2`). ROCKNIX's reason is "GMU issues" (the GPU's
  management unit). The menu draws in software and never submits GPU work, so the GPU is runtime-suspended while the
  menu is up. The quirk may only be needed while a game uses the GPU. This is not proven: msm loads the GPU at the
  first DRM open, which banana-ui does.
- Fix (experiment): give `banana-perf` the job of turning the quirk on and off. `ui` mode: `tune sleep pre` (state
  allowed). Every game mode: `tune sleep post` (state off). Keep the boot default as now. If GMU errors
  (`dmesg | grep -i gmu`) appear while in the menu over an hour, revert.
- Verify: at menu idle, `cat /sys/devices/system/cpu/cpu*/cpuidle/state*/usage` deltas over 60 s, and
  `cat /sys/kernel/debug/pm_genpd/pm_genpd_summary` (the cluster domain's state). Run `pw 120` with the state allowed
  and with it disabled. After an hour in the menu and a dozen game launches, check `dmesg | grep -i -E 'gmu|hfi'`.
- Needs hardware: yes

### PERF-15: RG DS assumptions that remain on the Thor's paths
- Severity: low
- Location and problem, one per line:
  - ui/src/kms.cpp:561-600: the interrupt-storm check counts `fe040000.vop` (RK3568's VOP) in /proc/interrupts. On the
    Thor it always returns -1, so the check is silently off. That is harmless, but a DPU storm (`ae01000.display-controller`
    / `msm_dpu`) would go unnoticed. Fix: take the IRQ name from a `BANANA_DISPLAY_IRQ` env var (hw.conf
    `HW_DISPLAY_IRQ`) and default to `fe040000.vop`.
  - system/rootfs/usr/libexec/banana/run-retroarch:76-88: writes `mupen64plus-EnableNativeResFactor = "1"` to every
    card, which is right for the Mali-G52 and needless on the Adreno 740. This is a quality issue, not a performance
    one: on the Thor, the marker should set 2 (or 3) when `/etc/banana/board` is `thor`.
  - ui/src/pool.h:69: the menu's tile pool is capped at 4 threads ("four slow ones"). That is fine on the Thor (it
    keeps the X3 out), so leave it, but write the reason down there.
  - system/rootfs/etc/banana/bananad.conf: `mic_gain` and the LED settings describe the rk817 and do nothing on the
    Thor. That is harmless, but the Thor's Settings shouldn't show them.
  - `superdrastic` (nds): banana-perf sets the `performance` governor on all clusters and leaves BananaDS's own
    governor to cap clocks through `scaling_max_freq`. BananaDS's source is not in this repo, so whether it walks every
    policy (0, 3, 7) or only policy0 (the RG DS's single one) can't be checked here. If it only writes policy0, the X3
    and mid cores stay pinned at their top clocks for the whole DS game. Verify:
    `cat /sys/devices/system/cpu/cpufreq/policy*/scaling_max_freq` 30 s into a DS game. If policy3/7 show their
    maximum, change `nds` to `balanced` on the Thor (in systems.conf) until BananaDS handles clusters.
- Verify: as given per line.
- Needs hardware: partly

---

## What run-wayland/sway costs now (for comparison with the new compositor)

These are not findings against sway; the numbers are for comparing the replacement against. All of them are estimates
from the code and need measuring the way described.

| Cost | Now (sway-lite through run-wayland) | How to measure on the Thor |
|---|---|---|
| Start time | The shell writes the configuration and child script (~10 forks), then `setsid sway`. Then wlroots' DRM backend on the leased fd (via `banana-leaseshim.so`) opens it, sets up EGL/GLES on freedreno, modesets **both** DSC panels (the top to its preferred 120 Hz, see PERF-07), then `exec child`, then the program. With `--keyboard` an extra `sleep 1` (browser only). Expect roughly 0.5-1.5 s before the program's first frame, on top of the program's own start. | Add `say "sway up"` as the first line of the generated `child` and compare with the "run-wayland: ..." start line in `/data/banana/logs/run-wayland.log` (1 s resolution: use `cut -d' ' -f1 /proc/uptime` instead of `date` for both). Also compare banana-ui.log's "game start: the menu let go in" with the program's own first-frame log. |
| Memory | sway + wlroots + Mesa GLES context: ~30-50 MB RSS. Swapchains: wlroots allocates up to 4 scanout buffers per output with GBM: top 1080x1920x4 = 8.3 MB each, bottom 1080x1240x4 = 5.4 MB each, so up to ~55 MB of GPU memory, also with `--keep-bottom` if the output is enabled before `power off`. The menu keeps its own 2+2 dumb buffers (~27 MB) during the game. | `grep -E '^(Rss|Pss)' /proc/$(pidof sway)/smaps_rollup`; `cat /sys/kernel/debug/dri/0/gem` (msm lists every BO with its size and owner) during a Dolphin game; `free -m` before and during. |
| Copies per frame | The client's buffer is composited into sway's output buffer with a 90° transform: one full-screen GPU render pass per output per frame (read 8.3 MB plus write 8.3 MB on the top, ~1 GB/s at 60 fps). Direct scanout is impossible while the output has a transform, unless the client renders pre-rotated and sets `wl_surface.set_buffer_transform` (ROCKNIX's Mesa pre-rotation patches). On the bottom output the same applies for two-screen programs. | `cat /sys/kernel/debug/dri/0/state` during play: the primary plane's `fb` allocator/owner is sway's buffer (composited), not the client's (scanout). GPU busy: `cat /sys/class/devfreq/3d00000.gpu/cur_freq` and `/sys/kernel/debug/dri/0/gpu`... (busy %) with the same scene under sway and, for RetroArch, through its own KMS. |
| Latency | One more frame than KMS-direct (the client commits, sway composites at the next vblank). With FIFO at 120 Hz, frame callbacks arrive at 120 Hz. | A 240 fps phone camera on a button press with an LED in frame, under sway and with RetroArch on KMS; or `WAYLAND_DEBUG=1` timestamps. |
| Power at a static picture | sway re-composites only on damage, but runs the top output at 120 Hz (PERF-07). | `pw 120` with an emulator paused, sway vs. the replacement. |
| Teardown | The program exits, then `swaymsg exit`, then the menu takes the lease back and modesets both panels again. | banana-ui.log "game end: the menu back in ... ms". |

---

## Summary

| ID | Severity | Title |
|---|---|---|
| PERF-01 | high | The Thor's screensaver redraws both panels in full at 30 fps for minutes and holds the A510s at their top clock |
| PERF-02 | high | On the charger the Thor never suspends (an RG DS charging-LED rule), and the menu never auto-sleeps |
| PERF-03 | medium | The menu's sound keeps PipeWire, the DSP and the amplifiers running 20 s after every click |
| PERF-04 | medium | The menu's clock boost raises policy0 only, the A510 cluster on the Thor |
| PERF-05 | medium | "performance" pins all clusters and the GPU at their top clocks for light systems |
| PERF-06 | medium | The idle menu wakes every 5 s for Bshare, and every timeout rebuilds the frame |
| PERF-07 | medium | The top panel runs at 120 Hz in the menu and under sway; RetroArch modesets 120↔60 on every game |
| PERF-08 | medium | banana-ui wakes on every stick movement and touch during a game |
| PERF-09 | low | bananad wakes 5 times a second while the menu is dimmed |
| PERF-10 | medium | The sleep hook kills PipeWire: slower sleep entry, and a paused game's audio stream may not survive |
| PERF-11 | low | data-layout forks one mkdir per system on the boot's critical path; systems-merge runs twice |
| PERF-12 | low | The fan follows the mean of all zones; the hottest core is diluted |
| PERF-13 | low | LED breathe and battery colour are shell loops writing I2C LEDs (80/s, and every 30 s) |
| PERF-14 | low | cpu0/state1 off keeps the CPU cluster out of power-collapse at menu idle (experiment) |
| PERF-15 | low | RG DS assumptions left: the VOP storm check, N64 1x, rk817 settings, BananaDS's governor and clusters |

## Not checked

- Nothing was run on a Thor. All power, time and wake-up numbers are estimates. Each finding gives its measurement.
- BananaDS's and SuperDrastic's own CPU governors and thread pinning (an external repository): whether they handle
  three cpufreq policies (PERF-15).
- RetroArch's KMS mode choice on a lease was taken from upstream drm_ctx behaviour, not from the pinned source
  (PERF-07's 120→60 modeset on each launch).
- How pipewire-alsa clients behave when the server exits under a SIGSTOPped game (PERF-10).
- Whether the msm DPU's inline rotation (patches 0066, 7.2-0013/0018) works with linear dumb buffers. If it did, the
  menu could let the DPU turn the picture instead of `PanelFit::blit` doing it on the CPU. On x86 the current
  rotated blit of the top canvas measured 2.5 ms a frame (a host benchmark of `PanelFit::blit`, 1440x1080 to
  1080x1920 rot 90), so expect several ms on an A510. Measure the "copy" column of `BANANA_FRAME_STATS=1` on the
  Thor before spending effort there.
- The kernel configuration beyond governors, devfreq and idle (for example TEO vs. menu cpuidle governor, HZ, uclamp):
  THOR-TUNING already lists them as open measurements.
- The new compositor (out of scope), Wi-Fi/ath12k power (ASPM), Bluetooth, and the Store, browser and PC-game paths.
- `tune zram` recompression timing during play (a 10-minute timer that may run zstd over GBs during a game): probably
  fine; measure with `time /usr/libexec/banana/tune recompress` after an hour of PS2 play.
