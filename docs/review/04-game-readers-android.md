# Review 04: game readers (NDS/GBA) and the Android launcher

Area GAME: `ui/src/nds/`, `ui/src/gba/`, `ui/src/android_*`, `android/` (launcher app, banana-hwd).

How this was checked: I read every file in the area. The parsers that take untrusted input got the closest look: `nitro.cpp`,
`rom.cpp`, `ram.cpp`, `townmap.cpp`, `gen3rom.cpp`, the smol decoder in `expansion.cpp`, `session.cpp`, all the
`android_*.cpp` files, every launcher Java class, and `banana-hwd.c`. I also built a throwaway sanitizer driver in the
scratchpad. It ran 300k random inputs through the NARC, BLZ, LZ, Gen IV/V text, `Rom::openMemory`, `NarcFile` and
`RamReader::deliver` code, and 200k inputs through `decompressPic` (smol/LZ77), under g++ with
`-fsanitize=address,undefined`. Neither run crashed. Random input only reaches the shallow paths, though. GAME-01 was
confirmed with a crafted ROM (see its Evidence).

Overall, the ROM and RAM parsers are careful. Nearly every offset read from a ROM or from game RAM goes through a
checked `Span::u16/u32`, a `ptr(..., len)` that checks against the ROM size, or an `inRam()` test. The RAM reader only
uses replies whose length matches the request, and `CompLink`/`bcomp` match requests by sequence number, so a late
reply can't be mixed into a newer set. The findings below are the exceptions to that, followed by lifecycle and
robustness bugs on the Android side.

---

### GAME-01: `NarcFile` allocates up to 4 GiB because of sizes in the ROM, before checking them against the file (crash on a corrupt ROM)
- Severity: medium
- Location: ui/src/nds/nitro.cpp:195-198 (`NarcFile::open`), ui/src/nds/nitro.cpp:216-224 (`NarcFile::operator[]`)
- Problem: `NarcFile::open` reads `btafLen` and `count` from the archive and checks only that they agree with each
  other (`count <= (btafLen-12)/8`). It never compares them with the archive's own size. It then runs
  `Bytes fat((size_t)count * 8)`. With `btafLen = 0xFFFFFFF0` and `count = 0x1FFFFFFC`, that is a zero-filled 4 GiB
  vector, allocated before `readPart` gets a chance to fail. In the same way, `operator[]` allocates
  `fat_[i].second - fat_[i].first` bytes (up to 4 GiB) for one member before `readPart` notices that the member lies
  outside the file. Nothing in the companion catches `std::bad_alloc`, so the result is `std::terminate`: banana-ui
  dies (on Android, the whole launcher). On the RG DS / Thor the OOM killer may strike first. This path runs from
  `RomImpl::sprite()` (the sprite archive) whenever a page shows a Pokémon. That includes a cache-hit start, where the
  ROM is opened lazily. All it takes is a corrupt or truncated `.nds`, or a hack with a broken pokegra NARC.
  (`Narc::parse`, the in-memory version, is fine: it checks `p + btafLen > n`.)
- Evidence: a crafted 0x300-byte ROM (FNT with one file `x`, a NARC with `BTAF len 0xFFFFFFF0, count 0x1FFFFFFC`)
  under `ulimit -v 2000000`:
  ```
  fileId x=0
  exception: std::bad_alloc
  ```
  Without the limit, `NarcFile::open` took 5.8 s while it zero-filled the 4 GiB vector.
- Fix: check every size against the member's length before allocating. Store that length in `open`:
  ```diff
  --- a/ui/src/nds/nitro.cpp
  +++ b/ui/src/nds/nitro.cpp
  @@ bool NarcFile::open(const Rom& rom, const std::string& path)
  -		const uint32_t btafLen = rd32(c + 4), count = rd32(c + 8);
  -		if (btafLen < 12 || count > (btafLen - 12) / 8) return false;
  +		const uint32_t btafLen = rd32(c + 4), count = rd32(c + 8);
  +		const uint64_t len = rom.fileSize(id_);	// (new: fat_[id].second - fat_[id].first)
  +		if (btafLen < 12 || p + btafLen > len || count > (btafLen - 12) / 8) return false;
  @@
  -			if (fat_[i].second < fat_[i].first) { fat_.clear(); return false; }
  +			if (fat_[i].second < fat_[i].first || img_ + fat_[i].second > len) { fat_.clear(); return false; }
  ```
  Add `uint64_t Rom::fileSize(int id) const { return id < 0 || (size_t)id >= fat_.size() ? 0 : fat_[id].second - fat_[id].first; }`
  to `nitro.h`/`nitro.cpp`. Also check `p + btnfLen <= len`. With those checks in place, `operator[]` only ever
  allocates sizes that fit inside the member. As a second line of defence, wrap the body of `RomImpl::sprite()` (and
  `loadRom`) in `try { ... } catch (const std::bad_alloc&) { return nullptr; }`.
- Verify: add a case to `ui/tests/nds-rom-test.cpp` (or a new small test) that builds the ROM above with
  `Rom::openMemory` and asserts that `NarcFile::open` returns false quickly with no large allocation. Run
  `make -C ui tests/nds-rom-test && ui/tests/nds-rom-test`, then `ui/tests/run.sh`.
- Needs hardware: no

### GAME-02: Android `Display::present()` blits by the cached window size, not the locked buffer's size (possible heap overflow)
- Severity: medium
- Location: ui/src/android_display.cpp:201-228 (and `setWindow` at :84-100)
- Problem: `setWindow()` saves `ANativeWindow_getWidth/Height` when the surface arrives, and the panel fit is set to
  those dimensions. `present()` then locks a buffer and calls `p[s].fit.blit(screens[s], b.bits, b.stride*4, d)`.
  `PanelFit::blit` writes rows `toPanel(d).y0..y1` up to the fit's `panelH` and columns up to `panelW`
  (panelfit.cpp:99-121). It never looks at `b.width`/`b.height`. Only the later `swizzle` is clamped to the buffer
  (line 224). The window size can change before `surfaceChanged` → `nativeSurface` updates the cached size: a
  resize, a display mode change, multi-window (the activities are `resizeableActivity="true"` and `configChanges`
  includes `screenSize`), or the BLAST queue picking up a new size before the UI thread calls back. If the core locks
  a smaller buffer in that window, `blit` writes past the end of the gralloc buffer. In identity mode the same goes for
  `memcpy` rows up to the canvas height.
- Evidence: `ANativeWindow_lock(w.w, &b, &r)` is followed by `p[s].fit.blit(..., (uint32_t)b.stride * 4, d)`, and
  nothing compares `b.width/b.height` with `p[s].fit.panelW()/panelH()`. `sheetPlace()` already gets this right
  (`n = std::min(sw, (int)b.width)` and its `sy < sh` row check).
- Fix: after locking, refit to the buffer actually received:
  ```diff
  			if (ANativeWindow_lock(w.w, &b, &r) != 0) continue;
  -			bool whole = w.fresh || r.left != pd.x0 || r.top != pd.y0 || r.right != pd.x1 || r.bottom != pd.y1;
  +			bool whole = w.fresh || r.left != pd.x0 || r.top != pd.y0 || r.right != pd.x1 || r.bottom != pd.y1;
  +			if (b.width != p[s].fit.panelW() || b.height != p[s].fit.panelH())
  +			{
  +				// (the window changed size before surfaceChanged told us: fit to the buffer we hold)
  +				w.width = b.width; w.height = b.height;
  +				p[s].fit.set(screenWidth(s), screenHeight(s), b.width, b.height, 0);
  +				whole = true;
  +			}
  ```
  `whole` already clears the buffer and redraws everything. The order matters: the refit has to come before the
  `whole` block recomputes `pd`.
- Verify: on the Thor, put HomeActivity into split screen or freeform (or change display size with
  `adb shell wm size 1600x900` and back) while the menu animates, and watch `logcat -s banana-ui DEBUG` for tombstones.
  Without hardware, review the diff against panelfit.cpp.
- Needs hardware: yes (to reproduce); no (to apply)

### GAME-03: picking the same game again after its emulator was closed opens the emulator's own front end, without the ROM
- Severity: medium
- Location: android/launcher/src/main/java/org/bananaos/launcher/Games.java:75, :123-139; HomeButton.java:141
- Problem: `Games.launch` sends a request back to `backToGame()` whenever `p.equals(pkg) && romPath.equals(rom)`.
  `pkg`/`rom` are never cleared when the game ends. In `backToGame()`, if `getRunningTasks` finds no task for the
  package (the player quit RetroArch, or the emulator finished its activity), the code falls back to
  `getLaunchIntentForPackage(pkg)` with `RESET_TASK_IF_NEEDED`. That starts the emulator's main menu with no game. So
  after quitting a game, picking it again from the menu opens RetroArch's front end instead of the game. A Home tap
  from the menu has the same problem: `HomeButton.tap` → `Games.backToGame` opens the emulator front end when nothing
  is running any more.
- Evidence: Games.java:75 `if (p.equals(pkg) && romPath.equals(rom)) { backToGame(c); return null; }`;
  :134-138: the fallback is the package's launcher intent, which carries no ROM.
- Fix: have `backToGame` report whether it found the task, and start the game fresh when it didn't:
  ```java
  /** true when the game's task came to the front */
  static boolean backToGame(Context c) {
      if (pkg == null) return false;
      ActivityManager am = c.getSystemService(ActivityManager.class);
      try {
          for (ActivityManager.RunningTaskInfo t : am.getRunningTasks(16))
              if (t.baseActivity != null && pkg.equals(t.baseActivity.getPackageName())) {
                  am.moveTaskToFront(t.taskId, 0, onTop().toBundle());
                  return true;
              }
      } catch (SecurityException e) { Log.w(Core.TAG, "no task list: " + e.getMessage()); }
      pkg = null; rom = null;      // (the game is gone: nothing to go back to)
      return false;
  }
  ```
  In `launch`: `if (p.equals(pkg) && romPath.equals(rom) && backToGame(c)) return null;` (otherwise fall through to a
  normal start). In `HomeButton.tap` and `HomeActivity.onNewIntent`, ignoring the return value is fine: with no task,
  the menu stays. If the launcher isn't privileged and so has no `REAL_GET_TASKS`, keep the old intent-based fallback
  only for the `SecurityException` case.
- Verify: on the Thor, start a GBA game, quit RetroArch from its own menu, then pick the same game again. The game
  should start, not RetroArch's front end. Then start a game, press Home (tap) to reach the menu, and tap Home again.
  You should be back in the running game.
- Needs hardware: yes

### GAME-04: when the quick sheet's surface is slow, the overlay stays up with focus while the core thinks it is closed
- Severity: medium
- Location: android/launcher/src/main/java/org/bananaos/launcher/Core.java:176-185; QuickSheet.java:31-84;
  ui/src/android_display.cpp:234-243
- Problem: `Core.showSheet(true)` waits at most 2 s for `QuickSheet.show` to report its surface. On a timeout it
  returns false, so `Display::sheetOpen()` returns false and the core never sets `sheetOn`. But
  `QuickSheet.view` was already added to the WindowManager, focusable, `MATCH_PARENT`, on display 1, and nobody
  removes it. From then on:
  (a) the invisible overlay holds the focus and swallows the bottom screen's touches/keys over the game;
  (b) `QuickSheet.showing()` is true, so every Home tap sends F24 to the core (HomeButton.java:140) instead of
  bringing up the menu;
  (c) the next `show()` returns `ready` at once (`if (view != null) ready.run()`) even if surface slot 2 never arrived,
  so `sheetOpen()` fails again.
  `ready.run()` can also run after the timeout, when its latch has already expired. Both `ok[0]` writes race with the
  core thread's read.
  The surface can come late on a busy GPU (a game in front, first inflate of the window context).
- Evidence: Core.java:183 `done.await(on ? 2000 : 1000, ...)` with no cleanup on timeout. QuickSheet.java:82
  `view = box;` is set before the surface exists.
- Fix: on a timeout, undo the show on the UI thread, and make the result thread-safe:
  ```java
  static boolean showSheet(boolean on) {
      CountDownLatch done = new CountDownLatch(1);
      final java.util.concurrent.atomic.AtomicBoolean ok = new java.util.concurrent.atomic.AtomicBoolean(false);
      ui.post(() -> {
          if (on) QuickSheet.show(app, () -> { ok.set(true); done.countDown(); }, done::countDown);
          else QuickSheet.hide(() -> { ok.set(true); done.countDown(); });
      });
      boolean in = false;
      try { in = done.await(on ? 2000 : 1000, TimeUnit.MILLISECONDS); } catch (InterruptedException ignored) { }
      if (on && (!in || !ok.get())) { ui.post(() -> QuickSheet.hide(() -> { })); return false; }
      return ok.get();
  }
  ```
  In `QuickSheet.show`, only call `ready.run()` when `view != null` and the surface has come (keep a `static boolean
  surfaceUp` that `surfaceChanged` sets and `surfaceDestroyed` clears). If `view != null && !surfaceUp`, call `failed`.
- Verify: on the Thor, add a temporary `SystemClock.sleep(2500)` in the sheet's `surfaceChanged`, hold Home 3 s over a
  game, and check that the bottom screen still takes touches and that a Home tap brings up the menu. Remove the sleep
  afterwards.
- Needs hardware: yes

### GAME-05: `RomProvider` lets an emulator write or truncate ROMs, its grants are never revoked, and the path check is check-then-open
- Severity: low
- Location: android/launcher/src/main/java/org/bananaos/launcher/Games.java:87-92; RomProvider.java:27-42
- Problem:
  (1) `Games.launch` grants `FLAG_GRANT_READ_URI_PERMISSION | FLAG_GRANT_WRITE_URI_PERMISSION`, on the intent and
  through `grantUriPermission`. `RomProvider.openFile` passes the caller's `mode` straight to
  `ParcelFileDescriptor.parseMode`, so `"w"`/`"wt"` opens the ROM with `O_TRUNC`. Any emulator launched with
  `data = content` can overwrite or truncate the player's ROM. The design only needs read access.
  (2) The `grantUriPermission(p, ...)` grants are never revoked, so they pile up for every game ever launched until
  reboot.
  (3) `fileOf()` checks `getCanonicalPath()` but returns and opens the non-canonical `File`. A symlink swapped between
  the check and the open escapes the `roms/` check. The card's FAT/exFAT doesn't support symlinks, but
  `/sdcard/roms` on internal storage (the fallback in `Core.pickStorage`) does.
- Evidence: Games.java:89/91 `... | Intent.FLAG_GRANT_WRITE_URI_PERMISSION`; RomProvider.java:41
  `ParcelFileDescriptor.open(fileOf(u), ParcelFileDescriptor.parseMode(mode))`; RomProvider.java:28-34 open `f`, not
  `canon`.
- Fix: grant read only: `Intent.FLAG_GRANT_READ_URI_PERMISSION` in both places. In `openFile`, refuse write modes:
  ```java
  if (!"r".equals(mode)) throw new SecurityException("read only");
  File f = fileOf(u);   // return new File(canon) from fileOf
  return ParcelFileDescriptor.open(f, ParcelFileDescriptor.MODE_READ_ONLY);
  ```
  Make `fileOf` return `new File(canon)`. In `launch`, before granting a new URI, revoke the previous game's grant
  (`c.revokeUriPermission(prevUri, FLAG_GRANT_READ_URI_PERMISSION)`), remembering `prevUri` in a static.
- Verify: `adb shell content write --uri content://org.bananaos.launcher.roms/<rom path>` (run as the shell
  user, after granting it to `com.android.shell`) should fail. A content-URI game (any `data = content` entry in
  launch.conf) should still start.
- Needs hardware: yes (for the launch check)

### GAME-06: `Core.launch` reports success when the UI thread doesn't answer within 5 s
- Severity: low
- Location: android/launcher/src/main/java/org/bananaos/launcher/Core.java:167-173; ui/src/android_jni.cpp:169-179
- Problem: if `done.await(5, SECONDS)` times out, `launch` returns `err[0]`, which is still `null`. JNI turns that into
  `""` (`str(e, nullptr)`), and `runGame` treats it as success: it sends `GAME START ... ` to banana-hwd (the system's
  colour and clock profile) and returns true. The UI thread may still run `Games.launch` later and fail with a toast,
  or it may succeed after the core has moved on. `err[0]` is also written on the UI thread and read on the core
  thread without synchronisation.
- Fix:
  ```java
  static String launch(String[] spec) {
      final java.util.concurrent.atomic.AtomicReference<String> err = new java.util.concurrent.atomic.AtomicReference<>();
      CountDownLatch done = new CountDownLatch(1);
      ui.post(() -> { try { err.set(Games.launch(app, spec)); } catch (Exception e) { err.set(e.toString()); } done.countDown(); });
      try { if (!done.await(5, TimeUnit.SECONDS)) return "the launcher didn't answer in time"; }
      catch (InterruptedException e) { return "interrupted"; }
      return err.get();
  }
  ```
- Verify: review only. Optionally, put a 6 s sleep in `Games.launch` and check that the menu shows the error and that
  `banana-hwd` logs no `GAME START`.
- Needs hardware: no

### GAME-07: `ramHints()` overlap scan uses 32-bit address arithmetic that wraps (OOB read with a crafted overlay table)
- Severity: low
- Location: ui/src/nds/rom.cpp:1490-1496 (also the hg-engine overlap test at :1481)
- Problem: `lo = max(b.ram, f.ram)`, `hi = min(b.ram + bo.size(), f.ram + fo.size())`, and the loop
  `for (a = (lo+31)&~31; a + 32 <= hi; a += 32)` are all `uint32_t`. The overlay RAM addresses come from the ROM's
  overlay table. Example: the battle overlay at `ram = 0x100` (end 0x200) and the field overlay at
  `ram = 0xFFFFFFE0` with 0x200 bytes (end wraps to 0x1E0). Then `lo = 0xFFFFFFE0` and `hi = 0x1E0`. For
  `a = 0xFFFFFFE0`, `a + 32` wraps to 0, which is `<= hi`, and `&bo[a - b.ram]` = `&bo[0xFFFFFEE0]` is read: a segfault
  in `loadRom`'s caller. Retail ROMs never place an overlay near 4 GiB, so only a crafted or garbage `.nds` triggers
  it.
- Fix: do the range arithmetic in 64 bits and reject overlays outside main RAM:
  ```diff
  -		const uint32_t lo = std::max(b.ram, f.ram), hi = std::min(b.ram + (uint32_t)bo.size(), f.ram + (uint32_t)fo.size());
  -		for (uint32_t a = (lo + 31) & ~31u; a + 32 <= hi; a += 32)
  +		const uint64_t lo = std::max<uint64_t>(b.ram, f.ram),
  +			hi = std::min<uint64_t>((uint64_t)b.ram + bo.size(), (uint64_t)f.ram + fo.size());
  +		for (uint64_t a = (lo + 31) & ~31ull; a + 32 <= hi; a += 32)
  ```
  Keep `h.battleSig = { (uint32_t)a, 32 }`. At :1481, compute `o.ram + o.size` and `fl.ram + fl.size` as `uint64_t`
  too.
- Verify: `make -C ui tests/nds-rom-test && ui/tests/nds-rom-test` (with ROMs if available: the RamHints must not
  change for retail games). For the crafted case, a unit test that writes such a ROM to a temp file, then
  `loadRom` + `ramHints` must return an empty hint rather than crash.
- Needs hardware: no

### GAME-08: Gen V `zones()` indexes `locationNames[0]` when the location bank is empty
- Severity: low
- Location: ui/src/nds/rom.cpp:706 and :732
- Problem: for Gen V, a zone's name index is clamped with `(size_t)nm < names ? nm : 0`, and then
  `l.name = out.locationNames[zone[m].first]` runs. If `bank(f.bLocations)` came back empty (the bank number is past
  the text NARC, or `gen5Text` refused it: a hack that moved its text, or a damaged ROM), `names == 0` and
  `locationNames[0]` is an out-of-bounds read on an empty vector: UB, normally a crash. Gen IV is safe because
  `entry()` requires `name < names`.
- Fix: in `zones()`, right after `const size_t names = ...`, add
  `if (names == 0) { err = "no location names"; return false; }`. Or, at :732, use
  `l.name = (size_t)zone[m].first < names ? out.locationNames[zone[m].first] : std::string();`.
- Verify: `ui/tests/nds-rom-test` still passes on the retail ROMs. Review the diff.
- Needs hardware: no

### GAME-09: lost wake-up in `waitWin()` can hold up the first frame for up to 10 s (top) or 3 s (bottom)
- Severity: low
- Location: ui/src/android_display.cpp:50-69
- Problem: `waitWin` checks `hasWin(slot)` while holding `waitM`, then waits on `waitCv`. `signal()` (called from
  `setWindow` on the UI thread) calls `waitCv.notify_all()` without taking `waitM`. If the surface arrives between the
  core's `hasWin()` returning false and `wait_until` releasing `waitM`, the notify is lost. `Display::open` then sleeps
  until the timeout (10 s for the top screen at the first start). `bottomW/bottomH` are also plain `int`s, written on
  the UI thread and read on the core thread.
- Fix:
  ```diff
   void signal()
   {
   	uint64_t one = 1;
   	if (changed() >= 0 && write(changed(), &one, 8) < 0) {}
  -	waitCv.notify_all();
  +	{ std::lock_guard<std::mutex> l(waitM); }	// (a waiter between its check and its wait sees this)
  +	waitCv.notify_all();
   }
  ```
  Make `bottomW/bottomH` `std::atomic<int>`.
- Verify: review only (it's a timing race). On the Thor, a cold boot should show the menu with no ~10 s black gap in
  `logcat -s banana-ui` between `surface 0: here` and the first `display (Android)` line.
- Needs hardware: no

### GAME-10: if banana-hwd's connection drops during a press, `HomeButton` stays "down" and the quick menu opens 3 s later
- Severity: low
- Location: android/launcher/src/main/java/org/bananaos/launcher/Hwd.java:185-211; HomeButton.java:129-137
- Problem: `HomeButton.event(true, FROM_HWD)` sets `down = true` and posts the 3 s `hold`. If the daemon connection
  ends before the `tap`/`release` line (the daemon restarted by init, or a client dropped on `EAGAIN` in
  `send_line`), nothing releases the button. `hold()` fires 3 s later and opens the quick menu over the game, even
  though the player let go long ago. Every later "down" is also dropped as a duplicate until some "up" arrives.
- Fix: when the subscription loop ends, release the button state that came from the daemon:
  ```java
  } catch (Exception e) { ... }
  HomeButton.lost();   // after the try, before the sleep
  ```
  with, in HomeButton:
  `static void lost() { Core.ui.post(() -> { if (down) { down = false; held = true; Core.ui.removeCallbacks(hold); } }); }`.
  `held = true` stops the release from counting as a tap.
- Verify: on the Thor, hold the Home button over a game, run `adb shell stop banana-hwd` within 1 s and release.
  No quick menu should appear. Then `adb shell start banana-hwd`.
- Needs hardware: yes

### GAME-11: the input queue drops its oldest events when full, including key releases (stuck keys)
- Severity: low
- Location: ui/src/android_input.cpp:95-103
- Problem: once `queue.size() > 512`, `push` throws away the oldest event, whatever its kind. A stalled core (a long
  ROM decode on the loop, a GC pause on the UI side) with a pad stick moving can produce 512 events, and the dropped
  event can be a `KEY` up: that button then stays pressed in the core (menu auto-repeat runs off). On the Thor,
  joystick MotionEvents arrive at about 250 Hz, so the cap is reached after about 2 s of stall.
- Fix: coalesce instead of dropping. For `AXES`, replace the last queued `AXES` of the same device; for `TOUCH`
  moves, replace the last queued move on the same screen. Drop only those. Never drop `KEY` or touch down/up events:
  ```cpp
  if (r.kind == Raw::AXES || (r.kind == Raw::TOUCH && r.action == 1))
      for (auto it = queue.rbegin(); it != queue.rend(); ++it)
          if (it->kind == r.kind && (r.kind == Raw::AXES ? it->device == r.device : it->screen == r.screen && it->action == 1))
          { *it = r; return wakeAfter(); }
  ```
  Keep the 512 cap only as a last resort, popping the oldest non-KEY event.
- Verify: `make -C ui host` still builds (Android-only file, so `#ifdef`). On the Thor, block the core (e.g. open the
  DS companion's first ROM read), wiggle the stick and tap a face button, and check the button doesn't repeat
  afterwards.
- Needs hardware: yes

### GAME-12: `__wrap_open` reads an absent `mode` argument for every `O_DIRECTORY` open
- Severity: low
- Location: ui/src/android_tools.cpp:403-409
- Problem: `O_TMPFILE` is `__O_TMPFILE | O_DIRECTORY`, so `flags & (O_CREAT | O_TMPFILE)` is true for a plain
  `open(dir, O_RDONLY | O_DIRECTORY)`, and `va_arg` reads a variadic argument the caller never passed. That is
  undefined behaviour. On arm64 it reads a stale register, harmlessly, because `mode` is ignored without
  `O_CREAT`/`O_TMPFILE`.
- Fix: `if ((flags & O_CREAT) || (flags & O_TMPFILE) == O_TMPFILE) { va_list ap; ... }`
- Verify: build the APK (`android/launcher`, `./gradlew assembleRelease` or the Soong build) and check the menu's file
  browser still opens folders.
- Needs hardware: no

### GAME-13: no fuzz target covers the ROM/RAM parsers that read the player's files and game memory
- Severity: low
- Location: ui/fuzz/ (targets: json, expr, zip, romicon, cardfiles, layout)
- Problem: the parsers with the most untrusted arithmetic have no fuzz target: `nitro::Rom`/`Narc`/`NarcFile`/BLZ/LZ/
  Gen IV/V text, `loadRom`'s cache `load()`, `RamReader::deliver`, `gba::readRomData` (gen3rom/expansion) and the
  smol decoder. GAME-01 is the kind of bug such a harness finds within seconds. My scratchpad driver (random
  bytes, ASan+UBSan via g++, since this host's clang lacks compiler-rt) ran 300k/200k inputs with no crash, but random
  bytes don't get past the magic checks deep enough.
- Fix: add `ui/fuzz/nitro.cpp`, which dispatches on the first byte to: `Narc::parse` + `gen4Text`/`gen5Text` on each
  member, `blzDecompress`, `lzDecompress`, `arm9Unpack`, and `Rom::openMemory` followed by `arm9`/`overlays9`/
  `overlay9(0..3)` and `NarcFile::open` on each path with `[0..3]`. Add `ui/fuzz/ramreader.cpp`, which builds a
  `RamReader` for Platinum and for Black 2, takes `wants()`, and fills each range from the input (empty when the input
  runs out) before `deliver()`. Add `ui/fuzz/gba.cpp` for `decompressPic` and `detectGame`+`readRomData` on an input
  padded to 16 MiB. Add these to `TARGETS` in `ui/fuzz/run.sh`, and seed nitro with the test fixtures from
  `ui/tests/nds-fixture.h`.
- Verify: `FUZZ_SECONDS=120 ui/fuzz/run.sh nitro ramreader gba` on a machine with clang's compiler-rt. Before GAME-01
  is fixed, nitro should find the 4 GiB allocation (libFuzzer's `-rss_limit_mb`/`-malloc_limit_mb`).
- Needs hardware: no

---

## Summary

| ID | Severity | Title |
|----|----------|-------|
| GAME-01 | medium | `NarcFile` allocates up to 4 GiB because of ROM sizes before checking them (bad_alloc crash; confirmed) |
| GAME-02 | medium | Android `present()` blits by the cached window size, not the locked buffer's (possible heap overflow) |
| GAME-03 | medium | Re-picking a game after its emulator closed opens the emulator front end without the ROM |
| GAME-04 | medium | Quick sheet overlay left up with focus when its surface is slow; app and core disagree |
| GAME-05 | low | RomProvider grants and honours write access, never revokes grants, opens the non-canonical path |
| GAME-06 | low | `Core.launch` reports success on a 5 s UI-thread timeout |
| GAME-07 | low | `ramHints()` 32-bit wrap gives an OOB read with a crafted overlay table |
| GAME-08 | low | Gen V `zones()` indexes an empty `locationNames` |
| GAME-09 | low | Lost wake-up in `waitWin()` delays the first frame by up to 10 s |
| GAME-10 | low | Home button stuck "down" after the hwd connection drops; spurious quick menu |
| GAME-11 | low | Input queue overflow drops key releases (stuck keys) |
| GAME-12 | low | `__wrap_open` reads an absent `mode` for `O_DIRECTORY` opens |
| GAME-13 | low | No fuzz targets for the NDS/GBA ROM and RAM parsers |

## Not checked
- `ui/src/nds/pages.cpp` (2975 lines) and `logic.cpp`: I only checked how they index RomData. Every species, move,
  item and ability lookup goes through bounds-checked helpers (`species()`, `move()`, `itemName()`, `abilityName()`,
  logic.cpp `sp()`/`move()`). Layout and drawing code was not reviewed.
- `ui/src/nds/guide.cpp` (bundled JSON guides) and `overlay.cpp` beyond the shm reads (`iconRect` reads
  `shm->icon_rect` non-atomically, but it is only used for layout and hit tests).
- `ui/src/pokemon.cpp` / `pokemap.cpp` (pkmn::Companion, the GBA live-memory reader and its LZ77): outside the listed
  files. They feed `gen3live.cpp`, which only converts a Snapshot and bounds-checks its table lookups.
- The rest of `ui/src/gba/expansion.cpp` past the smol decoder and the table finders (`findSpecies/Moves/Items/
  Trainers`, the RAM profile): skimmed only. It uses `ptrAt(..., len)`/`u32At` throughout.
- `android/system/hwd/hw.c` beyond the command handlers reached from the socket (sysfs probing, the fan curve,
  the LEDs). Its SELinux policy restricts connections to platform_app/priv_app/system_app/shell, and the request
  arguments are whitelisted or range-checked.
- `android/product/*`, `android/manifest`, `android/system/emulators/*`, `launch.conf` content, the Gradle/Soong build
  files, and the launcher tests (`android/launcher/tests`).
- Nothing was run on Android hardware. The Android findings come from reading the code.
