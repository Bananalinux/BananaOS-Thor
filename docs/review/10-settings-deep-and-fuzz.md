# Review 10: settings.cpp page by page, and the ui/fuzz harnesses (AREA: SETX)

Scope: `ui/src/settings.cpp` (8160 lines: every page's open / press / touch / save path, its jobs and its writers) and
`ui/fuzz/`. Findings already in `02-ui-settings.md` (SET-01..08) and `03-ui-library-network.md` (LIB-01, the Bshare
body parser) are not repeated.

How I checked: by reading the code; SETX-10 by a scratch fuzz harness; SETX-01, -02 and -04 by running the host build of banana-ui
(`ui/banana-ui`, headless, `BANANA_BOARD=thor`, the fixture of `ui/tests/fixture.sh`, the same environment as
`ui/tests/setup-thor.sh`) in a scratch directory. The fuzzers ran from a scratch copy of `ui/fuzz/run.sh` with the
one-line build fix of SETX-03 applied; nothing in the repository was changed except this file.

---

### SETX-01: A tap on the PC games page changes whatever Settings row was selected last (silently; Restart / Shut down after two taps)
- Severity: high
- Location: ui/src/settings.cpp:1996-2110 (`Settings::touch`), ui/src/settings_pc.cpp:57-65 (`openPcGames`)
- Problem: `touch()` sends each page to its own handler (`QUICK`, `NETWORKS`, ..., `UPDATES`) but has no case for
  `page == PCGAMES`. `openPcGames()` sets `inGroups = false`, so a tap on the PC games hub falls through to the code
  for the Settings list: a tap on the bottom chips' right half calls `change(1)` on `items[sel]`, and a tap in the
  list area selects, then on a second tap changes, a Settings row the user cannot see. `sel` is whatever row Settings
  was left on (or row 0). Depending on that row, tapping "A Open" (the chip the page draws at the bottom right) turns
  the volume up, switches the theme or Wi-Fi off, changes the DS emulator, or, on Sleep / Restart / Shut down (two
  presses arm and fire an ACTION row), puts the handheld to sleep or restarts it. The PC game is never opened. The
  hub is the Thor's PC games tile (`pcHub()` is false on the RG DS), and the Thor's bottom panel is a touchscreen, so
  every Thor user who taps this page hits it.
- Evidence (host build, `BANANA_BOARD=thor`, `BANANA_PCGAMES=system/rootfs/usr/libexec/banana/pc-games`, one game in
  `BANANA_PC_ROMS`):
  ```
  script: home 0; section Display & sound; rowstate; press start; pcgames; pcstate;
          touch 1 600 440; touch 1 600 440; touch 1 600 440; rowstate; pcstate
  banana-ui: rowstate: row sel=15 Display & sound|Volume|||50%|volume
  banana-ui: pcgames open
  banana-ui: pcstate: level=0 filter=0 shown=1 game=Alpha state=installed
  banana-ui: touch 600 440: settings result 2        (x3)
  banana-ui: rowstate: row sel=15 Display & sound|Volume|||80%|volume
  banana-ui: pcstate: level=0 filter=0 shown=1 game=Alpha state=installed     <- the game never opened
  ```
- Fix: route the page, and never let a non-LIST page reach the list code again:
  ```diff
  --- a/ui/src/settings.cpp
  +++ b/ui/src/settings.cpp
  @@ Settings::Result Settings::touch(float x, float y, bool down)
   		if (page == QUICK) return touchQuick(cx, cy);
  +		if (page == PCGAMES)
  +		{
  +			// the chips (renderPc: B Back on the left, A Open / OK on the right); rows: not by touch yet
  +			if (downY >= 418 && downY <= 466) return pressPc(downX < 320 ? Key::B : Key::A);
  +			return NONE;
  +		}
   		if (page == NETWORKS) return touchNetworks(cx, cy);
  @@
   		if (inGroups)
   		{
  ...
   		}
  +		if (page != LIST) return NONE;	// (a page without a touch handler: never the hidden list's rows)
   		int gEnd = groupEnd(groupOf(sel));
  ```
  Better still, add a `touchPc()` in settings_pc.cpp that maps a tap on a row (renderPc's `rowY`, `pitch`, `rowH`,
  `VIS`, `pcTop`) to selecting it and a second tap to `pressPc(Key::A)`, as `touchNetworks` does.
- Verify: add to `ui/tests/setup-thor.sh` after the `pc` run:
  `ts_run pctouch "home 0; section Display & sound; rowstate; press start; pcgames; touch 1 600 440; rowstate; pcstate"`
  with the same environment as `pc`, then `ts_check pctouch "level=1"` (the game's sheet opened) and check that the
  two `rowstate` lines show the same value. Run `ui/tests/run.sh` (or `sh ui/tests/setup-thor.sh`).
- Needs hardware: no

### SETX-02: Thor: Nintendo DS > Widescreen is never saved (it writes /storage/bananads, which neither Thor route reads)
- Severity: medium
- Location: ui/src/settings.cpp:746-752
- Problem: the Widescreen row's file is `"/storage/bananads/bananads.conf"`. On the Thor's own image (docs/THOR-OS.md)
  there is no `/storage`: `setConfValue` cannot create `bananads.conf.new` there and returns without a word, so the
  row shows "On" until Settings is opened again and then "Off", and BananaDS never sees it. BananaDS on that image
  reads `/data/bananads/bananads.conf` (run-bananads:6,29, and the BananaDS page's own rows, settings.cpp:780). On the
  ROCKNIX route BananaDS reads `/storage/.config/bananads/bananads.conf`
  (rocknix/packages/emulators/standalone/bananads-sa/scripts/start_bananads.sh:14,23), not `/storage/bananads/`.
  So the row works on neither route.
- Evidence (host build, `BANANA_BOARD=thor`):
  ```
  rowstate: row sel=1 Nintendo DS|Widescreen|render.widescreen|/storage/bananads/bananads.conf|Off|choice
  press right ->      ... |On|choice
  Settings closed and opened again ->  ... |Off|choice
  ls /storage -> No such file or directory
  ```
- Fix:
  ```diff
  -		if (board_() == "thor")
  -		{
  -			add(N, "nds", "Widescreen", "...",
  -				"/storage/bananads/bananads.conf", "render.widescreen", { "Off", "On" }, { "off", "16:9" });
  +		if (board_() == "thor")
  +		{
  +			// BananaDS's own file: Banana's image keeps it on the card (run-bananads), ROCKNIX's in .config (start_bananads.sh)
  +			const std::string wide = getenv("BANANA_ROCKNIX") ? "/storage/.config/bananads/bananads.conf" : "/data/bananads/bananads.conf";
  +			add(N, "nds", "Widescreen", "...", wide, "render.widescreen", { "Off", "On" }, { "off", "16:9" });
  ```
  `save()` already runs `mkdir -p /data/bananads` for files under `/data/bananads/` (settings.cpp:1499). For the
  ROCKNIX path add the same `mkdir -p` for `/storage/.config/bananads`. Also make `setConfValue` report failure
  (return `bool`) and have `save()` set `message = "Couldn't save: the card can't be written."` when it fails, so a
  wrong path is never silent again.
- Verify: host run as above (`BANANA_BOARD=thor`, `BANANA_DS_ROOT` unset): after `press right`, `grep widescreen
  /data/bananads/bananads.conf` on a scratch root (or point the path through an env stand-in as `BANANA_DS_ROOT` does
  for `dsRoot()`), and the row still reads On after Settings is opened again. On the Thor: turn it on, start a 3D DS
  game, the top panel is filled 16:9.
- Needs hardware: no (host); yes to see the picture

### SETX-03: `make fuzz` / `ui/fuzz/run.sh` does not build: the sources' `-Isrc` is missing
- Severity: medium (the six fuzz targets have silently not been runnable; CI does not run them)
- Location: ui/fuzz/run.sh:27; ui/Makefile:20 (`UI_FLAGS = -Isrc`)
- Problem: run.sh compiles every `SRC` file of ui/Makefile with `FLAGS` that lack the Makefile's `-Isrc`. Since the
  Pokémon companion sources were added, `settings.cpp` includes `gba/host.h` -> `nds/session.h`, which includes
  `"nds/logic.h"` relative to `src/`. The build stops at the first object:
  ```
  In file included from ui/src/settings.cpp:11:
  In file included from ui/src/gba/host.h:9:
  ui/src/gba/../nds/session.h:11:10: fatal error: 'nds/logic.h' file not found
  ```
  `set -e` is on, so `make fuzz` exits non-zero before any target runs. (On a fresh Ubuntu host the link also needs
  the compiler-rt runtimes: `apt-get install libclang-rt-18-dev`, else `libclang_rt.fuzzer-x86_64.a` is missing.)
- Fix:
  ```diff
  --- a/ui/fuzz/run.sh
  +++ b/ui/fuzz/run.sh
  -FLAGS="-std=c++17 -O1 -g $SAN $(pkg-config --cflags freetype2 libdrm zlib)"
  +FLAGS="-std=c++17 -O1 -g -I$HERE/src $SAN $(pkg-config --cflags freetype2 libdrm zlib)"
  ```
  And note the runtime package in the header comment (`# needs clang and its compiler-rt (Ubuntu: libclang-rt-18-dev)`).
  Consider a CI job that runs `FUZZ_SECONDS=30 make fuzz`, so the build can't rot again.
- Verify: `FUZZ_SECONDS=3 sh ui/fuzz/run.sh` ends with `fuzz: no crashes`. With the fix applied in a scratch copy
  it did (all six targets built and ran; regression inputs replayed).
- Needs hardware: no

### SETX-04: Choose games (and Home server > Server) freeze the menu until the previous server request ends
- Severity: medium
- Location: ui/src/wifi.cpp:245-247 (`Job::start` joins a running thread); ui/src/settings.cpp:5366-5378
  (`openPickGames`), 8037-8045 (`startPairing`), 6758-6769 (`ENTRY_HS_ADDR` probe), 7332 (`SA_HOME`)
- Problem: `wifi::Job::start()` begins with `if (th.joinable()) th.join();`, so starting a job that is still running
  blocks the UI thread until the old command exits. Most callers check `running()` first, and pressArt's comment
  says why ("the whole menu still until it does"). Three do not:
  - `openPickGames()` starts `banana-sync ... games` unconditionally. Open Choose games, press B while the list is
    loading (`pressPickGames` lets B out at any time), press A on Choose games again: the menu hangs until the first
    request ends. banana-sync's requests time out after 60 s (sync.cpp:425, connect 10 s), so up to a minute
    with a slow or unreachable server.
  - `startPairing()` guards only `hsStep == 3`. While `discover` (hsStep 1) or `probe <address>` (hsStep 2, typed
    address, `hello` with a 5 s timeout and more) runs, A on Server again (or Pair on the setup's Home server
    slide, `SA_HOME`) joins it.
- Evidence (host build, a stand-in banana-sync whose `games` sleeps 6 s): `section Home server; press up x3; press a;
  press b` takes 6.1 s in all; adding a second `press a` takes 12.2 s: the second open waited the whole 6 s for the
  first request before starting its own, instead of the two overlapping.
- Fix: don't start a job that is running; keep the page in its loading state instead.
  ```diff
  @@ void Settings::openPickGames()
  -		pickGames.clear(); pickSys.clear(); pickError.clear();
  +		if (pickJob.running()) { page = PICKGAMES; pickLoading = true; return; }	// (the list asked for already: it comes)
  +		pickGames.clear(); pickSys.clear(); pickError.clear();
  @@ void Settings::startPairing()
  -		if (hsStep == 3) return;	// (waiting for RomM's approval or the server's answer)
  +		if (hsStep == 3 || hsJob.running()) return;	// (waiting for RomM's approval, or discover / probe still asking)
  @@ case ENTRY_HS_ADDR:
  +			if (hsJob.running()) { message = "Still asking the last address..."; return MOVED; }
   			hsStep = 2;
  ```
  (Optionally make `Job::start` itself refuse while `running()` and return `false`, so no future caller can block.)
- Verify: with the 6 s stand-in above (`BANANA_SYNC=<script>`, a paired `romsync.json`), the script
  `section Home server; press up; press up; press up; press a; press b; press a` finishes in about 6 s, and the
  page shows the list when it comes. On the Thor: pair with a server, switch it off, open Choose games, B, A: the
  menu still moves.
- Needs hardware: no

### SETX-05: Thor's own image gets the ROCKNIX route's DS emulator list: "melonDS" silently runs DraStic, SuperDrastic's page is hidden
- Severity: medium
- Location: ui/src/settings.cpp:728-737 (Emulator row), 768-770 (SuperDrastic page); system/rootfs/usr/libexec/banana/run-nds:29-31
- Problem: Settings decides the DS rows with `board_() == "thor"`, which is true on both Thor routes. The three-way
  list (BananaDS, melonDS, DraStic) and the hidden SuperDrastic page are written for the ROCKNIX route
  (`run-rocknix:24-29`, "the Thor's is ROCKNIX's, set up there"). The Thor's own Buildroot image (THOR-OS.md;
  `banana_thor_defconfig:78-80` ships SuperDrastic, DraStic and BananaDS, no melonDS) starts DS games with
  `run-nds`, which accepts only `bananads|superdrastic` and turns anything else into `superdrastic`. So on the
  Thor image: choosing melonDS runs DraStic with no word; and SuperDrastic's settings (shader, 3D resolution, CPU
  clock, hotkeys, Reset) cannot be reached although that is the emulator running. The route is known from
  `BANANA_ROCKNIX` (set by start_banana.sh; settings.cpp already uses it for the Sleep rows and Confirm button).
- Fix:
  ```diff
  -		if (board_() == "thor")
  +		if (board_() == "thor" && getenv("BANANA_ROCKNIX"))
   		{
   			// (the AYN Thor: ROCKNIX's DS emulators and BananaDS; run-rocknix starts the one chosen here)
  @@
  -		// (not on the AYN Thor: SuperDrastic is the RG DS's DraStic; the Thor's is ROCKNIX's, set up there)
  -		if (board_() != "thor")
  +		// (not on ROCKNIX: its DraStic is ROCKNIX's, set up there; Banana's own images, the Thor's included, have SuperDrastic)
  +		if (!getenv("BANANA_ROCKNIX"))
   			add(N, "nds", "SuperDrastic", ...);
  ```
  A card already set to `nds_emulator = melonds` then shows the value as it is (load() keeps unknown values); run-nds
  keeps running DraStic for it, which is what happens today.
- Verify: `BANANA_BOARD=thor` host run (no `BANANA_ROCKNIX`): `section Nintendo DS` lists Emulator with SuperDrastic /
  BananaDS and a SuperDrastic row; with `BANANA_ROCKNIX=1` the three-way list as now. `sh ui/tests/setup-thor.sh` still
  passes (update its expectations if it checks the DS rows).
- Needs hardware: no

### SETX-06: Settings writers can leave a short or lost file on the exFAT card (no directory fsync; a read error truncates; plain overwrites)
- Severity: medium
- Location: ui/src/settings.cpp:93-118 (`setConfValue`), 6088-6118 (`setPerGame`), 6638-6661 (`setDsName`),
  1464 and 1790 (`banana/backlight`), 7058, 7085, 7295 (`setup-step`, `setup-done`)
- Problem: `/data` is exFAT (rcS:90, no journal, mounted without `sync`). Three separate gaps:
  1. Read errors truncate. `setConfValue` reads the old file with `getline` and stops on the first failure, but only
     checks that the stream opened. An I/O error in the middle of the file (a worn card, the reason the "can't be
     read" check exists) ends the loop early; the shortened `out` is then written and renamed over the original, and
     every key after the bad sector is gone (RetroArch's ~1500-line retroarch.cfg, settings.conf). `setPerGame` has
     the same loop.
  2. The rename is not made durable. The new file is fsynced, but the directory is not. On exFAT the rename rewrites
     the directory entries and frees the old file's clusters; until the directory and the allocation bitmap reach the
     card, a power cut (the battery running out mid-change is the usual case on a handheld) can leave the old name
     pointing at freed clusters or no entry at all. rcS runs `fsck.exfat -y` at boot, which can then drop the file.
  3. Plain overwrites. `std::ofstream(data + "/backlight")` truncates and rewrites on every brightness step; a cut
     between the two leaves an empty file, which bananad throws away (both panels back to the kernel's default, the
     very case the comment at 1460 guards against). `setup-done` the same: an empty one runs the first-time setup
     again. `setPerGame` also ignores `fclose`'s result, and its last-entry `unlink` is unchecked.
- Fix: one helper, used by all of them (settings_defaults.cpp already has `writeAtomic`; extend and share it):
  ```cpp
  // settings_defaults.h
  bool writeAtomic(const std::string& path, const std::string& text);	// tmp, fsync, rename, fsync of the folder
  // settings_defaults.cpp
  bool writeAtomic(const std::string& path, const std::string& text)
  {
  	const std::string tmp = path + ".new";
  	FILE* w = fopen(tmp.c_str(), "w");
  	if (!w) return false;
  	bool ok = fwrite(text.data(), 1, text.size(), w) == text.size();
  	ok = fflush(w) == 0 && fsync(fileno(w)) == 0 && ok;
  	ok = fclose(w) == 0 && ok;
  	if (!ok || rename(tmp.c_str(), path.c_str()) != 0) { unlink(tmp.c_str()); return false; }
  	const size_t s = path.rfind('/');
  	int d = open(s == std::string::npos ? "." : path.substr(0, s ? s : 1).c_str(), O_RDONLY | O_DIRECTORY);
  	if (d >= 0) { fsync(d); close(d); }	// (the rename itself on the card: exFAT has no journal)
  	return true;
  }
  ```
  In `setConfValue` and `setPerGame`, after the read loop: `if (f.bad()) return;` (or `!f.eof()`), then
  `writeAtomic(path, out)`. Replace the `std::ofstream(...) <<` writes of `backlight`, `setup-done` and `setup-step`
  with `writeAtomic`. Make `setConfValue` return the bool (see SETX-02).
- Verify: `ui/tests/run.sh` (the settings tests write through these). A unit check: `setConfValue` on a file whose
  read fails half-way (e.g. a FUSE or `LD_PRELOAD` stub that returns EIO after N bytes) leaves the file unchanged.
  On the Thor: change a setting and pull the battery/power within a second, 10 times; settings.conf is always whole.
- Needs hardware: yes, to see the power-cut effect (the fixes are host-testable)

### SETX-07: Leaving Settings while Screen colours or Speaker EQ is open keeps the unsaved preview (EQ until the next boot)
- Severity: low
- Location: ui/src/settings.cpp:1393-1400 (`close`), 4548-4556 (`openColors` turns the colour table off), 4741-4749
  (`openEq` plays the edits live); ui/src/main.cpp:3355 (the Home menu over a game closes Settings as the game goes on)
- Problem: both pages change the live system while they are open (the colour table off so the page can draw the
  values itself; the EQ curve written to the ALSA plugin as each slider moves) and undo it only in their own
  B / START / A handlers. `close()` does not undo it. When Settings is open over a paused game (START in the Home
  menu, main.cpp:3119-3125) and the game is resumed, main.cpp:3355 calls `settingsView.close()`: the game then
  plays with the panel's correction off, and with the unsaved EQ edits. main.cpp reapplies the colours after the
  game (4082-4083), but nothing reapplies the saved EQ before the next boot (main.cpp:2702 is the only call).
- Fix: in `close()`, before `page = LIST`:
  ```cpp
  if (page == COLORS && setColors) setColors(colSaved);	// (the table as kept)
  if (page == SPEAKEREQ) { eqEdit = eqSaved; eqLive(eqSaved); }	// (the EQ as kept)
  ```
- Verify: on the Thor: start a game, Home, START (Settings), Display & sound > Speaker EQ, move a slider, Home to go
  back to the game: the sound is the saved EQ. Same for Screen colours (correct the bottom panel first): the game's
  panel keeps its correction.
- Needs hardware: yes

### SETX-08: The Volume row runs `volume set` (wpctl on the Thor) synchronously on the UI thread at every step
- Severity: low
- Location: ui/src/settings.cpp:1470-1475 (`save`, `Item::VOLUME`)
- Problem: each LEFT/RIGHT on Volume does `system("/usr/libexec/banana/volume set N")` and waits. load() already moved
  `volume get` to a background job because it cost ~22 ms on the RG DS. On the Thor the script talks to PipeWire
  through `wpctl` (volume:31-43), a new client connection per call; while the sound server is restarting (sleep
  hooks, a Bluetooth sink appearing) `wpctl` can wait for the socket, and the menu stops with it. A held RIGHT repeats
  the call per step. Touch slides (SETX-01's path, or the row) do the same.
- Fix: run it in the background, coalesced: a `wifi::Job volSetJob;` and in save():
  ```cpp
  volWant = atoi(v.c_str());
  if (!volSetJob.running()) volSetJob.start("/usr/libexec/banana/volume set " + std::to_string(volWant) + " 2>/dev/null", sync);
  ```
  and in `update()`, when `volSetJob.take(out)` returns and `volWant` differs from the level just set, start it
  again with `volWant`. `poke("bananad")` after the last one.
- Verify: on the Thor, hold RIGHT on Volume: the bar moves every repeat without stalls; `wpctl get-volume
  @DEFAULT_AUDIO_SINK@` ends at the shown level. Host: `ui/tests/run.sh` still passes (sync mode runs it at once).
- Needs hardware: yes (timing)

### SETX-09: Deleting update packages calls a global `sync()` on the UI thread
- Severity: low
- Location: ui/src/settings.cpp:4226-4238 (`deletePkg`), 4240-4246 (`deleteOldPkgs`: one `sync()` per package)
- Problem: `::sync()` flushes every dirty page of every filesystem and waits. Deleting old packages while anything
  else writes to the card (a Files copy, a scrape, an earlier multi-GB package download's last pages) stalls the
  menu for as long as that writeback takes, once per package removed. Only the directory needs to be durable.
- Fix: drop `::sync()` from `deletePkg`; after the loop in `deleteOldPkgs` (and after a single `deletePkg` from the Y
  key) fsync the updates folder: `int d = open(updatesDir.c_str(), O_RDONLY | O_DIRECTORY); if (d >= 0) { fsync(d); close(d); }`.
- Verify: on the Thor, start a large copy in Files, then X X on an old package in Updates: the list answers at once.
- Needs hardware: yes (timing)

### SETX-10: Joining a network overflows `int` when wifi.conf has `priority=2147483647` (found by a scratch fuzz harness)
- Severity: low
- Location: ui/src/wifi.cpp:182 (`remember`), 206 (`prefer`); reached from Settings > Network (`Settings::join`, settings.cpp:3454-3473)
- Problem: `readConf` reads each block's `priority` with `atoi`, and `remember` / `prefer` write `top + 1`. wifi.conf
  is meant to be edited on a computer (wifi.h's header says so). A block with `priority=2147483647` makes `top + 1`
  signed overflow (undefined behaviour; in practice it wraps), so the network just joined from Settings is written
  with `priority=-2147483648`, the lowest, and wpa_supplicant keeps preferring the hand-written one: "Joining X..."
  then "Couldn't join X" while the other network is in range.
- Evidence: a scratch libFuzzer harness (wifi.conf through `savedNames`, `prefer`, `forget`, `remember`, plus
  `parseScan` / `parseStatus` on the same bytes; 124k runs in 150 s found nothing else). The input below:
  `wifi.cpp:206:59: runtime error: signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'`.
  Reproducer (63 bytes, hex):
  `6e 65 74 77 6f 72 6b 3d 7b 0a 09 73 73 69 64 3d 22 48 6f 6d 65 22 0a 09 70 73 6b 3d 22 31 32 33 34 35 36 37 38 22 0a 09 70 72 69 6f 72 69 74 79 3d 32 31 34 37 34 38 33 36 34 37 0a 7d 0a`
  (`network={\n\tssid="Home"\n\tpsk="12345678"\n\tpriority=2147483647\n}\n`).
- Fix: clamp what is read, so `top + 1` always fits:
  ```diff
  -					else if (k == "priority") cur->priority = atoi(v.c_str());
  +					else if (k == "priority") cur->priority = (int)std::max(0L, std::min(1000000L, strtol(v.c_str(), nullptr, 10)));
  ```
- Verify: add the reproducer as a case in the wifi part of `ui/tests` (or as the seed of a `wificonf` fuzz target, see
  below): after `remember`, the new block's priority is greater than every other block's.
- Needs hardware: no

---

## Fuzzing (ui/fuzz)

All six targets built (with SETX-03's `-I$HERE/src`) and ran 240 s each, two at a time, on a shared 4-CPU host,
after replaying `ui/fuzz/regressions/` (cardfiles 1, expr 10, layout 1 input: all pass). **No crashes, no timeouts,
no leaks, no UBSan reports.** Nothing was added to `ui/fuzz/regressions/` (no new reproducer for an existing target).

| Target | Executions | Speed | Coverage at the end |
|---|---|---|---|
| json | 452k | 1.9k/s | cov 366, ft 1914, corpus 267 |
| expr | 1.69M | 7.0k/s | cov 1256, ft 6122, corpus 1225 |
| zip | 295k | 1.2k/s | cov 230, ft 687, corpus 79 |
| romicon | 1.30M | 5.4k/s | cov 532, ft 874, corpus 123 |
| cardfiles | 23k | 95/s | cov 2862, ft 10055, corpus 590 |
| layout | 4.8k | 19/s | cov 9033, ft 28615, corpus 303 |

Notes for whoever runs them next:
- `layout` (19 exec/s) and `cardfiles` (95 exec/s) are too slow for a few minutes to mean much; each run renders both
  panel sizes / scans a library on disk. Give them `FUZZ_SECONDS=1800` in a nightly job, or add a `-max_len` (the
  corpus grows to 8 MB of themes).
- The known expression blow-ups of SET-02 (`replace`, `+`) were not hit in 1.69M `expr` runs, because the target's
  10 s timeout and 2 GB RSS limit are far above what 3 KB inputs reach within the dictionary. Add SET-02's two inputs
  to `ui/fuzz/regressions/expr/` when that fix lands, and consider `-timeout=2` for `expr` (a frame's evaluation must
  take milliseconds, not seconds).
- SET-04's quadratic JSON object needs ~1 MB inputs; `json`'s corpus stays under 55 KB per input. A regression input
  with 20k keys and `-timeout=1` would guard the fix.

### Parsers with no harness that should have one

Ranked by who controls the bytes:

1. **Bshare's HTTP reader** (`ui/src/bshare.cpp` `readHead`, `readBody`, then `parseJson` of the body): any device on
   the same Wi-Fi. LIB-01 found negative lengths by hand. A harness can feed bytes through a `socketpair` into
   `readHead` + `readBody` with a sink that copies into a `std::string` (limit 1 MB).
2. **The DS ROM reader for the Pokémon companion** (`ui/src/nds/rom.cpp` `loadRom`, `nds/nitro.cpp` NARC/FAT/FNT,
   `nds/townmap.cpp` `readDppt`/`readHgss`) and **the GBA ROM reader** (`gba/gen3rom.cpp` `readGame`/`readRomData`,
   `gba/expansion.cpp`): any ROM file on the card, including hacks. `romicon` only reads the banner.
3. **`library.cpp` `readGamelist`**: a hand-written XML reader for `gamelist.xml`, which ES/ROCKNIX tools and scrapers
   write onto the card. `cardfiles` puts no gamelist.xml in its folders; add one more `ConsumeRandomLengthString()`
   written as `roms/<sys>/gamelist.xml` before the scan.
4. **`theme.cpp`'s own JSON reader** (`readTheme`, SET-03) and **`sound.cpp` `loadWav`** (SET-01's hang): both from a
   theme folder on the card. Add `applyTheme`/`themeAccents` on the fuzzed file, and `loadWav` on a second file, to
   `cardfiles` or a `theme` target.
5. **`gamecomp.cpp` `parseDef`/`loadDef`**: game companion definitions (JSON) from the card. `json` covers the JSON
   syntax but not `parseMem`/`parseNum`'s arithmetic on the values.
6. **Game memory from the emulator** (`nds/ram.cpp` `parseMon`, `pokemon.cpp` `parseReply`): bytes from a running
   (possibly hacked) game over the companion pipe.
7. **wifi.conf** (`wifi.cpp` `readConf`, `savedNames`, `prefer`, `forget`, `remember`) and the wifi/bluetooth tool
   outputs (`parseScan`, `parseStatus`, `bluetooth.cpp` `parseDevices`): the scratch harness used for SETX-10 is
   20 lines (`wifi.cpp` alone links); put it in `ui/fuzz/wificonf.cpp`, add `wificonf` to run.sh's `TARGETS`, and
   save the reproducer above as `ui/fuzz/regressions/wificonf/priority-max` once SETX-10 is fixed.
8. Smaller, from the card: `fetch/jobfile.cpp` (`readJob`, `readOutcomes`, `parseStatus`), `fetch/servers.cpp`
   `loadServers`, `ScreenColors::load` (screen-colors.conf), speaker EQ profiles (`speaker_eq.cpp`), and the image
   decode path of box art / theme pictures (`rnds::decodeFile`; stb itself is fuzzed upstream, the wrapper is not).

---

## Summary

| ID | Severity | Title |
|----|----------|-------|
| SETX-01 | high | A tap on the PC games page changes the hidden Settings row (volume, theme, Wi-Fi; sleep/restart after two taps) |
| SETX-02 | medium | Thor: DS Widescreen writes /storage/bananads, read by neither route: never saved |
| SETX-03 | medium | `make fuzz` / ui/fuzz/run.sh does not build (no `-Isrc`) |
| SETX-04 | medium | Choose games / Server reopened while a request runs: the menu freezes up to 60 s (`Job::start` joins) |
| SETX-05 | medium | Thor image gets the ROCKNIX DS list: melonDS runs DraStic, SuperDrastic's page hidden |
| SETX-06 | medium | Settings writers: read error truncates, no directory fsync on exFAT, plain overwrites |
| SETX-07 | low | Closing Settings over a game keeps the unsaved colour / EQ preview |
| SETX-08 | low | Volume steps run `volume set` (wpctl) synchronously on the UI thread |
| SETX-09 | low | Deleting update packages calls global `sync()` on the UI thread |
| SETX-10 | low | wifi.conf `priority=2147483647`: joining from Settings overflows `int` (lowest priority) |

## Not checked

- The drawing code (render*, box, text caching) beyond the index use in each page's list; settings_v3.cpp,
  settings_quick.cpp, settings_pc.cpp, settings_files.cpp, settings_servers.cpp and settings_bshare.cpp except where a
  settings.cpp path enters them.
- The first-time setup's renderSetup layout and the Steam QR drawing.
- `rocknix-options` calls (`loadRx` / `setRx`) run Python synchronously per press on the ROCKNIX route; I did not
  time them on hardware.
- The fuzz targets' coverage of library.cpp's gamelist reader and theme.cpp's own JSON reader (SET-03 suggests adding
  it); I only ran the six existing targets.
- Anything needing the Thor itself (SETX-06..09's timing and power-cut behaviour).
