# Verification of review 08 (PERF, the AYN Thor's power, clocks, wake-ups and boot)

An adversarial pass over `docs/review/08-thor-performance.md`. Every cited line was read again. The ROCKNIX package
(`rocknix/`, `tools/rocknix-banana.sh`) was checked to see which image each finding reaches. Nothing was run on a Thor.

**Which image a finding applies to.** There are two Thor images:
- **BR** is the Buildroot image (`buildroot/configs/banana_thor_defconfig`). It has `kms.cpp`, bananad, `rcS`,
  `data-layout`, `sleep.d`, the native `handheld` fan loop and `etc/banana/hw/thor.conf`.
- **RX** is the ROCKNIX image (`rocknix/packages/ui/banana-frontend`). Here banana-ui runs on SDL under ROCKNIX's sway
  (`kms_sdl.cpp`). The installer leaves out bananad, `run-wayland`, `data-layout` and rcS. `sleep.d/20-sound` is
  installed but nothing runs it. The fan is ROCKNIX's `fancontrol`, and battery mode on the rings is ROCKNIX's
  `ledcontrol`. banana-perf, `handheld` (except fan and battery mode), `sound.cpp` and the menu loop are shared.
  Systems come from `es-systems-to-banana.py`, not `board/thor/systems.conf`. `hw-env` is not sourced, so
  `BANANA_SOUND` is unset.

**SM8550 facts checked.**
- **cpufreq policies.** policy0 = cpu0-2 (A510), policy3 = cpu3-6 (2x A715 + 2x A710, one policy), policy7 = cpu7
  (X3). docs/THOR-TUNING.md:61 checks this against `sm8550.dtsi`, and banana-perf's header says the same.
- **Panel refresh.** ICNA3520 top panel: 120 Hz (`modes[0]`, PREFERRED) and 60 Hz. The 60 Hz mode has the **same
  pixel clock**. It is the 120 Hz timing with a 2006-line vertical front porch (patch 0057, :290 vs :302). The bottom
  CH13726A runs at 60 Hz.
- **Charge LED.** The Thor's device tree **does** have one more LED besides the HTR3212 rings: an RGB LPG LED
  `power_led` (label `power-led`) on `&pm8550_pwm` (`board/thor/dts/qcs8550-ayn-common.dtsi:1154-1179`). Review 08
  says there is none. Two things keep it from mattering:
  - bananad's `led_path()` only matches names ending in `:power`, `:status` or `:charging`, so nothing in BananaOS
    drives it.
  - The LPG is in the PMIC and keeps running in suspend. The RG DS rule ("the PWM stops in suspend") still doesn't
    apply.
- **Real sleep.** No real sleep has been shown on the Thor yet. docs/THOR-PORT.md:167-173 and :268 say so: ROCKNIX
  uses "fake suspend", and with the ADSP owning the RTC there is no RTC wake. PERF-02 depends on this.

---

### PERF-01: screensaver at 30 fps with the A510s pinned
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (high). Images: BR and RX.**

The claim holds:
- The Thor default is 60 s (main.cpp:2832).
- `saverTime` sets `usedTime`, so `nextWake` runs at `fps`, which is 30 because thor-oled.json sets no `fps`.
- Damage is one bounding box, so 40 logos spread over the screen mean an almost full-canvas blit.
- `boost.frame` runs on every flipped frame.

It is worse than reported. banana-ui does not know about bananad's dim or its "dark on the charger" state. With the
lid shut on a charger, inputs are grabbed by bananad, so after 60 s the saver starts and renders at 30 fps behind the
dark panels for the whole charge.

Fixes 1 and 2 are right as written. Fix 3 needs two corrections:
- Do not gate it on `/run/banana/dim`. RX has no bananad, so the blank would never happen there.
- Do not write `bl_power` from banana-ui. bananad owns the backlights (dim, undim, `backlights_power` around sleep).
  A second writer leaves panels dark if banana-ui restarts while blanked. On AMOLED a black frame with no further
  frames gets nearly all of the win.

Corrected fix 3:
```cpp
// main.cpp, the saver block: blank once the saver has run screensaver_off_seconds (default 300 on thor, 0 = never)
if (saver.on && !saver.blank && saver.offSeconds > 0 && nowMs() - saver.since >= saver.offSeconds * 1000)
{ std::lock_guard<std::mutex> l(worker.uiLock); saver.blank = true; ui->setSaverBlank(true); dirty = true; }
// LayoutMenu: setSaverBlank(true) draws only a black rect on both screens; nextWake() returns -1 while blank.
// saverOff() clears saver.blank (the existing first-press path).
```
Also set `saver.since = nowMs()` where `saver.on = true` (main.cpp:4389), next to `boost.release()`.

Measurement plan: fine as written. Also measure with the lid shut on the charger (`top` on banana-ui).

### PERF-02: on the charger the Thor never suspends
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (high, but gated on milestone M3). Image: BR only.**

The code path is as described (bananad.c:937-971, and :2262 for auto-sleep). It runs after `hooks("pre")`, so the fan
is already stopped and Wi-Fi and sound are down. One evidence correction: the DTS has an LPG `power-led` (see the top).
It is unused, and in any case survives suspend, so the rule's reason still doesn't hold on the Thor.

The fix is the right shape, but it must not ship before real sleep works on the Thor:
- THOR-PORT M3 lists mem sleep as research. That includes a wake about 2 s after the power-key path on Banana Pocket.
- There is no RTC wake. With no RTC wake, the weak-charger shutdown in the dark loop (bananad.c:950-958) and the
  timed battery check have no equivalent inside a suspend.

Corrected plan:
1. Add `HW_CHARGE_AWAKE`, the `hw-env` export and `charge_awake()` exactly as proposed. Leave the default as yes.
2. Put `HW_CHARGE_AWAKE=no` into thor.conf only once M3 has shown three things on the Thor:
   - `success` in `/sys/power/suspend_stats` rising on a lid close;
   - `capacity` rising across a 1 h suspend on the charger;
   - a clean wake by lid and by power key.
3. Until then, PERF-01's blank (corrected above) removes most of the dark-awake cost.

Its verify steps are good.

### PERF-03: 20 s of silence keeps PipeWire, the DSP and the amplifiers running
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (medium). Images: BR and RX.**

On BR, sound.cpp:146 keeps the stream open for 20 s and `hw-env` exports `BANANA_SOUND=pipewire`, so the fix's gate
works there. On RX, `start_banana.sh` does not source `hw-env`, so `BANANA_SOUND` is unset and the fix would do
nothing.

Add to `rocknix/packages/ui/banana-frontend/sources/start_banana.sh`, next to the other exports (~:108):
```sh
export BANANA_SOUND=pipewire   # (hw.conf's HW_SOUND: the menu's sound closes its stream soon, PipeWire keeps the sink warm)
```

About the amplifiers: the Thor also has 2x AW88166. After the menu closes its stream, WirePlumber keeps the sink
running for about 5 s, so the amplifier's ~0.4 s retry still finds a clock. The "clipped first click" check in the
plan is the right test. The reviewer's 1.5 s is fine. Nothing changes on the RG DS.

### PERF-04: ClockBoost raises policy0 only
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (medium). Images: BR and RX.**

The policy numbering is right. The proposed sketch has a bug: "if governor != schedutil return" inside the loop
returns half-way, leaving some policies raised and `on` unset. Each policy needs its own state.

CORE-08's alternative, uclamp, does not work on either kernel: `# CONFIG_UCLAMP_TASK is not set` in
`board/thor/linux-rocknix.config:175`. Its option (a), policy3 only, misses threads that EAS leaves on the A510s.

Corrected struct (it replaces main.cpp:2382-2403):
```cpp
struct ClockBoost
{
	struct P { std::string dir, low; bool up = false; };
	std::vector<P> ps; bool scanned = false, on = false; double lastFrame = 0;
	static std::string rd(const std::string& f) { std::ifstream i(f); std::string v; i >> v; return v; }
	static void wr(const std::string& f, const std::string& v) { std::ofstream(f) << v << "\n"; }
	void scan()
	{
		scanned = true;
		for (int c = 0; c < 64; c++)
		{
			const std::string d = "/sys/devices/system/cpu/cpufreq/policy" + std::to_string(c);
			std::ifstream rc(d + "/related_cpus"); std::string l;
			if (!std::getline(rc, l)) continue;
			std::istringstream s(l); std::string x; int n = 0; while (s >> x) n++;
			if (n == 1 && c > 0) continue;	// a lone prime core (the Thor's X3): not for a 2-D menu
			ps.push_back({ d, "", false });
		}
	}
	void frame(double now)
	{
		lastFrame = now;
		if (on) return;
		if (!scanned) scan();
		for (auto& p : ps)
		{
			if (rd(p.dir + "/scaling_governor") != "schedutil") continue;	// a game's profile: that cluster left alone
			p.low = rd(p.dir + "/scaling_min_freq");
			const std::string high = rd(p.dir + "/scaling_max_freq");
			if (p.low.empty() || high.empty()) continue;
			wr(p.dir + "/scaling_min_freq", high); p.up = true; on = true;
		}
	}
	void idle(double now) { if (on && now - lastFrame > 300) release(); }
	void release() { for (auto& p : ps) if (p.up) { wr(p.dir + "/scaling_min_freq", p.low); p.up = false; } on = false; }
	int wake(double now) const { return on ? std::max(1, (int)(lastFrame + 301 - now)) : -1; }
};
```
On the RG DS this is policy0 only, as before.

Extra measurement: raising policy3's floor to its maximum (about 2.8 GHz on four cores) may cost more than it gains.
A/B test the floor at the maximum against the nearest OPP at or below 71%, using the `BANANA_FRAME_STATS` late frames.

### PERF-05: "performance" for light systems
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (medium). Images: BR (`board/thor/systems.conf`) and RX
(`es-systems-to-banana.py:17`, which the reviewer missed).**

The pinning is real. Three parts of the fix need changing.

**(a) Do not move psx to `balanced`, and do not give 3-D systems plain `balanced`.** `steady` exists because
schedutil lets the cores fall between page flips in RetroArch (the Silent Hill measurement in banana-perf's header).
For Flycast, YabaSanshiro and Beetle Saturn (`core.saturn`), Mupen64Plus and Virtual Jaguar, use `steady`. It keeps
schedutil with a floor and still avoids the top OPP.

**(b) Drop fix 2** (no floor for the X3 under `steady`). Under EAS the heaviest thread of a demanding core is the one
most likely to sit on the X3, so this would remove the floor exactly where it is needed. An idle, power-collapsed X3
costs almost nothing at a higher floor.

**(c) Fix 3 doesn't work on the Thor.** `board/rgds/post-build.sh:27-31` **deletes** `systems.history` on the Thor,
so a card copy saying `perf = performance` counts as the user's own choice and wins.

Corrected diffs:
```
# buildroot/board/thor/systems.conf
[gameandwatch] perf = balanced      [cdi] perf = balanced
[dreamcast] [naomi] [atomiswave] [saturn] [atarijaguar] [n64]  perf = steady
(keep ps2, psp, psvita, 3ds, gamecube, wii, pc, ports = performance; psx = steady)

# new buildroot/board/thor/systems.history (id<TAB>key<TAB>value), one line per system changed above, e.g.
dreamcast	perf	performance

# buildroot/board/rgds/post-build.sh:30, in place of the rm:
if [ -f "$(dirname "$0")/../${2:-rgds}/systems.history" ]; then cp "$(dirname "$0")/../${2:-rgds}/systems.history" "$T/etc/banana/systems.history"; else rm -f "$T/etc/banana/systems.history"; fi

# rocknix/.../es-systems-to-banana.py PERF: move 'dreamcast','naomi','atomiswave','saturn','n64','n64dd' from
# 'performance' to 'steady' (run-rocknix passes steady to runemu.sh as "schedutil auto")
```

PS2 (AetherSX2/PCSX2), Switch-class emulators and GameCube/Wii (Dolphin) keep `performance`, so they are not
affected. The measurement plan is good. Add the RetroArch frame-time graph or `video_frame_delay` statistics for the
steady runs.

### PERF-06: the idle menu wakes every 5 s, and every timeout redraws
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (medium → low). Image: BR. On RX this cost is dwarfed by CORE-01's 20 Hz
timer.**

The reviewer's fix 1 would **break** things. Expired banners are taken off the screen only by the
`n == 0 → dirty` redraw:
- low battery (`low.until`);
- the Bshare notice (`bsNotice.until`);
- `fetchNotice.until`;
- the volume OSD (`osdUntil`).

Those timeouts are lowered only so the redraw happens when the banner ends (main.cpp:4461-4484), and nothing else
sets `dirty` then. With `engineWake <= timeout` alone, a banner would stay up until the next press.

Use CORE-07's version instead. It sets `dirty` only when a drawing deadline has passed: the engine's wake, the
minute, the saver, `low.until`, `bsNotice.until`, `fetchNotice.until` and `osdUntil`.

Keep the reviewer's fix 2, the inotify watch on `bshare-request`, `bshare-receive` and `bshare-send` in
`$BSHARE_RUN` (or `/run/banana`), with the 5 s look as a fallback. It is better than CORE-07's "30 s when no bshare
files". Severity drops to low: the render usually composes nothing.

### PERF-07: the top panel runs at 120 Hz
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (medium → low until measured). Image: BR (`kms.cpp`, `run-wayland`). RX:
ROCKNIX's sway chooses the mode, not this repo.**

These parts check out:
- The preferred mode is 120 Hz and `Display::open` takes it (kms.cpp:216-221).
- docs/THOR-PORT.md:138 already lists 60 vs 120 Hz as an open decision.

Two corrections:
- **The power win is smaller than "the DSI link and DPU at 120 Hz" suggests.** The 60 Hz mode has the same pixel
  clock, so the link and the DPU's clock don't change. Only the panel's scan and the DPU's fetch halve. Treat the
  phone mW figures as an upper bound.
- **"RetroArch modesets 120→60 on every game" is unverified.** Upstream drm_ctx takes `modes[0]` (the preferred
  mode, 120) when `video_fullscreen_x/y` are 0, and `etc/banana/retroarch.cfg` sets neither, so RetroArch may simply
  run at 120 Hz. Either way, the kms.cpp change is correct and harmless on the RG DS (one mode per panel).

Add to the run-wayland fix: it only covers the sway branch. When `banana-wl` is present (commit 8b18e53, still work in
progress), the mode is banana-wl's to choose, so give it the same 60 Hz default.

Verify: add `grep -E 'vrefresh|mode' /sys/kernel/debug/dri/0/state` inside a RetroArch game, to settle which mode
RetroArch picks.

### PERF-08: banana-ui wakes on stick and touch events during a game
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (medium). Images: BR (homeWait and gamePanel); RX whenever `homeLease` is set
(main.cpp:3961).**

The mask is per file descriptor (EVIOCSMASK), so the emulator's own reads are untouched, and the menu's `openInput()`
after the game puts the full mask back.

Two corrections:
- In `gamePanel`, keep EV_KEY and ABS_HAT0X/Y on pads. Hats only change on presses, so they cost no wakes, and
  `settingsView.gameButton` and the companion keys must keep working on both boards. Mask only ABS_X/Y, plus every
  ABS axis of the touchscreen that is not the panel's.
- Leave the 100 ms → 250 ms timeout change out. The panel loop also runs the companion's pages and animations each
  pass, and the gain is about 6 wakes a second.

homeWait: keys only (`homeCodes`). Apply the mask again after the `openInput()` in homeWait's rescan branch.

### PERF-09: bananad wakes 5 times a second while dimmed
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (low). Image: BR.**

The reviewer's premise "nobody moves the stick, so they don't fire" is wrong for jittery sticks. The quiet pad fds are
masked to every EV_ABS axis, including RX/RY. The RG DS Plus right stick sends about 110 events a second at rest
(input.cpp:187-189), so polling them would turn 5 wakes a second into about 110.

Poll only the touchscreens. For sticks, use a slower cap:
```c
struct pollfd pf[MAXDEV * 2 + 3];
...
int q_stick = 0;
if (dimmed && !recst.on)
	for (int i = 0; i < nquiet; i++) {
		if (quiet[i].touch) pf[n++] = (struct pollfd){ quiet[i].fd, POLLIN, 0 };
		else q_stick = 1;
	}
...
if (recst.on && nquiet && wait > 0.2) wait = 0.2;
else if (dimmed && q_stick && wait > 1.0) wait = 1.0;	/* a stick push undims within a second; its jitter wakes nothing */
```
`quiet_scan()` already drains these fds after each poll. Verify `wk bananad` while dimmed on both boards.

### PERF-10: the sleep hook kills PipeWire
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (medium, measure first). Image: BR only (on RX nothing runs `sleep.d`).**

The 2 s bounded wait is real (sound-server:47-49). The open question about paused clients is real too.

Before trying `wpctl set-profile` (step 2), use the repo's own recovery path:
- RetroArch carries Banana's `AUDIO_REINIT` patch (`buildroot/patches/retroarch/0001`). bananad already sends it on
  `/run/banana/retroarch.cmd` with `O_NONBLOCK` (bananad.c:1244-1250).
- The other players (banana-ui, SuperDrastic, BananaDS) reopen when `/run/banana/asound.conf` changes.

So after the post hooks, in pipewire mode, bananad should:
1. wait until `sound-server wait 5` succeeds (in its child);
2. rewrite `/run/banana/asound.conf` (a rename, so its mtime changes);
3. write `AUDIO_REINIT\n` to the command fifo, non-blocking.

Do the fifo write in C, not in the shell hook: a shell open of a fifo with no reader blocks. Keep the reviewer's
step 1, the faster `down`, with at most 0.5 s.

### PERF-11: data-layout forks about 60 mkdir and systems-merge runs twice
**Verdict: CONFIRMED (low). Image: BR only.**

This is correct:
- busybox init waits for `::sysinit` (rcS) before `::respawn` (banana-ui-session), so the two merges run one after
  the other.
- The Thor's list has about 60 systems.
- The mtime check is safe. hwclock runs after data-layout, so the clock only moves forward, which at worst triggers an
  extra merge.

Add `set -f` around the unquoted `mkdir -p $dirs`, so a folder name with `*` isn't globbed:
`( set -f; IFS='<newline>'; [ -n "$dirs" ] && mkdir -p $dirs )`.

The gain is tens of ms at most. Read it from boot-times.

### PERF-12: the fan follows the mean of the zones
**Verdict: CONFIRMED (low). Image: BR only (RX uses ROCKNIX's fancontrol).**

handheld:91-100 averages `cpu*` and `gpuss*` zones. The DTS really has trips with no cooling maps, so this loop is the
only fan control. The `max(mean, hottest - 10)` expression works in busybox ash arithmetic.

It does not hurt the demanding emulators: the fan only starts earlier. Verify with the reviewer's PS2 run plus
`pwm1`.

### PERF-13: LED breathe and battery mode loops
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (low). Breathe: BR and RX. battery_loop: BR only (RX uses ledcontrol).**

The loop counts are right: 8 group-LED writes every 0.1 s. Each multicolor write means 3 HTR3212 channel writes.

Drop the pattern-trigger option:
- `CONFIG_LEDS_TRIGGER_PATTERN` is off.
- Its software mode steps a gradual pattern every 50 ms (`UPDATE_INTERVAL`) per LED, which is 160 group writes a
  second, so twice today's I2C traffic.
- The 8 LEDs would start out of phase.

Keep the two script fixes:
- In `battery_loop`, remember the last colour and call `rings` only when it changes. Read capacity and status with
  the shell's `read`, not `cat | head` or `grep`.
- In `breathe`, use 8 levels at 0.25 s.

### PERF-14: cpu0/state1 off at menu idle
**Verdict: CONFIRMED as an experiment (low). Image: BR only (RX keeps ROCKNIX's own 096-cpuidle).**

The reasoning holds: SM8550 has one DSU cluster power domain over all 8 CPUs.

Two corrections to the method:
- `banana-perf <game mode>` is started in the background at launch (main.cpp:3377 `&`), so the game may start GPU
  work before the state is turned off. Make the "off" step synchronous before the exec, in run-game code rather than
  in the backgrounded banana-perf.
- Do **not** turn it back on in the `banana-perf ui &` that runs while a game is held behind the Home menu
  (main.cpp:3314). That game still owns a GPU context.

Run the GMU check over a day before keeping it.

### PERF-15: RG DS assumptions left
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (low). Mostly BR.**

- **The VOP storm check: replace with CORE-09.** Don't point it at the DPU IRQ. The "storm" threshold and the
  panels-off/on remedy are an RK3568 VOP2 workaround, and turning both DSC panels off and on for an unobserved msm
  problem is speculative. Implement CORE-09: remember the miss and stop scanning `/proc/interrupts`. Optionally add
  `HW_DISPLAY_IRQ`, empty on the Thor.
- **N64 at 1x on the Thor: confirmed.** In `run-retroarch`, skip the `.banana-defaults-n64-1` block when
  `/etc/banana/board` is `thor`, or write 2.
- **The Pool cap of 4: confirmed.** This is a comment only.
- **rk817 settings: confirmed.** The Settings "LEDs" row (settings.cpp:721) is added on every board, and the Thor's
  `power-led` doesn't match bananad's names. Hide the row when bananad's `led_path` finds no LED: for example, gate
  it on `/run/banana/leds` written by bananad, or on the board.
- **BananaDS and the clusters: confirmed.** This is a measurement only. It applies to BR (`perf = superdrastic`). RX
  uses `steady` for nds.

---

## Extra observation (not in review 08)

- **EXTRA-1 (low, needs hardware).** `qcs8550-ayn-common.dtsi` gives 13 thermal zones (cpuss0-3, cpu7-top,
  gpuss0-7) `polling-delay = <200>`:
  - That means about 65 kernel thermal polls a second, forever, including at menu idle.
  - The trips are `passive` with no cooling maps, so the polling does nothing.
  - tsens is interrupt-driven, and the fan loop reads `temp` itself.

  Measure the kworker wakes (`/proc/timer_list`, or `perf sched` at menu idle). Then consider `polling-delay = <0>`
  for these zones in a BananaOS DTS patch. That needs care against ROCKNIX re-syncs (the `rocknix-sync` skill).

## Overlap with review 01 (ui-core)

| Pair | Which to implement | Conflict? |
|---|---|---|
| PERF-06 / CORE-07 (idle 5 s wake, timeout → dirty) | **CORE-07's dirty rule** (drawing deadlines only) **plus PERF-06 fix 2** (inotify for Bshare, 5 s fallback). Not PERF-06 fix 1: it leaves expired banners on screen. | Yes, both rewrite main.cpp:4497. Take CORE-07's version of that line. |
| PERF-04 / CORE-08 (ClockBoost policy0 only) | **PERF-04, as corrected above** (each multi-CPU policy with its own state). CORE-08(b) uclamp needs `CONFIG_UCLAMP_TASK`, which is off. CORE-08(a) policy3 only misses the A510s. | Yes, same struct. Do one of them. |
| PERF-15 item 1 / CORE-09 (VOP storm check) | **CORE-09** (stop scanning after a miss). Leave PERF-15's DPU IRQ variable unset on the Thor. | Same function (`vopIrqs`). They merge easily if `HW_DISPLAY_IRQ` is added at all. |
| PERF-01, PERF-06 / CORE-01 (RX: 20 Hz SDL timer, 3 s full redraw, sway tree) | **Both.** CORE-01 is the RX image's idle cost (kms_sdl.cpp). PERF-01's saver fixes apply on RX too. PERF-06 is the BR (KMS) loop. | No: different files. With CORE-01 part 2, RX re-exposes without a render, which fits PERF-01's blank. |

## Verdicts

| ID | Verdict | Severity after check | Image(s) |
|---|---|---|---|
| PERF-01 | CONFIRMED-WITH-CORRECTED-FIX (blank without `bl_power`, not gated on `/run/banana/dim`) | high | BR, RX |
| PERF-02 | CONFIRMED-WITH-CORRECTED-FIX (Thor has an unused LPG power-led; ship `HW_CHARGE_AWAKE=no` only after M3 proves sleep and charging in sleep) | high (gated) | BR |
| PERF-03 | CONFIRMED-WITH-CORRECTED-FIX (export `BANANA_SOUND=pipewire` on RX too) | medium | BR, RX |
| PERF-04 | CONFIRMED-WITH-CORRECTED-FIX (per-policy state; A/B the policy3 floor) | medium | BR, RX |
| PERF-05 | CONFIRMED-WITH-CORRECTED-FIX (`steady`, not balanced, for 3-D systems; psx unchanged; no X3 change; Thor needs its own systems.history; RX's PERF table too) | medium | BR, RX |
| PERF-06 | CONFIRMED-WITH-CORRECTED-FIX (fix 1 breaks banner expiry: use CORE-07's rule) | low | BR |
| PERF-07 | CONFIRMED-WITH-CORRECTED-FIX (same pixel clock: smaller win; RetroArch's 120→60 switch unverified; cover banana-wl) | low until measured | BR |
| PERF-08 | CONFIRMED-WITH-CORRECTED-FIX (keep keys and hats in gamePanel; no timeout change) | medium | BR, RX (homeLease) |
| PERF-09 | CONFIRMED-WITH-CORRECTED-FIX (poll touch fds only; stick jitter) | low | BR |
| PERF-10 | CONFIRMED-WITH-CORRECTED-FIX (measure; recover with `AUDIO_REINIT` and an `asound.conf` rewrite from bananad) | medium | BR |
| PERF-11 | CONFIRMED (add `set -f`) | low | BR |
| PERF-12 | CONFIRMED | low | BR |
| PERF-13 | CONFIRMED-WITH-CORRECTED-FIX (no pattern trigger) | low | BR, RX (breathe) |
| PERF-14 | CONFIRMED (experiment; toggle synchronously, not for the held-game `ui`) | low | BR |
| PERF-15 | CONFIRMED-WITH-CORRECTED-FIX (storm check → CORE-09; LEDs row gating) | low | mostly BR |
| EXTRA-1 | NEW: 13 thermal zones polled every 200 ms for no effect | low | BR (RX: ROCKNIX's DTS) |
