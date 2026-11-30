# Review 01: banana-ui core (AREA CORE)

Scope: `ui/src` main.cpp (display, input, game hand-off and main-loop parts), kms.cpp/kms.h, kms_sdl.cpp, input.cpp,
video.cpp, panelfit.cpp, damage.h, pool.h, leaseshim.c, bcomp.c/.h, complink.cpp, bovl.c/.h, vkbd.cpp, recorder.cpp,
plus a skim of soft.cpp, splash.cpp, arrival.cpp and gamecomp.cpp.

How the findings were checked:
- All of them come from reading the code. Line numbers are from the tree at the time of this review.
- CORE-06 was reproduced with a small host harness that links `complink.cpp` and `bcomp.c`. Its output is shown in that finding.
- The rotated blit was timed on the host: 3.5 ms for a 1920x1080 panel turned 90 degrees, against 0.66 ms upright. It
  isn't reported as a finding.
- The SDL and FFmpeg builds could not be compiled here, because the host has no SDL2 or libav* development packages.
  CORE-01 and CORE-02 are therefore based on the code alone.

Note: the Thor's ROCKNIX image runs banana-ui with `BANANA_DISPLAY=sdl` under sway
(`rocknix/packages/ui/banana-frontend/sources/start_banana.sh:165`). Because of that, kms_sdl.cpp is the Thor's main
display path, and the KMS path is used by the Buildroot Thor image and the RG DS.

---

### CORE-01: Under sway (the Thor's ROCKNIX image) an idle menu never sleeps: it wakes 20 times a second, redraws both screens in full every 3 s, and queries sway's whole tree every 3 s
- Severity: high (battery on the Thor's main image)
- Location: ui/src/kms_sdl.cpp:49-57 (`sdlArm`), ui/src/kms_sdl.cpp:437-471 (`handleSdl`), ui/src/main.cpp:4582
- Problem: There are three separate costs while the menu sits idle.
  1. `sdlArm()` always sets a 50 ms `it_interval` on the timerfd. That timerfd is `pollFd()`, so the main loop wakes
     20 times a second forever. Each wake runs a whole loop pass: `ui->update`, `rearrange`, `bsNotice.check` (which reads three
     files once a second) and the rest.
  2. `handleSdl()` sets `exposed = true` once nothing has been presented for 3 s (line 440). On that, the main loop does
     `be.invalidate(); dirty = true;` (main.cpp:4582), which means a full software render of both screens
     (1920x1080 + 1240x1080). That is followed by `SDL_UpdateWindowSurfaceRects` of everything, so sway composites
     both outputs. `sdlDue` is reset by that present, so 3 s later the same thing happens again, indefinitely.
  3. Every 3 s, `swayTree()` (lines 446-452) asks sway for its full tree as JSON (`GET_TREE`) and parses it, whether or
     not anything happened.

  Result: an idle Thor menu (ROCKNIX image) keeps a CPU core waking at 20 Hz, does a full-frame render and composite
  every 3 s, and makes sway serialize its tree every 3 s. The panels can't sit idle. This drains the battery on the
  menu and also while the screensaver is off.
- Evidence:
  ```cpp
  its.it_interval.tv_nsec = 50 * 1000000L;                                    // kms_sdl.cpp:53
  if (!pending && sdlDue > 0 && monoNs() - sdlDue > 3000000000LL) { exposed = true; sdlDue = monoNs(); }   // :440
  if (monoNs() - windowsCheckedAt > 3000000000LL) { ... swayTree() ... }       // :447-452
  if (disp.compositor()) { if (disp.takeExposed()) { be.invalidate(); dirty = true; } }   // main.cpp:4582
  ```
- Fix: there are three parts.
  1. Make the idle pump slow, and pace frames with one-shot timers:
     ```cpp
     void Display::sdlArm(int64_t at)
     {
         if (sdlTimer < 0) return;
         itimerspec its = {};
         // idle: SDL's events (an exposure, a resize, sway's pings) pumped once a second; a pending present's refresh exact
         its.it_interval.tv_sec = 1;
         const int64_t t = at > 0 ? at : monoNs() + 1000000000LL;
         its.it_value.tv_sec = t / 1000000000; its.it_value.tv_nsec = t % 1000000000;
         timerfd_settime(sdlTimer, TFD_TIMER_ABSTIME, &its, nullptr);
     }
     ```
     A better long-term option is to also poll SDL's Wayland fd. Get it with `SDL_GetWindowWMInfo` (`info.info.wl.display`) and
     `wl_display_get_fd`, expose it through a second `Display::pollFds()`, and call `SDL_PumpEvents()` when it is readable.
     Then the 1 s pump only covers missed cases.
  2. Limit the recovery work (the 3 s "lost picture" re-expose and the window check) to a time window after the events
     that cause the problem. Add a member `int64_t sdlRecoverUntil = 0;` and set it to `monoNs() + 15e9` in `openSdl`,
     `giveBackSdl`, `sheetCloseSdl` and `closeSdl`'s caller path (after a game). In `handleSdl`, run the line-440 re-expose
     and the line-447 window check only while `monoNs() < sdlRecoverUntil`. For the re-expose, commit the existing
     surfaces again instead of invalidating the backend:
     ```cpp
     if (!pending && sdlDue > 0 && monoNs() < sdlRecoverUntil && monoNs() - sdlDue > 3000000000LL)
     {
         for (int s = 0; s < 2; s++) if (sdlWin[s]) SDL_UpdateWindowSurface(W_(sdlWin[s]));	// (the same pixels again: no render)
         sdlDue = monoNs();
     }
     ```
     When the window check actually moves a window (the `swayRun(... move ...)` branch), set `exposed = true` there, so a
     full redraw happens only when something really changed.
  3. Optional: subscribe to sway's `output` and `workspace` events (IPC type 2) on a persistent socket. That gives a real
     trigger instead of the time window.
- Verify: On the Thor (ROCKNIX image), leave the menu idle for 60 s on the home screen. Run
  `perf stat -e 'syscalls:sys_enter_poll' -p $(pidof banana-ui) -- sleep 30`, or count `/proc/$(pidof banana-ui)/schedstat`
  wakeups: they should drop from about 600 per 30 s to about 30. `top` should show banana-ui and sway near 0% CPU. Also
  check that the windows still come back after a game that switches VT (BananaDS) and after a lid close and open. The
  host check is `rocknix/tests/home-sway.sh` and `ui/tests/sway-test.sh` with `make -C ui host SDL=1`.
- Needs hardware: yes (for the battery measurement); the code change can be tested under headless sway on the host

### CORE-02: A theme video that has one frame, is a cover picture, or hits a read error makes the decoder thread spin a core at 100% and redraw the menu continuously
- Severity: medium
- Location: ui/src/video.cpp:116-127, ui/src/video.cpp:162-170
- Problem: When `av_read_frame` fails, the code treats it as end of file. It seeks back to the start and sets
  `start = -1; firstPts = -1`. The first frame after the seek therefore gets `due = start + 0 = now`, so it is published
  at once with no wait.
  - With a one-frame clip, or a still picture muxed as video, the loop is: read frame, decode, scale, publish,
    hit EOF, seek, and again. Nothing sleeps.
  - The same happens when the best stream is an `AV_DISPOSITION_ATTACHED_PIC`, because seeking re-queues the attached
    picture.
  - It also happens on any persistent non-EOF read error (a truncated file, an I/O error on the card), where the seek
    succeeds and the read fails again.
  - Every pass increments `frameSerial`, so the main thread also takes a new background frame and redraws on every
    wake.

  Normal clips have a smaller problem: at each loop point the last frame is replaced immediately by the first frame,
  with no wait for the last frame's duration.
- Evidence:
  ```cpp
  if (r < 0) { ... av_seek_frame(...); start = -1; firstPts = -1; continue; }   // :117-127, no sleep, any error
  if (firstPts < 0) { firstPts = pts; start = monoNowMs(); }                     // :164 -> due == now
  ```
- Fix (in `run()`):
  ```cpp
  const bool still = st->disposition & AV_DISPOSITION_ATTACHED_PIC;
  const AVRational fr = st->avg_frame_rate.num > 0 ? st->avg_frame_rate : AVRational{ 30, 1 };
  const int64_t frameMs = std::max<int64_t>(10, (int64_t)(1000 * av_q2d(av_inv_q(fr))));
  int loopFrames = 0, readErrs = 0;
  int64_t nextLoopAt = -1;     // the next loop's first frame: one frame after the last one shown
  int64_t lastDue = 0;
  ...
  int r = av_read_frame(fmt, pkt);
  if (r < 0)
  {
      if (r != AVERROR_EOF && ++readErrs < 20) { std::this_thread::sleep_for(std::chrono::milliseconds(50)); continue; }
      if (r != AVERROR_EOF) { fail(); break; }
      // (drain as now)
      if (still || loopFrames <= 1)
      {
          // a single picture: shown, nothing more to decode
          nextDueMs = -1;
          while (!stop) std::this_thread::sleep_for(std::chrono::milliseconds(100));
          break;
      }
      loopFrames = 0;
      nextLoopAt = lastDue + frameMs;
      ... seek as now ...
      firstPts = -1;
      continue;
  }
  readErrs = 0;
  ...
  if (firstPts < 0) { firstPts = pts; start = nextLoopAt >= 0 ? nextLoopAt : monoNowMs(); nextLoopAt = -1; }
  ...
  lastDue = due; loopFrames++;
  ```
  Check that `nextFrameMs()` returns -1 for the still case. It does, because `nextDueMs = -1` is set before the idle
  wait.
- Verify: Make a one-frame video with `ffmpeg -f lavfi -i color=red:s=320x240 -frames:v 1 one.mp4`, set it as a theme's
  `video` element on a `VIDEO=1` build, and check that `top` shows banana-ui near 0% CPU. A 2 s clip should still loop
  smoothly. A truncated file (`head -c 20000 clip.mp4 > bad.mp4`) should end with the video failing, not spinning.
- Needs hardware: no (needs a host with FFmpeg dev packages)

### CORE-03: The screens' sizes are recomputed on every `Display::open()`, but `SoftBackend` keeps the sizes from the first open, so a changed geometry makes `blit` read past the canvas
- Severity: medium (memory safety; the trigger depends on the hardware)
- Location: ui/src/main.cpp:2685 (the only `be.setScreens`), ui/src/main.cpp:4070, ui/src/main.cpp:4220 (re-opens);
  ui/src/kms.cpp:261/275/282, ui/src/kms_sdl.cpp:194-196; ui/src/panelfit.cpp:119
- Problem: `open()` and `openSdl()` call `canvasFor()` and `screensFor()` again each time, from whatever the panels or
  outputs report at that moment. The backend's buffers (`scr[s]`, `screenWidth(s) * screenHeight(s)` words) are sized
  only once, at start-up. `present()` then calls `p[s].fit.blit(screens[s], ...)` with `lw = disp.screenWidth(s)`, and
  reads `canvas[cy * lw + cx]`. If a re-open (after every game, or `dispRetryAt`) produces a larger screen than at
  start-up, this reads beyond `be.scr[s]` and can crash or show garbage.

  How this could happen:
  - Under SDL, the bottom output can be missing when the windows are reopened after a game that took the VT or
    turned the output off. Then `n == 1` and `bi = ti`, so screen 1 gets the top's 1920x1080 against a 1240x1080
    buffer.
  - A first open could have caught a window before sway had made it fullscreen, so the sizes were wrong from the start.
  - `BANANA_CANVAS` or `BANANA_STAGE` could change between runs.

  Touch mapping (`openInput`) uses the new fit, while drawing uses the old stage, so touches also land in the wrong
  place.
- Evidence: `be.setScreens(...)` appears only at main.cpp:2685. Nothing after `disp.open()` at 4070 or 4220 compares
  `disp.screenWidth(s)` with `be.screenWidth(s)`.
- Fix: Fix the canvas geometry for the life of the process inside `Display`. Only the panel fit may change.
  - kms.h (private):
    ```cpp
    bool geomSet = false; int gW = 0, gH = 0, gCW[2] = {0,0}, gCH[2] = {0,0};
    void lockGeometry() { if (!geomSet) { geomSet = true; gW = W; gH = H; for (int s=0;s<2;s++){ gCW[s]=CW[s]; gCH[s]=CH[s]; } }
                          else { W = gW; H = gH; for (int s=0;s<2;s++){ CW[s]=gCW[s]; CH[s]=gCH[s]; } } }
    ```
  - kms.cpp `open()`: call `lockGeometry();` right after `screensFor(uw, uh);` (before the `p[s].fit.set(...)` loop).
  - kms_sdl.cpp `openSdl()`: call it right after `screensFor(pw, ph);` (before `p[s].fit.set`).

  `PanelFit::set(lw, lh, pw, ph, rot)` already handles any panel size, so the old canvas is just fitted to the new
  panel. Also add a guard in `Display::present()` and `presentSdl()`:
  `if (screenWidth(s) * screenHeight(s) == 0) continue;`. Log once when a re-open's geometry differs from the locked
  one, so it shows up in `banana-ui.log`.
- Verify: On the host, run `BANANA_DISPLAY=sdl` under headless sway (`ui/tests/sway-test.sh`). Disable the second
  headless output (`swaymsg output HEADLESS-2 disable`), launch and quit a game through `/run/banana/launch`, and check
  that there is no crash under ASan (`make -C ui host SDL=1 CXXFLAGS='-O1 -g -fsanitize=address'`). On the Thor,
  `banana-ui.log` should show no geometry-change line after normal games.
- Needs hardware: no (to reproduce under sway on the host); yes (to see whether the Thor ever triggers it)

### CORE-04: After a game, if another program still holds DRM master, the menu's frames are dropped silently and nothing retries, so the panels stay black until a button is pressed
- Severity: medium
- Location: ui/src/kms.cpp:536-546 (`present`), ui/src/kms.cpp:399-416 (`blank`), ui/src/kms.cpp:265-266, ui/src/main.cpp:4070-4072
- Problem: In the non-lease path (every game on the RG DS, and on the Thor with `home_switch=off`), the game's processes
  may still hold master for a moment after the `sh` that banana-ui waits on has exited. Examples are a compositor
  winding down, or a launcher's background child. In that window:
  - `open()` waits at most 1 s and returns success with `masterAtOpen=false`.
  - `blank()`'s `drmSetMaster` and `drmModeSetCrtc` fail without any check.
  - In `present()`, `drmModePageFlip` fails, `drmSetMaster` fails again, `drmModeSetCrtc` fails (`failedSets++`), and
    `pn.front = back` is set anyway.

  The game's framebuffers go away with its fd, so the CRTCs end up off or black. Once the iris animation has finished,
  the menu is idle and presents nothing more. When the master does become free, nothing calls `restore()`, so the
  panels stay black or stale until a button press causes damage. The buffers themselves are correct: `blit` writes
  them whether or not the flip worked. Only the "put them up again" step is missing. The code's own comment at
  kms.cpp:538-541 describes this same class of freeze (2026-10-27).
- Evidence:
  ```cpp
  failedFlips++;
  drmSetMaster(fd);
  if (drmModeSetCrtc(fd, pn.crtc, bf.fb, ...) != 0) failedSets++;   // no record that the panel isn't showing us
  pn.front = back;
  ```
- Fix:
  - kms.h: add `bool lost = false;` and the public methods
    ```cpp
    bool lostMaster() const { return lost; }
    // the master taken again and the current buffers put up; false while another program still holds it
    bool retake() { if (!lost || fd < 0 || sdl) return true; if (drmSetMaster(fd) != 0) return false; lost = false; restore(); return true; }
    ```
  - kms.cpp `present()` else-branch: `if (drmModeSetCrtc(...) != 0) { failedSets++; lost = true; }`.
  - kms.cpp `blank()`: `if (drmModeSetCrtc(...) != 0) lost = true;`.
  - kms.cpp `open()`: after the master loop, `lost = !masterAtOpen && !handOver;`.
  - kms.cpp `close()`: `lost = false;`.
  - main.cpp main loop, before the timeout computation:
    ```cpp
    if (disp.isOpen() && disp.lostMaster())
    {
        if (disp.retake()) { logf("panels: the display's master taken back"); dirty = true; }
        else { /* looked at again in 100 ms */ }
    }
    ```
    In the timeout computation, add:
    `if (disp.isOpen() && disp.lostMaster() && (timeout < 0 || timeout > 100)) timeout = 100;`.
- Verify: On the host or QEMU (`tools/qemu-boot.sh`, virtio GPU), start a game that keeps a child holding
  `/dev/dri/card0` as master for 2 s after its launcher exits. A test launcher can do
  `(python3 -c 'import os,time,fcntl;f=os.open("/dev/dri/card0",os.O_RDWR);time.sleep(2)' &)`. After it quits, the menu
  must appear within about 100 ms of the holder exiting, with no key press, and the log must show the "taken back"
  line. On the RG DS, check games that run through run-wayland.
- Needs hardware: no (QEMU); worth a check on the RG DS

### CORE-05: Multitouch slots are ignored: a second finger moves the touch, and lifting either finger releases it while one is still down
- Severity: medium (Thor: the bottom panel sits right under the thumbs)
- Location: ui/src/input.cpp:303-343
- Problem: For a type-B multitouch screen (edt-ft5x06 on the Thor, and the RG DS's), the code takes
  `ABS_MT_POSITION_X/Y` from whatever slot is current, ignores `ABS_MT_SLOT`, and sets `down = false` on
  `ABS_MT_TRACKING_ID == -1` from any slot. Two failure cases:
  - Thumb A is held on a list and thumb B touches elsewhere. B's coordinates overwrite `dv->x/y`, so the drag jumps to B.
  - B lifts first. `down` becomes false and a `TOUCH_UP` is sent at B's position while A is still down. BTN_TOUCH
    stays 1 and sends no event, so A's further movement is ignored until A lifts and touches again.

  The result is stray taps, which can activate a button where the second finger was.
- Evidence:
  ```cpp
  if (e.type == EV_ABS && (e.code == ABS_MT_POSITION_X || e.code == ABS_X)) { dv->x = e.value; ... }
  else if (e.type == EV_ABS && e.code == ABS_MT_TRACKING_ID && e.value < 0) dv->down = false;
  ```
- Fix: Follow only the first contact.
  - input.h `Dev`: add `bool mt = false; int slot = 0, primary = -1;`.
  - input.cpp `open()`: set `dv.mt = mt;`. For mt devices, read the current slot:
    `input_absinfo si = {}; if (ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &si) == 0) dv.slot = si.value;`.
  - input.cpp `read()`, touch branch:
    ```cpp
    if (dv->mt)
    {
        if (e.type == EV_ABS && e.code == ABS_MT_SLOT) { dv->slot = e.value; continue; }
        if (e.type == EV_ABS && e.code == ABS_MT_TRACKING_ID)
        {
            if (e.value >= 0 && dv->primary < 0) { dv->primary = dv->slot; dv->down = true; }
            else if (e.value < 0 && dv->slot == dv->primary) { dv->primary = -1; dv->down = false; }
            continue;
        }
        if (e.type == EV_ABS && e.code == ABS_MT_POSITION_X) { if (dv->slot == dv->primary) { dv->x = e.value; dv->moved = true; } continue; }
        if (e.type == EV_ABS && e.code == ABS_MT_POSITION_Y) { if (dv->slot == dv->primary) { dv->y = e.value; dv->moved = true; } continue; }
        if (e.type == EV_ABS && (e.code == ABS_X || e.code == ABS_Y)) continue;   // (pointer emulation follows the oldest contact)
        if (e.type == EV_KEY && e.code == BTN_TOUCH) continue;                     // (down comes from the slot)
    }
    // then the existing single-touch handling and the SYN_REPORT block, unchanged
    ```
    The `ABS_X/ABS_Y` initial-position logic in `open()` stays as it is.
- Verify: Add a unit test to `ui/tests/input-test.cpp`. Feed a FIFO device (`BANANA_INPUT_FIFO` can be extended
  with a `touch` flag) the sequence: slot0 down at (100,100), slot1 down at (500,500), slot1 move, slot1 up, slot0 move
  to (120,100), slot0 up. Expect one DOWN at 100,100, one MOVE to 120,100 and one UP, and nothing at 500,500. On the
  Thor, put a thumb on the bottom screen's edge and tap a tile with the other thumb: the tile should not activate.
- Needs hardware: no (unit test); yes (final check)

### CORE-06: CompLink wedges for good on a request larger than the data area, and its queue then grows without limit
- Severity: low (no current companion asks for more than 4 KB per read, but definitions are user-written JSON)
- Location: ui/src/complink.cpp:60-69
- Problem: In `flush()`, a `READ_CORE_MEMORY a n` line with `n > BCOMP_DATA_SIZE` (about 1 MB) and `total == 0`
  `break`s without consuming the line. `queued.erase(0, at)` then removes nothing. Every later `send()` appends to
  `queued`, `flush()` stops on the same first line, `nSent` stays 0, and no request ever goes out again. Meanwhile
  `send()` keeps returning `true`, so the caller (`gamePanel`, main.cpp:3500) never falls back to RetroArch's pipe, and
  `queued` grows each tick for the rest of the game.
- Evidence (host harness linking complink.cpp and bcomp.c, with `attach_seq` forced to 1):
  ```
  send("READ_CORE_MEMORY 2000000 2000000\nREAD_CORE_MEMORY 3000000 4\n")
  waiting after big line: 0, req_seq 0
  waiting after more: 0, req_seq 0          <- three more small sends: nothing ever sent
  ```
- Fix:
  ```cpp
  if (n > 0 && total + n <= BCOMP_DATA_SIZE) { sent[nSent++] = { (uint32_t)a, (uint32_t)n }; total += n; }
  else if (n > BCOMP_DATA_SIZE) { /* can never fit a set: dropped */ fprintf(stderr, "banana-ui: companion: a read of %lu bytes is too big for the export\n", n); }
  else if (n > 0) break;	// the next set
  ```
  Also, in `send()`, cap the queue: `if (queued.size() > 256 * 1024) queued.clear();`.
- Verify: Rebuild the harness above (or add the case to `ui/tests/companions`/`gamecomp-test.cpp`). After a too-big
  line, `waiting()` should be 1 and `req_seq` 1, with the 4-byte read sent.
- Needs hardware: no

### CORE-07: The KMS menu also wakes and re-renders when idle: a forced 5 s timeout, and every poll timeout marks the frame dirty
- Severity: low
- Location: ui/src/main.cpp:4475-4479, ui/src/main.cpp:4497
- Problem: The timeout is capped at `bsNotice.lookedAt + 5000 - now`. When `poll()` returns 0, `n == 0 && !want`
  sets `dirty = true`, so every 5 s the idle menu runs a full `ui->render()` (draw-list compare) and a `present()`. The
  same applies to deadlines that need no redraw, such as `boost.wake`, `roms.due` and the 500 ms `resumeLater` poll.
  The Bshare look only needs `bsNotice.check()`, which already runs at the top of the loop.
- Fix: Mark the frame dirty only when a deadline that needs drawing has expired. Compute `double drawAt`, the minimum
  of the absolute deadlines for `ui->nextWake()` / `settingsView.nextWake()`, the minute tick, the saver, `low.until`,
  `bsNotice.until`, `fetchNotice.until` and `osdUntil`. Then replace line 4497 with
  ```cpp
  if (n == 0 && !want && drawAt > 0 && nowMs() + 1 >= drawAt) dirty = true;
  ```
  Also, when Bshare isn't running (no `/run/banana/bshare-*` files), drop the 5 s cap, or raise it to 30 s.
- Verify: Run `strace -c -p $(pidof banana-ui)` for 60 s on an idle home screen: there should be no `DRM_IOCTL_*` and
  about one `poll` return per minute instead of 12. The clock still has to tick each minute.
- Needs hardware: no (QEMU)

### CORE-08: The clock boost raises only `policy0`, which on the Thor is the A510 little cluster
- Severity: low (Thor performance and battery)
- Location: ui/src/main.cpp:2382-2402
- Problem: `ClockBoost` writes `scaling_min_freq = scaling_max_freq` on `/sys/devices/system/cpu/cpufreq/policy0`
  only. On the RG DS (RK3566, one cluster) that covers every core. On SM8550, `policy0` is cpu0-2 (A510), and
  policy3 and policy7 are the A715 and X3 cores. The `Pool` threads and the main thread are free to run on the big
  cores, which stay on schedutil and are not boosted, while the little cores are pinned at their maximum during
  animations, using power for no gain.
- Fix: Boost the policy (or policies) that the render threads run on. Either:
  - (a) read `HW_UI_CPUFREQ_POLICY` from `/etc/banana/hw.conf` (Thor: `policy3`; default `policy0`), or
  - (b) preferably, stop touching min_freq and set a utilisation clamp on the menu's threads while frames change:
    `sched_setattr(0, {.sched_flags = SCHED_FLAG_UTIL_CLAMP_MIN, .sched_util_min = 512})` for the main thread and the
    Pool threads, and 0 again on `release()`. This works on every board with schedutil, and needs no sysfs writes or
    root.
- Verify: On the Thor, scroll the library while watching
  `cat /sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq` and the frame stats in banana-ui.log (`fstat`). The
  late-frame rate should not get worse, and the little cluster should no longer sit at maximum.
- Needs hardware: yes

### CORE-09: Interrupt-storm detection is specific to the RK3568, but it still reads /proc/interrupts every 10 s on the Thor
- Severity: low
- Location: ui/src/kms.cpp:562-579, ui/src/main.cpp:4234-4242, ui/src/main.cpp:4076-4104
- Problem: `vopIrqs()` looks for `fe040000.vop` (the RK3568 VOP2). On the Thor it always returns -1. The main loop
  still opens and scans all of `/proc/interrupts` every 10 s, and again after every game. On SM8550 that file has
  hundreds of lines across 8 CPU columns. No harm is done, but the work is pointless on that SoC.
- Fix: In `vopIrqs()`, remember a miss and stop looking:
  ```cpp
  static bool absent = false;
  if (absent) return -1;
  ... if (n < 0) absent = true; return n;
  ```
  Alternatively, take the IRQ name from hw.conf (`HW_VOP_IRQ`, empty on the Thor).
- Verify: On the Thor, `strace -e openat -p $(pidof banana-ui)` should show no `/proc/interrupts` after the first
  look.
- Needs hardware: no

### CORE-10: bovl: the touch ring can hand out a half-written entry, and the painter trusts header fields the presenter can write
- Severity: low
- Location: ui/src/bovl.c:250-257 (`bovl_touch_next`), ui/src/bovl.c:146-149 (`bovl_unmap`), ui/src/bovl.c:224-241
- Problem:
  1. The writer fills `touch[h % 64]` and only then publishes `head = h + 1`. While it writes entry `h = tail + 64`,
     which is the same slot as `tail`, the reader sees `head - tail == 64`. Its check (`> BOVL_TOUCHES`) passes, so it
     can return a torn touch. This can only happen when the ring is full (64 touches not read), for example while
     banana-ui's overlay is busy.
  2. banana-ui is the painter, and it maps the file read-write together with BananaDS (the presenter). `bovl_unmap()`
     munmaps `s->total_size` bytes, and `bovl_paint_xrgb()` writes through `s->stride`, `s->slot_off` and
     `s->slot_size`, all read from the shared header. A presenter bug that overwrites the header (it shares the
     mapping) would make banana-ui write out of bounds, or unmap the wrong length.
- Fix:
  1. In `bovl_touch_next`:
     ```c
     if (head - *tail >= BOVL_TOUCHES) { if (lost) *lost += head - *tail - (BOVL_TOUCHES - 1); *tail = head - (BOVL_TOUCHES - 1); }
     ...
     if (LD(&s->touch_head) - *tail >= BOVL_TOUCHES) continue;
     ```
  2. In `nds/overlay.cpp`, keep the size the file was created with (`size_t mapSize = bovl_size(w,h,2)`) and unmap with
     `munmap(shm, mapSize)` instead of `bovl_unmap`. Before each paint in `bovl_paint_xrgb`, check that the header still
     matches what was created: add `uint32_t w, h, stride, slot_off, slot_size` to the C API as a `bovl_geom` the caller
     keeps, and refuse to paint if they differ.
- Verify: Add a unit test with 65 pushes and no reads: `bovl_touch_next` must return the newest 63 and report
  `lost = 2`. `ui/tests/run.sh` covers the ndsoverlay presenter test (`ndsoverlay` op) and must still pass.
- Needs hardware: no

### CORE-11: leaseshim only intercepts `/dev/dri/card0` for the single-panel lease, but banana-ui opens whichever card has the panels
- Severity: low (already listed as "check" in docs/THOR-PORT.md:259)
- Location: ui/src/leaseshim.c:21, ui/src/kms.cpp:190-200
- Problem: `Display::open()` takes the first `/dev/dri/card*` with two connected panels. The Thor kernel has
  `CONFIG_DRM_SIMPLEDRM=y` (buildroot/board/thor/linux-rocknix.config:4643), so if OpenABL hands over an EFI framebuffer
  the msm device may end up as `card1`. In game-panel mode (no `BANANA_HOME_LEASE`), the shim then never matches.
  RetroArch opens the real `card1`, can't get master because banana-ui holds it, and the game fails to start or shows
  nothing. `run-retroarch`, `run-ps1` and `run-gw` also read `/sys/class/drm/card0-*`.
- Fix: Record the path in `Display` (`std::string devPath;`, set to `path` when a card is accepted, with a public
  `const std::string& device() const`). In `runGame`'s child, set `BANANA_DRM_CARD=disp.device()` next to
  `BANANA_DRM_LEASE_FD`. In leaseshim.c:
  ```c
  const char* card = getenv("BANANA_DRM_CARD");
  if (getenv("BANANA_HOME_LEASE") ? strncmp(path, "/dev/dri/card", 13) : strcmp(path, card && *card ? card : "/dev/dri/card0")) return -1;
  ```
  The launch scripts can use `${BANANA_DRM_CARD##*/}-*` in place of `card0-*`.
- Verify: On the Thor, run `ls /sys/class/drm/`. If msm is `card1`, start a RetroArch game with the game panel on: it
  must take its panel (the log shows the lease being used, `run-retroarch`'s monitor 1).
- Needs hardware: yes

---

## Summary

| ID | Severity | Title |
|----|----------|-------|
| CORE-01 | high | SDL/sway idle: 20 Hz pump, full redraw and sway tree query every 3 s |
| CORE-02 | medium | Video decoder spins at 100% on one-frame, cover-picture or unreadable clips |
| CORE-03 | medium | Geometry changed on re-open, backend not resized: blit over-reads |
| CORE-04 | medium | Lost DRM master after a game is never retried: black panels until a press |
| CORE-05 | medium | Multitouch slots ignored: second finger moves or releases the touch |
| CORE-06 | low | CompLink wedges on an oversized request; queue grows without limit |
| CORE-07 | low | KMS idle menu re-renders every 5 s (every poll timeout marks dirty) |
| CORE-08 | low | Clock boost only on policy0 (Thor's little cluster) |
| CORE-09 | low | RK-only storm detection scans /proc/interrupts every 10 s on the Thor |
| CORE-10 | low | bovl touch-ring off-by-one; painter trusts header fields the presenter can write |
| CORE-11 | low | leaseshim hardcodes /dev/dri/card0 |

## Not checked
- Real-hardware DRM behaviour: whether msm DPU on SM8550 accepts the leases (`drmModeCreateLease` with all planes),
  legacy `drmModeSetPlane` for the sheet, GAMMA_LUT, plane `rotation`/`zpos`, and the order the card nodes come up in.
- SDL=1 and VIDEO=1 builds were not compiled (no SDL2 or FFmpeg dev packages on this host). kms_sdl.cpp and video.cpp
  were reviewed by reading only.
- soft.cpp's rasteriser and draw-list diffing, beyond the screen geometry; splash.cpp and arrival.cpp renderers (only
  their frame loops in main.cpp); gamecomp.cpp's definition parser and expression engine (only `requests`/`feed`).
- The nds/ and gba/ companions, the Android files, sound.cpp, the settings*.cpp pages, and bananad's side of the
  signals (SIGUSR1/2, game.pid, game.held).
- fd inheritance into games from files outside this area (settings.cpp:1339 and sync.cpp open sockets without CLOEXEC).
- `ui/tests/run.sh` was not run in full. Only the CompLink harness and a panelfit timing were built and run.
