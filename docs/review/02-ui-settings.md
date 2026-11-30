# Review 02: banana-ui settings, layout, theme and parsing (AREA: SET)

Scope: `ui/src` settings.cpp, settings_*.cpp/.h, wifi.cpp, bluetooth.cpp, sound.cpp, speaker_eq.cpp, eq/, lang.cpp,
theme.cpp, colors.cpp, layout.cpp, expr.cpp, json.cpp, sheet.h, menu.h.

I reproduced every finding below. I built each one as a small host program in a scratch directory, using the repo's
own source files or the exact function copied out of them. Line numbers are from the current tree.

---

### SET-01: A theme's WAV file with a chunk length near 4 GiB makes banana-ui hang at startup (an endless loop)
- Severity: high
- Location: ui/src/sound.cpp:27-47 (the bad line is 46)
- Problem: `loadWav` walks the RIFF chunks with `at += 8 + len + (len & 1);`. `len` is a `uint32_t`, so
  `8 + len + (len & 1)` is worked out in 32-bit unsigned arithmetic and wraps around. For an unknown chunk (for
  example `LIST`) with `len = 0xFFFFFFF8` or `0xFFFFFFF7`, the step is 0, so `at` never moves and the
  `while (at + 8 <= b.size())` loop never ends. `Sound::Sound` loads the theme's own sounds (`sounds.scroll`,
  `sounds.select`, ... from `rnds::themeFiles.sounds`, filled by theme.cpp:433-437) on the main thread when the menu
  starts. One crafted or corrupt `.wav` in a theme folder on the SD card is enough: banana-ui freezes at every boot
  while that theme is selected.
  Related problem: `themeFile()` (theme.cpp:230) accepts absolute paths and any file `ifstream` can open. A theme
  with `"sounds": {"scroll": "/dev/zero"}`, or a path to a FIFO, makes `loadWav` read forever or until memory runs
  out. A real multi-hundred-MB WAV is also read into memory in full.
- Evidence: I copied `loadWav` verbatim into a host program and fed it `RIFF....WAVE` + `LIST` + `len=0xFFFFFFF8`:
  `timeout 5 ./wav bad.wav; echo rc=$?` printed `rc=124`, which means it was killed after 5 s.
- Fix:
  ```diff
  --- a/ui/src/sound.cpp
  +++ b/ui/src/sound.cpp
  @@ static bool loadWav(
  -		FILE* f = fopen(path.c_str(), "rb");
  -		if (!f) return false;
  +		// a regular file of at most 8 MB (a menu sound is a few KB; /dev/zero or a FIFO named by a theme read for ever)
  +		struct stat st;
  +		if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > 8 * 1024 * 1024) return false;
  +		FILE* f = fopen(path.c_str(), "rb");
  +		if (!f) return false;
   		std::vector<uint8_t> b;
   		uint8_t buf[4096];
   		size_t n;
  -		while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
  +		while ((n = fread(buf, 1, sizeof buf, f)) > 0 && b.size() <= 8u * 1024 * 1024) b.insert(b.end(), buf, buf + n);
  @@
  -			at += 8 + len + (len & 1);
  +			at += 8 + (size_t)len + (len & 1);	// (in size_t: a len near 4 GiB wrapped the 32-bit sum to 0, a loop for ever)
  ```
  `#include <sys/stat.h>` is currently included only under `#ifdef BANANA_ALSA`. Move it out of the `#ifdef`.
- Verify: add a case to `ui/tests/wav-test.cpp` that writes the 44-byte file above (RIFF, WAVE, `LIST`, length
  0xFFFFFFF8) and checks that `loadWav` returns false. Then run `make -C ui tests/wav-test && ui/tests/wav-test`. The
  case must finish at once, not hang.
- Needs hardware: no

### SET-02: A layout theme's expression can grow a string without limit (UI freeze and running out of memory every frame)
- Severity: high
- Location: ui/src/expr.cpp:425-430 (`replace`), ui/src/expr.cpp:480 (`+` on strings); the vars are evaluated per
  screen per frame at ui/src/layout.cpp:1701 and 1744
- Problem: the parser limits nesting (64) and node count (4096), but nothing limits how long a string value can get.
  Two ways to blow it up:
  1. `replace(s, a, b)` with a longer `b` multiplies the length on every nested call. It also runs in O(n^2) time,
     because `s.replace` is done in place in a loop. Seven nested `replace(..., 'a', 'aaaaaaaaaa')` make a string of
     10^8 bytes, and the in-place replace never finishes in practice.
  2. `+` joins strings without a limit. A theme's `vars` are evaluated in order and each can read the ones before it
     (`"b": "=a+a+a+...+a"`, then `"c": "=b+b+..."`), so a few vars give gigabytes.

  Layout themes come from the card, or downloaded and copied there. They are evaluated on every frame, so the menu
  hangs or gets OOM-killed, at every boot if the theme is the selected one.
- Evidence (host build of expr.cpp with a 5-line driver):
  ```
  ./ex "replace(replace(replace('aaaaaaaaaa','a','aaaaaaaaaa'),'a','aaaaaaaaaa'),'a','aaaaaaaaaa')"  -> len 10000
  7 levels of the same -> still running after 120 s (killed)
  ```
  The fuzz regression corpus (`ui/fuzz/regressions/expr`) covers `pad` and `substr` sizes, but not `replace` or `+`.
- Fix: put a limit on every string that an operator builds, and make `replace` linear. In expr.cpp:
  ```diff
  +	// the longest string an expression makes (a theme's text is a line or two; growth without end hung the menu)
  +	static const size_t MAX_STR = 64 * 1024;
  @@ call(): replace
  -			if (!a.empty()) for (size_t at = 0; (at = s.find(a, at)) != std::string::npos; at += b.size()) s.replace(at, a.size(), b);
  -			return EV(s);
  +			if (a.empty()) return EV(s);
  +			std::string r;
  +			size_t from = 0;
  +			for (size_t at; (at = s.find(a, from)) != std::string::npos && r.size() < MAX_STR; from = at + a.size())
  +				r.append(s, from, at - from).append(b);
  +			if (r.size() < MAX_STR) r.append(s, from, std::string::npos);
  +			if (r.size() > MAX_STR) r.resize(MAX_STR);
  +			return EV(r);
  @@ evalExpr(): ADD
  -		case ExprNode::ADD: if (a.isStr || b.isStr) return EV(a.str() + b.str()); return a.n + b.n;
  +		case ExprNode::ADD:
  +			if (a.isStr || b.isStr)
  +			{
  +				std::string r = a.str();
  +				if (r.size() < MAX_STR) r += b.str();
  +				if (r.size() > MAX_STR) r.resize(MAX_STR);
  +				return EV(r);
  +			}
  +			return a.n + b.n;
  ```
  Also apply the same cap at the end of `Prop::eval` for TEMPLATE (`if (r.size() > MAX_STR) r.resize(MAX_STR);`) and
  inside its loop, because a template joins parts too.
- Verify: add `ui/fuzz/regressions/expr/replace-nested` (the 7-level text above) and `ui/fuzz/regressions/expr/add-chain`
  (`=('aaaaaaaaaaaaaaaa'+'aaaaaaaaaaaaaaaa')` nested, or 2000 `+x` terms over a long literal). Run
  `ui/fuzz/run.sh expr` (it replays the regressions first). Both must finish in milliseconds.
- Needs hardware: no

### SET-03: theme.cpp's own JSON reader recurses without a depth limit (stack overflow from one file in the themes folder)
- Severity: medium
- Location: ui/src/theme.cpp:47-77 (`Json::value` and `Json::object` call each other)
- Problem: theme.cpp has a second, simpler JSON reader (`struct Json`) for the plain theme keys. Unlike json.cpp
  (limit 64) and the layout compiler (limit 48), it has no depth limit, and it builds the prefix string `"a.a.a...."`
  at every level, which costs O(depth^2) memory. `readTheme` runs on every `*.json` in `/data/banana/themes`:
  `userThemes()` lists them all when Settings builds its rows (settings.cpp:604 and 1229), and `applyTheme` reads the
  selected one at boot (main.cpp:2638). A file of `{"a":` nested about 200k deep (1 MB) crashes banana-ui with
  SIGSEGV. Because the listing reads every theme, the file does not even need to be the selected theme for Settings
  to crash. This reader is not one of the fuzz targets (the `json` target only fuzzes json.cpp).
- Evidence: I copied `struct Json` verbatim into a host program and parsed 200000 nested objects: `Segmentation fault`,
  `rc=139`.
- Fix: thread a depth through and fail past 64:
  ```diff
  -		void value(const std::string& key, std::map<std::string, std::string>& out)
  +		int depth = 0;
  +		void value(const std::string& key, std::map<std::string, std::string>& out)
   		{
   			ws();
   			if (i >= s.size()) { ok = false; return; }
   			if (s[i] == '"') { out[key] = str(); return; }
  -			if (s[i] == '{') { object(key, out); return; }
  +			if (s[i] == '{')
  +			{
  +				if (++depth > 64) { ok = false; i = s.size(); return; }	// (as json.cpp: a stack overflow otherwise)
  +				object(key, out);
  +				depth--;
  +				return;
  +			}
  ```
  Better long term: drop `struct Json` and read the theme with `readJsonFile` (json.cpp), flattening objects into the
  `"key.sub"` map. That parser is already depth-limited and fuzzed.
- Verify: write `/tmp/t/deep.json` with 200000 nested `{"a":` (python: `'{"a":'*200000 + '1' + '}'*200000`), run
  banana-ui on the host with `BANANA_THEMES=/tmp/t` and open Settings > Themes. There must be no crash, and the theme
  is listed under its file name. Also add `theme.cpp` to `ui/fuzz/cardfiles.cpp` (`readTheme` through
  `themeAccents`, `themeSetsAccent` or `applyTheme`) so the fuzzer covers it.
- Needs hardware: no

### SET-04: json.cpp's duplicate-key check makes large objects O(n^2) (a 1 MB object takes about 7 s)
- Severity: medium
- Location: ui/src/json.cpp:136-138
- Problem: for every member, the parser compares the key against all earlier members of the same object
  (`for (auto& e : v->obj) if (e.first == k) ...`). An object with 80k members (about 1 MB) takes 7 s to parse on a
  desktop x86 core, so longer on the handheld. `parseJson` reads data from the network: bshare.cpp:563 and 745 (a
  LAN peer's request body), ra_browse.cpp:138 and 214 (RetroAchievements answers), sync.cpp:388 and 1637
  (home-server replies). It also reads themes. Some of these calls run on threads whose result the UI waits for. A
  LAN peer, or a theme file, can stall them for seconds.
- Evidence: a host build with json.cpp gave `260007 bytes, 20000 keys: 0.37 s` and
  `1040007 bytes, 80000 keys: 7.02 s` (quadratic).
- Fix: index the keys while the object is parsed (keep the vector so member order is unchanged):
  ```diff
  +#include <unordered_map>
  @@ if (c == '{')
   					v->kind = JVal::OBJ;
   					i++;
  +					std::unordered_map<std::string, size_t> at;	// key -> its place in obj (a duplicate: the last one wins)
   					for (;;)
   					{
  @@
  -						bool dup = false;
  -						for (auto& e : v->obj) if (e.first == k) { e.second = m; dup = true; }	// the last one wins
  -						if (!dup) v->obj.emplace_back(k, m);
  +						auto d = at.find(k);
  +						if (d != at.end()) v->obj[d->second].second = m;	// the last one wins
  +						else { at.emplace(k, v->obj.size()); v->obj.emplace_back(std::move(k), m); }
  ```
  `k` is used in the `fail("':' expected after ...")` message before this point, so moving it here is safe.
  `JVal::get` is also linear, but it is called per lookup, not per member, so it can stay as it is.
- Verify: `ui/fuzz/run.sh json` still passes. A host micro-benchmark (80k keys) finishes in under 0.1 s.
  `ui/tests/run.sh` still passes (themes and gamecomp read the same documents).
- Needs hardware: no

### SET-05: Bshare tells peers a Thor is an "RG DS"
- Severity: low
- Location: ui/src/settings_bshare.cpp:243-249
- Problem: `name()` falls back on the board file when no device name is set:
  `b.compare(0, 9, "rgds-plus") == 0 || b.empty() ? "RG DS Plus" : "RG DS"`. On a Thor (`/etc/banana/board` =
  `thor`) other devices see it as "RG DS". `Settings::deviceName()` (settings.cpp:6978) already knows "Thor".
- Fix:
  ```diff
  -			std::string b = readAll("/etc/banana/board");
  -			return b.compare(0, 9, "rgds-plus") == 0 || b.empty() ? "RG DS Plus" : "RG DS";
  +			std::string b = readAll("/etc/banana/board");
  +			while (!b.empty() && isspace((unsigned char)b.back())) b.pop_back();
  +			if (b == "thor") return "AYN Thor";
  +			return b == "rgds-plus" || b.empty() ? "RG DS Plus" : b == "rgds" ? "RG DS" : "Handheld";
  ```
  The same kind of RG-DS-only naming is in speaker_eq.cpp:79 (`tunedName()` gives "Handheld Tuned" on a Thor) and
  settings.cpp:5113 (the Updates page says "handheld"). Add a `thor` case to both when a Thor speaker profile
  (`ui/assets/speaker-eq/thor.txt`) exists. Today only `rgds-plus.txt` is there, so a Thor has no tuned profile and
  the row shows "None", which is correct.
- Verify: `BANANA_BOARD=thor` host run, open Bshare with an empty device name: the name shown is "AYN Thor". On the
  Thor, a second Banana device on the LAN lists it as "AYN Thor".
- Needs hardware: no (host); yes to confirm it on a peer

### SET-06: The "Choose games" list is renamed over the old one without checking the write (a full card leaves it short or empty)
- Severity: low
- Location: ui/src/settings.cpp:5411-5422 (`Settings::savePickGames`)
- Problem: the new file is written with an `ofstream`, and nothing checks whether the writes or the close succeeded.
  It is then always renamed over `homesync-games.txt`. On a full or failing card, a truncated or empty list replaces
  the user's chosen games, and the next home-server sync syncs nothing or the wrong set. Every other settings writer
  (`setConfValue`, `writeAtomic`, wifi.cpp `writeConf`, colors.cpp) checks fwrite, fflush, fsync and fclose before
  renaming.
- Fix:
  ```diff
  -		std::string tmp = data + "/homesync-games.txt.new";
  -		{
  -			std::ofstream f(tmp);
  -			f << "# Home server > Choose games: ...\n";
  -			for (auto& g : pickGames) if (g.on) f << g.key << "\n";
  -		}
  -		rename(tmp.c_str(), (data + "/homesync-games.txt").c_str());
  -		::sync();
  -		pickDirty = false;
  +		std::string text = "# Home server > Choose games: the games to sync (Games to sync: Chosen), their first file on the server\n";
  +		for (auto& g : pickGames) if (g.on) text += g.key + "\n";
  +		if (!writeAtomic(data + "/homesync-games.txt", text)) { message = "Couldn't save the chosen games: is the card full?"; return; }
  +		pickDirty = false;
  ```
  Use settings_defaults.cpp's `writeAtomic`: expose it in settings_defaults.h, or copy the 8-line function.
- Verify: on the host, make the data folder a small tmpfs (`mount -t tmpfs -o size=4k`), fill it, then change the
  choice. The old `homesync-games.txt` must stay unchanged and the message must show.
- Needs hardware: no

### SET-07: Layout `video` element casts an unbounded float size to int (undefined behaviour)
- Severity: low
- Location: ui/src/layout.cpp:1300-1301
- Problem: `aw` and `ah` come from `boxOf` without any limit (a theme's `"w": "=1e30"` or `"scale": 1e30`), and then
  `const int pw = std::max(2, (int)bw)` casts them. Converting a float that is out of `int` range is undefined
  behaviour. The comment on `intIn` (layout.cpp:788) says this class of bug was fixed elsewhere, but not here.
  `VideoPlayer::open` rejects absurd sizes afterwards, so the practical effect today is only a UBSan report (and on
  x86 a negative value that is then refused).
- Fix:
  ```diff
  -			const int pw = std::max(2, (int)bw), ph = std::max(2, (int)bh);
  +			const int pw = std::max(2, intIn(bw, 0, 8192)), ph = std::max(2, intIn(bh, 0, 8192));
  ```
- Verify: `ui/fuzz/run.sh layout` with a seed theme that has a `video` element of `"w": "=1e30"` and a `src` that
  exists. UBSan stays quiet.
- Needs hardware: no

### SET-08: In NetworkManager mode a saved non-ASCII SSID is written as hex, which wifi-nm cannot read
- Severity: low (only when `HW_SERVICES=systemd`, the ROCKNIX mode. `thor.conf` does not set it today, so a Thor
  uses wpa_supplicant and is not affected.)
- Location: ui/src/wifi.cpp:170-174; system/rootfs/usr/libexec/banana/wifi-nm `conf_get` (the line with the
  `sed -n "/network={/...` match)
- Problem: `remember()` writes any SSID with a byte above 0x7e as hex (`ssid=436166c3a9`). This includes every UTF-8
  name, such as "Café" or names with emoji. wpa_supplicant reads hex, but wifi-nm's `conf_get` only matches
  `ssid="..."`, so `up` finds no SSID and does nothing. Joining such a network fails silently.
- Fix: write quoted SSIDs for UTF-8 as well, and use hex only for control bytes. wpa_supplicant's quoted string ends
  at the last `"`, so other bytes, a `"` included, are fine:
  ```diff
  -			for (unsigned char c : n.ssid) if (c < 0x20 || c > 0x7e) printable = false;
  +			for (unsigned char c : n.ssid) if (c < 0x20 || c == 0x7f) printable = false;	// (UTF-8 quoted: wifi-nm reads only "...")
  ```
- Verify: `ui/tests/fake-wifi.sh` / `ui/tests/run.sh`. Join an SSID "Café" and check that wifi.conf has
  `ssid="Café"`, that `wifi-nm up` (with `BANANA_NMCLI` pointed at a stub) passes `Café` to nmcli, and that
  `savedNames()` still returns it.
- Needs hardware: no

---

## Summary

| ID | Severity | Title |
|----|----------|-------|
| SET-01 | high | A WAV chunk length near 4 GiB wraps the 32-bit step to 0: banana-ui hangs at startup; `/dev/zero` as a theme sound reads for ever |
| SET-02 | high | Expressions (`replace`, `+`, vars) grow strings without limit: the menu freezes or runs out of memory every frame |
| SET-03 | medium | theme.cpp's own JSON reader has no depth limit: a deeply nested theme file crashes banana-ui (SIGSEGV) |
| SET-04 | medium | json.cpp's duplicate-key check is O(n^2): a 1 MB object parses in about 7 s (network and theme input) |
| SET-05 | low | Bshare names a Thor "RG DS" (and the speaker EQ and Updates names are RG-DS-only) |
| SET-06 | low | `savePickGames` renames an unchecked write over the old list: lost on a full card |
| SET-07 | low | The video element's size cast float to int is undefined for huge theme values |
| SET-08 | low | NetworkManager mode: UTF-8 SSIDs saved as hex are never joined |

## Not checked
- settings.cpp page by page (8k lines). I covered its shell-command construction (every `popen`, `system` and
  `sh -c` call: they use `shellQuote` or local `q()` quoting or argv execs, and I found no injection), its conf
  writers and its Wi-Fi and Bluetooth flows. I did not review the drawing code or each page's cursor arithmetic.
- settings_servers.cpp and settings_files.cpp beyond the command and secret paths. Their helpers run through argv
  sessions (fetch and fileops), which are outside this area.
- lang.cpp `match()` backtracking with several `%s` slots against long strings: the cost could grow polynomially or
  worse, but the `.tsv` files ship in the image (they are trusted), so I did not measure it.
- json.cpp `\u` surrogate pairs with a bad low half produce invalid UTF-8 (the arithmetic wraps). I believe this is
  harmless, but I did not check rnds' UTF-8 decoder against it.
- Directory fsync after `rename()`: `/data` is exFAT (rcS:90). The settings writers fsync the file but not the
  directory, so a power cut right after a save may bring back the old file. I did not test this on hardware.
- The ALSA plugin `eq/pcm_banana_eq.c` (I reviewed only `eq.h`'s parsing and limits, which look sound) and
  `Sound::run`'s ALSA state machine on the Thor's audio path.
- I did not run the libFuzzer targets (`ui/fuzz/run.sh`); the reproductions were standalone host builds.
