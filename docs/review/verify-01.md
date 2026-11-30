# Verify 01: adversarial check of review 01 (banana-ui core)

Tree: `57b710f` (the review's own commit). Checked against the real code, with a build this time. All builds and test
runs were done in a scratch copy, and no source in the repo was changed.

- `make host SDL=1 VIDEO=1` built cleanly on the host (Debian packages libsdl2-dev, libav*-dev and the CI list).
- Headless sway 1.x with two outputs, the same layout as `ui/tests/sway-test.sh` (HEADLESS-1 1920x1080 and HEADLESS-2
  1240x1080), was used for CORE-01 and CORE-03.
- Small host harnesses linked the real `video.cpp`, `input.cpp`, `complink.cpp` and `bcomp.c` for CORE-02, -05 and -06.
- `ui/tests/run.sh` was run against the SDL+VIDEO build. The result is at the end.

Each section gives the verdict, the reasons, and a corrected diff where one is needed. Severity changes are noted.

---

### CORE-01: CONFIRMED-WITH-CORRECTED-FIX (high stays; part 2 of the fix needs a real trigger)

Reproduced under headless sway: the menu was left idle on the home screen and measured from 18 s to 38 s with
`strace -c -f` and `/proc/<pid>/stat`.

| build | loop passes / 20 s (`access` of /run/banana/launch) | sway IPC connects | `timerfd_settime` (presents) | CPU ticks |
|---|---|---|---|---|
| as is | 433 (about 21 Hz) | 7 (one `GET_TREE` every 3 s) | 12 (one full present every 3 s) | 38 |
| fix parts 1 + 2 (below) | 20 (1 Hz) | 0 | 0 | 0 |

With the fix, both screens still showed the menu (grim mean 0.23 and 0.17, not black). So all three costs are real.

Part 1 (a 1 s idle pump) is correct as written. Pending presents still arm the exact refresh time, so frame pacing is
unchanged.

Part 2 is the risky part. It gates the recovery work on a time window after openSdl, giveBack and sheetClose only. That
would regress the case named in the 2026-11-14 comment above the window check, and any output turned off and on
outside a game:
- ROCKNIX's start script turns the second output off and on for up to 10 s.
- A lid or DPMS power cycle can happen at any time.
- On the ROCKNIX image, nothing guarantees bananad's SIGUSR1 after a wake.

The corrected fix keeps the cheap re-commit (no render) and opens the recovery window on real sway events as well. A
persistent IPC subscription is read without blocking inside `handleSdl()`, so no second poll fd is needed. Without
sway, behaviour stays as it is today.

```diff
--- ui/src/kms.h  (private, with the other sdl* members)
+		int swayEvents = -1;			// (sway's output/workspace/window events: recovery runs a while after one)
+		int64_t sdlRecoverUntil = 0;
--- ui/src/kms_sdl.cpp
 	void Display::sdlArm(int64_t at)
 	{
 		if (sdlTimer < 0) return;
 		itimerspec its = {};
-		its.it_interval.tv_nsec = 50 * 1000000L;
-		if (at > 0) { its.it_value.tv_sec = at / 1000000000; its.it_value.tv_nsec = at % 1000000000; }
-		else { const int64_t n = monoNs() + its.it_interval.tv_nsec; its.it_value.tv_sec = n / 1000000000; its.it_value.tv_nsec = n % 1000000000; }
+		its.it_interval.tv_sec = 1;	// idle: SDL's events pumped once a second; a pending present's refresh exactly
+		const int64_t t = at > 0 ? at : monoNs() + 1000000000LL;
+		its.it_value.tv_sec = t / 1000000000; its.it_value.tv_nsec = t % 1000000000;
 		timerfd_settime(sdlTimer, TFD_TIMER_ABSTIME, &its, nullptr);
 	}
+	// a socket subscribed to sway's output, workspace and window events (IPC type 2), non-blocking; -1 without sway.
+	// (factor swayAsk's path lookup and connect into swayConnect() and use it in both)
+	static int swaySubscribe()
+	{
+		const int f = swayConnect();
+		if (f < 0) return -1;
+		const std::string m = "[\"output\",\"workspace\",\"window\"]";
+		... send "i3-ipc" + {len, 2} + m, read the 14-byte header and its {"success":true} payload as swayAsk does ...
+		fcntl(f, F_SETFL, fcntl(f, F_GETFL) | O_NONBLOCK);
+		return f;
+	}
```
In `openSdl()`, after `sdlArm(0);`:
```cpp
		if (swayEvents < 0) swayEvents = swaySubscribe();
		sdlRecoverUntil = monoNs() + 15000000000LL;
```
In `giveBackSdl()` and `sheetCloseSdl()`, at the end:
```cpp
		sdlRecoverUntil = monoNs() + 15000000000LL;
```
In `closeSdl()`:
```cpp
		if (swayEvents >= 0) ::close(swayEvents);
		swayEvents = -1;
```
In `handleSdl()`, replace the 3 s re-expose and gate the window check:
```cpp
		// sway said something changed (an output off/on or moved, a workspace made, a window moved): recovery for 15 s
		if (swayEvents >= 0)
		{
			char b[4096]; ssize_t n; bool any = false;
			while ((n = recv(swayEvents, b, sizeof b, MSG_DONTWAIT)) > 0) any = true;
			if (n == 0) { ::close(swayEvents); swayEvents = -1; }
			if (any) sdlRecoverUntil = monoNs() + 15000000000LL;
		}
		const bool recover = swayEvents < 0 || monoNs() < sdlRecoverUntil;	// (no subscription: every 3 s, as before)
-		if (!pending && sdlDue > 0 && monoNs() - sdlDue > 3000000000LL) { exposed = true; sdlDue = monoNs(); }
+		if (recover && !pending && sdlDue > 0 && monoNs() - sdlDue > 3000000000LL)
+		{
+			for (int s = 0; s < 2; s++) if (sdlWin[s]) SDL_UpdateWindowSurface(W_(sdlWin[s]));	// (the same pixels again: no render)
+			sdlDue = monoNs();
+		}
 		static int64_t windowsCheckedAt = 0;
-		if (monoNs() - windowsCheckedAt > 3000000000LL)
+		if (recover && monoNs() - windowsCheckedAt > 3000000000LL)
```
In the `swayRun(... move ...)` branch, add `exposed = true;`, so that a moved window is drawn in full.

Also put `exposed = true; sdlRecoverUntil = monoNs() + 15000000000LL;` where an SDL window event sets `redraw`. Part 3
of the review (the subscription) is therefore no longer optional: it is what makes part 2 safe.

The RG DS is not affected, because kms_sdl.cpp is used only with SDL. This still has to be checked on the Thor with
`rocknix/tests/home-sway.sh`, after BananaDS (the VT switch), and after a lid close.

### CORE-02: CONFIRMED-WITH-CORRECTED-FIX (medium; one sub-claim not reproduced)

A harness ran the real `VideoPlayer` for 3 s on four inputs (FFmpeg 6.1 on the host):

| input | frames published | `nextFrameMs()==0` | CPU |
|---|---|---|---|
| `one.avi`, a single MJPEG frame | 11746 | 300 of 300 polls | 2.14 s, a full core |
| `one.mp4`, a single H.264 frame (`-frames:v 1`) | 0 | 0 | 2.81 s, a full core |
| `clip.mp4`, 2 s at 30 fps | 93 | 12 | 0.11 s |
| `trunc.mp4`, a faststart file cut in half | 91 | 19 | 0.18 s |

Findings from these runs:
- The spin is real.
- With H.264, the decoder holds the only frame until the drain. The EOF branch drains with
  `while (avcodec_receive_frame(dec, fr) == 0) {}` and throws the frame away, so the thread spins and the video never
  appears. The review's Verify command makes exactly this file. The review's fix stops the spin but still shows
  nothing, and every normal clip also loses its last decoder-delayed frames at each loop point.
- Cover pictures (`withcover.mp3`, `withcover.m4a` with `attached_pic`) did not spin. They show one frame and stop.
  That sub-claim is not reproduced on FFmpeg 6.1.
- A truncated MP4 returns `AVERROR_EOF`, not an error, and loops its readable part. The Verify line saying it should
  "end with the video failing" is wrong.

Corrected fix:
- Publish the drained frames through the same path.
- Stop on a single frame.
- Never retry a hard read error that came before any frame was shown.

Move the per-frame body (from `if (fr->width <= 0 ...)` to `frameSerial++`) into a lambda `show(AVFrame*)`. It returns
false on the `sws` failure, and it sets `lastDue = due; loopFrames++;` at its end.

```cpp
			const bool still = st->disposition & AV_DISPOSITION_ATTACHED_PIC;
			const AVRational afr = st->avg_frame_rate.num > 0 && st->avg_frame_rate.den > 0 ? st->avg_frame_rate : AVRational{ 30, 1 };
			const int64_t frameMs = std::max<int64_t>(10, (int64_t)(1000 * av_q2d(av_inv_q(afr))));
			int loopFrames = 0;
			int64_t nextLoopAt = -1, lastDue = 0;
			...
				int r = av_read_frame(fmt, pkt);
				if (r == AVERROR(EAGAIN)) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); continue; }
				if (r < 0)
				{
					if (r != AVERROR_EOF && loopFrames == 0) { fail(); break; }	// (unreadable from the start: no spin)
					// the end: what the decoder still holds shown too (a one-frame H.264 clip has its only frame here)
					avcodec_send_packet(dec, nullptr);
					while (!stop && avcodec_receive_frame(dec, fr) == 0) if (!show(fr)) break;
					if (failed) break;
					if (still || loopFrames <= 1)
					{
						nextDueMs = -1;	// a single picture: shown, nothing more to decode (nextFrameMs() -1: no wakes)
						while (!stop) std::this_thread::sleep_for(std::chrono::milliseconds(100));
						break;
					}
					avcodec_flush_buffers(dec);
					if (av_seek_frame(...) < 0) { fail(); break; }	// (as now)
					loopFrames = 0;
					nextLoopAt = lastDue + frameMs;	// the loop's first frame one frame after the last one shown
					firstPts = -1;
					continue;
				}
			...
					if (firstPts < 0) { firstPts = pts; start = nextLoopAt >= 0 ? nextLoopAt : monoNowMs(); nextLoopAt = -1; }
```
This needs no hardware. Re-run the harness on all four files and `ui/tests/run.sh`.

### CORE-03: CONFIRMED (medium; crash reproduced, fix verified)

Reproduced under headless sway:
1. Start the menu.
2. `swaymsg output HEADLESS-2 disable`.
3. Launch a game through `/run/banana/launch`. With no emulator installed it exits at once, and the windows are
   reopened.

The re-open logs `screen 1 on display 0 ..., 1920x1080`, and banana-ui then dies with SIGSEGV (status 139). With
`lockGeometry()` applied as the review writes it (after `screensFor` in both `open()` and `openSdl()`), the same run
logs `the screens came back as 1920x1080/1920x1080: kept at 1920x1080/1240x1080`, stays up and draws.

The fix is correct as written. The RG DS is unaffected: its geometry never changes, so the lock is a no-op there.
Corrections:
- The bullet saying "BANANA_CANVAS or BANANA_STAGE could change between runs" doesn't apply. The environment is fixed
  for the life of the process, so drop it.
- Put the log line in kms.cpp, not in the header (kms.h has no `<cstdio>`).

Side finding, same run, worth fixing with it (low): `openSdl()` maps SDL displays to sway names by matching `rect`
against `GET_OUTPUTS`, and that list includes disabled outputs. After the disable, the remaining display was named
`HEADLESS-2`, the disabled one. The window check then tried every 3 s to "move" both windows to the disabled output
(`screen 1's window was shown on HEADLESS-1: back to HEADLESS-2`, repeated). Fix: in the `swayName` loop, skip outputs
with `!o->flag("active")`.

### CORE-04: DOWNGRADE (low)

The code reading is right:
- `open()` returns with `masterAtOpen=false` after 1 s.
- `blank()` and `present()`'s `drmModeSetCrtc` failures are unchecked.
- Nothing calls `restore()` later.

Two things make the claim weaker:
- The trigger is speculative. `run-wayland` waits for its sway (`wait $SP` in a loop), and no launcher in the tree was
  found that leaves a DRM-master child behind its `sh` for more than 1 s. The Thor's ROCKNIX image uses SDL, so this
  path doesn't apply there.
- "Black until a button press" is overstated for the top screen. The next minute's clock damage makes `present()` fail
  its flip, call `drmSetMaster` (which now succeeds) and `drmModeSetCrtc` the buffer. The top screen therefore
  recovers within 60 s when the theme draws a clock. The bottom screen stays stale until a press.

The proposed fix is correct and safe. `drmSetMaster` on an fd that is already master returns 0, and a non-master
`SetCrtc` failure retries only once, because `retake()` clears `lost` before `restore()`. Keep it as a low-priority
hardening, to be checked in QEMU as the review describes.

### CORE-05: CONFIRMED-WITH-CORRECTED-FIX (medium)

Reproduced with a pipe-fed type-B device (edt-ft5x06's sequence including pointer emulation) through the real
`Input::read`:
```
as is:  DOWN 100,100 / MOVE 500,500 / MOVE 520,500 / UP 520,500      (A's later move and lift: nothing)
fixed:  DOWN 100,100 / MOVE 120,100 / UP 120,100
```
The review's fix works. It has one hole: the kernel drops an `ABS_MT_POSITION_*` value that equals that slot's last
value, and it does this per slot. When a new primary contact starts in a slot at the same position that slot last had,
no position is sent, and `dv->x/y` keeps the previous primary's point, which may come from another slot. The fix is a
per-slot cache, seeded at open with `EVIOCGMTSLOTS`. With it, a retouch in slot 1 came out at slot 1's last point
(`DOWN 520,500`).

```diff
--- ui/src/input.h  (Dev)
+			bool mt = false; int slot = 0, primary = -1;
+			int sx[16] = {}, sy[16] = {};	// (each slot's last position: the kernel sends none that didn't change)
--- ui/src/input.cpp open(), in `if (mt || st)`
+				dv.mt = mt;
+				if (mt)
+				{
+					input_absinfo si = {};
+					if (ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &si) == 0) dv.slot = si.value;
+					struct { uint32_t code; int32_t v[16]; } q;
+					q.code = ABS_MT_POSITION_X; if (ioctl(fd, EVIOCGMTSLOTS(sizeof q), &q) == 0) for (int k = 0; k < 16; k++) dv.sx[k] = q.v[k];
+					q.code = ABS_MT_POSITION_Y; if (ioctl(fd, EVIOCGMTSLOTS(sizeof q), &q) == 0) for (int k = 0; k < 16; k++) dv.sy[k] = q.v[k];
+				}
--- ui/src/input.cpp read(), first thing inside `if (dv->touch) {`
+					if (dv->mt && e.type == EV_ABS)
+					{
+						const bool inSlot = dv->slot >= 0 && dv->slot < 16;
+						if (e.code == ABS_MT_SLOT) { dv->slot = e.value; continue; }
+						if (e.code == ABS_MT_TRACKING_ID)
+						{
+							if (e.value >= 0 && dv->primary < 0)
+							{
+								dv->primary = dv->slot; dv->down = true;
+								if (inSlot) { dv->x = dv->sx[dv->slot]; dv->y = dv->sy[dv->slot]; dv->moved = true; }
+							}
+							else if (e.value < 0 && dv->slot == dv->primary) { dv->primary = -1; dv->down = false; }
+							continue;
+						}
+						if (e.code == ABS_MT_POSITION_X || e.code == ABS_MT_POSITION_Y)
+						{
+							const bool x = e.code == ABS_MT_POSITION_X;
+							if (inSlot) (x ? dv->sx : dv->sy)[dv->slot] = e.value;
+							if (dv->slot == dv->primary) { (x ? dv->x : dv->y) = e.value; dv->moved = true; }
+							continue;
+						}
+						if (e.code == ABS_X || e.code == ABS_Y) continue;	// (pointer emulation: the oldest contact)
+					}
+					if (dv->mt && e.type == EV_KEY && e.code == BTN_TOUCH) continue;	// (down comes from the slots)
```
Single-touch and pointer devices take the existing path unchanged. The RG DS's touchscreen is also type B and gets
the same fix. Add the sequence above to `ui/tests/input-test.cpp`: `Input::Dev` is private, so either add a test hook
or build the test with `-Dprivate=public`, as the harness did.

### CORE-06: CONFIRMED-WITH-CORRECTED-FIX (low)

Reproduced with the real `complink.cpp` and `bcomp.c`:
- As is, after the big line: `waiting 0, req_seq 0`.
- After three more sends: still `0/0`, and `queued` keeps growing (141 bytes).

With the fix: `waiting 1, req_seq 1`, and the 4-byte read is sent. One correction: the companion re-sends its
requests every tick, so the new `fprintf` would flood banana-ui.log. Log it once.
```cpp
				else if (n > BCOMP_DATA_SIZE)
				{
					static bool said = false;	// (the companion asks again every tick)
					if (!said) { said = true; fprintf(stderr, "banana-ui: companion: a read of %lu bytes is too big for the export: dropped\n", n); }
				}
				else if (n > 0) break;	// the next set
```
The queue cap in `send()` is fine as proposed.

### CORE-07: CONFIRMED (low; fix acceptable, two corrections)

On KMS, the 5 s Bshare look bounds `timeout`. `poll` returns 0, and `n == 0 && !want` sets `dirty`, which runs
`ui->render()`. This doesn't apply under SDL, where the pump fd always wakes the loop with `n > 0`.

Corrections to the claim:
- `present()` with no damage `continue`s both screens and issues no ioctl. The cost is the draw-list build only, and
  the review's Verify step ("no `DRM_IOCTL_*`") already passes today. Measure with the `fstat` render counter or CPU
  time instead.
- The minute tick, the saver, `roms.due`, `resumeLater` and key repeat all set `dirty` themselves at the top of the
  loop. Only `ui/settingsView.nextWake()`, `low.until`, `bsNotice.until`, `fetchNotice.until` and `osdUntil` need
  the poll-timeout redraw.

So `drawAt` only needs those five deadlines, though including more is harmless. Keep the 5 s look, because nothing
else wakes the KMS menu for Bshare.

### CORE-08: CONFIRMED-WITH-CORRECTED-FIX (low; needs hardware)

`ClockBoost` touches only `policy0`. Option (b), the review's preferred one, does not work on these kernels:
`# CONFIG_UCLAMP_TASK is not set` in both `buildroot/board/thor/linux-rocknix.config:175` and
`buildroot/board/rgds/linux-rocknix.config:168`, so `sched_setattr` with `SCHED_FLAG_UTIL_CLAMP_MIN` fails with
EOPNOTSUPP. The snippet also lacks `SCHED_FLAG_KEEP_ALL`, so it would reset the thread's policy and nice value.

Use option (a). Read `getConfValue("/etc/banana/hw.conf", "HW_UI_CPUFREQ_POLICY", "policy0")`, the same way
`HW_HOME` is read, and accept a space-separated list. Set `HW_UI_CPUFREQ_POLICY=policy3` in both
`system/rootfs/etc/banana/hw/thor.conf` and `rocknix/packages/ui/banana-frontend/sources/hw-thor.conf`. The default
keeps the RG DS as it is. Whether the gain is real depends on EAS placement on SM8550: measure it as the review
says, and keep `policy0` if the late-frame rate gets worse.

### CORE-09: CONFIRMED (low, a nit)

`vopIrqs()` scans `/proc/interrupts` every 10 s and after every game. It does this under SDL too, because the main
loop doesn't check `disp.compositor()`. On the Thor it always returns -1. The cached-miss fix is safe: on the RG DS
the VOP IRQ exists before the display can open, and no test fakes `/proc/interrupts`. An equally simple alternative is
to skip the look when `disp.compositor()`.

### CORE-10: part 1 CONFIRMED (low); part 2 DOWNGRADE (hardening, nit)

Part 1 is right. `bovl_touch_push` writes `touch[h % 64]` before publishing `head = h + 1`. With `head - tail == 64`,
the reader copies the slot being written, and the recheck `> 64` doesn't catch it. The `>= BOVL_TOUCHES` /
`BOVL_TOUCHES - 1` fix is correct: 65 pushes give the newest 63 with `lost = 2`, and a write during the copy then
shows up as `head - tail >= 64`.

Part 2 is defence against a buggy BananaDS, which is the project's own emulator running as the same user. It is not
a trust boundary. A new C-API `bovl_geom` is more than this needs. If it is done at all, `nds/overlay.cpp` already
keeps `W` and `H`: snapshot `stride`, `slot_off`, `slot_size` and `total_size` right after `bovl_create`, skip the
paint when the header differs, and `munmap` the snapshot size.

### CORE-11: CONFIRMED (low; hardware-dependent)

The shim matches only `/dev/dri/card0` for a single-panel lease, while `Display::open()` takes whichever card has the
panels. The Thor config has `CONFIG_DRM_SIMPLEDRM=y` and `CONFIG_SYSFB=y`, so `card1` is possible, though not
certain: msm removes simpledrm before it registers. The ROCKNIX image is SDL and uses no leases, so this applies only
to the Buildroot Thor image.

The review's exact-path fix (`BANANA_DRM_CARD` from `disp.device()`) is the right one. Don't "simplify" it to match
any `/dev/dri/card*` in single-panel mode: on the RG DS panfrost is its own DRM device, and a GPU open of it would get
the lease. `sdl2/0001-banana-panels.patch` hardcodes `card0` too, and should get the same variable.

---

## ui/tests/run.sh

The suite was run against the unmodified SDL=1 VIDEO=1 build, from a scratch copy of `ui/` that had `system`, `rocknix`,
`buildroot` and `tools` linked beside it. It took 7m41s and exited 1. None of the failures is in the code under review,
and every other test passed. The failures, grouped by cause:

- **Caused by the scratch layout**: all 19 of the `rocknix thor:` lines. `tools/rocknix-banana.sh` does `cd ../ui`,
  and the copy was named `ui-sdl`. For the same reason, the home and game-panel sway tests skipped themselves.
- **Caused by the harness on this host**: `thor-saver: ... logos don't move` and `menu didn't come back`.
  ImageMagick 6.9.12 prints `compare -metric AE` in scientific notation (`1.04842e+06`), and
  the copy's `cut -d. -f1` turned that into 1. The images really differ by about 1M pixels.
  Commit `3f0743e` fixed this while the verification was running.
- **Caused by the network**: `ota: nodns`, because the host can't reach GitHub.
- **Not root-caused, and outside this area**:
  - The setup flow and setup update at both sizes: the box-art slide offers only `Next`, not `Fetch art for new games`.
  - `the recorder: no 'settings closed'`.

  Both look like scraper or timing behaviour, not display code. They should be re-checked on CI before anyone blames
  a CORE fix.

The sway-based findings (CORE-01, CORE-03) were checked with the dedicated scripts described above.

## Summary

| ID | Review severity | Verdict | Notes |
|----|-----------------|---------|-------|
| CORE-01 | high | CONFIRMED-WITH-CORRECTED-FIX | Reproduced: 21 Hz to 1 Hz, IPC 7 to 0, CPU 38 to 0 ticks. Gate recovery on sway events, not only on the menu's own events |
| CORE-02 | medium | CONFIRMED-WITH-CORRECTED-FIX | Reproduced the 100% spin. The drain also discards frames (a one-frame H.264 never shows); cover-art spin not reproduced |
| CORE-03 | medium | CONFIRMED | SIGSEGV reproduced and fixed by lockGeometry. Side finding: disabled sway outputs matched by name |
| CORE-04 | medium | DOWNGRADE (low) | No known trigger; the top screen recovers at the next clock tick. Fix is fine |
| CORE-05 | medium | CONFIRMED-WITH-CORRECTED-FIX | Reproduced. Add per-slot position cache (EVIOCGMTSLOTS) |
| CORE-06 | low | CONFIRMED-WITH-CORRECTED-FIX | Reproduced and fixed. Log the drop once |
| CORE-07 | low | CONFIRMED | No ioctls today (render only); five deadlines are enough |
| CORE-08 | low | CONFIRMED-WITH-CORRECTED-FIX | uclamp is off in both kernels: use the hw.conf policy list |
| CORE-09 | low | CONFIRMED | Nit |
| CORE-10 | low | CONFIRMED (part 1) / DOWNGRADE (part 2) | Part 2 is hardening, simpler in overlay.cpp |
| CORE-11 | low | CONFIRMED | Keep the exact-path fix; matching any card breaks the RG DS |
