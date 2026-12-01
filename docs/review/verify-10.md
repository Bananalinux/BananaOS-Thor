# Verify 10: SETX-01 .. SETX-10 (settings.cpp page by page, ui/fuzz)

How I checked: I read every cited line and its callers. I built banana-ui (`ALSA=0`, the `host` flags, -j2) in a scratch
copy of `ui/` and did not touch `ui/banana-ui`. I ran it headless with `BANANA_BOARD=thor`, the Thor's screens
(`--size 1440x1080 --screens 1920x1080,1240x1080`), the fixture of `ui/tests/fixture.sh` and the real `pc-games` tool, as
`ui/tests/setup-thor.sh` does. I tried the corrected fixes for SETX-01, -04 and -10 in that scratch copy, and ran
`wifi::Job` and `wifi.cpp` alone under UBSan. Nothing in the repository was changed except this file.

---

## SETX-01: taps on the PC games page fall through to the hidden Settings list
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (high)**

- I reproduced it in two ways. First, the report's script (no frame drawn, `touch 1 600 440` x3): Volume went from 50% to 80%,
  and the game did not open. Second, as on the device, after a frame is drawn, so that `StageShift::untouch` maps the Thor's
  chip band. Volume was not reused here: with Settings left on Power > Shut down, two taps on the drawn "A Open" chip
  (`touch 1 600 470`) return `settings result 1` then `settings result 6`. 6 is `Settings::POWEROFF`, which main.cpp:2997
  turns into `kill(1, SIGUSR2)`, and pcstate stays `level=0`. This is a real shutdown from two taps on "Open".
- No other page has this fall-through. `touch()` has a handler for every other value of `enum Page`: LIST, NETWORKS,
  KEYBOARD, UPDATES, SETUP, GAME, ARTPICK, COLORS, BLUETOOTH, THEMES, CREDITS, PICKGAMES, FILES, BSHARE, SERVERS, SPEAKEREQ
  and QUICK. PCGAMES is the only one that reaches the list code. Swipes on PCGAMES also scroll the hidden list.
- The report's quick fix (`downX < 320 ? B : A`) is not good enough. The hub draws four chips (renderPc: B Back, then X
  Steam library on the left; Y Filter, then A Open on the right). With that fix, a tap on "Y Filter" opens the game.
  Below is a `touchPc` that hit-tests the chips as they are drawn and handles the rows. I built and ran it: the Volume and
  Shut-down cases no longer change anything; a tap on the A chip opens the sheet; on the Y chip it changes the filter
  (filter 0 -> 1 -> 2); on the B chip it closes the hub; a tap on a row selects it, and a second tap opens it. The RG DS
  never shows the hub (`pcHub()` is false there), so this does not affect it.
  ```diff
  --- a/ui/src/settings.h
  +++ b/ui/src/settings.h
  @@
   		Result pressPc(Key k);
  +		Result touchPc(float cx, float cy);
   		void renderPc();
  --- a/ui/src/settings.cpp
  +++ b/ui/src/settings.cpp
  @@ Settings::Result Settings::touch(float x, float y, bool down)
   		if (page == QUICK) return touchQuick(cx, cy);
  +		if (page == PCGAMES) return touchPc(cx, cy);
   		if (page == NETWORKS) return touchNetworks(cx, cy);
  @@
   			return NONE;
   		}
  +		if (page != LIST) return NONE;	// (a page without its own touch: never the hidden list's rows)
   		int gEnd = groupEnd(groupOf(sel));
  --- a/ui/src/settings_pc.cpp
  +++ b/ui/src/settings_pc.cpp
  @@
  +	// a tap on the hub: the chips where renderPc draws them; a row: the first tap picks it, a second opens it (A)
  +	Settings::Result Settings::touchPc(float cx, float cy)
  +	{
  +		const bool mat = material() && lay();
  +		const Measures m = measures();
  +		const float rowY = mat ? m.rowY : 80, pitch = mat ? m.rowPitch : 41, rowH = mat ? m.rowH : 37;
  +		const int VIS = mat ? 7 : 8;
  +		if (downY >= 418 && downY <= 466)
  +		{
  +			if (pcLevel == 1) return pressPc(downX < 320 ? Key::B : Key::A);	// (B Back, A Change / OK)
  +			const float bw = faceWidth("B", "Back"), aw = faceWidth("A", "Open"), yw = faceWidth("Y", "Filter");
  +			if (downX <= 18 + bw) return pressPc(Key::B);
  +			if (downX >= 622 - aw) return pressPc(Key::A);
  +			if (downX >= 622 - aw - 10 - yw) return pressPc(Key::Y);
  +			if (!steamTool.empty() && downX >= 18 + bw + 10 && downX <= 18 + bw + 10 + faceWidth("X", "Steam library")) return pressPc(Key::X);
  +			return NONE;
  +		}
  +		const int r = (int)std::floor((downY - rowY) / pitch);
  +		if (downY >= rowY && r >= 0 && r < VIS && downY - rowY - r * pitch <= rowH)
  +		{
  +			if (pcLevel == 0)
  +			{
  +				const auto v = pcShown();
  +				if (pcTop + r >= (int)v.size()) return NONE;
  +				if (v[pcTop + r] != pcSel) { pcSel = v[pcTop + r]; return MOVED; }
  +				return pressPc(Key::A);
  +			}
  +			if (r >= (int)pcRows.size()) return NONE;
  +			if (r != pcRow) { pcRow = r; pcArm = false; return MOVED; }
  +			return pressPc(Key::A);
  +		}
  +		// a swipe up or down on the list: a page of games on (as L / R)
  +		if (pcLevel == 0 && std::fabs(cy - downY) > 40) return pressPc(cy < downY ? Key::R : Key::L);
  +		(void)cx;
  +		return NONE;
  +	}
  +
   	void Settings::renderPc()
  ```
  (One trade-off: with the sheet's first row ("Play") selected, two taps in the same spot open the sheet, then start the
  game. This matches how touchNetworks behaves.)
- The report's Verify step needs one change. To test as the device works, draw a frame first and tap the chip where it
  is drawn: `... pcgames; shot pct; touch 1 600 470; rowstate; pcstate`. `ts_check pctouch "level=1"`, and the two
  `rowstate` values must match. Also run the report's version, which draws no frame (`touch 1 600 440`).

## SETX-02: Thor's DS Widescreen row writes /storage/bananads
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (medium; Buildroot image only)**

- On the Buildroot Thor image this is correct. Nothing creates `/storage` (it does not appear in buildroot/board/thor or
  system/rootfs/etc). `buildroot/board/thor/systems.conf:113` starts DS games with `run-nds`, then `run-bananads`, which
  reads `/data/bananads/bananads.conf` (run-bananads:6,29). The row's `.new` file cannot be created, and `setConfValue`
  returns without a word.
- On ROCKNIX the report is wrong. The row's comment and `start_banana.sh:37-53` describe the sideloaded BananaDS
  (`rocknix/sideload/start_bananads.sh` runs `/storage/bananads/bananads.sh`), which reads `/storage/bananads/bananads.conf`,
  the exact file the row writes. start_banana.sh also links `/data/bananads` to `/storage/bananads`. Switching to
  `/storage/.config/bananads` when `BANANA_ROCKNIX` is set would break the sideload, which works today.
- A simpler fix that is right on both images: write the same file as the rest of the BananaDS page. `save()` already runs
  `mkdir -p /data/bananads` (settings.cpp:1499). It has no `getenv`, and the RG DS never shows the row.
  ```diff
  -			add(N, "nds", "Widescreen", "...",
  -				"/storage/bananads/bananads.conf", "render.widescreen", { "Off", "On" }, { "off", "16:9" });
  +			// (BananaDS's own file, as the BananaDS page's rows: run-bananads reads it on Banana's image; on ROCKNIX
  +			// start_banana.sh makes /data/bananads the sideload's /storage/bananads)
  +			add(N, "nds", "Widescreen", "...",
  +				"/data/bananads/bananads.conf", "render.widescreen", { "Off", "On" }, { "off", "16:9" });
  ```
  The report's `setConfValue` -> `bool` and the "Couldn't save" message are still worth doing (see the helper below).
- Not in settings.cpp, but related: on a ROCKNIX image that has only the packaged `bananads-sa` (reads
  `/storage/.config/bananads`) and no sideload, `/data/bananads` stays a plain folder. In that case the whole BananaDS
  page writes somewhere BananaDS never reads. start_banana.sh should link `/data/bananads` to `/storage/.config/bananads`
  when `/storage/bananads` is absent. I did not test this.

## SETX-03: `ui/fuzz/run.sh` does not build (no `-Isrc`)
**Verdict: CONFIRMED (medium)**

- Reproduced: `clang++ -fsyntax-only` on settings.cpp with run.sh's flags fails with `'nds/logic.h' file not found`
  (session.h:11). Adding `-Isrc` makes it compile. The one-line fix is correct. It also applies to `build()`, which uses
  the same `$FLAGS`. `libclang_rt.fuzzer-x86_64.a` is present on this host. I did not run a full fuzz campaign again.

## SETX-04: opening Choose games / Server again joins the running job
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (medium): the bug and the fix are right; the evidence and Verify are not**

- The bug is real. `wifi::Job::start` joins a running thread (wifi.cpp:247). I ran `Job` alone: `start("sleep 3")`,
  then `start("true")`, and the second call blocked for 3.00 s. `openPickGames`, `startPairing` (hsStep 1/2) and
  `ENTRY_HS_ADDR` start their jobs without checking `running()`.
- The report's host evidence proves nothing. Headless banana-ui always calls `settings.setSync(true)` (main.cpp:1185), so
  every `Job::start` runs the command inline. "6.1 s vs 12.2 s" is two synchronous 6 s runs, not a join. In the same
  way, the report's Verify ("finishes in about 6 s") fails even with the fix. I measured 12.06 s with the
  `openPickGames` guard applied, because in sync mode the first job has finished before the second A. Verify this with a
  unit test of `Job` (as above) or on the device instead.
- The diff is correct. I checked that B leaves `pickLoading` set and that `pollPickGames` runs from `update()` while the
  page is closed, so the guarded reopen does receive the list. Keep the report's three hunks. Better still, also make
  `Job::start` return `false` and do nothing while `running()`, so that no caller can block. All current callers either
  check `running()` already or are covered by the three hunks. The art search (settings.cpp:6821) is already protected by
  `pressArt`'s busy checks.

## SETX-05: the Thor's Buildroot image gets ROCKNIX's DS emulator list
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (medium): add the ROCKNIX half that was missed**

- Confirmed. `banana_thor_defconfig:78-80` ships SuperDrastic, DraStic and BananaDS, and no melonDS. Its systems.conf
  runs `run-nds`, which accepts only `bananads|superdrastic` and turns `melonds` into DraStic. The report's two
  `getenv("BANANA_ROCKNIX")` changes are right. `BANANA_ROCKNIX` is set only by start_banana.sh:108, and the RG DS is
  unchanged (it has no `BANANA_ROCKNIX`, so it keeps the else branch and the SuperDrastic page).
- Missed, and reproduced: on ROCKNIX, the "melonDS" choice does not survive a restart. `normalizeSettings`
  (main.cpp:2609) checks `nds_emulator` against `NDS[] = { "superdrastic", "bananads" }` (settings_defaults.cpp:37) and
  replaces `melonds` with the default. With `nds_emulator = melonds` and `BANANA_ROCKNIX=1`, one start of banana-ui left
  `nds_emulator = superdrastic` and the row showed DraStic. Add:
  ```diff
  --- a/ui/src/settings_defaults.cpp
  -		const char* const NDS[] = { "superdrastic", "bananads", nullptr };
  +		const char* const NDS[] = { "superdrastic", "bananads", "melonds", nullptr };	// (melonds: ROCKNIX's; run-nds treats it as superdrastic)
  ```
  (Also update the comment for `nds_emulator` in system/rootfs/etc/banana/settings.conf.)

## SETX-06: the Settings writers on exFAT
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (medium): use the shared helper below**

- All three gaps are real. (1) The `getline` loops in `setConfValue` and `setPerGame` treat a mid-file `badbit` (EIO) as
  end of file, then rename the shortened text over the original. (2) No writer fsyncs the folder after its rename.
  `/data` is exFAT, mounted without `sync` (rcS:90), with `fsck.exfat -y` at boot (rcS:92). (3) The `backlight` file
  (written on every brightness step), `setup-step` and `setup-done` are plain truncating `ofstream`s. An empty
  `setup-done` does run the setup again (`setupNeeded` compares its first line with `SETUP_MARK`).
- The report's helper conflicts with the corrected SET-06 fix (verify-02-07: `writeAtomic` is inside settings_defaults.cpp's
  anonymous namespace). It also does not cover LIB-07 (verify-03-05: create-only with `O_EXCL` on the final path,
  because exFAT has no `link()`), and its read side cannot tell EIO from a missing file. Use the one design below.
- The same pattern exists outside settings.cpp: `wifi.cpp` `writeConf`, and bananad.c:1525 (`fopen(".../backlight", "w")`).
  Move the first to the helper. The second is C, so give it the same three steps by hand.

## SETX-07: closing Settings over a game keeps the colour / EQ preview
**Verdict: CONFIRMED (low)**

- `close()` (settings.cpp:1393) undoes neither one. `openColors` switches the table off (4553), and `openEq` plays the
  edits live. The B/START handlers undo them with exactly the report's two lines (`setColors(colSaved)` at 4607;
  `eqEdit = eqSaved; eqLive(eqSaved)` at 4810-4811). main.cpp:3355 calls `close()` under `uiLock` when the game resumes, and
  the EQ is applied only at startup (main.cpp:2702). The fix applies as written, before `page = LIST`.

## SETX-08: Volume runs `volume set` synchronously
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (low)**

- Confirmed: `system("/usr/libexec/banana/volume set N")` runs on every step (1472). On the Thor the call is `wpctl`, and
  on ROCKNIX the script also sources `001-functions` and runs `set_setting` (volume:31-43).
- The report's sketch leaves out two things. (a) `update()` runs only while Settings is open (main.cpp:4245), so the
  last coalesced level is lost if Settings closes mid-hold. (b) `pageWake` (3436) must keep polling while the job runs.
  Corrected:
  ```cpp
  // settings.h
  wifi::Job volSetJob; int volWant = -1, volSent = -1;
  // save(), Item::VOLUME
  volWant = atoi(v.c_str());
  if (!volSetJob.running()) { volSent = volWant; volSetJob.start("/usr/libexec/banana/volume set " + std::to_string(volSent) + " 2>/dev/null", sync); }
  return;
  // update()
  std::string vs;
  if (volSetJob.take(vs))
  {
  	if (volWant != volSent) { volSent = volWant; volSetJob.start("/usr/libexec/banana/volume set " + std::to_string(volSent) + " 2>/dev/null", sync); }
  	else poke("bananad");	// it keeps the level across reboots
  }
  // pageWake(): add volSetJob.running() to the first line's list
  // close(): the last level asked for, if it was never sent
  if (volWant >= 0 && volWant != volSent) { volSent = volWant; spawn("/usr/libexec/banana/volume", "set", std::to_string(volWant).c_str()); }
  ```

## SETX-09: `deletePkg` calls global `sync()`
**Verdict: CONFIRMED (low)**

- Confirmed: settings.cpp:4236 runs one `::sync()` per package removed, on the UI thread. The fix is correct. Use the
  helper's `atomicfile::syncDir(updatesDir + "/x")`, once after `deleteOldPkgs`' loop and once after a single
  `deletePkg`. On Linux exFAT, a folder's fsync flushes that device's metadata, not every dirty page in the system, so
  the unlink is still made durable.

## SETX-10: `priority=2147483647` overflows `top + 1`
**Verdict: CONFIRMED-WITH-CORRECTED-FIX (low): the report's fix does not fix it**

- Reproduced under UBSan: `wifi.cpp:182` and `:206`, `2147483647 + 1`. The network just joined is written with
  `priority=-2147483648`.
- The report's clamp is wrong. `readConf` would read the value as 1000000, but the hand-written block is copied
  unchanged (`out += o.text`), so wpa_supplicant still sees `2147483647` and the new block gets `1000001`. It still
  loses, and the report's own Verify ("greater than every other block's") would fail on the file. The fix below lowers
  any block at or above a cap in its text too. With `Home=2147483647` and `Cafe=99999999999`: remember(New) gives
  New=1000000 and the others 999999; then prefer(Cafe) gives Cafe=1000000 and the others 999999. No UBSan reports.
  ```diff
  -		struct Block { std::string text, ssid; int priority = 0; };
  +		struct Block { std::string text, ssid; long long priority = 0; };
  +		// what remember / prefer write: one above the top, kept small (a hand-written priority=2147483647 would overflow)
  +		static const long long PRIO_CAP = 1000000;
  @@ readConf
  -					else if (k == "priority") cur->priority = atoi(v.c_str());
  +					else if (k == "priority") cur->priority = strtoll(v.c_str(), nullptr, 10);
  @@ (before savedNames)
  +		// a block's text with its priority line set to p (replaced, or added before the closing brace)
  +		static std::string withPriority(const std::string& text, long long p)
  +		{
  +			std::istringstream in(text);
  +			std::string ln, b;
  +			while (std::getline(in, ln))
  +			{
  +				std::string t = trim(ln);
  +				size_t eq = t.find('=');
  +				if (eq != std::string::npos && trim(t.substr(0, eq)) == "priority") continue;
  +				if (t == "}") b += "\tpriority=" + std::to_string(p) + "\n";
  +				b += ln + "\n";
  +			}
  +			return b;
  +		}
  +		// the highest priority, after any block at or above PRIO_CAP was brought down to PRIO_CAP - 1 (in its text too:
  +		// wpa_supplicant reads the file, not these numbers)
  +		static long long topPriority(std::vector<Block>& blocks)
  +		{
  +			long long top = 0;
  +			for (auto& b : blocks)
  +			{
  +				if (b.priority >= PRIO_CAP) { b.priority = PRIO_CAP - 1; b.text = withPriority(b.text, b.priority); }
  +				top = std::max(top, b.priority);
  +			}
  +			return top;
  +		}
  @@ remember
  -			int top = 0;
  -			for (auto& b : blocks) top = std::max(top, b.priority);
  +			const long long top = topPriority(blocks);
  @@ prefer
  -			int top = 0, at = -1;
  -			for (size_t i = 0; i < blocks.size(); i++) { top = std::max(top, blocks[i].priority); if (blocks[i].ssid == ssid && at < 0) at = (int)i; }
  +			int at = -1;
  +			for (size_t i = 0; i < blocks.size(); i++) if (blocks[i].ssid == ssid && at < 0) at = (int)i;
   			if (at < 0) return false;
  -			// its priority line replaced (or one added before the closing brace)
  -			std::istringstream in(blocks[at].text);
  -			... (the loop)
  +			const long long top = topPriority(blocks);
  +			const std::string b = withPriority(blocks[at].text, top + 1);
  ```

---

## One write helper for SETX-06, SET-06 and LIB-07

The helper must meet three requirements:
- SET-06 (verify-02-07): reachable from settings.cpp. Today's `writeAtomic` is inside an anonymous namespace.
- LIB-07 (verify-03-05): an exclusive create on exFAT. There is no `link()` there, and `rename` overwrites, so the
  exclusive step must be `O_EXCL` on the final path.
- SETX-06: it must tell a read error from a missing file, and fsync the folder.

Design: a new **header-only** `ui/src/atomicfile.h`. Being header-only, it needs no new source file, so ui/Makefile's
`SRC`, `FETCH_SRC`, `ui/fuzz/run.sh` (which parses `SRC`) and both images' package builds stay as they are. banana-fetch
includes it as `"../atomicfile.h"`. I compiled it and checked: missing file returns ENOENT, a folder returns EISDIR,
replace and read back work, a missing folder returns false, and a second createNew returns EEXIST.

```cpp
// Files on the card written so that a power cut leaves the old file or the new one, never a short one. /data is
// exFAT on the RG DS and the Thor's own image (no journal, no link(): rcS mounts it without sync), ext4 on ROCKNIX.
#pragma once
#include <cerrno>
#include <fcntl.h>
#include <string>
#include <sys/types.h>
#include <unistd.h>

namespace banana
{
	namespace atomicfile
	{
		// the folder that holds path made durable (a rename, a new or removed name in it); best effort
		inline void syncDir(const std::string& path)
		{
			const size_t s = path.rfind('/');
			const std::string dir = s == std::string::npos ? "." : s == 0 ? "/" : path.substr(0, s);
			int d = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
			if (d >= 0) { (void)::fsync(d); ::close(d); }
		}
		inline bool writeAll(int fd, const char* p, size_t n)
		{
			while (n)
			{
				ssize_t w = ::write(fd, p, n);
				if (w < 0 && errno == EINTR) continue;
				if (w <= 0) return false;
				p += w; n -= (size_t)w;
			}
			return true;
		}
		// the whole file: 0 read, ENOENT not there, any other errno: there but not read whole (EIO). A caller that
		// rewrites the file leaves it alone on anything but 0 and ENOENT
		inline int readAll(const std::string& path, std::string& out)
		{
			out.clear();
			int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
			if (fd < 0) return errno ? errno : EIO;
			char buf[65536];
			for (;;)
			{
				ssize_t n = ::read(fd, buf, sizeof buf);
				if (n < 0 && errno == EINTR) continue;
				if (n < 0) { int e = errno ? errno : EIO; ::close(fd); out.clear(); return e == ENOENT ? EIO : e; }
				if (n == 0) break;
				out.append(buf, (size_t)n);
			}
			::close(fd);
			return 0;
		}
		// path replaced by text: <path>.new written, fsynced, renamed over path, the folder fsynced. False (the old file
		// untouched, the .new removed) on any failure
		inline bool replace(const std::string& path, const std::string& text, mode_t mode = 0644)
		{
			const std::string tmp = path + ".new";
			int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);
			if (fd < 0) return false;
			bool ok = writeAll(fd, text.data(), text.size()) && ::fsync(fd) == 0;
			if (::close(fd) != 0) ok = false;
			if (!ok || ::rename(tmp.c_str(), path.c_str()) != 0) { ::unlink(tmp.c_str()); return false; }
			syncDir(path);
			return true;
		}
		// path made with these bytes only if it isn't there (O_EXCL on path itself: exFAT has no link()). 0 made;
		// EEXIST another process made it first (use that one); another errno: failed, nothing left behind
		inline int createNew(const std::string& path, const void* data, size_t n, mode_t mode = 0600)
		{
			int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
			if (fd < 0) return errno ? errno : EIO;
			bool ok = writeAll(fd, static_cast<const char*>(data), n) && ::fsync(fd) == 0;
			if (::close(fd) != 0) ok = false;
			if (!ok) { int e = errno ? errno : EIO; ::unlink(path.c_str()); return e == EEXIST ? EIO : e; }
			syncDir(path);
			return 0;
		}
	}
}
```

Where each user calls it:
- **settings_defaults.cpp**: the anonymous `writeAtomic(path, text)` becomes `return atomicfile::replace(path, text);`
  (or its callers call `atomicfile::replace` directly). The anonymous namespace stays as it is, which resolves
  verify-02-07's point 1.
- **SET-06** `savePickGames`: replace verify-02-07's copied fopen/fsync/rename block with
  `if (!atomicfile::replace(path, text)) { pickError = "..."; return; }` and drop the `::sync()`. Keep everything else in
  that corrected fix (`pickError`, START checks `pickDirty`).
- **SETX-06** `setConfValue` (make it return `bool`; settings.h:1067 changes too):
  ```cpp
  std::string old;
  const int rc = atomicfile::readAll(path, old);
  if (rc != 0 && rc != ENOENT) return false;	// there but not read whole (a card error): left alone
  std::istringstream f(old);
  ... the same getline loop over f ...
  return atomicfile::replace(path, out);
  ```
  Do the same in `setPerGame` and `setDsName`. In `setPerGame`, also check the result of its `unlink`, then call
  `atomicfile::syncDir(path)`. Write `backlight` (1464, 1790), `setup-step` (7058, 7295) and `setup-done` (7085) through
  `atomicfile::replace(data + "/...", text)`. `save()` sets `message = "Couldn't save: the card can't be written."` when
  `setConfValue` returns false (the SETX-02 follow-up).
- **wifi.cpp** `writeConf`: `return atomicfile::replace(path, text, 0600);` (it currently ignores `fclose`'s result).
- **LIB-07** `fetch/secret.cpp`: read with `atomicfile::readAll(keyPath, k)`. On `rc != 0 && rc != ENOENT`, return
  false and leave the key alone. A damaged key (`rc == 0`, size not 32) is moved to `.bad` as verify-03-05 says. Then
  make the new key with `int e = atomicfile::createNew(keyPath, file, sizeof file, 0600); if (e == EEXIST) return
  open(keyPath, serial); if (e) return false;`.
- **SETX-09**: `atomicfile::syncDir(updatesDir + "/x")` in place of `::sync()`.

Costs: `replace` adds one folder fsync per write. On exFAT that call flushes the device's dirty metadata, and right after
the file's own fsync there is little left to flush. A held brightness key already pays one fsync per step today.
`fmask=0000` on exFAT makes `mode` meaningless there; it matters on ROCKNIX's ext4 (0600 for the key and wifi.conf).

---

## Summary

| ID | Original severity | Verdict | Note |
|----|----|----|----|
| SETX-01 | high | CONFIRMED-WITH-CORRECTED-FIX | Reproduced through to `POWEROFF` from two taps on "A Open"; PCGAMES is the only page that falls through; `touchPc` hit-tests the four chips (the quick fix sent Y Filter to A) |
| SETX-02 | medium | CONFIRMED-WITH-CORRECTED-FIX | Broken on the Buildroot image only; ROCKNIX's sideload reads /storage/bananads. Fix: `/data/bananads/bananads.conf`, with no `getenv` |
| SETX-03 | medium | CONFIRMED | Reproduced; `-I$HERE/src` fixes it |
| SETX-04 | medium | CONFIRMED-WITH-CORRECTED-FIX | Bug real (`Job` join measured 3.00 s); the host evidence and Verify are artifacts of headless sync mode |
| SETX-05 | medium | CONFIRMED-WITH-CORRECTED-FIX | Also add `melonds` to settings_defaults' `NDS[]`: today `normalizeSettings` resets ROCKNIX's melonDS choice at every start (reproduced) |
| SETX-06 | medium | CONFIRMED-WITH-CORRECTED-FIX | One header-only `atomicfile.h` (`readAll` / `replace` / `createNew` / `syncDir`) covers SETX-06, SET-06 and LIB-07 |
| SETX-07 | low | CONFIRMED | |
| SETX-08 | low | CONFIRMED-WITH-CORRECTED-FIX | Flush the last level in `close()`; add the job to `pageWake` |
| SETX-09 | low | CONFIRMED | Use `atomicfile::syncDir` |
| SETX-10 | low | CONFIRMED-WITH-CORRECTED-FIX | The report's clamp leaves the hand-written block on top; lower it in its text (tested under UBSan) |
