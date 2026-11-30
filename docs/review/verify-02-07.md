# Verification of reviews 02 (SET) and 07 (EXT)

An adversarial check of every finding in `docs/review/02-ui-settings.md` and `docs/review/07-rocknix-store-tools.md`.
For each one I read the cited code at the current tree (HEAD `703eb1c`). Where it was cheap I also reproduced the bug
on the host, applied the proposed fix to a scratch copy, and re-ran the reproduction and the related tests.

Verdicts: **CONFIRMED** (the bug is real and the proposed fix is right), **CONFIRMED-WITH-CORRECTED-FIX** (the bug is
real but the diff needs the change given below), **DOWNGRADE** (real, but the severity is lower), **REJECTED**.

---

## Report 02: UI settings

### SET-01: WAV chunk length near 4 GiB makes banana-ui hang
**Verdict: CONFIRMED**

- Reproduced. I built `loadWav` from `ui/src/sound.cpp` as it is and gave it a 44-byte RIFF/WAVE/`LIST` file with
  `len = 0xFFFFFFF8`. It hung (`timeout 5` returned rc=124). `8 + len` wraps to 0 in `uint32_t`.
- The proposed diff applies. With it, the same file returns `false` at once, and `/dev/zero` also returns `false` at
  once (the stat/`S_ISREG` check). Moving `#include <sys/stat.h>` out of the `#ifdef` is needed and is enough.
  `tests/wav-test.cpp` already includes `sys/stat.h`, so including it twice is harmless.
- One side claim is wrong: a theme sound that names a **FIFO** blocks earlier, in `theme.cpp` `themeFile()`
  (`std::ifstream(name)` opens it, and an open on a FIFO blocks until a writer appears). `loadWav` is never reached, so
  this diff does not cover the FIFO case. That case is not reachable from the card (exFAT has no FIFOs). Only an
  absolute path to a system FIFO reaches it, for example `run-retroarch`'s. If the implementer wants to close it too,
  this optional extra hunk works:
  ```diff
  --- a/ui/src/theme.cpp
  +++ b/ui/src/theme.cpp
  @@ static std::string themeFile(const Dirs& dirs, const std::string& name)
   		if (name.empty()) return "";
  -		if (name[0] == '/') return std::ifstream(name) ? name : "";
  -		for (auto& dir : dirs) { std::string p = dir + "/" + name; if (std::ifstream(p)) return p; }
  +		// (a regular file only: opening a FIFO a theme names blocks for ever)
  +		auto reg = [](const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode); };
  +		if (name[0] == '/') return reg(name) && std::ifstream(name) ? name : "";
  +		for (auto& dir : dirs) { std::string p = dir + "/" + name; if (reg(p) && std::ifstream(p)) return p; }
   		return "";
  ```
  (`#include <sys/stat.h>` in theme.cpp if it isn't there.)

### SET-02: Expressions grow strings without limit
**Verdict: CONFIRMED**

- Reproduced with a host build of `ui/src/expr.cpp` and a 5-line driver. Six nested `replace(...,'a','aaaaaaaaaa')`
  give 10^7 bytes. Seven levels were still running after 20 s (rc=124). No evaluation budget exists elsewhere.
  `layout.cpp` evaluates `vars` per screen per frame (lines 1701 and 1744).
- I applied the proposed `replace` and `ADD` hunks to a copy. The 7-level case finishes in 4 ms and returns 65536
  bytes. On small inputs (`'abcabc'/'b'/'XY'`, `'xx'/'x'/'xx'`, an empty replacement, `'ab'+1`) the results match the
  old code byte for byte. `MAX_STR` must be declared before `call()`, for example at the top of `namespace banana` in
  expr.cpp. Also add the TEMPLATE cap, as the report says.
- Parity: `tools/theme-studio/tests/expr.test.js` (350/350 pass) checks `expr.js` against expr.cpp and against the
  wasm build. No case reaches 64 KB, so the cap does not break parity. For true parity, give `expr.js` the same cap
  and rebuild `wasm/banana-engine.js` when convenient.

### SET-03: theme.cpp's JSON reader recurses without a depth limit
**Verdict: CONFIRMED**

- Reproduced. I copied `struct Json` (theme.cpp:20-78) verbatim and parsed 200000 nested `{"a":`. It crashed with
  SIGSEGV (rc=139). The reader runs for every theme in the folder via `userThemes()` (theme.cpp:217).
- With the proposed depth counter the same input gives `ok=0` and returns at once. The diff applies to the current
  code. Real themes nest about 3 levels, so a limit of 64 is safe.

### SET-04: json.cpp duplicate-key check is O(n^2)
**Verdict: CONFIRMED**

- Reproduced. An object with 80000 keys (869 KB) parses in 6.48 s. Reachability is real: `bshare.cpp` reads up to
  1 MB of body (`readBody(..., 1 << 20)`) and calls `parseJson` before it checks the receive mode.
- With the proposed `unordered_map` index the same object parses in 0.049 s. A duplicate key still makes the last
  value win, in the first key's position. The overhead on many small objects (50k `{a,b,c}` objects) is 0.030 s →
  0.034 s, which is acceptable. The diff applies to the current code.

### SET-05: Bshare names a Thor "RG DS"
**Verdict: CONFIRMED-WITH-CORRECTED-FIX**

- The settings text is wrong, but `settings_bshare.cpp` `name()` is only used for the page's own help text ("Seen
  as ..."). What **peers** see comes from the helper: `ui/src/bshare.cpp:218`,
  `m.model = board == "rgds" ? "RG DS" : "RG DS Plus"`, which is used as both alias and `deviceModel`. So on a Thor,
  peers see "RG DS Plus", while the settings page says "RG DS". The proposed diff fixes only the page, so the Verify
  step's "a peer lists it as AYN Thor" would fail.
- The proposed `name()` also ignores `BANANA_BOARD`, so the report's own host check (`BANANA_BOARD=thor`) would still
  show "RG DS Plus". `board_()` is `static` in settings.cpp, so it can't be called from here.
- Corrected diff:
  ```diff
  --- a/ui/src/settings_bshare.cpp
  +++ b/ui/src/settings_bshare.cpp
  @@ std::string name() const
   			std::string n = ui->dsName();
   			if (!n.empty()) return n;
  -			std::string b = readAll("/etc/banana/board");
  -			return b.compare(0, 9, "rgds-plus") == 0 || b.empty() ? "RG DS Plus" : "RG DS";
  +			const char* e = getenv("BANANA_BOARD");	// (the host tests' stand-in, as settings.cpp's board_())
  +			std::string b = e ? e : readAll("/etc/banana/board");
  +			while (!b.empty() && isspace((unsigned char)b.back())) b.pop_back();
  +			// (the same names banana-bshare gives LocalSend peers, bshare.cpp me())
  +			return b == "thor" ? "AYN Thor" : b == "rgds" ? "RG DS" : "RG DS Plus";
  --- a/ui/src/bshare.cpp
  +++ b/ui/src/bshare.cpp
  @@ Me me()
  -		m.model = board == "rgds" ? "RG DS" : "RG DS Plus";
  +		m.model = board == "thor" ? "AYN Thor" : board == "rgds" ? "RG DS" : "RG DS Plus";
  ```
  (Add `#include <cctype>` to settings_bshare.cpp if a build complains about `isspace`.) An empty or missing board
  file still gives "RG DS Plus", so `ui/tests/bshare-test.sh:41` (`alias == "RG DS Plus"` on the host) still passes.
  The speaker-EQ and Updates names can stay as they are: there is no `thor.txt` profile, as the report says.

### SET-06: savePickGames renames an unchecked write over the old list
**Verdict: CONFIRMED-WITH-CORRECTED-FIX**

- The bug is real (settings.cpp:5411-5423: an unchecked `ofstream`, then `rename` every time).
- The proposed diff does not compile or work as written:
  1. `writeAtomic` in settings_defaults.cpp sits inside an anonymous `namespace { }` (line 13), so "expose it in the
     header" means moving it out first. The report's alternative, copying the function, is simpler.
  2. `message` is the Wi-Fi/Bluetooth/LIST help line, and the pick-games page never draws it. The page shows
     `pickError` (settings.cpp:5492). The START path also closes Settings straight after the save, so a `message`
     there is never seen.
  3. The B path already expects a failed save to leave `pickDirty` set (`savePickGames(); if (pickDirty) return
     MOVED;`). START ignores it.
- Corrected diff:
  ```diff
  --- a/ui/src/settings.cpp
  +++ b/ui/src/settings.cpp
  @@ void Settings::savePickGames()
   		if (!pickDirty) return;
  -		std::string tmp = data + "/homesync-games.txt.new";
  -		{
  -			std::ofstream f(tmp);
  -			f << "# Home server > Choose games: the games to sync (Games to sync: Chosen), their first file on the server\n";
  -			for (auto& g : pickGames) if (g.on) f << g.key << "\n";
  -		}
  -		rename(tmp.c_str(), (data + "/homesync-games.txt").c_str());
  +		std::string text = "# Home server > Choose games: the games to sync (Games to sync: Chosen), their first file on the server\n";
  +		for (auto& g : pickGames) if (g.on) text += g.key + "\n";
  +		const std::string path = data + "/homesync-games.txt", tmp = path + ".new";
  +		// (a full card: the short copy is dropped and the old list kept, as setConfValue does)
  +		FILE* w = fopen(tmp.c_str(), "w");
  +		bool ok = w && fwrite(text.data(), 1, text.size(), w) == text.size();
  +		if (w) { ok &= fflush(w) == 0 && fsync(fileno(w)) == 0; ok &= fclose(w) == 0; }
  +		if (!ok || rename(tmp.c_str(), path.c_str()) != 0)
  +		{
  +			unlink(tmp.c_str());
  +			pickError = "The chosen games couldn't be saved: is the card full?";
  +			return;	// (pickDirty stays: the page stays open)
  +		}
  +		pickError.clear();
   		::sync();
   		pickDirty = false;
   	}
  @@ Settings::Result Settings::pressPickGames(Key k)
  -		if (k == Key::START) { savePickGames(); page = LIST; mOpen = false; return CLOSED; }
  +		if (k == Key::START) { savePickGames(); if (pickDirty) return MOVED; page = LIST; mOpen = false; return CLOSED; }
  ```
  `unistd.h` and `cstdio` are already included in settings.cpp.

### SET-07: The video element's size is cast from float to int without a range check
**Verdict: CONFIRMED**

- `boxOf` (layout.cpp:1341-1369) never limits `w`, `h` or `scale`, so `(int)bw` at line 1301 is undefined behaviour
  for `"=1e30"`.
- `intIn(bw, 0, 8192)` is correct and also maps NaN to 0, which becomes 2. Today x86 gives INT_MIN (so 2) and aarch64
  saturates to INT_MAX. With the fix, a huge value becomes 8192, and `VideoPlayer::open` (video.cpp:45) still refuses
  `w*h > 4096^2`. Behaviour is the same, without the undefined cast. The diff applies.

### SET-08: NetworkManager mode cannot read UTF-8 SSIDs that wifi.cpp saves as hex
**Verdict: CONFIRMED (raise the severity to medium; the "Thor not affected" note is wrong)**

- `wifi.cpp:170-174` writes hex for any byte above 0x7e. `wifi-nm` `conf_get` matches only `ssid="..."`.
- The severity note is wrong. The ROCKNIX image route ships
  `rocknix/packages/ui/banana-frontend/sources/hw.conf` with `HW_SERVICES=systemd`, and hw-thor.conf only adds lines.
  So **the Thor on ROCKNIX uses wifi-nm** and is affected. The failure is also worse than "does nothing":
  `conf_get ssid | head -n 1` then picks the next *quoted* SSID (an older network), and `conf_get psk` returns the new
  network's psk, so `up` tries the wrong pair.
- The fix is right. wpa_supplicant reads a quoted SSID as raw bytes up to the last `"`, and wifi.cpp's own `ssidOf`
  does the same (wifi.cpp:101-104), so the RG DS (wpa_supplicant) also keeps working. No host test depends on the hex
  form.

---

## Report 07: ROCKNIX, Store, tools and CI

### EXT-01: CI is red: billing, and `sh -n` fails on a bash script
**Verdict: CONFIRMED**

- `gh run list` shows every recent run failing in 1-5 s, which matches the billing block. Locally, the current
  "Shell scripts parse" loop under dash prints `tools/rocknix-sideload.sh: 18: Syntax error: "(" unexpected`. That
  file is `#!/usr/bin/env bash`.
- I ran the proposed loop, including the five ROCKNIX-side scripts, under dash: rc=0, no output. All five files exist.
  The line numbers in the report are off by about 3 (the step is at ci.yml:63-64 now), which doesn't matter.

### EXT-02: Store: `dest`, `folder` or `entry` with `..` can replace or delete directories and write files as root
**Verdict: DOWNGRADE to medium, with a corrected fix**

- Reproduced. I downloaded the pinned `rocknixds-store` (`ed9e3b5`), applied 0001-0003 and ran the PoC. `victim/`
  lost `precious`, and `escaped.sh` was written at `<ROOT>/`. The same holds in ROCKNIX mode, because `P()` also
  joins `ROOT + "/storage/../victim"`.
- Why I downgraded it: the same package author already runs code as root through `post_install`
  (`install()`, line ~1154) and through the launch scripts. So for a hostile package this adds no new capability. It
  remains a robustness bug: a mistaken `app.json` can wipe data.
- The proposed check works. With it in a scratch 0004, the PoC prints
  `FAIL evil: dest must be a plain path under /storage`, `<ROOT>` is untouched, and
  `store/test-banana.py` still prints `banana store: OK`. Two corrections:
  1. `posixpath.normpath(p) != p` alone already rejects `..`, `.`, `//` and a trailing `/`. The extra `"/../" in`
     tests are redundant.
  2. The proposed check does **not** stop a plain but destructive `dest` such as `/storage/roms` (BananaOS
     `/data/roms`) or `/storage/.config`. `install()` would `os.replace` and `rmtree` the whole ROM folder. The
     catalog's real dests are all one folder below `/storage/.config/rocknixds/` or `/storage/roms/ports/`
     (PortMaster), so allow only those.
- Corrected `layout()` hunk for `0004-store-layout-paths-confined.patch` (plus `import posixpath` after `import os`):
  ```python
      for k in ("dest", "folder"):
          p = str(lay[k])
          if not p.startswith("/storage/") or posixpath.normpath(p) != p:
              raise Fail("%s: %s must be a plain path under /storage" % (i, k))
      # dest: one folder of its own under the apps' place or Ports, never the Store's own folders or a whole data folder
      d = lay["dest"]
      parent, name = posixpath.split(d)
      if parent not in ("/storage/.config/rocknixds", "/storage/roms/ports") or name in ("store", "apps") or name.startswith("."):
          raise Fail("%s: dest must be a folder of its own under /storage/.config/rocknixds or /storage/roms/ports" % i)
      e = str(lay["entry"])
      if e and (e != posixpath.basename(e) or e.startswith(".")):
          raise Fail("%s: bad entry name" % i)
  ```
  `folder` needs no allow-list, because only `entry` and `images/` files are written into it, and the `entry` rule
  confines those. The current catalog (ereaderds, gbads, bank, portmaster, and the defaults of dodakvarter and
  bshare) passes. The `banana_path()` `..` guard and `safe_rel(entry)` in `list_in_menu()` are fine as extra guards
  but are not needed once `layout()` checks these, because `stored_layout()` also goes through `layout()`.
  `tools/rocknix-banana.sh:59` copies `*.patch`, so the ROCKNIX route picks up 0004, and it sorts before 0010.

### EXT-03: Store trust model: a mutable catalog, and checksums from the same GitHub release
**Verdict: CONFIRMED (a design decision for the owner, not a code bug)**

- The code matches the description. `CATALOG_URL` is `raw.githubusercontent.com/JorreFog/BananaLinux/main/...`
  (patched line 75). `release_of()` takes `sha256` from the same API answer's `assets[].digest` (lines 502-504).
  Only PortMaster's release is pinned in `store/catalog.json`.
- This is ordinary app-store supply-chain trust. The local agent should **not** choose between options 1, 2 and 3
  without the owner. Option 1 (pin every release) moves the trust onto the catalog's `main` branch, which is still
  unsigned. Only option 2 removes that. No hardware work is involved.

### EXT-04: The Store's test and Theme Studio's tests never run in CI
**Verdict: CONFIRMED-WITH-CORRECTED-FIX**

- True: ci.yml runs `make test` without `ROCKNIXDS_STORE`, and never runs `make theme-studio`. The Store step as
  proposed works: I ran the same download, `git apply` and test locally, and it printed `banana store: OK`.
  `expr.test.js` (350/350) and `optimize.test.js` (86/86) pass, and `wasm/banana-engine.js` is tracked in git.
- The Theme Studio step as proposed would turn CI red:
  1. `tools/theme-studio/tests/schema.test.py` **fails today** on `thor-oled.json`
     (`'saver' was unexpected at ['screens']`, and its library top and bottom screens don't validate).
     `docs/theme.schema.json` is behind the engine. Fix the schema first, as its own item, then add this test.
  2. `pip install jsonschema` on the ubuntu-24.04 runner's system Python is refused (PEP 668, externally managed).
     Use `sudo apt-get install -y python3-jsonschema` when the schema test is added.
- Corrected second step (the Store step stays as proposed):
  ```yaml
      - name: Theme Studio (the expression port vs the engine, Optimize)
        run: node tools/theme-studio/tests/expr.test.js && node tools/theme-studio/tests/optimize.test.js
  ```

### EXT-05: The CI Thor image job clones ROCKNIX into the repository's own `rocknix/`
**Verdict: CONFIRMED**

- `rocknix/` is tracked (README.md, ROCKNIX, packages, patches, sideload, tests), so the `git clone ... rocknix` at
  ci.yml:148 fails.
- The rename to `rocknix-dist` is complete: clone, checkout, `rocknix-banana.sh`, both cache paths, `make` and the
  artifact paths. `rocknix-banana.sh` takes a relative path without `cd`. The docs clone into `../rocknix`, outside
  the repo, so they need no change. The job also `needs: checks`, so it stays blocked until EXT-01 is fixed.

### EXT-06: The ROCKNIX image doesn't ship steam-thorbtn.py
**Verdict: CONFIRMED**

- `grep` finds `steam-thorbtn.py` only in the sideload kit, `start_banana.sh:67-68` and `rocknix-sideload.sh`.
  Neither `rocknix-banana.sh` nor `package.mk` installs it.
- The three-part fix is right. The heredoc is `<<'EOF2'` (quoted), so `$T` is expanded when Steam.sh runs, as it
  should be. `python3` is in the image (start_banana.sh already runs `es-systems-to-banana.py` with it). The final
  check needs the hardware.

### EXT-07: Theme Studio's preview server accepts cross-site POSTs
**Verdict: CONFIRMED-WITH-CORRECTED-FIX**

- Reproduced. With `serve.py --themes-dir <tmp>` running, a `curl` with `Origin: http://evil.example` and
  `Content-Type: text/plain` got `{"ok": true}`. `<tmp>/x.json` and `<tmp>/a/b.sh` were written.
  `render.js` already sends `content-type: application/json`, and so does `serve.test.py`, so requiring it breaks
  nothing.
- The proposed `_trusted` has a bug: `host.split(":")[0]` turns `[::1]:8777` into `[`, which rejects IPv6 loopback.
  It also doesn't say how to allow `--host 0.0.0.0`.
- Corrected version, tested on a patched Handler. Evil origin with text/plain: 403. No origin with text/plain: 403.
  Same origin with JSON: 200. A DNS-rebinding `Host: evil.example`: 403. A plain GET: 200. `Host: [::1]:port`: 200.
  ```python
      def _allowed_hosts(self):
          port = self.server.server_port
          names = {"127.0.0.1", "localhost", "[::1]"}
          bind = str(self.server.server_address[0])
          if bind not in ("", "0.0.0.0", "::", "127.0.0.1", "::1", "localhost"):	# (--host <a LAN address>)
              names.add("[%s]" % bind if ":" in bind else bind)
          return names | {"%s:%d" % (n, port) for n in names}

      def _trusted(self, post):
          hosts = self._allowed_hosts()
          if (self.headers.get("host") or "").strip().lower() not in hosts:	# (DNS rebinding)
              return False
          origin = self.headers.get("origin")
          if origin is not None and origin.rstrip("/").lower() not in {"http://" + h for h in hosts}:
              return False
          # a cross-site "simple" POST can't send this without a preflight, which this server never answers
          return not post or (self.headers.get("content-type") or "").lower().startswith("application/json")
  ```
  In `do_GET`, add `if path.startswith("/api/") and not self._trusted(False): return self._send(403, "forbidden",
  "text/plain")`. Put the same check with `True` at the top of `do_POST`.

### EXT-08: ROCKNIX package.mk files have no PKG_SHA256
**Verdict: CONFIRMED**

- `grep PKG_SHA256 rocknix/` finds nothing. Buildroot's `github` helper downloads the same
  `github.com/<o>/<r>/archive/<ref>.tar.gz` URL as the ROCKNIX `PKG_URL`s, so the `rocknixds-store.hash` value
  (`199771...ada0`) applies to banana-apps, and `mame-gnw.hash` (`0929cc...9f84`) applies to mame-gnw.
- I could not re-download them here (the proxy refuses github.com with 403), so the four other values must be computed
  as the report says. The severity (low) stands.

### EXT-09: rocknix-register.py silently skips an emulator it can't register
**Verdict: CONFIRMED**

- `add_cores` (line 83-84) `continue`s and `add_features` (line 100) skips without a word. I checked the ROCKNIX pin
  (`4fc79d7`, fetched from raw.githubusercontent.com). All 14 systems the script uses have an `add_es_system` line,
  including famicom, sfc and genesis, and `es_features.cfg` matches the retroarch `<cores>` regex. So **no
  allow-list is needed** at today's pin, and exiting non-zero won't break the current build.
- `rocknix/tests/register.sh` only has nds and gba (with their packages present), so the change keeps it passing.
  `rocknix-banana.sh` runs under `set -e`, so a non-zero exit stops the build, as intended. Record a miss in both
  places (`add_cores`' `if not m` and `add_features`' retroarch `if m:` else), then `sys.exit(...)` after both edits.

---

## Summary

| ID | Verdict | Note |
|----|---------|------|
| SET-01 | CONFIRMED | Reproduced the hang. The fix works. The FIFO case is in `themeFile()`; an optional hunk is given |
| SET-02 | CONFIRMED | Reproduced. The fix is linear and capped; declare `MAX_STR` before `call()` |
| SET-03 | CONFIRMED | Reproduced the SIGSEGV. The depth limit fixes it |
| SET-04 | CONFIRMED | 6.48 s → 0.049 s. Last-wins order is kept |
| SET-05 | CONFIRMED-WITH-CORRECTED-FIX | Peers' name comes from `bshare.cpp:218`; honour `BANANA_BOARD` |
| SET-06 | CONFIRMED-WITH-CORRECTED-FIX | `writeAtomic` is in an anonymous namespace; show `pickError`; START must check `pickDirty` |
| SET-07 | CONFIRMED | |
| SET-08 | CONFIRMED (raise to medium) | The ROCKNIX Thor image uses wifi-nm (`HW_SERVICES=systemd`) |
| EXT-01 | CONFIRMED | Reproduced under dash. The new loop passes |
| EXT-02 | DOWNGRADE to medium (fix corrected) | `post_install` already runs as root; also block whole-folder dests such as `/storage/roms` |
| EXT-03 | CONFIRMED (owner's decision) | |
| EXT-04 | CONFIRMED-WITH-CORRECTED-FIX | `schema.test.py` fails today; `pip install` is refused on ubuntu-24.04 |
| EXT-05 | CONFIRMED | |
| EXT-06 | CONFIRMED | |
| EXT-07 | CONFIRMED-WITH-CORRECTED-FIX | `[::1]` host parsing; allow a `--host` LAN address |
| EXT-08 | CONFIRMED | The two known hashes match the Buildroot ones; the others are not re-verified (github.com is blocked here) |
| EXT-09 | CONFIRMED | All 14 systems exist at the ROCKNIX pin; no allow-list needed |
