# Verification of review 04 (game readers and the Android launcher)

I tried to disprove each finding in `docs/review/04-game-readers-android.md` against the current tree (HEAD `d0b0410`).
For every one I read the cited code, its callers and any guard higher up. Where it was cheap I reproduced on the host.
I built the readers with g++ and `-fsanitize=address,undefined` through a small mutational driver: this host's clang
has no compiler-rt, so `-fsanitize=fuzzer` doesn't link. That driver ran the harness given at the end of this file.

Verdicts: **CONFIRMED**, **CONFIRMED-WITH-CORRECTED-FIX** (the bug is real but the proposed fix is wrong or
incomplete; use the diff here), **DOWNGRADE** (real, with the severity changed) and **REJECTED**.

---

### GAME-01: `NarcFile` allocates up to 4 GiB from ROM sizes: CONFIRMED (medium)
- I reproduced it twice. First, a crafted 0x300-byte ROM (one file `x`, a NARC with `BTAF len 0xFFFFFFF0,
  count 0x1FFFFFFC`) goes through `NarcFile::open`. With `ASAN_OPTIONS=max_allocation_size_mb=2048` that gives
  `allocation-size-too-big ... NarcFile::open nitro.cpp:197`. Second, the fuzz harness below found the **`operator[]`**
  variant on its own (nitro.cpp:222, a member whose end is past the file) within its 120 s run on unfixed code.
- Nothing catches the exception: there is no `catch` anywhere in `ui/src`, so `bad_alloc` means `std::terminate`.
- I applied the proposed fix in a scratch copy (the diff below). The crafted ROM is then rejected,
  `tests/nds-rom-test` passes (73 checks, 0 failed), and 2.7 M fuzz executions in 5 min found nothing. `Rom::fileSize`
  is new. It goes inline in `nitro.h` because `fat_` is private. `Rom::read()` is already bounded, since `load()`
  checks every FAT end against the ROM size.

```diff
--- a/ui/src/nds/nitro.h
+++ b/ui/src/nds/nitro.h
@@ class Rom
 		bool readPart(int id, uint64_t off, size_t n, uint8_t* dst) const;
+		// file id's size in bytes (0: no such file)
+		uint64_t fileSize(int id) const { return id < 0 || (size_t)id >= fat_.size() ? 0 : fat_[(size_t)id].second - fat_[(size_t)id].first; }
--- a/ui/src/nds/nitro.cpp
+++ b/ui/src/nds/nitro.cpp
@@ bool NarcFile::open(const Rom& rom, const std::string& path)
 		const uint32_t btafLen = rd32(c + 4), count = rd32(c + 8);
-		if (btafLen < 12 || count > (btafLen - 12) / 8) return false;
+		const uint64_t len = rom.fileSize(id_);
+		// (sizes from the archive checked against the file before anything is allocated for them)
+		if (btafLen < 12 || p + btafLen > len || count > (btafLen - 12) / 8) return false;
@@
-		if (btnfLen < 8) return false;
+		if (btnfLen < 8 || p + btnfLen > len) return false;
@@
-			if (fat_[i].second < fat_[i].first) { fat_.clear(); return false; }
+			if (fat_[i].second < fat_[i].first || img_ + fat_[i].second > len) { fat_.clear(); return false; }
```
The `try/catch (std::bad_alloc)` around `sprite()`/`loadRom` is optional. With the checks above it isn't needed for
this bug.

### GAME-02: `present()` blits by the cached window size, not the locked buffer's: CONFIRMED (medium)
- `PanelFit::blit` (panelfit.cpp:99-121) writes up to the fit's `pw/ph` and never sees `b.width/b.height`. Only the
  `swizzle` rectangle is clamped (android_display.cpp:224). `ANativeWindow_setBuffersGeometry(w, 0, 0, fmt)` asks for
  the producer's default size. `lock()` dequeues at the default size that is current *then*. SurfaceView updates
  that size (BLAST `update`) on the UI thread before it calls `surfaceChanged`, so the core can lock a buffer of the
  new size while `wins[s].width` still holds the old one. If the new buffer is smaller, the heap overflows.
- The trigger is rare on a fixed-landscape handheld (a resize, multi-window, `wm size`), but the result is memory
  corruption, so medium stands. The fix applies as written. It goes right after `ANativeWindow_lock`, before the
  `whole` block that recomputes `pd` (that block already clears the buffer and redraws all of it). Its field names
  (`w.width`, `p[s].fit.set`, `screenWidth(s)`) match the current code. The RG DS build doesn't compile this file
  (`#ifdef __ANDROID__`).

### GAME-03: re-picking a game whose emulator closed opens the emulator's front end: CONFIRMED-WITH-CORRECTED-FIX (medium)
- `pkg`/`rom` are cleared only when the package is uninstalled (Games.java:121). After the emulator *finishes*
  its activity (RetroArch's Quit does this), `getRunningTasks` doesn't list its task, and the fallback
  `getLaunchIntentForPackage` opens the front end with no ROM. Two location fixes: the Home-button call is
  HomeButton.java:37, not :141, and HomeActivity.java:78.
- The proposed fix has a flaw. It says the old fallback is still reached "for the `SecurityException` case", but
  without REAL_GET_TASKS, `getRunningTasks` doesn't throw. It silently returns only the caller's own tasks. The
  README allows sideloading (manifest comment: "or the system's page when sideloaded"), and then REAL_GET_TASKS isn't
  granted. With the fix as written, a sideloaded launcher would decide that every game is gone. It would restart a
  running game from scratch on every re-pick and do nothing on a Home tap. So clear the state only when the task
  list can be trusted:

```java
/** true when the game came back to the front (or was asked to) */
@SuppressWarnings("deprecation")
static boolean backToGame(Context c) {
    if (pkg == null) return false;
    ActivityManager am = c.getSystemService(ActivityManager.class);
    // (privileged, REAL_GET_TASKS: the list has every task; else it has only our own, and says nothing about the game)
    boolean seesAll = c.checkSelfPermission("android.permission.REAL_GET_TASKS") == PackageManager.PERMISSION_GRANTED;
    try {
        for (ActivityManager.RunningTaskInfo t : am.getRunningTasks(16))
            if (t.baseActivity != null && pkg.equals(t.baseActivity.getPackageName())) {
                am.moveTaskToFront(t.taskId, 0, onTop().toBundle());
                return true;
            }
    } catch (SecurityException e) { seesAll = false; Log.w(Core.TAG, "no task list: " + e.getMessage()); }
    if (seesAll) { pkg = null; rom = null; return false; }	// (the game ended: nothing to go back to)
    Intent i = c.getPackageManager().getLaunchIntentForPackage(pkg);
    if (i == null) { pkg = null; rom = null; return false; }
    i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED);
    try { c.startActivity(i, onTop().toBundle()); return true; } catch (Exception e) { Log.w(Core.TAG, "back to the game", e); return false; }
}
```
  In `launch`, use `if (p.equals(pkg) && romPath.equals(rom) && backToGame(c)) return null;`. Add
  `import android.content.pm.PackageManager;`. The other callers can ignore the result. `launcherBack()` already ran
  when HomeActivity resumed, so clearing `pkg` doesn't lose the play time.

### GAME-04: quick sheet overlay left up when its surface is slow: DOWNGRADE (low)
- The bug is real. On a 2 s timeout, `showSheet` returns false and nobody removes the focusable `MATCH_PARENT`
  overlay. `QuickSheet.showing()` then stays true, and Home taps go to the core as F24 (HomeButton.java:36). Point (c)
  is weaker than stated: if the surface came late, `wins[2]` is set and the next `sheetOpen()` works.
- I downgraded it because it needs `addView` plus surface creation to take more than 2 s on a 1-overlay window. I
  can't see a realistic way to get there on an SM8550 short of a stalled system_server. The proposed fix
  (AtomicBoolean, hide on timeout, `surfaceUp` gate) is correct as written. The posted `hide` runs after any late
  `ready`, so the surface is torn down either way.

### GAME-05: RomProvider grants write and opens the caller's mode: CONFIRMED-WITH-CORRECTED-FIX (low)
- Confirmed: Games.java:89/91 grant READ|WRITE, and RomProvider.java:41 opens with `parseMode(mode)`.
- Correction 1: removing `FLAG_GRANT_WRITE_URI_PERMISSION` from both places is the whole fix. A grantee that holds
  only a read grant is already refused any mode containing `w`, because `ContentProvider.Transport.openFile` runs
  `enforceFilePermission` before `openFile`. The read-only `openFile` is defence in depth: accept `"r"` only and open
  with `MODE_READ_ONLY`. Compatibility risk: an emulator in `android/system/launch.conf` that opens its `data = content`
  URI with `"rw"` will now fail. Test each of them (the content entries at lines 94, 102, 160, 171, 182, 220, 243 and
  254: Dolphin, DraStic, Azahar, ARMSX2, PPSSPP and the others).
- Correction 2: drop the revoke step, or limit it. Revoking the previous ROM's grant when another game starts can
  break an emulator still running behind the menu that re-opens its ROM. The grants are per (package, ROM) and gone
  at reboot, so they don't pile up in any way that matters.
- Correction 3: the symlink TOCTOU is mostly theoretical. `/sdcard` is FUSE (MediaProvider), which doesn't let apps
  create symlinks, and the provider isn't exported. Returning `new File(canon)` from `fileOf` is still a harmless
  one-line hardening.

### GAME-06: `Core.launch` reports success on a 5 s timeout: CONFIRMED-WITH-CORRECTED-FIX (low)
- Confirmed: on timeout `err[0]` is null. `str(e, nullptr)` gives `""`, and `runGame` sends `GAME START` and returns
  true (android_jni.cpp:170-177).
- The proposed fix still lets the posted runnable start the game *after* the core has reported failure, which is the
  opposite inconsistency. Make the UI-thread run and the core's give-up exclusive:

```java
static String launch(String[] spec) {
    final AtomicInteger state = new AtomicInteger(0);	// 0 waiting, 1 running on the UI thread, 2 given up by the core
    final AtomicReference<String> err = new AtomicReference<>();
    CountDownLatch done = new CountDownLatch(1);
    ui.post(() -> {
        if (!state.compareAndSet(0, 1)) return;	// (the core stopped waiting: not started behind its back)
        try { err.set(Games.launch(app, spec)); } catch (Exception e) { err.set(e.toString()); }
        done.countDown();
    });
    try {
        if (!done.await(5, TimeUnit.SECONDS)) {
            if (state.compareAndSet(0, 2)) return "the launcher didn't answer in time";
            done.await();	// (already starting it: its answer)
        }
    } catch (InterruptedException e) { return "interrupted"; }
    return err.get();
}
```
  (imports: `java.util.concurrent.atomic.AtomicInteger`, `AtomicReference`.)

### GAME-07: `ramHints()` 32-bit wrap reads out of bounds: CONFIRMED (low)
- Checked by hand: `b.ram=0x100, |bo|=0x100, f.ram=0xFFFFFFE0, |fo|=0x200`. Then `lo=0xFFFFFFE0` and
  `hi=min(0x200, 0x1E0)=0x1E0`. The first `a` is 0xFFFFFFE0, `a+32` wraps to 0, which is `<= hi`, and the loop reads
  `bo[0xFFFFFEE0]`. `overlays9()` takes `ram` straight from the table, with no range check.
- In 64 bits, `hi = 0x200` and the loop doesn't run. Without a wrap, `a ≥ max(b.ram, f.ram)` and `a+32 ≤ hi` keep both
  indexes in range, so retail hints don't change. The fix is correct as written. `h.battleSig = { (uint32_t)a, 32 }`
  is needed because `Range` holds 32-bit addresses. The :1481 change only affects which overlay gets picked. It is
  not a memory-safety issue.

### GAME-08: Gen V `zones()` indexes an empty `locationNames`: CONFIRMED (low)
- `texts()` accepts an empty `bank(f.bLocations)` (rom.cpp:256). Gen V then clamps `nm` to 0 and indexes
  `locationNames[0]` at :732 for each 48-byte zone record. Gen IV is safe, because `entry()` requires `name < names`.
- Of the two proposed fixes, use the graceful one:
  `l.name = (size_t)zone[m].first < names ? out.locationNames[zone[m].first] : std::string();`. It keeps a hack with
  moved texts loading, with blank place names. The `return false` variant turns it into "can't read this ROM".

### GAME-09: lost wake-up in `waitWin()`: CONFIRMED (low)
- Confirmed. The waiter checks `hasWin` under `waitM`. `signal()` notifies without `waitM`, so a notify between that
  check and `wait_until` is lost, and the waiter sleeps until the timeout. The fix (an empty
  `lock_guard<std::mutex>(waitM)` before `notify_all`) is correct. It can't deadlock: `signal()` runs after
  `setWindow` has released `wins[slot].m`, and the lock order is always `waitM` → `wins[].m`.
- Correction: the `bottomW/bottomH` atomics aren't needed. `nativeBottomSize` runs once in `Core.start`, before
  `nativeStart` creates the core thread, which is a happens-before. They are harmless if added.

### GAME-10: Home button stuck "down" after the hwd connection drops: CONFIRMED-WITH-CORRECTED-FIX (low)
- Confirmed. A drop is EOF, so `readLine()` returns null and the loop ends normally. `banana-hwd.c:110-113` drops a
  client on any failed `send`. Nothing resets `down`, so the 3 s `hold` fires.
- The proposed `lost()` runs after *every* pass of the loop, including the failed connects every 10 s while the daemon
  is absent. It also clears a press that came from the focused window (`FROM_KEYS`), which would cancel a real hold
  in the launcher. Remember where the press came from, and call `lost()` only after a connection that had subscribed:

```java
// HomeButton
private static int downFrom;
static void event(boolean isDown, int from) {
    Core.ui.post(() -> {
        if (isDown == down) return;
        down = isDown;
        if (isDown) { downFrom = from; held = false; Core.ui.postDelayed(hold, HOLD_MS); return; }
        Core.ui.removeCallbacks(hold);
        if (!held) tap();
    });
}
/** banana-hwd went away mid-press: its press let go of, as no tap */
static void lost() { Core.ui.post(() -> { if (down && downFrom == FROM_HWD) { down = false; held = true; Core.ui.removeCallbacks(hold); } }); }
```
  In `Hwd.listen`, set a local `boolean subscribed = true` after the `SUBSCRIBE` write, and after the try/catch add
  `if (subscribed) HomeButton.lost();`. Declare `subscribed` before the `try`.

### GAME-11: input queue overflow drops key releases: CONFIRMED-WITH-CORRECTED-FIX (low)
- Confirmed: `push` pops the oldest event of any kind once the queue passes 512 (android_input.cpp:99). Joystick
  `ACTION_MOVE` isn't batched by Android the way touch is, and Keys.java:80-84 forwards every one.
- The proposed coalescing is wrong in two ways. (1) It replaces *any* earlier AXES of the device, searching back
  past KEY events, which moves stick or hat state ahead of key events that came before it. (2) It coalesces all the
  time. `Input::read` turns AXES into PRESS/RELEASE of the directions, **including the hat (the D-pad on many pads)**,
  so merging a hat-press AXES with the hat-release AXES that follows makes a D-pad tap disappear in normal use. The
  safe version coalesces only under pressure and only with the newest event, and when full drops the oldest non-KEY
  event. Every AXES carries the whole state, so a later one restores what was dropped.

```cpp
void push(const Raw& r)
{
	{
		std::lock_guard<std::mutex> l(qm);
		// (a core that isn't reading: stick and touch moves merge into the newest one; keys and touch down/up never go)
		if (queue.size() >= 256 && !queue.empty())
		{
			Raw& b = queue.back();
			if (r.kind == Raw::AXES && b.kind == Raw::AXES && b.device == r.device) { b = r; goto queued; }
			if (r.kind == Raw::TOUCH && r.action == 1 && b.kind == Raw::TOUCH && b.action == 1 && b.screen == r.screen) { b = r; goto queued; }
		}
		if (queue.size() >= 1024)
		{
			auto it = std::find_if(queue.begin(), queue.end(), [](const Raw& q) { return q.kind != Raw::KEY; });
			queue.erase(it != queue.end() ? it : queue.begin());
		}
		queue.push_back(r);
	}
queued:
	android::wake();
}
```
  (Or the same without `goto`, using a `bool merged`. It needs `<algorithm>`.)

### GAME-12: `__wrap_open` reads an absent `mode` for `O_DIRECTORY`: CONFIRMED (low)
- Confirmed. Bionic (from the kernel UAPI) defines `O_TMPFILE` as `__O_TMPFILE | O_DIRECTORY`, so the test at
  android_tools.cpp:405 is true for a plain `O_DIRECTORY` open. The fix
  `(flags & O_CREAT) || (flags & O_TMPFILE) == O_TMPFILE` is bionic's own `needs_mode()` test. It is harmless on
  arm64 today, which is why the severity is low.

### GAME-13: no fuzz targets for the ROM/RAM parsers: CONFIRMED (low)
- Confirmed: `ui/fuzz/` has json, expr, zip, romicon, cardfiles and layout targets, and none of them reach
  `nitro`/`rom`/`gen3rom`. The harness below found GAME-01's `operator[]` variant within its 120 s run, without being
  told about it. `ui/fuzz/run.sh` can't run on this host: there is no `libclang_rt.*`.
- One caution about the proposal: padding GBA inputs to 16 MiB, as suggested, makes every execution allocate and
  table-scan 16 MiB, around 10 ms or more each. Fuzz the GBA reader without padding (bounds checks against short
  ROMs). Retail-shaped tables need real ROMs as seeds, which the repo can't ship.

---

## Proposed harness: `ui/fuzz/gamerom.cpp` (not added to the repo)

It matches the existing targets' style. The first byte picks the reader. It links against run.sh's object set as it
is, because `src/nds/*` and `src/gba/*` are already in the Makefile's `SRC +=` lines. To use it, add `gamerom` to
`TARGETS` in `ui/fuzz/run.sh` and add a `gamerom)` seeds case. The seeds are a small NitroFS ROM like
`tests/nds-rom-test.cpp`'s `makeRom()` with its files replaced by `makeNarc()` archives, prefixed with `\x04`, plus
the same ROM prefixed with `\x05\x02`. Run it with the default `-rss_limit_mb=2048`. libFuzzer's malloc limit then
reports GAME-01 as `out-of-memory (malloc(4294967264))`.

```cpp
// Fuzz target: the DS Pokémon companion's ROM readers (src/nds/nitro.cpp, src/nds/rom.cpp) and the GBA one
// (src/gba/gen3rom.cpp, src/gba/expansion.cpp's picture decoder). The first byte picks the reader, the rest is its input:
//   0  Narc::parse, then each member as Gen IV text, Gen V text and LZ
//   1  blzDecompress            2  lzDecompress            3  arm9Unpack (the next 4 bytes: its RAM address)
//   4  Rom::openMemory, then arm9, overlays9, overlay9(0..3), and every file read whole and opened as a NarcFile
//      (members 0..3 read)
//   5  loadRom on the input as a .nds (no cache; the next byte picks one of the nine games' codes, written at 0x0C),
//      then ramHints and a few sprites
//   6  a GBA ROM: the next byte picks one of the five codes, written at 0xAC; findTables, readGame, a few sprites
//   7  decompressPic from offset 0 (the next 2 bytes: where in the input)
// Each input's .nds gets a path of its own (loadRom opens a file).
#include "../src/gba/expansion.h"
#include "../src/gba/gen3rom.h"
#include "../src/nds/nitro.h"
#include "../src/nds/rom.h"
#include "../src/pokemon.h"
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <unistd.h>
#include <vector>

using namespace banana;
using namespace banana::nds;
using nitro::Bytes;

static void put(const std::string& path, const uint8_t* data, size_t size)
{
	if (FILE* f = fopen(path.c_str(), "wb")) { fwrite(data, 1, size, f); fclose(f); }
}

static void members(const nitro::Narc& n)
{
	for (size_t i = 0; i < n.size(); i++)
	{
		nitro::Span s = n[i];
		nitro::gen4Text(s.p, s.n);
		nitro::gen5Text(s.p, s.n);
		Bytes out;
		nitro::lzDecompress(s.p, s.n, out);
	}
}

static void rom(const Bytes& image)
{
	nitro::Rom r;
	if (!r.openMemory(image)) return;
	Bytes b;
	r.arm9(b);
	r.overlays9();
	for (int i = 0; i < 4; i++) r.overlay9(i, b);
	for (auto& p : r.paths())
	{
		if (r.read(p.second, b))
		{
			nitro::Narc n;
			if (n.parse(b)) members(n);
		}
		nitro::NarcFile f;
		if (f.open(r, p.first))
			for (size_t i = 0; i < 4 && i < f.size(); i++) f[i];
	}
}

static void loadNds(const uint8_t* data, size_t size)
{
	static const char* codes[] = { "ADAE", "APAE", "CPUE", "IPKE", "IPGE", "IRBO", "IRAO", "IREO", "IRDO" };
	if (size < 1) return;
	Bytes img(data + 1, data + size);
	if (img.size() < 0x200) img.resize(0x200);
	memcpy(&img[12], codes[data[0] % 9], 4);
	static unsigned long n = 0;
	std::string path = "/tmp/banana-fuzz-nds-" + std::to_string(getpid()) + "-" + std::to_string(n++ % 4096) + ".nds";
	put(path, img.data(), img.size());
	std::string err;
	if (auto r = loadRom(path, "", &err))
	{
		ramHints(*r);
		for (uint16_t sp : { 1, 25, 151, 493, 649 }) r->sprite(sp, false, 0), r->sprite(sp, true, 1);
	}
	unlink(path.c_str());
}

static void gbaRom(const uint8_t* data, size_t size)
{
	static const char* codes[] = { "AXVE", "AXPE", "BPEE", "BPRE", "BPGE" };
	if (size < 1) return;
	auto img = std::make_shared<std::vector<uint8_t>>(data + 1, data + size);
	if (img->size() < 0x200) img->resize(0x200);
	memcpy(img->data() + 0xac, codes[data[0] % 5], 4);
	pkmn::RomTables t = pkmn::findTables(img->data(), img->size(), pkmn::detectGame(img->data(), img->size()));
	t.rom = img;
	nds::Game g;
	bool unsupported = false;
	if (auto r = gba::readGame(t, &g, &unsupported))
		for (uint16_t sp : { 1, 25, 151, 386, 412 }) r->sprite(sp, false, 0);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	if (size < 1) return 0;
	const uint8_t which = data[0] % 8;
	data++; size--;
	switch (which)
	{
	case 0: { nitro::Narc n; if (n.parse(data, size)) members(n); break; }
	case 1: { Bytes in(data, data + size), out; nitro::blzDecompress(in, out); break; }
	case 2: { Bytes out; nitro::lzDecompress(data, size, out); break; }
	case 3:
		if (size >= 4)
		{
			Bytes in(data + 4, data + size), out;
			nitro::arm9Unpack(in, nitro::rd32(data), out);
		}
		break;
	case 4: rom(Bytes(data, data + size)); break;
	case 5: loadNds(data, size); break;
	case 6: gbaRom(data, size); break;
	case 7:
		if (size >= 2)
		{
			std::vector<uint8_t> out;
			gba::decompressPic(data + 2, size - 2, nitro::rd16(data) % (size - 1), out, 64 * 64 * 4);
		}
		break;
	}
	return 0;
}
```

**Local run.** There is no libFuzzer runtime on this host, so I compiled the harness with g++ 13 and
`-fsanitize=address,undefined -fno-sanitize-recover=undefined`. I linked it against `nitro rom townmap model`, the
Makefile's `GBA_ROM_SRC`, and a ~100-line mutational driver (seeds from `nds-rom-test`'s `makeRom`/`makeNarc`, a
4-byte "interesting values" mutator, and `ASAN_OPTIONS=max_allocation_size_mb=2048`).
- Unfixed tree, 120 s: **crash**. ASan `allocation-size-too-big` in `NarcFile::operator[]` (nitro.cpp:222), found by
  mode 4 from the seed ROM. This is GAME-01. The crafted GAME-01 ROM replayed through the harness also crashes, at
  nitro.cpp:197.
- With the GAME-01 fix applied (scratch copy only), 300 s: **2,721,795 executions, no crash.** Coverage caveat: modes
  5 and 6 stop at game detection or table lookup without real ROMs, so `rom.cpp`'s decoders past `files()` and
  `gen3rom`'s table readers were barely reached. Seed it with the player's ROMs (or the NDS/GBA ROM test directories)
  on a machine that has them.

---

## Summary

| ID | Reviewer severity | Verdict | Final severity |
|----|-------------------|---------|----------------|
| GAME-01 | medium | CONFIRMED (reproduced; fix verified) | medium |
| GAME-02 | medium | CONFIRMED | medium |
| GAME-03 | medium | CONFIRMED-WITH-CORRECTED-FIX (non-privileged `getRunningTasks` doesn't throw) | medium |
| GAME-04 | medium | DOWNGRADE (fix fine) | low |
| GAME-05 | low | CONFIRMED-WITH-CORRECTED-FIX (dropping the write grant suffices; skip revoke) | low |
| GAME-06 | low | CONFIRMED-WITH-CORRECTED-FIX (stop the late launch too) | low |
| GAME-07 | low | CONFIRMED | low |
| GAME-08 | low | CONFIRMED (use the graceful variant) | low |
| GAME-09 | low | CONFIRMED (atomics unnecessary) | low |
| GAME-10 | low | CONFIRMED-WITH-CORRECTED-FIX (track the press's source; only after a subscribed connection) | low |
| GAME-11 | low | CONFIRMED-WITH-CORRECTED-FIX (proposed coalescing drops D-pad taps) | low |
| GAME-12 | low | CONFIRMED | low |
| GAME-13 | low | CONFIRMED (harness above; found GAME-01) | low |
