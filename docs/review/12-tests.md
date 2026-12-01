# Review 12: regression tests for the findings, and the state of the test suites

Scope: every finding in docs/review/01..08 and 11 (CORE, SET, LIB, GAME, SYS, EXT, PERF, AUX), the repo's test
suites, and what `.github/workflows/ci.yml` runs. It is written for the local agent that implements the fixes on a
machine with an AYN Thor.

The rule for the local agent: **every fix lands in the same commit as its regression test, and the test is run once
before the fix (it must fail, or hang where noted) and once after (it must pass).** Section 2 gives that test for each
finding: the file it goes in (an existing script wherever one fits), the case in the repo's own style, and the command
that runs it. Where a finding can only be checked on the Thor, the entry says what to observe there. Section 1 is
the inventory and what happened when the suites were run here. Section 3 lists test gaps that matter for the Thor
but aren't tied to a finding.

The snippets are short on purpose. They use the helpers that already exist in each file (`bad`, `check`, `ok`,
`CHECK`, `EQ`, `expect`, `st_check`, ...). Where a test needs a hook the code doesn't have yet (an environment
variable that points a hard-coded path at a temporary folder, a test-only headless op), the entry says so, and the hook
is part of the fix.

---

## 1. Inventory

### 1.1 The suites, and who runs them

| Suite | What it covers | How it is run | In CI? |
|---|---|---|---|
| `ui/tests/run.sh` | The headless menu at both panel sizes and the Thor's (1920x1080 + 1240x1080, the Thor OLED theme, the saver), the setup, Wi-Fi/Bluetooth/Files/Bshare/sync/OTA pages against stand-ins. It also builds and runs the C++ unit tests (`pokemon-test`, `gamecomp-test`, `complink-test`, `nds-rom-test`, `nds-townmap-test`, `guide-test`, `nds-pages-test`, `nds-ram-test`, `gba-rom-test`, `gba-exp-test`, `nds-romfile-test`, `nds-logic-test`, `soft-base-test`, `gba-live-test`, `sheet-test`, `input-test`, `panelfit-test`, `lang-raw-test`, `eq-test`, `wav-test`, `lang-test`, `ra_test`, `fileops-test` with TSan) and sources or calls `systems-merge.sh`, `tools/systems-history.sh --check`, `setup-thor.sh`, `ux.sh`, `setup.sh`, `ota.sh`, `update-apply.sh`, `sync.sh`, `rocknix/tests/run.sh`, `sway-test.sh`, `rocknix/tests/home-sway.sh` | `make test` (first line) | yes, through `make test` |
| `ui/tests/bshare-test.sh` | banana-bshare against a made-up LocalSend app | `make test` (2nd line) | yes, but only if `run.sh` passed (see 1.3) |
| `ui/tests/fetch-test.sh` | banana-fetch: archives (zip/7z/RAR with `7zz`), the session, the job runner, against "dir" servers | `make test` (3rd line) | same as above |
| `ui/tests/fetch-servers.sh` | banana-fetch against real FTP/FTPS/SFTP/SMB servers in Docker (`ui/tests/servers/docker-compose.yml`) | by hand | no |
| `store/test-banana.py` | the patched rocknixds-store in BananaOS mode | `make test` with `ROCKNIXDS_STORE=<checkout>` | no: skipped (EXT-04) |
| `rocknix/tests/run.sh` | es-systems-to-banana.py, then `services.sh`, `backlight.sh`, `perf.sh`, `handheld.sh`, `options.sh`, `register.sh`, `thor.sh`, the standalone emulators' scripts parse, `bananads-sway.sh`, `gamepanel-sway.sh`; `real-image.sh` when `ROCKNIX_ROOTFS` is set | from `ui/tests/run.sh` | partly (the sway ones skip, `real-image.sh` never runs) |
| `ui/tests/sway-test.sh`, `rocknix/tests/home-sway.sh`, `rocknix/tests/gamepanel-sway.sh` | banana-ui's SDL display (the Thor's ROCKNIX path) under headless sway | from `run.sh`, but only with a `SDL=1` build | **no**: `make test` builds without SDL, and the CI step that builds `SDL=1` runs no test |
| `rocknix/tests/bananads-sway.sh` | BananaDS under sway | needs `BANANADS=<binary>` | no |
| `system/tests/*-test.sh` (10 files) | launchers, tune, pc-games, steam, data-link, usb-debug, ra-standalone, run-wayland (sway), post-build, sysstat | CI steps "DS launchers", "Kernel tunables", "The AYN Thor's launchers" | yes |
| `system/tests/banana-wl-test.sh` | the new compositor (system/banana-wl) under run-wayland, on Thor-sized portrait outputs | by hand; needs wlroots 0.19 | **no** (not in CI, not in any Makefile target) |
| `system/bananad/tests/sleep-test.sh` (+ `sleep-test.d/*.sh`) | bananad's sleep, dim, lid, charging, power-off, in its own namespaces with a made-up /sys | CI (sudo) | yes |
| `ui/fuzz/run.sh` | libFuzzer + ASan/UBSan: json, expr, zip, romicon, cardfiles, layout; `regressions/<target>/` replayed first | `make fuzz` | no |
| `tools/theme-studio/tests/run.sh` | expr.js parity with `ui/src/expr.cpp`, optimize.js, the wasm engine vs banana-ui, serve.py, browser tests, the schema | `make theme-studio` | no (EXT-04) |
| `tools/theme-studio-desktop/tests/smoke.py` | the PySide6 designer | `make theme-studio-desktop` | no |
| `android/launcher/tests/run.sh` | the Android launcher's C++ on a PC: the launch table reader, `android_tools.cpp` (the wrapped `open`/`popen`, the path mapping) | by hand | **no** (and not listed in any doc's test list) |
| CI "Shell scripts parse" | `sh -n` over the init scripts, `usr/bin`, `usr/libexec/banana`, sleep hooks, board scripts, `tools/*.sh` | CI | yes, and it fails (EXT-01) |
| CI "Buildroot defconfigs keep every option" | the four defconfigs against Buildroot 2026.02.3 | CI | yes (not run here: it clones Buildroot and applies its patches) |
| CI image / boot / rocknix-thor jobs | the SD images, a QEMU boot, the Thor's ROCKNIX image | `workflow_dispatch` only | the Thor job cannot work (EXT-05) |

### 1.2 What happened when the suites were run here

Host: Ubuntu 24.04 x86_64, 4 cores shared with other agents (`make -j2`), running as root, behind an HTTPS proxy.
Packages per ci.yml (`g++-aarch64-linux-gnu` and `7zz` 26.03 installed for this; libsmb2 6.2 was already present;
`libsdl2-dev`, `sway`, `grim`, `clang` 18 with compiler-rt, `strace`, `valgrind`, `dash` present; no `busybox`, no
`mkfs.vfat`, no `iproute2`, no FFmpeg dev packages, no Firefox or Chromium). The suites ran on a clone of the tree at
e716a4b, plus a second clone at 3d358cf for the banana-wl test.

| Suite | Result | Time | Why / notes |
|---|---|---|---|
| `make -j2 test` | **exit 2** | 12 min 54 s | `ui/tests/run.sh` failed, so make stopped and the bshare, fetch and store lines never ran (see 1.3, item 3). Run separately below. |
| `ui/tests/run.sh`: unit tests (pokemon 1140 checks, complink, nds-rom, nds-townmap, guide, nds-pages, nds-ram, gba-rom, gba-exp, nds-romfile, nds-logic, soft-base, gba-live, sheet, input, panelfit, lang-raw, eq, wav, lang, ra_test, fileops with TSan), systems-merge, the headless views, Wi-Fi, Bluetooth, Files, OTA (all but one case), update-apply (dash), the RomM sync (all but two cases), rocknix/tests/run.sh (services, backlight, perf, handheld, options, register, thor) | pass | | `pokemon-test` real-ROM checks, the GBA pages' panel tests and the Unbound test skip (no ROMs); fileops on FAT32/exFAT skips (no `mkfs.vfat`); the SVG test skips (no `magick`, the IM7 binary). |
| `ui/tests/run.sh`: `tools/systems-history.sh --check` | **FAIL** | | The checkout is shallow (`git rev-parse --is-shallow-repository` is `true`, 74 commits). The check rebuilds the history from `git log --follow`, so in a shallow clone the 23 old values are missing and the committed file looks stale. CI uses `fetch-depth: 0`, so CI passes. A local agent with a shallow clone gets this false failure (1.3, item 5). |
| `ui/tests/run.sh`: thor-saver | **FAIL** (also in CI) | | `compare -metric AE` prints `1.04842e+06` on ImageMagick 6.9.12-98, which is Ubuntu 24.04's version and so CI's too. `cut -d. -f1` turns that into `1`, which is not `> 5000`. Two checks fail: "the top screen's logos don't move" and "the menu didn't come back after it". The bottom screen passes only because it has fewer pixels (AE < 10^6). A real CI failure once CI runs again (1.3, item 4). |
| `ui/tests/run.sh`: setup flow / setup update (both sizes), "thor accounts: Steam wasn't logged out" | **FAIL** when run as root | | The headless menu reads and writes the host's real `/run/banana` (`settings.cpp` hard-codes `/run/banana/scrape.status`, `awake.pid`; the recorder case binds `/run/banana/recorder.sock`). As root these files exist. A box-art fetch started in one case leaves `running 0 0 |starting` for the next case, and after 90 s that turns into `error stopped`, so the box-art slide shows "Try again". Another agent's concurrent `run.sh` (also root) wrote into the same recorder socket. Re-run under `unshare -m` with a tmpfs on `/run/banana` (4 min 23 s): "thor accounts", ota "nodns" (proxy unset) and the sync cases pass. The setup box-art cases still fail at one size or the other, because one case's scrape status leaks into the next inside the same run. The recorder case is below. As a normal user (CI) `/run/banana` isn't writable and none of this happens (1.3, item 8). |
| `ui/tests/run.sh`: ota "nodns" | **FAIL** (environment) | | Under `HTTPS_PROXY`, curl reports the proxy's broken connection instead of "couldn't resolve". It passes with the proxy variables unset. |
| `ui/tests/run.sh`: sync "a bare address didn't find https on 443 / didn't try 8092 first" | **FAIL** (environment) | | `unshare -rn` works, but `ip` (iproute2) isn't installed: `sh: 2: ip: not found`. The block should skip when `ip` is missing. |
| `ui/tests/run.sh`: `sway-test.sh`, `home-sway.sh`, `gamepanel-sway.sh` | skipped | | `make test` builds banana-ui without `SDL=1`. Results with an `SDL=1` build: see the last rows. |
| `ui/tests/bshare-test.sh` | pass, 30 + 21 checks | 1 s | |
| `ui/tests/fetch-test.sh` | pass, 91 checks | 15 s | with `7zz` and libsmb2 |
| `store/test-banana.py` | pass | | Run with EXT-04's recipe: the pinned `rocknixds-store` from JorreFog/ROCKNIXDS@ed9e3b5 plus the three patches. `git apply` warns about the file mode (100644 vs 100755), which is harmless. |
| `system/tests/{launchers,tune,pc-games,steam,data-link,usb-debug,ra-standalone,run-wayland,post-build,sysstat}-test.sh` | all pass | 4, 2, 2, 5, 1, 0, 1, 25, 1, 0 s | `steam-test.sh` runs without busybox, so with the host's `sed`/`cut` (CI is the same). |
| `system/tests/banana-wl-test.sh` | pass | 20 s | Only with a wlroots 0.19.2 prefix (`PKG_CONFIG_PATH`/`LD_LIBRARY_PATH` pointed at one built in this session's scratchpad). Ubuntu 24.04 has no wlroots 0.19, so it skips in CI and on a stock host. |
| `system/bananad/tests/sleep-test.sh` | pass, 174 checks | 187 s | as root |
| bananad native and aarch64 `-Werror` builds | pass | | |
| CI "Shell scripts parse" loop under dash | **FAIL** | | `tools/rocknix-sideload.sh: 18: Syntax error: "(" unexpected` (EXT-01) |
| `android/launcher/tests/run.sh` | pass | | |
| theme-studio `expr.test.js` / `optimize.test.js` | pass, 350/350 and 86/86 | | |
| theme-studio `schema.test.py` | **FAIL** | | `thor-oled.json`: `screens.saver` isn't in `docs/theme.schema.json` ("Additional properties are not allowed ('saver' was unexpected)"), and its `library.top`/`library.bottom` lists match no schema branch. The summary line says "FAILED (22 theme(s))", but 22 is the number of themes checked; only thor-oled fails. If EXT-04's CI step is added as written, CI goes red on this. |
| theme-studio `engine.test.js` (via `tools/theme-studio/tests/run.sh`) | **FAIL** | 66 s | The committed `tools/theme-studio/wasm/banana-engine.js` is stale: "built from other sources (38097189a0d31113, now 4f147778e21072d0)". 26 theme/size pairs differ from banana-ui (thor-oled by 144k-366k pixels). Rebuilding needs emscripten (`sh tools/theme-studio/wasm/build.sh`), which this host doesn't have. Because run.sh has `set -e`, the serve, browser, UI and schema tests after it never ran in that run. |
| theme-studio `serve.test.py` | pass | | run on its own |
| `ui/fuzz/run.sh` | **does not build** as committed; with `FUZZ_CXX="clang++ -I<repo>/ui/src"`: no crashes, `FUZZ_SECONDS=15` | 7 min 40 s (mostly the ASan build) | All regression inputs pass (expr 10, cardfiles 1, layout 1). Executions in 15 s: json 29 557, expr 263 975, zip 35 269, romicon 15 487, cardfiles 1 534, layout 70. The layout target is too slow to find much in a short CI run; give it a longer budget or a lighter scope (see 1.3 item 9). |
| `ui/tests/sway-test.sh` (`SDL=1` build) | pass | 17 s | |
| `rocknix/tests/gamepanel-sway.sh` (`SDL=1`, root) | pass | 13 s | |
| `rocknix/tests/home-sway.sh` (`SDL=1`, root) | **FAIL**, 11 checks | 42 s | banana-ui logs "home: the game stopped, the menu up", but the stand-in game keeps drawing under the menu, and sway shows the game's window, not the menu's, on HEADLESS-1. The game is frozen through the cgroup v2 freezer of a slice the test makes. In this container that probably has no effect. Not confirmed as a code regression: re-run on a normal host before blaming a fix. |
| `ui/tests/run.sh`: the flight recorder case | **FAIL** as root; never runs in CI | | The block runs only when `/run` is writable, so CI (non-root) skips it. In a private `/run/banana` it still fails: after `press right; press left`, two `press b` leave Settings open, so no "settings closed" or "menu library" event is sent. The script's key sequence looks stale against the current Settings, or depends on fixture state left by earlier cases. |

### 1.3 CI: steps that would fail, and tests that never run

CI hasn't started a job since 2026-11-23 (billing; ignored here). Once it starts again:

1. **"Shell scripts parse" fails** on `tools/rocknix-sideload.sh` (bash arrays under dash). This is EXT-01; its test is in section 2.
2. **thor-saver fails in `make test`** on ubuntu-24.04's ImageMagick 6.9.12-98: `compare -metric AE` prints large
   counts in scientific notation, and `cut -d. -f1` turns `1.04842e+06` into `1`. Fix the two call sites,
   `ui/tests/run.sh:143,148`, to parse the number with awk:
   ```sh
   ae() { compare -metric AE "$1" "$2" null: 2>&1 | awk '{ printf "%d", $1 }'; }   # (IM 6.9.12 prints 1.04842e+06)
   [ "$(ae "$OUT/thor-saver-a-$sc.png" "$OUT/thor-saver-b-$sc.png")" -gt 5000 ] || ...
   ```
   (`ux.sh`'s `ux_lt` already compares with awk, and `run.sh:1423` only tests `= 0`. Both are fine.)
3. **`make test` hides later suites.** The `test:` recipe runs `ui/tests/run.sh`, `bshare-test.sh`, `fetch-test.sh` and the
   store test as separate lines, so the first failure stops the rest. Make each line run and fail at the end:
   ```make
   test: ui
   	@f=0; ui/tests/run.sh || f=1; \
   	if [ -x ui/banana-bshare ]; then sh ui/tests/bshare-test.sh || f=1; fi; \
   	if [ -x ui/banana-fetch ]; then sh ui/tests/fetch-test.sh || f=1; fi; \
   	if [ -n "$(ROCKNIXDS_STORE)" ]; then python3 store/test-banana.py "$(ROCKNIXDS_STORE)" || f=1; else echo "store test skipped (set ROCKNIXDS_STORE to a rocknixds-store checkout)"; fi; \
   	exit $$f
   ```
4. **Never invoked**, though they cover the Thor's main paths:
   - The three sway tests (`ui/tests/sway-test.sh`, `rocknix/tests/home-sway.sh`, `rocknix/tests/gamepanel-sway.sh`).
     CI's "banana-ui with SDL" step builds `SDL=1` and runs nothing. Add to that step:
     `sudo apt-get install -y sway grim && sh ui/tests/sway-test.sh && sudo sh rocknix/tests/home-sway.sh && sudo sh rocknix/tests/gamepanel-sway.sh`.
     The last two need root for `/run/banana`.
   - `system/tests/banana-wl-test.sh`: the new compositor's only test. It needs wlroots 0.19, which Ubuntu 24.04
     doesn't have. Add a CI step that builds wlroots 0.19.2 into a prefix (meson; cache it with `actions/cache` keyed
     on the version) and runs the test with `PKG_CONFIG_PATH`/`LD_LIBRARY_PATH` set. Append it to the "AYN Thor's
     launchers" step's `&&` chain.
   - `ui/fuzz/run.sh` (`make fuzz`). Add a short CI step, `FUZZ_SECONDS=20 sh ui/fuzz/run.sh`, which replays
     `regressions/` first. Several fixes below put their regression inputs there, and nothing replays them today.
   - `store/test-banana.py` and Theme Studio (EXT-04).
   - `android/launcher/tests/run.sh` (passes; 10 s). Add it to the "banana-ui and its helpers" step.
   - `ui/tests/fetch-servers.sh` (Docker). The runner has Docker: a CI step can run
     `docker compose -f ui/tests/servers/docker-compose.yml up -d && sh ui/tests/fetch-servers.sh --setup && sh ui/tests/fetch-servers.sh`.
     LIB-02's test lives there.
   - `rocknix/tests/real-image.sh` (needs a ROCKNIX SM8550 root fs). It belongs in the `rocknix-thor` job, after the
     build: `ROCKNIX_ROOTFS=<the built image's squashfs, unsquashed> sh rocknix/tests/real-image.sh`.
5. **`tools/systems-history.sh --check` fails in a shallow clone** (as here). Skip with a note:
   `[ "$(git rev-parse --is-shallow-repository)" = true ] && { echo "systems-history: shallow clone, not checked"; exit 0; }`.
6. **schema.test.py fails on thor-oled.json.** Fix `docs/theme.schema.json` (`screens.saver`, and whatever element
   property thor-oled's library screens use that the schema lacks; `jsonschema.exceptions.best_match` on those two
   errors names it) before EXT-04 adds the step.
7. **Environment-sensitive cases.** These pass in CI but fail on a developer machine. A local agent's red run should
   not be blamed on its fix.
   - `ota.sh` "nodns" behind an HTTPS proxy. In `u()`, run the script under `env -u https_proxy -u HTTPS_PROXY -u http_proxy -u HTTP_PROXY`.
   - `sync.sh`'s bare-address block without iproute2. Guard it with `command -v ip >/dev/null &&` next to the `unshare -rn true` test.
8. **Running the suites as root writes the host's `/run/banana`.** The local agent's machine, and the Thor itself, are
   root. banana-ui's headless runs and the recorder case use the real `/run/banana` (settings.cpp's
   `/run/banana/scrape.status`, `/run/banana/awake.pid`, `lang-missing.txt`, `boot-times`, the recorder socket). This
   makes cases depend on each other's leftovers, and concurrent runs talk to each other. **On a Thor, running
   `ui/tests/run.sh` would overwrite the live system's `/run/banana`.** Until every path follows `BANANA_RUN`, run the
   suite in a private mount namespace when root:
   ```sh
   # top of ui/tests/run.sh
   if [ "$(id -u)" = 0 ] && [ -z "$BANANA_TEST_NS" ] && command -v unshare >/dev/null; then
       exec env BANANA_TEST_NS=1 unshare -m sh -c 'mkdir -p /run/banana && mount -t tmpfs tmpfs /run/banana && exec sh "$0" "$@"' "$0" "$@"
   fi
   ```
   Also clear `/run/banana/scrape.status` between the setup cases (`setup.sh`'s `st_run`). The real fix is to make
   `Settings` read `scrape.status`/`awake.pid` from `BANANA_RUN`, like the helpers already do.
9. **`ui/fuzz/run.sh` doesn't build.** Its `FLAGS` lack `-I$HERE/src`, so `src/nds/session.h`'s `#include "nds/logic.h"`
   isn't found (`fatal error: 'nds/logic.h' file not found` while compiling settings.cpp). Add `-I$HERE/src` to `FLAGS`.
   Until then, `FUZZ_CXX="clang++ -I$PWD/ui/src"` works around it. Every SET/GAME fix below that adds a
   `ui/fuzz/regressions/` input depends on this.
10. **Theme Studio's wasm engine is stale** (`engine.test.js` fails, see 1.2). Rebuild `wasm/banana-engine.js` with
    emscripten before wiring Theme Studio into CI. Also drop `set -e` from `tools/theme-studio/tests/run.sh` (or
    collect failures), so one failing part doesn't hide the rest.
11. CI's "Packages" step lacks what the not-yet-run suites need: `sway grim` (sway tests), `clang` with compiler-rt
   (fuzz; the runner has clang, so check `-fsanitize=fuzzer` links), `python3-jsonschema` (schema test), and
   `busybox` (steam-test uses the image's busybox `sed`/`cut` when present).

---

## 2. A regression test for each finding

Format per finding: **File** (where it goes), the test, **Run** (the command), and **Thor** where the check needs the
handheld. "Unit" tests are C++ in `ui/tests/*.cpp` with a Makefile target and a line in `ui/tests/run.sh` in the
existing pattern:
```sh
make -s -C "$HERE" tests/<name> >/dev/null && "$HERE/tests/<name>" 2> "$OUT/<name>.log" || { echo "FAIL <what>: $(grep FAIL "$OUT/<name>.log" | head -3)"; fail=1; }
```

### 2.1 Review 01, banana-ui core (CORE)

**CORE-01: idle menu under sway wakes 20 times a second, redraws every 3 s, queries sway's tree every 3 s**
- File: `ui/tests/sway-test.sh`, after the first `grim` lines while `$UI` still runs. The fix adds a test-only
  `BANANA_TRACE_RENDER=1` (a `logf("render")` where the main loop calls `ui->render()`). Set it on that run's command
  line.
  ```sh
  # CORE-01: an idle menu under sway sleeps: the 50 ms SDL pump woke it ~200 times in 10 s, and it redrew in full every 3 s
  wakes() { awk '/^voluntary_ctxt_switches/ { print $2 }' /proc/$UI/status; }
  r0=$(grep -c 'render$' "$OUT/sway-banana-ui.log"); w0=$(wakes); sleep 10; w1=$(wakes)
  r1=$(grep -c 'render$' "$OUT/sway-banana-ui.log")
  [ $((w1 - w0)) -le 40 ] || { echo "FAIL sway test: the idle menu woke $((w1 - w0)) times in 10 s"; fail=1; }
  [ $((r1 - r0)) -le 1 ] || { echo "FAIL sway test: $((r1 - r0)) renders in 10 s of idle"; fail=1; }
  ```
  (`/proc/<pid>/status` counts the main thread only. That is the loop.)
- Run: `make -C ui clean && make -C ui host SDL=1 && sh ui/tests/sway-test.sh`
- Thor (ROCKNIX image): `perf stat -e 'syscalls:sys_enter_ppoll' -p $(pidof banana-ui) -- sleep 30` on an idle home screen
  should show about 30, not about 600. Also check that the windows come back after a BananaDS game and after a lid
  close and open.

**CORE-02: theme video with one frame, a cover picture, or a read error spins the decoder**
- File: new `ui/tests/video-test.cpp`. Add the Makefile target (only meaningful with `VIDEO=1`; link
  `src/video.cpp $(pkg-config --libs libavformat libavcodec libswscale libavutil)`), and a `run.sh` line guarded by
  `pkg-config --exists libavformat`.
  ```cpp
  // CORE-02: a clip that is one picture (or cut short) is shown, and then the decoder sleeps: no frame after frame
  #include "video.h"
  #include <cstdio>
  #include <ctime>
  #include <unistd.h>
  int main(int argc, char** argv)
  {
  	int fails = 0;
  	for (int i = 1; i < argc; i++)
  	{
  		banana::VideoPlayer v;
  		if (!v.open(argv[i], 320, 240)) continue;			// (the cut-short one may be refused: fine)
  		timespec a, b; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &a);
  		uint64_t serial = 0; int frames = 0, w, h; std::vector<uint8_t> px;
  		for (int k = 0; k < 100; k++) { if (v.take(serial, px, w, h)) frames++; usleep(10000); }
  		clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &b);
  		double cpu = (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
  		if (frames > 2 || cpu > 0.2) { fprintf(stderr, "FAIL %s: %d frames, %.2f s of CPU in 1 s\n", argv[i], frames, cpu); fails++; }
  	}
  	if (!fails) fprintf(stderr, "video-test: all passed\n");
  	return fails != 0;
  }
  ```
- Run: `ffmpeg -f lavfi -i color=red:s=320x240 -frames:v 1 /tmp/one.mp4 && ffmpeg -f lavfi -i testsrc=d=2 /tmp/two.mp4 && head -c 20000 /tmp/two.mp4 > /tmp/cut.mp4 && make -C ui VIDEO=1 tests/video-test && ui/tests/video-test /tmp/one.mp4 /tmp/cut.mp4`
  (needs `libavformat-dev libavcodec-dev libswscale-dev`, which this host lacks). Also check that the 2 s clip
  still loops: `frames >= 40` for `two.mp4`.
- Thor: `top -d 5` with Thor OLED's video tiles on a game with a one-frame video: banana-ui near 0%.

**CORE-03: geometry recomputed on re-open while SoftBackend keeps the first sizes (blit over-read)**
- File: `rocknix/tests/home-sway.sh`, around the two-screen game it already starts and ends.
  ```sh
  # CORE-03: the bottom output gone while a game runs: the menu re-opens on one output and keeps its first geometry
  swaymsg output HEADLESS-2 disable >/dev/null
  # (the game ended here as the test already ends it: the Home hold)
  sleep 2; swaymsg output HEADLESS-2 enable >/dev/null; sleep 2
  kill -0 $UIP 2>/dev/null || bad "banana-ui died after a game with the bottom output gone"
  grep -q 'AddressSanitizer' "$OUT/home-sway-ui.log" && bad "ASan: $(grep -m1 'ERROR: AddressSanitizer' "$OUT/home-sway-ui.log")"
  grep -q 'geometry' "$OUT/home-sway-ui.log" || bad "no 'geometry differs from the first open' line"
  ```
- Run: `make -C ui clean && make -C ui host SDL=1 CXXFLAGS='-O1 -g -std=c++17 -fsanitize=address' && sudo sh rocknix/tests/home-sway.sh`
- Thor: `grep geometry /storage/.banana/logs/banana-ui.log` stays empty after a day of normal games.

**CORE-04: lost DRM master after a game is never retried (black panels)**
- Hardware or QEMU only: there is no DRM device on the host. File: a QEMU case in `tools/qemu-boot.sh`'s game step,
  with a stand-in launcher that keeps the card after it exits:
  ```sh
  # a game whose child holds /dev/dri/card0 as master for 2 s after the launcher returns
  printf '#!/bin/sh\n(python3 -c "import os,time; f=os.open(\\"/dev/dri/card0\\", os.O_RDWR); time.sleep(2)" &)\nexit 0\n' > /data/roms/test/holder.sh
  ```
  Then check `grep -q "the display's master taken back" banana-ui.log`, and that the screenshot taken 3 s after
  the game, with no key pressed, isn't black.
- Thor (Buildroot image, `home_switch = off`): quit a RetroArch game 20 times. The menu must appear each time with
  no key pressed. `grep -c 'taken back' banana-ui.log` shows how often the retry was needed.

**CORE-05: multitouch slots ignored**
- File: `ui/tests/input-test.cpp`. The fix adds `BANANA_INPUT_FIFO_TOUCH=1`, which makes the FIFO device a type-B
  touchscreen (`dv.touch = dv.mt = true`, range 0 to `pw`/`ph`).
  ```cpp
  // CORE-05: two thumbs: only the first contact is followed; the second's moves and its lift change nothing
  static void multitouch()
  {
  	char dir[] = "/tmp/input-test-XXXXXX"; if (!mkdtemp(dir)) return;
  	std::string fifo = std::string(dir) + "/touch"; mkfifo(fifo.c_str(), 0600);
  	setenv("BANANA_INPUT_FIFO", fifo.c_str(), 1); setenv("BANANA_INPUT_FIFO_TOUCH", "1", 1);
  	banana::Input in; in.open("", 1024, 1024);
  	int w = open(fifo.c_str(), O_WRONLY | O_NONBLOCK);
  	auto ev = [&](int t, int c, int v) { input_event e = {}; e.type = t; e.code = c; e.value = v; (void)!write(w, &e, sizeof e); };
  	auto syn = [&] { ev(EV_SYN, SYN_REPORT, 0); };
  	ev(EV_ABS, ABS_MT_SLOT, 0); ev(EV_ABS, ABS_MT_TRACKING_ID, 1); ev(EV_ABS, ABS_MT_POSITION_X, 100); ev(EV_ABS, ABS_MT_POSITION_Y, 100); ev(EV_KEY, BTN_TOUCH, 1); syn();
  	ev(EV_ABS, ABS_MT_SLOT, 1); ev(EV_ABS, ABS_MT_TRACKING_ID, 2); ev(EV_ABS, ABS_MT_POSITION_X, 500); ev(EV_ABS, ABS_MT_POSITION_Y, 500); syn();
  	ev(EV_ABS, ABS_MT_POSITION_X, 520); syn();
  	ev(EV_ABS, ABS_MT_TRACKING_ID, -1); syn();						// the second thumb lifts
  	ev(EV_ABS, ABS_MT_SLOT, 0); ev(EV_ABS, ABS_MT_POSITION_X, 120); syn();		// the first one moves on
  	ev(EV_ABS, ABS_MT_TRACKING_ID, -1); ev(EV_KEY, BTN_TOUCH, 0); syn();
  	std::vector<banana::InputEvent> got; int fds[8], n = in.fds(fds, 8);
  	for (int i = 0; i < n; i++) in.read(fds[i], [&](const banana::InputEvent& e) { got.push_back(e); });
  	expect((int)got.size(), 3, "multitouch: down, one move, up");
  	if (got.size() == 3)
  	{
  		expect(got[0].type, banana::InputEvent::TOUCH_DOWN, "first: down"); expect((int)got[0].x, 100, "down at x 100");
  		expect(got[1].type, banana::InputEvent::TOUCH_MOVE, "then a move"); expect((int)got[1].x, 120, "moved to x 120 (not 500 or 520)");
  		expect(got[2].type, banana::InputEvent::TOUCH_UP, "up only when the first thumb lifts");
  	}
  	close(w); unlink(fifo.c_str()); rmdir(dir); unsetenv("BANANA_INPUT_FIFO"); unsetenv("BANANA_INPUT_FIFO_TOUCH");
  }
  ```
  (Add `#include <fcntl.h> <sys/stat.h> <unistd.h> <linux/input.h> <vector> <string>`, and call `multitouch()` from `main`.)
- Run: `make -C ui tests/input-test && ui/tests/input-test`
- Thor: rest a thumb on the bottom screen's edge and tap a tile with the other thumb. The tile must not activate.

**CORE-06: CompLink wedges on a request larger than the data area**
- File: `ui/tests/complink-test.cpp`, before `bcomp_detach(&p)`.
  ```cpp
  	// CORE-06: a read bigger than the whole export can never go out: dropped, and the read behind it is answered
  	CHECK(link.send("READ_CORE_MEMORY 2000000 2000000\nREAD_CORE_MEMORY 2000040 4\n"));
  	CHECK(link.waiting());
  	bcomp_service(&p, 10);
  	CHECK(link.receive() == "READ_CORE_MEMORY 2000040 c0 c3 c6 c9\n");
  	for (int i = 0; i < 100000; i++) link.send("READ_CORE_MEMORY 2000000 2000000\n");	// (no producer service: the queue must stay capped)
  	CHECK(link.queuedForTest() <= 256 * 1024);
  ```
  (`queuedForTest()` returns `queued.size()`, next to the existing `ageForTest`.)
- Run: `make -C ui tests/complink-test && TMPDIR=/tmp ui/tests/complink-test`

**CORE-07: KMS menu re-renders on every poll timeout (5 s cap)** and **PERF-06** (the same code)
- File: `ui/tests/sway-test.sh`, using CORE-01's `BANANA_TRACE_RENDER`. The main loop's timeout and dirty logic are
  shared by the KMS and SDL paths, so the SDL run on the host covers them.
  ```sh
  # CORE-07 / PERF-06: 30 s of idle with the saver off: no render on a poll timeout (one every 5 s before), the clock's minute at most
  printf 'screensaver_seconds = 0\n' >> "$D/settings.conf"      # (before the menu starts)
  r0=$(grep -c 'render$' "$OUT/sway-banana-ui.log"); sleep 30; r1=$(grep -c 'render$' "$OUT/sway-banana-ui.log")
  [ $((r1 - r0)) -le 1 ] || { echo "FAIL sway test: $((r1 - r0)) renders in 30 s of idle (a render per poll timeout)"; fail=1; }
  # and a Bshare request still shows its banner within a second
  printf 'id\t1\nalias\tPhone\n' > "$BANANA_RUN/bshare-request"; sleep 1.2
  grep -q 'bshare' "$OUT/sway-banana-ui.log" || { echo "FAIL sway test: the Bshare banner didn't come"; fail=1; }
  ```
  Run the menu with `BANANA_RUN=$RT/run` for this. (The menu's own `/run/banana` must come from `BANANA_RUN`; see 1.3 item 8.)
- Run: as CORE-01.
- Thor: `strace -c -p $(pidof banana-ui)` for 60 s on an idle home screen (KMS image): no `DRM_IOCTL_*`, about
  one `poll` return a minute.

**CORE-08: clock boost only on policy0** and **PERF-04** (same code; PERF-04's fix is the one to take)
- File: new `ui/tests/clockboost-test.cpp`. The fix moves `ClockBoost` from main.cpp into `src/clockboost.h`, with
  the cpufreq root from `BANANA_CPUFREQ` (as banana-perf already reads it).
  ```cpp
  // CORE-08 / PERF-04: the boost raises every cluster but a lone prime core, and gives each its own floor back
  #include "clockboost.h"
  ...
  static void policy(const std::string& root, int n, const char* cpus, const char* lo, const char* hi)
  {
  	std::string d = root + "/policy" + std::to_string(n); mkdir(d.c_str(), 0755);
  	put(d + "/related_cpus", cpus); put(d + "/scaling_governor", "schedutil");
  	put(d + "/scaling_min_freq", lo); put(d + "/scaling_max_freq", hi);
  }
  int main()
  {
  	std::string r = tmpdir(); setenv("BANANA_CPUFREQ", r.c_str(), 1);
  	policy(r, 0, "0 1 2", "307200", "2016000"); policy(r, 3, "3 4 5 6", "499200", "2803200"); policy(r, 7, "7", "595200", "3187200");
  	banana::ClockBoost b; b.frame(1000);
  	CHECK(get(r + "/policy0/scaling_min_freq") == "2016000"); CHECK(get(r + "/policy3/scaling_min_freq") == "2803200");
  	CHECK(get(r + "/policy7/scaling_min_freq") == "595200");		// (the X3 left alone)
  	b.release();
  	CHECK(get(r + "/policy0/scaling_min_freq") == "307200"); CHECK(get(r + "/policy3/scaling_min_freq") == "499200");
  	// the RG DS: one policy, as before
  	...
  }
  ```
- Run: `make -C ui tests/clockboost-test && ui/tests/clockboost-test`
- Thor: scroll a shelf with `BANANA_FRAME_STATS=1` and watch `cat /sys/devices/system/cpu/cpufreq/policy*/scaling_min_freq`.
  policy0 and policy3 are at their maximum while frames change and back afterwards, policy7 never moves, and the
  late-frame count is no worse.

**CORE-09: RK-only storm check scans /proc/interrupts every 10 s on the Thor** (and PERF-15's first bullet)
- Host: no harness reaches `vopIrqs()` (KMS only). Review the diff: the miss is remembered, and the IRQ name comes
  from `BANANA_DISPLAY_IRQ`/`HW_DISPLAY_IRQ`.
- Thor: `strace -f -e trace=openat -p $(pidof banana-ui) 2>&1 | grep -c /proc/interrupts` over 60 s is 0 after the
  first look. With `HW_DISPLAY_IRQ` set to the DPU's name (from `grep -i dpu /proc/interrupts`), the storm check
  counts it: `grep 'interrupt' banana-ui.log`.

**CORE-10: bovl touch ring hands out a half-written entry; painter trusts header fields**
- File: new `ui/tests/bovl-test.cpp` (Makefile like `complink-test`: `$(CXX) ... tests/bovl-test.cpp -x c++ src/bovl.c`).
  ```cpp
  // CORE-10: a full touch ring (64 written, none read, one more): the newest 63, 2 lost, never the slot being written
  #include "bovl.h"
  ...
  	bovl_shm* s = bovl_create(path, 64, 64, 2);
  	for (int i = 0; i < 65; i++) bovl_touch_push(s, 1, i, i, i);
  	uint32_t tail = 0, lost = 0; bovl_touch t; int n = 0, first = -1, last = -1;
  	while (bovl_touch_next(s, &tail, &t, &lost)) { if (first < 0) first = t.x; last = t.x; n++; }
  	CHECK(n == 63 && first == 2 && last == 64 && lost == 2);
  	// the presenter wrote over the header: the painter refuses instead of writing through the new stride
  	bovl_geom g = bovl_geom_of(s);
  	s->stride = 1u << 30;
  	std::vector<uint32_t> px(64 * 64);
  	CHECK(bovl_paint_xrgb_checked(s, &g, px.data(), 64, bovl_rect{ 0, 0, 64, 64 }, 0) == 0);
  ```
  (The names `bovl_geom`, `bovl_geom_of` and `bovl_paint_xrgb_checked` stand for whatever the fix calls them.)
- Run: `make -C ui tests/bovl-test && ui/tests/bovl-test`. The `ndsoverlay` headless op in `ui/tests/run.sh` must still pass.

**CORE-11: leaseshim only intercepts /dev/dri/card0**
- File: new `ui/tests/leaseshim-test.sh`, called from `run.sh`. The shim is a preload that can be tested on the host:
  ```sh
  # CORE-11: the shim hands the lease to an open of the card the menu named (BANANA_DRM_CARD), not only card0
  cc -shared -fPIC -o "$OUT/leaseshim.so" "$HERE/src/leaseshim.c" -ldl
  printf 'import os\nfd = os.open("/dev/dri/card1", os.O_RDWR)\nprint(os.readlink("/proc/self/fd/%%d" %% fd))\n' > "$OUT/opencard.py"
  exec 9<"$OUT/opencard.py"     # (any open fd stands in for the lease: the shim must return a dup of it)
  r=$(BANANA_DRM_LEASE_FD=9 BANANA_DRM_CARD=/dev/dri/card1 LD_PRELOAD="$OUT/leaseshim.so" python3 -I "$OUT/opencard.py" 2>&1)
  [ "$r" = "$OUT/opencard.py" ] || { echo "FAIL leaseshim: an open of BANANA_DRM_CARD didn't get the lease: $r"; fail=1; }
  ```
- Thor: `ls /sys/class/drm/`. If msm is `card1`, start a RetroArch game with the game panel on. It must take its
  panel (run-retroarch's log names the lease).

### 2.2 Review 02, settings (SET)

**SET-01: a WAV chunk length near 4 GiB hangs banana-ui; /dev/zero as a theme sound**
- File: `ui/tests/wav-test.cpp`, before `if (fails) return 1;` (add `#include <unistd.h>`).
  ```cpp
  	// SET-01: an unknown chunk whose length is near 4 GiB (the 32-bit step wrapped to 0: a loop for ever), and /dev/zero
  	alarm(5);	// (a hang is a failure, not a stuck run)
  	for (uint32_t len : { 0xFFFFFFF8u, 0xFFFFFFF7u })
  	{
  		std::vector<uint8_t> b;
  		b.insert(b.end(), { 'R', 'I', 'F', 'F' }); put32(b, 36); b.insert(b.end(), { 'W', 'A', 'V', 'E' });
  		b.insert(b.end(), { 'L', 'I', 'S', 'T' }); put32(b, len); b.resize(44, 0);
  		std::string p = std::string(dir) + "/huge-chunk.wav";
  		FILE* f = fopen(p.c_str(), "wb"); fwrite(b.data(), 1, b.size(), f); fclose(f);
  		pcm.clear();
  		CHECK(!banana::loadWav(p.c_str(), pcm, rate, channels), "a chunk of %u bytes must be refused", len);
  	}
  	CHECK(!banana::loadWav("/dev/zero", pcm, rate, channels), "/dev/zero must be refused, not read for ever");
  	alarm(0);
  ```
- Run: `make -C ui tests/wav-test && ui/tests/wav-test /tmp`. Before the fix it is killed by SIGALRM.

**SET-02: expression strings grow without limit (`replace`, `+`, vars)**
- File: two new inputs in `ui/fuzz/regressions/expr/`, which `ui/fuzz/run.sh` replays with `-timeout=10`.
  ```sh
  python3 -c "
  s = \"'aaaaaaaaaa'\"
  for i in range(7): s = \"replace(%s, 'a', 'aaaaaaaaaa')\" % s
  open('ui/fuzz/regressions/expr/replace-nested', 'w').write('=' + s)
  s = \"'\" + 'a' * 4096 + \"'\"
  for i in range(14): s = '(%s + %s)' % (s, s)
  open('ui/fuzz/regressions/expr/add-chain', 'w').write('=' + s)"
  ```
  Also add a layout regression for vars that feed each other, `ui/fuzz/regressions/layout/vars-grow.json`:
  `{"name": "regression: vars that double", "vars": {"a": "='aaaaaaaaaaaaaaaa'", "b": "=a+a+a+a+a+a+a+a", "c": "=b+b+b+b+b+b+b+b", "d": "=c+c+c+c+c+c+c+c", "e": "=d+d+d+d+d+d+d+d", "f": "=e+e+e+e+e+e+e+e"}, "screens": {"home": {"top": [{"type": "text", "text": "=f"}]}}}`
- Run: `sh ui/fuzz/run.sh expr layout` (or `FUZZ_SECONDS=1` to replay only). Both must finish in milliseconds.
  Also add `make test` coverage: `gamecomp-test`'s expression cases evaluate the same engine, so
  `EQ(evalExpr(compileExpr("=len(" + nested + ")"), sc).num(), 65536.0)` (the cap) belongs there.

**SET-03: theme.cpp's JSON reader has no depth limit (SIGSEGV)**
- File: `ui/tests/run.sh`, next to the other Thor theme runs.
  ```sh
  # SET-03: a theme 200 000 objects deep among the card's themes, and chosen: the menu starts (it crashed on the stack)
  DT=$OUT/deep-theme; rm -rf "$DT"; mkdir -p "$DT"; cp -r "$FX/data" "$DT/data"; echo "setup 2" > "$DT/data/setup-done"
  python3 -I -c "import sys; open(sys.argv[1], 'w').write('{\"a\":' * 200000 + '1' + '}' * 200000)" "$DT/deep.json"
  echo "theme = user:deep" >> "$DT/data/settings.conf"
  BANANA_THEMES="$DT" "$HERE/banana-ui" --headless "$OUT/deep-" --size 640x480 --assets "$HERE/assets/rnds" \
      --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$FX/roms" --data "$DT/data" \
      --script "home 0; press start; settle; shot settings" 2> "$OUT/deep.log"
  rc=$?; [ $rc = 0 ] || { echo "FAIL deep theme: banana-ui exited $rc (139: the stack)"; fail=1; }
  ```
  Also make `ui/fuzz/cardfiles.cpp` feed one more split-out file to `themeSetsAccent("file:<path>")` (theme.cpp's
  reader). Then add `ui/fuzz/regressions/cardfiles/deep-theme`.
- Run: `make -C ui host && sh ui/tests/run.sh` (or the block alone), and `sh ui/fuzz/run.sh cardfiles`.

**SET-04: json.cpp's duplicate-key check is O(n^2)**
- File: a regression input in `ui/fuzz/regressions/json/` (a new folder; `run.sh` already replays any target's folder):
  ```sh
  python3 -c "open('ui/fuzz/regressions/json/keys-150k', 'w').write('{' + ','.join('\"k%d\":%d' % (i, i) for i in range(150000)) + '}')"
  ```
  Before the fix this takes well over `-timeout=10` under ASan. Afterwards it takes well under a second. For
  `make test`, add to `gamecomp-test.cpp` (it links json.cpp):
  ```cpp
  	// SET-04: 80 000 keys parse in linear time (a LAN peer's body, a theme)
  	std::string big = "{"; for (int i = 0; i < 80000; i++) big += (i ? ",\"k" : "\"k") + std::to_string(i) + "\":1"; big += ",\"k5\":2}";
  	auto t0 = std::chrono::steady_clock::now(); auto j = banana::parseJson(big);
  	double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  	CHECK(j && j->obj.size() == 80000 && j->get("k5")->num() == 2 && s < 0.5);
  ```
- Run: `sh ui/fuzz/run.sh json`; `make -C ui tests/gamecomp-test && ui/tests/gamecomp-test ...` (as run.sh calls it).

**SET-05: Bshare names a Thor "RG DS"** (and LIB-14's naming half)
- File: `ui/tests/bshare-test.sh`, at the end. The fix makes bshare.cpp and settings_bshare.cpp read `BANANA_BOARD`
  before `/etc/banana/board`, as settings.cpp already does.
  ```sh
  # SET-05 / LIB-14: a Thor tells LocalSend apps "AYN Thor" (it said "RG DS Plus")
  mkdir -p "$T/run2"
  BANANA_BOARD=thor BSHARE_RUN="$T/run2" BSHARE_PORT=53393 "$B" serve 2>"$T/thor.log" & TP=$!
  for i in $(seq 50); do [ -f "$T/run2/bshare.pid" ] && break; sleep 0.1; done
  a=$(curl -s http://127.0.0.1:53393/api/localsend/v2/info | python3 -I -c 'import json, sys; print(json.load(sys.stdin)["alias"])')
  kill $TP; [ "$a" = "AYN Thor" ] && ok "a Thor is named AYN Thor" || bad "a Thor is named '$a'"
  ```
  (`rm -f "$T/data/bananads/bananads.conf"` first: the DS nickname overrides the alias.)
  For settings_bshare's `name()`: a headless `BANANA_BOARD=thor` run that opens Bshare with an empty device name
  and greps the drawn name. `ux.sh` has the pattern.
- Run: `make -C ui banana-bshare && sh ui/tests/bshare-test.sh`
- Thor: a phone's LocalSend lists "AYN Thor".

**SET-06: "Choose games" list renamed over the old one without checking the write**
- File: `ui/tests/run.sh`, root only (it needs a full file system). The fix adds a test-only headless op
  `pickgames <index> on|off`, which sets a row and calls `savePickGames()`.
  ```sh
  # SET-06: a full card keeps the old "Choose games" list (it was replaced by a short or empty one)
  if [ "$(id -u)" = 0 ] && command -v unshare >/dev/null; then
      PG=$OUT/pick; rm -rf "$PG"; mkdir -p "$PG"
      unshare -m sh -c '
          mount -t tmpfs -o size=256k tmpfs "$1" && cp "$2/settings.conf" "$1/" && echo "setup 2" > "$1/setup-done" &&
          printf "# list\nnds/Peel Quest.nds\n" > "$1/homesync-games.txt" && head -c 1M /dev/zero > "$1/fill" 2>/dev/null
          "$3/banana-ui" --headless "$1/x-" --size 640x480 --assets "$3/assets/rnds" --systems "$4" --roms "$5" --data "$1" \
              --script "home 0; pickgames 0 off; pickgames 1 on" 2> "$1/../pick.log"
          cat "$1/homesync-games.txt" > "$1/../pick.after"' sh "$PG/d" "$FX/data" "$HERE" "$HERE/../system/rootfs/etc/banana/systems.conf" "$FX/roms"
      [ "$(cat "$PG/pick.after")" = "$(printf '# list\nnds/Peel Quest.nds')" ] || { echo "FAIL pick games: a full card changed the list: $(tr '\n' '|' < "$PG/pick.after")"; fail=1; }
      grep -q "Couldn't save the chosen games" "$PG/pick.log" || { echo "FAIL pick games: no message on a full card"; fail=1; }
  fi
  ```
  (`mkdir -p "$PG/d"` before the `unshare`.)
- Run: `sudo sh ui/tests/run.sh`

**SET-07: video element casts an unbounded float size to int**
- File: `ui/fuzz/regressions/layout/video-huge.json`:
  `{"name": "regression: a video of 1e30", "screens": {"home": {"top": [{"type": "video", "src": "{sys.icon}", "w": "=1e30", "h": "=-1e30"}]}}}`
  (UBSan's float-cast-overflow is part of `-fsanitize=undefined`, which run.sh uses, so the replay fails before the fix.)
- Run: `sh ui/fuzz/run.sh layout`

**SET-08: NetworkManager mode, UTF-8 SSIDs saved as hex are never joined**
- Two halves, two tests.
  - wifi.cpp writes quoted UTF-8. File: `ui/tests/run.sh`'s Wi-Fi block. `fake-wifi.sh` already lists
    `Café "Corner"` (5th network, WPA2/WPA3). Join it as the existing block joins "Neighbour 5G" and check:
    ```sh
    grep -q 'ssid="Café \\"Corner\\""\|ssid="Café "Corner""' "$conf" || { echo "FAIL $size: a UTF-8 SSID written as hex: $(grep ssid= "$conf" | tr -d '\t' | tr '\n' ' ')"; fail=1; }
    ```
    (wpa_supplicant's quoted form ends at the last `"`, so match what the fix writes.)
  - wifi-nm reads it. File: `rocknix/tests/services.sh`:
    ```sh
    # SET-08: a network whose name isn't ASCII is joined (wifi.conf as the menu writes it now: quoted UTF-8)
    printf 'network={\n\tssid="Café"\n\tpsk="password2"\n}\n' > "$T/data/wifi.conf"; : > "$T/log"
    sh "$L/wifi" up; ok log "device wifi connect Café password password2"
    ```
- Run: `sh rocknix/tests/services.sh`; `sh ui/tests/run.sh`.

### 2.3 Review 03, library, network, Files (LIB)

**LIB-01: negative Content-Length or chunk size aborts banana-bshare**
- File: `ui/tests/bshare-test.sh`, in the first Python heredoc before its summary print.
  ```python
  print("bshare LIB-01. a negative Content-Length or chunk size: refused, and the server stays up")
  def raw(req):
      sk = socket.create_connection(("127.0.0.1", 53391)); sk.settimeout(5); sk.sendall(req)
      try: r = sk.recv(4096).decode(errors="replace")
      except OSError: r = ""
      sk.close(); return r
  r1 = raw(b"POST /api/localsend/v2/register HTTP/1.1\r\nHost: x\r\nContent-Length: -1\r\n\r\n{\"alias\":\"x\"}")
  r2 = raw(b"POST /api/localsend/v2/register HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n-1\r\nabc\r\n0\r\n\r\n")
  check(r1 == "" or r1.startswith("HTTP/1.1 400"), "Content-Length -1: 400 or closed (%s)" % r1[:30])
  check(r2 == "" or r2.startswith("HTTP/1.1 400"), "chunk size -1: 400 or closed (%s)" % r2[:30])
  with urllib.request.urlopen(base + "info", timeout=5) as r: check(r.status == 200, "the server still answers after both")
  ```
- Run: `make -C ui banana-bshare && sh ui/tests/bshare-test.sh`. Before the fix the server dies on `std::terminate`
  and the last check fails.

**LIB-02: SMB keepalive uses the synchronous echo (use-after-free, 30 s stall)**
- File: `ui/tests/fetch-servers.sh` (Docker Samba), after the SMB `one` run.
  ```sh
  # LIB-02: an idle SMB session whose server went away: the keepalive neither touches freed memory nor stalls
  sid=$(ask "put|name=KA|protocol=smb|host=127.0.0.1|port=1445|user=test|password=test|remember=yes" | sed -n "s/^ok$tab//p")
  { printf 'connect\t%s\nlist\t/share\n' "$sid"; sleep 2; docker compose -f "$HERE/tests/servers/docker-compose.yml" stop samba >/dev/null 2>&1
    sleep 65; printf 'list\t/share\nquit\n'; } | valgrind -q --error-exitcode=99 "$F" serve > "$OUT/ka.out" 2>&1; rc=$?
  docker compose -f "$HERE/tests/servers/docker-compose.yml" start samba >/dev/null 2>&1
  check "LIB-02: no invalid read or write after the server went away" '[ $rc != 99 ]'
  check "LIB-02: the next request answered (an error, not a hang)" 'grep -q "^err" "$OUT/ka.out"'
  ```
  (Use the port the compose file maps for Samba.)
- Run: `docker compose -f ui/tests/servers/docker-compose.yml up -d && sh ui/tests/fetch-servers.sh --setup && sh ui/tests/fetch-servers.sh`

**LIB-03: unpacking syncs nothing before the archive is deleted**
- File: `ui/tests/fetch-test.sh`, after job 1-basic.
  ```sh
  # LIB-03: the unpacked files are on the card (syncfs) before the zip is deleted
  if command -v strace >/dev/null; then
      rm -f "$T/Zip Kart.nds"; cp "$S/Games/game.zip" "$S/Games/game2.zip"
      job 1b-sync "$id" yes yes "get|$z|/Games/game2.zip|$T/game2.zip"
      strace -f -e trace=syncfs,unlink,unlinkat -o "$OUT/lib03.trace" $F run
      check "LIB-03: syncfs before the archive is deleted" \
          'awk "/syncfs\\(/ && !s { s = NR } /unlink.*game2\\.zip/ { u = NR } END { exit !(s && u && s < u) }" "$OUT/lib03.trace"'
  fi
  ```
- Run: `sh ui/tests/fetch-test.sh`
- Thor: start a job with "delete archive" on a ~1 GB zip, pull the battery (or hold power for a hard off) right after
  "done", and boot. The game must be whole (`7zz t` against the source, or compare CRCs), or the archive must still be there.

**LIB-04: Thor's password key salt from /proc/device-tree/serial-number (absent under OpenABL)**
- File: `ui/tests/fetch-test.sh`, in "a password kept sealed". The fix also reads `BANANA_FETCH_TEST_SOCINFO` in tests,
  standing in for `/sys/devices/soc0/serial_number`.
  ```sh
  # LIB-04: no device-tree serial (OpenABL), Qualcomm's socinfo instead: the password is still bound to the handheld
  rm -f "$BANANA_DATA/logs/downloads.log"; echo 1234abcd > "$OUT/socinfo"
  BANANA_FETCH_TEST_SERIAL="$OUT/none" BANANA_FETCH_TEST_SOCINFO="$OUT/socinfo" ask "put|name=Soc|protocol=dir|host=$S|user=me|password=right|remember=yes" >/dev/null
  check "LIB-04: sealed with socinfo, not nas.key alone" '! grep -q "no serial number" "$BANANA_DATA/logs/downloads.log"'
  ```
- Run: `sh ui/tests/fetch-test.sh`
- Thor: `ls /proc/device-tree/serial-number; cat /sys/devices/soc0/serial_number`. Then save a NAS password: the
  downloads log must not say "no serial number".

**LIB-05: banana-sync deletes a game skipped in one run**
- File: `ui/tests/sync.sh` (RomM part) and `ui/tests/fake-romm.py`. The fake gets a hook,
  `POST /test/missing {"id"}`, which adds the id to `S["missing"]`. `roms()` then reports `"missing_from_fs": rid in S["missing"]`.
  ```sh
  # LIB-05: a ROM RomM reports missing_from_fs for one scan (its share unmounted for a moment): kept on the card
  curl -s -XPOST "$U/test/missing" -d '{"id": 103}' >/dev/null      # Old Game (gba)
  bs ra sync > "$OUT/romm-missing.log" 2>&1
  has "ra/roms/gba/Old Game (USA).gba"
  grep -q 'removed: 0' "$OUT/romm-missing.log" || bad "LIB-05: a skipped game was removed: $(grep removed "$OUT/romm-missing.log")"
  ```
  Use the id fake-romm gives the game (the file's comment lists them). Add the same for a Romhost game that gains a `../x`
  file when Romhost runs.
- Run: `sh ui/tests/sync.sh`

**LIB-06: `Library::scan()` stats every gamelist picture (6-8 stats per game on exFAT)**
- File: `ui/tests/run.sh`. Count the stats, not the time, so the check is deterministic:
  ```sh
  # LIB-06: a 5000-game gamelist scanned with about one directory read per folder, not ~7 stats a game
  BX=$OUT/big-fx; rm -rf "$BX"; "$HERE/tests/fixture.sh" "$BX" >/dev/null; mkdir -p "$BX/roms/gba/images"
  python3 -I - "$BX/roms/gba" <<'PY'
  import sys; d = sys.argv[1]; g = ['<gameList>']
  for i in range(5000):
      open('%s/g%04d.gba' % (d, i), 'w').close(); open('%s/images/g%04d.png' % (d, i), 'w').close()
      g.append('<game><path>./g%04d.gba</path><image>./images/g%04d.png</image><thumbnail>./images/g%04d-t.png</thumbnail><video>./v/g%04d.mp4</video></game>' % (i, i, i, i))
  open(d + '/gamelist.xml', 'w').write('\n'.join(g + ['</gameList>']))
  PY
  strace -f -c -e trace=stat,newfstatat,statx,lstat -o "$OUT/lib06.strace" "$HERE/banana-ui" --headless "$OUT/big-" --size 640x480 \
      --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" --roms "$BX/roms" --data "$BX/data" --script "home 0" 2>/dev/null
  n=$(awk '$NF ~ /stat/ { s += $4 } END { print s + 0 }' "$OUT/lib06.strace")
  [ "$n" -lt 15000 ] || { echo "FAIL LIB-06: $n stat calls for 5000 games"; fail=1; }
  ```
  Calibrate the bound once on the unfixed tree (expect about 35 000) and set it halfway to the fixed count.
- Run: `sh ui/tests/run.sh`
- Thor: the boot line "the games on the card changed" with its time, on a real scraped card, before and after.

**LIB-07: a short read of `nas.key` silently makes a new key**
- File: `ui/tests/fetch-test.sh`, after the sealed-password cases.
  ```sh
  # LIB-07: a nas.key that reads short (a flaky card): not replaced, and nothing sealed with a new one
  cp "$BANANA_DATA/nas.key" "$OUT/nas.key.good"; head -c 31 "$OUT/nas.key.good" > "$BANANA_DATA/nas.key"
  r=$(ask "put|name=Short|protocol=dir|host=$S|user=me|password=x|remember=yes")
  check "LIB-07: a damaged key is left as it is" '[ "$(wc -c < "$BANANA_DATA/nas.key")" = 31 ]'
  check "LIB-07: the password not sealed with a new key" '! sed -n "/name = Short/,/^\[/p" "$BANANA_DATA/nas.conf" | grep -q "^password = v2:"'
  cp "$OUT/nas.key.good" "$BANANA_DATA/nas.key"
  ```
- Run: `sh ui/tests/fetch-test.sh`

**LIB-08: zip members inflated past their declared size**
- File: `ui/tests/fetch-test.sh`'s Python archive block, plus a job.
  ```python
  # LIB-08: a zip whose directory says 1000 bytes for a member that inflates to 1 MB
  p = w + '/liar.zip'
  with zipfile.ZipFile(p, 'w', zipfile.ZIP_DEFLATED) as z: z.writestr('liar.nds', b'\0' * 1048576)
  d = bytearray(open(p, 'rb').read())
  for sig, off in ((b'PK\x03\x04', 22), (b'PK\x01\x02', 24)):
      i = d.find(sig); d[i + off:i + off + 4] = struct.pack('<I', 1000)
  open(p, 'wb').write(bytes(d))
  ```
  ```sh
  mkdir -p "$OUT/card/liar"
  { printf 'title = liar\nunpack = yes\ndelete_archive = no\nunwrap = yes\ntemp_root = %s\n' "$OUT/card"
    printf 'extract\t%s\t%s\n' "$OUT/liar.zip" "$OUT/card/liar"; } > "$J/92-liar.job"
  $F run
  check "LIB-08: a member longer than its directory entry: refused as damaged" 'grep -q damaged "$J/92-liar.finished.done"'
  check "LIB-08: never more than the declared size written" '[ ! -e "$OUT/card/liar/liar.nds" ] || [ "$(wc -c < "$OUT/card/liar/liar.nds")" -le 1000 ]'
  ```
- Run: `sh ui/tests/fetch-test.sh`

**LIB-09: Pokémon companion reads the icon palette-index table past its checked length**
- File: `ui/tests/pokemon-test.cpp`. Next to `addExtras` (the icon tables), build one more ROM with the species
  count at 300 and the palette-index pointer (`0x13c`) at `rom.size() - 301`, load its tables, and expect no icon
  past index 300.
  ```cpp
  	// LIB-09: 300 species, the palette-index table in the ROM's last 301 bytes: nothing read past it
  	std::vector<uint8_t> small = romWithSpecies(300);
  	put32(&small[0x13c], 0x08000000 + (uint32_t)small.size() - 301);
  	RomTables t2; CHECK(readRomTables(small.data(), small.size(), t2));
  	CHECK(t2.icons.size() <= 413);
  ```
  (`romWithSpecies` and `readRomTables` stand for the builder and loader the test already uses for the Gen III
  tables. The point is to run that loader under ASan with the table at the very end.)
- Run: `make -C ui tests/pokemon-test CXXFLAGS='-O1 -g -std=c++17 -fsanitize=address' && ui/tests/pokemon-test /tmp/out`.
  Before the fix ASan reports a heap-buffer-overflow.

**LIB-10: banana-sync sends the RomM token to an absolute cover URL's host**
- File: `ui/tests/sync.sh` and `fake-romm.py`. The fake gets a hook `POST /test/cover-url {"id","url"}`, which
  makes that ROM's `path_cover_large` absolute. A second fake on another port logs the `Authorization` header it gets.
  ```sh
  # LIB-10: a cover on another host gets no bearer token
  P2=$(port); python3 -I -c '
  import http.server, sys
  class H(http.server.BaseHTTPRequestHandler):
      def log_message(self, *a): pass
      def do_GET(self):
          open(sys.argv[2], "a").write(self.headers.get("Authorization", "-") + "\n")
          self.send_response(200); self.send_header("Content-Length", "4"); self.end_headers(); self.wfile.write(b"\x89PNG")
  http.server.HTTPServer(("127.0.0.1", int(sys.argv[1])), H).serve_forever()' "$P2" "$OUT/other-host.log" & PIDS="$PIDS $!"
  curl -s -XPOST "$U/test/cover-url" -d "{\"id\": 102, \"url\": \"http://127.0.0.1:$P2/x.png\"}" >/dev/null
  rm -f "$OUT/ra/roms/gba/media/box/"*; bs ra sync > "$OUT/romm-cover.log" 2>&1
  [ -s "$OUT/other-host.log" ] || bad "LIB-10: the absolute cover wasn't fetched"
  grep -q Bearer "$OUT/other-host.log" && bad "LIB-10: the RomM token went to another host"
  ```
- Run: `sh ui/tests/sync.sh`

**LIB-11: Bshare reports a file received when its rename failed; nothing fsynced**
- File: `ui/tests/bshare-test.sh`, first heredoc.
  ```python
  print("bshare LIB-11. a folder the file can't be renamed into: 500, counted as failed, no .part left")
  rd = T + "/data/banana/received"; os.makedirs(rd, exist_ok=True); os.chmod(rd, 0o555)
  s, b = post("prepare-upload", files(("r1", "note.txt", b"note")))
  j = json.loads(b) if s == 200 else {"sessionId": "", "files": {}}
  s2, _ = post("upload?sessionId=%s&fileId=r1&token=%s" % (j["sessionId"], j["files"].get("r1", "")), raw=b"note")
  os.chmod(rd, 0o755)
  check(s2 == 500, "a rename that failed: 500 (%d)" % s2)
  check(not any(n.endswith(".part") for n in os.listdir(rd)), "no .part left behind")
  ```
  As root, `chmod 555` doesn't stop writes. Use a name the target refuses instead (make `received/note.txt` a
  directory that isn't empty), so the rename fails for root too.
- Run: `sh ui/tests/bshare-test.sh`

**LIB-12: an unknown-size download resumes a stale `.part`**
- File: `ui/tests/fetch-test.sh`, after "a part bigger than the file".
  ```sh
  # LIB-12: a link (its size unknown, -1) whose .part is another file's: started again, not appended to
  head -c 500 /dev/urandom > "$T/Peel3.gba.part"
  job 4b-unknown "$id" no no "get|-1|/Games/GBA/Peel.gba|$T/Peel3.gba"
  $F run
  check "LIB-12: a stale part of an unknown-size file dropped" 'cmp -s "$S/Games/GBA/Peel.gba" "$T/Peel3.gba"'
  ```
- Run: `sh ui/tests/fetch-test.sh`

**LIB-13: RetroAchievements badge names used as a path unchecked**
- File: `ui/tests/ra_test.cpp`. The fix exposes `badgeFile` in `ra_browse.h` (or test through the cached-answer path that
  `run.sh` already drives).
  ```cpp
  	// LIB-13: a badge name with "../" (a compromised API or proxy) gives no path; RA's own names (digits, _lock) do
  	assert(ra::badgeFile("../../x", dir).empty());
  	assert(ra::badgeFile("12345_lock", dir) == dir + "/ra/badges/12345_lock.png");
  ```
- Run: `sh ui/tests/run.sh` (it builds and runs `ra_test`).

**LIB-14: Thor hardcoding (names, DS icon cover size from the first DSI connector)**
- Names: see SET-05's test (bshare). For banana-sync's `deviceName()`, the fix takes `BANANA_BOARD` or a
  `BANANA_DT_MODEL` test path. In `ui/tests/sync.sh`:
  `BANANA_BOARD=thor bs t2 pair ...; grep -q '"AYN Thor"' "$OUT/romm-log"` (the name fake-romm logs at pairing).
- Icon size: unit-testable once the glob takes a root (`BANANA_SYSFS`). In `run.sh`, make
  `$OUT/sysfs/class/drm/card0-DSI-1/modes` = `1080x1240` and `card0-DSI-2/modes` = `1080x1920`, with
  `BANANA_TOP=DSI-2`, run a headless library view of a DS game without art, and check the logged cover size is the
  top panel's.
- Thor: `ls /sys/class/drm/*DSI*/modes`. A DS game without box art shows its icon cover sized for the top screen.

### 2.4 Review 04, game readers and Android (GAME)

**GAME-01: `NarcFile` allocates up to 4 GiB from ROM sizes**
- File: `ui/tests/nds-rom-test.cpp`. Give `makeRom` a `files` parameter (default: today's three) so a crafted NARC
  can be `a/x.bin`.
  ```cpp
  // GAME-01: a NARC whose BTAF says 0x1FFFFFFC members, and one whose member is 4 GiB long: refused or empty,
  // never allocated (under a 512 MB address-space limit a 4 GiB vector throws, and nothing catches it)
  static void testNarcFileHuge()
  {
  	rlimit old, lim = { 512u << 20, 512u << 20 };
  	getrlimit(RLIMIT_AS, &old); setrlimit(RLIMIT_AS, &lim);
  	Bytes count = makeNarc({ bytes("x") }); put32(count, 20, 0xFFFFFFF0); put32(count, 24, 0x1FFFFFFC);
  	nitro::Rom r1; CHECK(r1.openMemory(makeRom(bytes("ARM9DATA"), 0x02000000, { bytes("top file"), count, bytes("deep y") })));
  	nitro::NarcFile f1; CHECK(!f1.open(r1, "a/x.bin"));
  	Bytes len = makeNarc({ bytes("member") }); put32(len, 32, 0xFFFFFFF0);	// member 0's end
  	nitro::Rom r2; CHECK(r2.openMemory(makeRom(bytes("ARM9DATA"), 0x02000000, { bytes("top file"), len, bytes("deep y") })));
  	nitro::NarcFile f2; if (f2.open(r2, "a/x.bin")) EQ(f2[0].n, (size_t)0);
  	setrlimit(RLIMIT_AS, &old);
  }
  ```
  Also add the bytes of both NARCs to GAME-13's `ui/fuzz/regressions/nitro/`.
- Run: `make -C ui tests/nds-rom-test && ui/tests/nds-rom-test`. Before the fix it dies with `std::bad_alloc`/terminate.

**GAME-02: Android `present()` blits by the cached window size**
- Android only (android_display.cpp doesn't build on the host). Review the diff against panelfit.cpp: the fit is
  set from the locked buffer's `width/height/stride` on every `present()`.
- Thor (Android build): with the menu animating, `adb shell wm size 1600x900`, then `wm size reset`. Then put
  HomeActivity in split screen. `adb logcat -s banana-ui DEBUG` must show no tombstone, and the menu redraws at the new size.

**GAME-03: picking the same game again opens the emulator's front end without the ROM**
- Android Java, no host harness (`android/launcher` has no JUnit tests). If the fix moves the decision into a pure
  helper (`Games.shouldResume(pkg, rom, taskFound)`), add a plain-JVM test under `android/launcher/src/test/java`
  run by `./gradlew test`. Otherwise, check on the Thor.
- Thor (Android): start a GBA game, quit RetroArch from its own menu, then pick the same game again. The game
  must start, not RetroArch's menu. Then start a game, tap Home to reach the menu, and tap Home again: you must be back in the running game.

**GAME-04: slow quick-sheet surface leaves an invisible focused overlay**
- Thor (Android): temporarily add `SystemClock.sleep(2500)` in the sheet's `surfaceChanged`, hold Home for 3 s over a
  game, and check that the bottom screen still takes touches and a Home tap brings the menu up. Remove the sleep.
  `adb shell dumpsys window | grep -c QuickSheet` must be 0 afterwards.

**GAME-05: `RomProvider` grants write access and never revokes**
- Thor (Android): `adb shell content write --uri content://org.bananaos.launcher.roms/<rom path> < /dev/null` (after
  `adb shell pm grant`ing it to the shell, or from a test app) must fail with a SecurityException or "read only".
  `adb shell dumpsys activity permissions | grep -c org.bananaos.launcher.roms` must not grow with each launch.
  A `data = content` game in launch.conf must still start.

**GAME-06: `Core.launch` reports success on a 5 s UI timeout**
- Android-only Java. Review, plus an optional Thor check: put a 6 s sleep in `Games.launch`. The menu must show the
  error, and `adb logcat -s banana-hwd` must have no `GAME START`.

**GAME-07: `ramHints()` overlap uses 32-bit arithmetic that wraps**
- File: `ui/tests/nds-rom-test.cpp`. The fix moves the overlap range into a helper the test can call
  (`bool overlapRange(uint32_t aRam, size_t aSize, uint32_t bRam, size_t bSize, uint64_t& lo, uint64_t& hi)` in rom.h):
  ```cpp
  	// GAME-07: an overlay at 0xFFFFFFE0 (its end wraps past 4 GiB) and one at 0x100: no overlap, nothing read
  	uint64_t lo, hi;
  	CHECK(!overlapRange(0x100, 0x100, 0xFFFFFFE0u, 0x200, lo, hi));
  	CHECK(overlapRange(0x02000000, 0x1000, 0x02000800, 0x1000, lo, hi) && lo == 0x02000800 && hi == 0x02001000);
  ```
  Also add the crafted `.nds` to `ui/fuzz/regressions/nitro/` (GAME-13).
- Run: `make -C ui tests/nds-rom-test && ui/tests/nds-rom-test`. With retail ROMs: `ui/tests/nds-rom-test <roms dir>`.
  The printed RamHints must not change.

**GAME-08: Gen V `zones()` indexes `locationNames[0]` when the bank is empty**
- The nitro fuzz target (GAME-13) covers it: a Gen V header with the location bank number past the text NARC goes
  into `ui/fuzz/regressions/nitro/genv-no-names`. ASan flags the read on an empty vector before the fix.
- Run: `sh ui/fuzz/run.sh nitro`

**GAME-09: lost wake-up in `waitWin()`**
- A timing race: review the diff (the notify takes `waitM`; `bottomW/H` become atomics).
- Thor (Android): 10 cold boots. `adb logcat -s banana-ui` shows no gap of about 10 s between `surface 0: here` and the
  first `display (Android)` line.

**GAME-10: HomeButton stays "down" if banana-hwd drops mid-press**
- Thor (Android): hold Home over a game, run `adb shell stop banana-hwd` within 1 s, and release. No quick menu may
  appear 3 s later. Then `adb shell start banana-hwd`, and Home works again on the first press.

**GAME-11: Android input queue drops key releases when full**
- File: if the fix moves the queue into a header (`src/android_input_queue.h`, as `sheet.h` is), test it in
  `android/launcher/tests/` next to `tools-test.cpp`:
  ```cpp
  	// GAME-11: 600 stick events and one key release in a full queue: the release survives, the axes coalesce
  	InputQueue q;
  	for (int i = 0; i < 600; i++) { q.push(Ev::axes(0, i, 0)); if (i == 10) q.push(Ev::key(BUTTON_A, false)); }
  	int ups = 0; Ev e; while (q.pop(e)) ups += e.kind == Ev::KEY && !e.down;
  	check(ups == 1, "the key release kept in a full queue");
  ```
- Run: `sh android/launcher/tests/run.sh`
- Thor (Android): stall the core (open the DS companion's first ROM read), wiggle the stick and tap a face button.
  The button must not repeat afterwards.

**GAME-12: `__wrap_open` reads an absent `mode` for every O_DIRECTORY open**
- File: `android/launcher/tests/tools-test.cpp`. Factor the condition into `static inline bool openHasMode(int flags)`:
  ```cpp
  	check(!openHasMode(O_RDONLY | O_DIRECTORY), "a directory open has no mode argument");
  	check(openHasMode(O_WRONLY | O_CREAT), "O_CREAT has one");
  	check(openHasMode(O_RDWR | O_TMPFILE), "O_TMPFILE has one");
  ```
- Run: `sh android/launcher/tests/run.sh`

**GAME-13: no fuzz target for the ROM/RAM parsers**
- The test is the target itself: `ui/fuzz/nitro.cpp` (dispatching on the first byte to `Narc::parse` + `gen4Text`/`gen5Text`,
  `Rom::openMemory` + `NarcFile`, BLZ/LZ, `loadRom` from a temp file, `RamReader::deliver`), and `ui/fuzz/gba.cpp`
  (`gba::readRomData`, the smol decoder). Add both to `TARGETS` in `ui/fuzz/run.sh` with seeds made from
  `nds-rom-test.cpp`'s builders (dump `makeRom()` and `makeNarc()` outputs with a `--seeds <dir>` flag on that test).
  Start `ui/fuzz/regressions/nitro/` with GAME-01's two NARCs, GAME-07's ROM and GAME-08's Gen V header.
- Run: `FUZZ_SECONDS=120 sh ui/fuzz/run.sh nitro gba`. Before GAME-01 is fixed, the nitro target should stop on the
  4 GiB allocation within seconds (`-rss_limit_mb=2048`, `-malloc_limit_mb` defaults to it).

### 2.5 Review 05, system scripts (SYS)

**SYS-01: an update that doesn't boot can't roll back by itself**
- File: `ui/tests/update-apply.sh`. The fix puts rcS's trial logic in its own script, `usr/libexec/banana/boot-trial`,
  which rcS calls, so it can be run against the made-up card. `card()` copies it with the same `sed` as `update` and
  adds a `reboot` stand-in to `$F/bin`.
  ```sh
  # 6. SYS-01: an update on trial that never reaches the menu goes back to the old slot on its third boot
  card trial; P=$(pkg trial 0.5.3 x)
  run trial apply "$P" || bad "trial: apply failed"
  [ "$(cat "$OUT/trial/boot/banana-trial" 2>/dev/null)" = "b a 0" ] || bad "trial: no trial recorded"
  echo b > "$OUT/trial/run/slot"
  for i in 1 2 3; do run trial-boot 2>/dev/null; env PATH="$OUT/trial/bin:$PATH" BANANA_RUN="$OUT/trial/run" $SH "$OUT/trial/boot-trial" boot; done
  [ "$(dflt trial)" = a ] || bad "trial: three boots that never reached the menu left the default on $(dflt trial)"
  [ ! -e "$OUT/trial/boot/banana-trial" ] || bad "trial: the trial file stayed"
  # reaching the menu ends the trial: no going back afterwards
  card ok2; P=$(pkg ok2 0.5.3 x); run ok2 apply "$P"; echo b > "$OUT/ok2/run/slot"
  env PATH="$OUT/ok2/bin:$PATH" BANANA_RUN="$OUT/ok2/run" $SH "$OUT/ok2/boot-trial" ready
  for i in 1 2 3; do env PATH="$OUT/ok2/bin:$PATH" BANANA_RUN="$OUT/ok2/run" $SH "$OUT/ok2/boot-trial" boot; done
  [ "$(dflt ok2)" = b ] || bad "trial: a system that reached the menu was rolled back"
  ```
  (Drop the `run trial-boot` placeholder if `boot-trial` needs no other setup.)
- Run: `bash ui/tests/update-apply.sh`
- Thor: apply an update built with `chmod -x /usr/bin/banana-ui` (a test build). The third power-on must come back
  on the old slot, and `logs/updates.log` must say so. For a kernel that panics, check that `panic=10` reboots (the
  bootloader half is still open).

**SYS-02: every Thor image ships passwordless root over USB**
- File: `system/tests/usb-debug-test.sh`. Replace the "on, with adbd" setup and add:
  ```sh
  # SYS-02: the Thor's profile on a fresh card (no usb_debug line): no gadget, no root over a cable
  rm -f "$T/data/settings.conf"
  sh "$U" up >/dev/null; [ -e "$G" ] && bad "a gadget on a fresh card (passwordless root over USB)"
  echo "usb_debug = on" > "$T/data/settings.conf"
  BANANA_USB_ADB=1 sh "$U" up >/dev/null || bad "up failed with usb_debug = on"
  ```
  Make the same change in `rocknix/tests/thor.sh`'s usb-debug-over-usbgadget part (the systemd branch).
- Run: `sh system/tests/usb-debug-test.sh && sh rocknix/tests/thor.sh`
- Thor: a fresh card shows no new USB device on a computer (`lsusb` on the computer) until `usb_debug = on` is set.

**SYS-03: quitting a PC game leaves pc.ext4 loop-mounted**
- File: `system/tests/pc-games-test.sh`.
  ```sh
  # SYS-03: the menu's Quit (TERM to the launcher's group) still reaches "pc-games umount"
  mkdir -p "$T/lx"
  printf '#!/bin/sh\ntrap "exit 3" TERM\nsleep 30 & wait\n' > "$T/lx/run-wayland"
  printf '#!/bin/sh\necho "pc-games $1" >> "%s/lx.log"\n' "$T" > "$T/lx/pc-games"
  chmod +x "$T/lx/run-wayland" "$T/lx/pc-games"; echo "exe = x.exe" > "$T/q.pc"
  BANANA_LIBEXEC="$T/lx" BANANA_HW_CONF=/nonexistent setsid sh "$HERE/rootfs/usr/libexec/banana/run-pc" "$T/q.pc" & LP=$!
  sleep 1; kill -TERM -$LP; sleep 1
  grep -qx 'pc-games umount' "$T/lx.log" 2>/dev/null || bad "SYS-03: a Quit left pc.ext4 mounted: $(cat "$T/lx.log" 2>/dev/null)"
  ```
  For the rcK half: a host test needs real mounts. Leave it to the Thor.
- Run: `sh system/tests/pc-games-test.sh`
- Thor: start a PC game and Quit from the menu. `grep /run/banana/pc /proc/mounts` and `pidof wineserver` must both
  be empty. Then start one, power off from the menu, and on the next boot `dmesg | grep -i exfat` must not say
  "not properly unmounted".

**SYS-04: Thor's `update apply` never refreshes `dtbs/qcom/<dtb>` or the BLS version**
- File: `ui/tests/update-apply.sh`. Let `run()` take the board from `${B:-rgds-plus}`.
  ```sh
  # 7. SYS-04: the AYN Thor's card: apply keeps OpenABL's /dtbs copy and the BLS entry's version in step
  card thor; F=$OUT/thor; mkdir -p "$F/boot/loader/entries" "$F/boot/dtbs/qcom"
  sed 's/@DTB@/qcs8550-ayn-thor/g' "$HERE/../buildroot/board/thor/extlinux.conf.in" > "$F/boot/extlinux/extlinux.conf"
  sed -e 's/@DTB@/qcs8550-ayn-thor/g' -e 's/@VERSION@/0.5.2.2/' "$HERE/../buildroot/board/thor/banana.conf.in" > "$F/boot/loader/entries/banana.conf"
  echo dtb-first > "$F/boot/dtbs/qcom/qcs8550-ayn-thor.dtb"
  d=$F/pkgsrc/banana-thor-0.5.3.update; mkdir -p "$d"
  echo kernel-0.5.3 > "$d/Image"; echo dtb-0.5.3 > "$d/qcs8550-ayn-thor.dtb"; echo 0.5.3 > "$d/VERSION"; echo thor > "$d/board"
  head -c $((40 * 1048576)) /dev/zero | tr '\0' x > "$d/rootfs.squashfs"
  (cd "$d" && sha256sum Image ./*.dtb rootfs.squashfs | sed 's# \./# #' > sha256sums)
  tar -cf "$F/data/banana/updates/banana-thor-0.5.3.update.tar" -C "$F/pkgsrc" banana-thor-0.5.3.update
  B=thor run thor apply "$F/data/banana/updates/banana-thor-0.5.3.update.tar" || bad "thor: apply failed"
  [ "$(cat "$F/boot/dtbs/qcom/qcs8550-ayn-thor.dtb")" = dtb-0.5.3 ] || bad "thor: /dtbs still has the first install's device tree"
  grep -q '^version *0.5.3' "$F/boot/loader/entries/banana.conf" || bad "thor: the BLS entry's version wasn't changed"
  B=thor run thor switch a; [ "$(cat "$F/boot/dtbs/qcom/qcs8550-ayn-thor.dtb")" = dtb-a-old ] || bad "thor: Previous version kept the new device tree"
  ```
  (For the last line, `card()` writes the Thor DTB name too when `B=thor`, giving `dtb-a-old`.)
- Run: `bash ui/tests/update-apply.sh`
- Thor: after an update, `cmp /boot/b/qcs8550-ayn-thor.dtb /sys/firmware/fdt` (the booted DT is the slot's), and
  OpenABL's menu shows the new version.

**SYS-05: Thor Wi-Fi off for the whole boot (5 s wait for wlan0)**
- Host, partly: the fix gives `wifi` a `BANANA_NET` root for `/sys/class/net` and reads `HW_DEVMGR`. Test in
  `rocknix/tests/services.sh` style (native mode, wpa_supplicant stand-in on PATH):
  ```sh
  # SYS-05: on a udev board wlan0 may come after 8 s (ath12k's firmware): up waits for it instead of giving up at 5 s
  printf 'HW_DEVMGR=udev\n' > "$T/hw-udev.conf"; mkdir -p "$T/net"
  ( sleep 8; mkdir -p "$T/net/wlan0" ) &
  BANANA_HW_CONF="$T/hw-udev.conf" BANANA_NET="$T/net" sh "$L/wifi" up; rc=$?
  [ $rc = 0 ] && grep -q wpa_supplicant "$T/log" || bad "SYS-05: wifi up gave up before wlan0 came ($rc)"
  ```
- Thor: 10 reboots with a saved network. `wifi status` says COMPLETED every time, and
  `grep wlan0 /run/banana/boot-times` shows when it appeared.

**SYS-06: `20-sound` and `30-handheld` race a quick re-sleep**
- File: `rocknix/tests/handheld.sh`, in the native part, using its fake /sys `$N`. The fix makes the hooks use
  `${BANANA_LIBEXEC:-/usr/libexec/banana}` and `${BANANA_RUN:-/run/banana}` for the lock.
  ```sh
  # SYS-06: a wake and the lid shut again at once: the sleep's "pre" waits for "post", and nothing is left lit or running
  HK=$HERE/../system/rootfs/etc/banana/sleep.d/30-handheld; printf 'HW_HANDHELD=yes\n' > "$N/hw.conf"
  hook() { env BANANA_HW_CONF="$N/hw.conf" BANANA_LIBEXEC="$(dirname "$H")" BANANA_SYS="$N/sys" BANANA_RUN="$N/run" BANANA_DATA="$N/data" BANANA_FAN_INTERVAL=0.2 ROCKNIX_SETTINGS= sh "$HK" "$1"; }
  for i in 1 2 3 4 5; do
      hook post & sleep 0.05; hook pre; wait
      [ -f "$N/run/fan.pid" ] && bad "SYS-06: a fan loop outlived a quick re-sleep ($i)"
      [ "$(cat "$L1/brightness")" = 0 ] || bad "SYS-06: the rings stayed lit through a quick re-sleep ($i)"
  done
  ```
  `20-sound` gets the same loop in a new `system/tests/sound-server-test.sh`, with stand-in `pipewire`/`wireplumber`
  that sleep. After `post & pre`, `pgrep -f "$T/bin/pipewire"` must be empty.
- Run: `sh rocknix/tests/handheld.sh`
- Thor: wake and close the lid again within 1 s, 10 times. Each time, `cat /run/banana/fan.pid` must match `ps`, the
  rings must be dark (`cat /sys/devices/platform/multi-ledl1/leds/rgb:l1/brightness` = 0), and `pidof pipewire` must be
  empty while asleep (with `sleep_debug`).

**SYS-07: the fan loop fails unsafe (no zone found: fan at 0)**
- File: `rocknix/tests/handheld.sh`, native part. The fix adds a rescan period, `BANANA_FAN_RESCAN` (seconds,
  default 60), for the test.
  ```sh
  # SYS-07: no thermal zone the loop knows: the fan at a safe 153, not 0; a zone that appears later is used
  Z=$T/nozones; mkdir -p "$Z/sys/class/hwmon/hwmon1" "$Z/run"; echo 0 > "$Z/sys/class/hwmon/hwmon1/pwm1"
  zf() { env BANANA_SYS="$Z/sys" BANANA_RUN="$Z/run" BANANA_DATA="$N/data" BANANA_TOOLS="$N/tools" BANANA_FAN_INTERVAL=0.2 BANANA_FAN_RESCAN=1 ROCKNIX_SETTINGS= sh "$H" "$@"; }
  zf fan moderate; sleep 0.6
  [ "$(cat "$Z/sys/class/hwmon/hwmon1/pwm1")" = 153 ] || bad "SYS-07: no zones, the fan at $(cat "$Z/sys/class/hwmon/hwmon1/pwm1")"
  mkdir -p "$Z/sys/class/thermal/thermal_zone0"; echo cpu-0-0 > "$Z/sys/class/thermal/thermal_zone0/type"; echo 40000 > "$Z/sys/class/thermal/thermal_zone0/temp"
  sleep 1.6; [ "$(cat "$Z/sys/class/hwmon/hwmon1/pwm1")" = 0 ] || bad "SYS-07: a zone that came later wasn't used"
  kill "$(cat "$Z/run/fan.pid")" 2>/dev/null
  ```
- Run: `sh rocknix/tests/handheld.sh`
- Thor: `cat /sys/class/thermal/thermal_zone*/type` includes the matched names (and `logs/handheld.log` lists
  them). Under load, `pwm1` rises.

**SYS-08: the beta password goes to whatever host the assets name**
- File: `ui/tests/ota.sh`, and `fake-http.py`'s request log, which also writes whether the request carried an
  `Authorization` header (`'%s %s %s\n' % (path, range, 'auth' if ... else '-')`; the existing greps match on the prefix).
  ```sh
  # SYS-08: the beta password only to the beta feed's host (127.0.0.1), not to the host the assets name (localhost)
  "$HERE/tests/fake-releases.sh" "$OUT/web/beta2" beta "http://localhost:$(cat "$OUT/port")/beta2/"
  mkdir -p "$OUT/beta2/data/updates"; cp "$OUT/beta/data/updates/.beta" "$OUT/beta2/data/updates/"
  BFEED=$WEB/auth/beta2/feed.json B=rgds-plus V=0.5.0 u beta2 check; BFEED=$WEB/auth/beta2/feed.json B=rgds-plus V=0.5.0 u beta2 download
  grep -q '^/beta2/files/' "$OUT/port.log" || bad "SYS-08: the package wasn't fetched from the assets' host"
  grep '^/beta2/files/' "$OUT/port.log" | grep -q ' auth$' && bad "SYS-08: the beta password went to the assets' host"
  ```
- Run: `sh ui/tests/ota.sh` (with the proxy variables unset; see 1.3 item 7).

**SYS-09: the share exposes the beta password and lets SMB users add a root SSH key** (with AUX-03's veto entries)
- File: new `system/tests/share-test.sh` (add it to CI's "AYN Thor's launchers" chain). It runs `share up` in native
  mode with stand-ins for `modprobe`, `pidof` (exit 1), `ksmbd.adduser` and `ksmbd.mountd`, then reads the
  configuration it wrote.
  ```sh
  #!/bin/sh
  # usr/libexec/banana/share's configuration (native, ksmbd) with stand-ins: the secrets on the card are vetoed
  HERE=$(cd "$(dirname "$0")/.." && pwd)
  T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; fail=0
  bad() { echo "FAIL share: $*"; fail=1; }
  mkdir -p "$T/bin" "$T/run" "$T/data"
  for t in modprobe ksmbd.adduser ksmbd.mountd ksmbd.control; do printf '#!/bin/sh\nexit 0\n' > "$T/bin/$t"; done
  printf '#!/bin/sh\nexit 1\n' > "$T/bin/pidof"; chmod +x "$T/bin/"*
  env PATH="$T/bin:$PATH" BANANA_RUN="$T/run" BANANA_DATA="$T/data" BANANA_HW_CONF=/nonexistent SHARE_LOCKED=1 \
      sh "$HERE/rootfs/usr/libexec/banana/share" up >/dev/null 2>&1
  v=$(sed -n 's/^[[:space:]]*veto files = //p' "$T/run/ksmbd.conf")
  for s in host_key_ed25519 accounts.conf ra.token wifi.conf nas.conf nas.key .beta authorized_keys account.config IsolatedStorage DepotDownloader; do
      case $v in */\*$s/*) ;; *) bad "'$s' is not vetoed: $v" ;; esac
  done
  [ $fail = 0 ] && echo "share: all checks passed"
  exit $fail
  ```
- Run: `sh system/tests/share-test.sh`
- Thor (Buildroot image): `share up`, then from a computer
  `smbclient //<thor>/banana -U banana%linux -c 'get banana/updates/.beta -'` must fail with
  NT_STATUS_OBJECT_NAME_NOT_FOUND, and `-c 'put /etc/hostname banana/ssh/authorized_keys'` must be refused.
  **On the ROCKNIX image this script isn't used at all** (`HW_SERVICES=systemd` hands sharing to ROCKNIX's Samba); see section 3.

**SYS-10: `apply` wipes the other slot before checking sha256sums covers the root**
- File: `ui/tests/update-apply.sh`.
  ```sh
  # 8. SYS-10: a package whose sha256sums leaves out rootfs.squashfs: refused before slot b is touched
  card nosum; P=$(pkg nosum 0.5.3 x); X=$OUT/nosum/x; mkdir -p "$X"
  tar -xf "$P" -C "$X" && sed -i '/rootfs.squashfs/d' "$X"/*/sha256sums && tar -cf "$P" -C "$X" "$(ls "$X")"; rm -rf "$X"
  run nosum apply "$P" && bad "SYS-10: a package whose sums leave out the root was applied"
  [ "$(cat "$OUT/nosum/boot/b/Image" 2>/dev/null)" = kernel-b-old ] || bad "SYS-10: slot b's kernel was wiped by a refused package"
  [ "$(dflt nosum)" = a ] || bad "SYS-10: the default moved to $(dflt nosum)"
  ```
- Run: `bash ui/tests/update-apply.sh`

**SYS-11: a cancel during the SHA256SUMS fetch leaves a stale state and pid file**
- File: `ui/tests/ota.sh`, and `fake-http.py`, which gets a `/hang/` prefix that sleeps 25 s before answering (it is a
  ThreadingHTTPServer, so other requests still go through).
  ```sh
  # SYS-11: Cancel while SHA256SUMS is still coming: "cancelled", the pid file gone, a later cancel kills nothing
  "$HERE/tests/fake-releases.sh" "$OUT/web/hang" "" "$WEB/hang/hang/"
  FEED=$WEB/hang/feed.json u hang check
  FEED=$WEB/hang/feed.json u hang download & dl=$!
  sleep 1; u hang cancel; wait $dl
  case $(st hang) in cancelled*) ;; *) bad "SYS-11: status after a cancel during the sums: '$(st hang)'" ;; esac
  [ ! -e "$OUT/hang/run/update-download.pid" ] || bad "SYS-11: the pid file stayed"
  ```
- Run: `sh ui/tests/ota.sh`

**SYS-12: run-wayland leaves the program running when the compositor dies first**
- File: `system/tests/run-wayland-test.sh` (sway). Do the same in `system/tests/banana-wl-test.sh` (banana-wl:
  kill `$BWL` instead of sway).
  ```sh
  # SYS-12: the compositor killed under a running program: the program is ended too, not left holding the pad and sound
  printf '#!/bin/sh\necho $$ > "%s/orphan.pid"\nexec sleep 60\n' "$T" > "$T/orphan"; chmod +x "$T/orphan"
  run -- "$T/orphan" & P=$!
  for i in $(seq 50); do [ -s "$T/orphan.pid" ] && break; sleep 0.1; done
  pkill -KILL -f "sway -c $T/run/wl/sway.conf"; wait $P
  sleep 6; kill -0 "$(cat "$T/orphan.pid")" 2>/dev/null && { bad "SYS-12: the program outlived its compositor"; kill "$(cat "$T/orphan.pid")"; }
  ```
- Run: `sh system/tests/run-wayland-test.sh` (sway); `PKG_CONFIG_PATH=... sh system/tests/banana-wl-test.sh` (wlroots 0.19).
- Thor: start the browser, `killall -9 banana-wl` (or sway on the ROCKNIX image), and `pidof cog` must be empty within 5 s.

**SYS-13: `pc-games run` exports a `.pc` file's env line unquoted**
- File: `system/tests/pc-games-test.sh`, after the first `run` case (the stand-in box64 logs `[$DXVK_HUD]`).
  ```sh
  # SYS-13: env words from the card: no glob expansion, bad names and PATH/LD_* skipped, the run still starts
  : > "$T/roms/My Game/bin/zz-a-file"; printf 'exe = My Game/bin/game.exe\nenv = DXVK_HUD=* BAD-NAME=1 PATH=/evil LD_PRELOAD=/x.so FOO=bar\n' > "$T/roms/Env.pc"
  : > "$T/log"; (cd "$T/roms/My Game/bin" && sh "$P" run "$T/roms/Env.pc" >/dev/null 2>&1)
  grep -q '\[\*\]' "$T/log" || bad "SYS-13: DXVK_HUD isn't the literal '*': $(cat "$T/log")"
  grep -q 'evil\|x.so' "$T/log" && bad "SYS-13: PATH or LD_PRELOAD came from the card"
  ```
  (Extend the stand-in box64's echo with `[$PATH] [$LD_PRELOAD]` for the last check.)
- Run: `sh system/tests/pc-games-test.sh`

### 2.6 Review 07, ROCKNIX, Store, tools, CI (EXT)

**EXT-01: CI's shell-parse step fails on tools/rocknix-sideload.sh**
- File: `.github/workflows/ci.yml` (the step itself is the test). Check the new loop locally under dash:
  ```sh
  dash -c 'for f in system/rootfs/etc/init.d/* system/rootfs/usr/bin/* system/rootfs/usr/libexec/banana/* system/rootfs/etc/banana/sleep.d/* \
      buildroot/board/rgds/*.sh buildroot/board/thor/*.sh tools/*.sh rocknix/packages/ui/banana-frontend/sources/*.sh rocknix/sideload/*.sh; do
      case "$(head -n 1 "$f")" in "#!"*python*) continue ;; "#!"*bash*) bash -n "$f" || exit 1 ;; *) sh -n "$f" || exit 1 ;; esac
  done' && echo "parse: ok"
  ```
  Today this prints `tools/rocknix-sideload.sh: 18: Syntax error: "(" unexpected` with the old loop, which is confirmed here.
- Run: the command above.

**EXT-02: a package's app.json can install, replace or delete any directory, and write a 0755 file anywhere**
- File: `store/test-banana.py`, after the eReaderDS remove.
  ```python
  # EXT-02: an app.json that points dest outside /storage, or onto the Store's own folders, or names an entry
  # "../../x.sh": refused, and nothing outside the app's folder is touched
  os.makedirs(root + "/victim"); open(root + "/victim/precious", "w").write("keep\n")
  for bad in ({"package": {"dest": "/storage/../victim"}}, {"package": {"dest": "/storage/.config/rocknixds/store"}},
              {"menu": {"entry": "../../../evil.sh"}}):
      z = os.path.join(t, "dl", "v1.2.9", "eReaderDS-v1.2.9.zip"); os.makedirs(os.path.dirname(z), exist_ok=True)
      with zipfile.ZipFile(z, "w") as zf:
          zf.writestr("Ports/eReaderDS.sh", "#!/bin/bash\n"); zf.writestr("app.json", json.dumps(bad))
      ...rewrite the API answer for v1.2.9 with this zip's digest, as above...
      o = run("refresh"); o = run("install", "ereaderds")
      check("FAIL" in o and "must be a plain path" in o or "bad entry" in o or "Store's own" in o, "refused: %s" % json.dumps(bad))
      check(open(root + "/victim/precious").read() == "keep\n", "the victim folder untouched")
      check(not os.path.exists(root + "/evil.sh") and not os.path.exists(root + "/data/evil.sh"), "no file written outside the shelf")
      check(os.path.isdir(root + "/data/store/data"), "the Store's own data still there")
  ```
  (Put `app.json` where `layout()` reads the package's own, at the zip's top.)
- Run: EXT-04's recipe (download the pinned file, `git apply` the patches including the new 0004), then
  `python3 store/test-banana.py <patched rocknixds-store>`.

**EXT-03: a mutable catalog's GitHub repos can run code as root**
- File: `store/test-banana.py` (or `rocknix/tests/run.sh`), a check on the shipped catalog. Which check depends on
  the option the fix chooses.
  - Option 1 (pin every release):
    ```sh
    python3 -I -c 'import json, sys
    c = json.load(open(sys.argv[1]))
    bad = [a["id"] for a in c["apps"] if "release" in a and "sha256" not in a["release"]]
    sys.exit("unpinned releases: %s" % ", ".join(bad) if bad else 0)' store/catalog.json
    ```
  - Option 2 (signed catalog): a test-banana.py case that serves a catalog with a bad signature as the network one.
    `list` must show the packaged catalog's versions.
  - Option 3 (allow-list): the network catalog adds `"release": {"github": "evil/repo"}` to an app, and `install`
    refuses it.
- Run: the command, or `python3 store/test-banana.py ...`.

**EXT-04: the Store's and Theme Studio's tests never run in CI**
- File: `.github/workflows/ci.yml`. The new steps are the test. Locally, the store recipe ran and passed here (1.2).
  Fix `docs/theme.schema.json` first, or the schema step fails on thor-oled.json (1.3 item 6).
- Run: the two steps' commands from 07-rocknix-store-tools.md, EXT-04.

**EXT-05: CI's Thor image job clones ROCKNIX into the repo's own `rocknix/`**
- File: `.github/workflows/ci.yml` (`rocknix-dist`). Add a cheap guard to the `checks` job so the path can't regress
  unnoticed:
  ```sh
  ! grep -nE 'clone .*ROCKNIX/distribution rocknix$|rocknix-banana.sh rocknix |cd rocknix &&|path: rocknix/(sources|release)' .github/workflows/ci.yml
  ```
- Run: that grep; and `gh workflow run CI -f thor_image=true` once billing works.

**EXT-06: the ROCKNIX image route doesn't ship steam-thorbtn.py**
- File: `rocknix/tests/thor.sh`, in the installer's file list:
  ```sh
  for f in bin/banana-perf ... rocknix-device rocknix-frontend hw.conf hw-thor.conf steam-thorbtn.py; do
  ```
  plus, for start_banana.sh's fallback:
  `grep -q '/usr/share/banana/rocknix/steam-thorbtn.py' "$S/start_banana.sh" || bad "Steam.sh has no image copy of steam-thorbtn.py to fall back to"`,
  and in `rocknix/tests/real-image.sh` part 1: `[ -f "$R/usr/share/banana/rocknix/steam-thorbtn.py" ] || bad "the image has no steam-thorbtn.py"`.
- Run: `sh rocknix/tests/thor.sh`
- Thor (image build): open Steam from Apps, then `systemctl status steam-thorbtn` is active. A tap opens Quick
  Access, and a 3 s hold returns to the menu.

**EXT-07: Theme Studio's preview server accepts cross-site POSTs**
- File: `tools/theme-studio/tests/serve.test.py`, after its health checks.
  ```python
  # EXT-07: a simple cross-site request (text/plain, Origin of another site) and a rebinding Host: 403, nothing written
  def raw_post(path, headers, body=b'{"theme":{},"name":"x"}'):
      req = urllib.request.Request(url + path, data=body, method="POST", headers=headers)
      try:
          with urllib.request.urlopen(req, timeout=10) as r: return r.status
      except urllib.error.HTTPError as e: return e.code
  if raw_post("/api/render", {"Origin": "http://evil.example", "Content-Type": "text/plain"}) != 403:
      fails.append("a cross-site text/plain POST wasn't refused")
  if raw_post("/api/send", {"Host": "evil.example:%d" % port, "Content-Type": "application/json"}) != 403:
      fails.append("a POST with another site's Host wasn't refused")
  if raw_post("/api/send", {"Content-Type": "text/plain"}) != 403:
      fails.append("a POST that isn't application/json wasn't refused")
  if list(Path(themes_dir).glob("x.json")): fails.append("a refused POST wrote a theme")
  ```
  (Use the folder the test passes as `--themes-dir`. `import urllib.error`.)
- Run: `python3 tools/theme-studio/tests/serve.test.py`

**EXT-08: ROCKNIX package.mk files have no PKG_SHA256**
- File: `rocknix/tests/run.sh`.
  ```sh
  # EXT-08: every Banana package that downloads a source pins its hash
  for mk in $(grep -l '^PKG_URL=' "$HERE"/packages/*/*/package.mk "$HERE"/packages/*/*/*/package.mk 2>/dev/null); do
      grep -q '^PKG_SHA256="[0-9a-f]\{64\}"' "$mk" || { echo "FAIL rocknix: no PKG_SHA256 in ${mk#$HERE/}"; fail=1; }
  done
  ```
- Run: `sh rocknix/tests/run.sh`. In the image job: change one digit, and `make docker-SM8550` (or `scripts/get <pkg>`) fails.

**EXT-09: rocknix-register.py silently skips an emulator whose system line it can't find**
- File: `rocknix/tests/register.sh`, at the end.
  ```sh
  # EXT-09: a ROCKNIX that moved "add_es_system gba": the script says so and fails, not a build with no BananaGBA
  M=$T/moved; mkdir -p "$M"; cp -r "$T/projects" "$M/"; rm -rf "$M/projects/ROCKNIX/devices/SM8550/options"
  printf '  if true; then\n    ADDITIONAL_PACKAGES="gamepadcalibration"\n  fi\n' > "$M/projects/ROCKNIX/devices/SM8550/options"
  sed -i '/add_es_system gba/d; /bananagba/d' "$M/projects/ROCKNIX/packages/virtual/emulators/package.mk"
  python3 "$HERE/tools/rocknix-register.py" "$M" SM8550 2> "$T/missed.err" && bad "a missing system line went unnoticed"
  grep -q 'not registered: .*gba' "$T/missed.err" || bad "the miss wasn't named: $(cat "$T/missed.err")"
  ```
- Run: `sh rocknix/tests/register.sh`

### 2.7 Review 08, Thor performance (PERF)

Most of these are measured on the Thor. Each entry gives the host check that guards the code path, plus what to
measure on the handheld (the `pw`, `wk` and `top` helpers from the thor-bringup skill).

**PERF-01: the saver redraws both panels at 30 fps and holds the clock boost**
- File: `ui/tests/run.sh`, the thor-saver block. The fix adds a headless op `wakein`, which logs `ui.nextWake()`
  relative to now.
  ```sh
  # PERF-01: the saver at the theme's saverFps (8): a frame every 125 ms, not 33; no clock boost while it runs
  BANANA_BOARD=thor BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" "$HERE/banana-ui" --headless "$OUT/thor-saverfps-" \
      --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
      --roms "$FX/roms" --data "$TO" --script "home 0; wait 300; saver on; wait 16; wakein" 2> "$OUT/thor-saverfps.log"
  w=$(sed -n 's/.*wakein \([0-9]*\).*/\1/p' "$OUT/thor-saverfps.log")
  [ "${w:-0}" -ge 100 ] || { echo "FAIL thor-saver: the saver wakes in ${w:-?} ms (30 fps)"; fail=1; }
  ```
  The boost half is covered by `clockboost-test` (CORE-08) if `ClockBoost` gets an `inhibit(bool)` that the saver
  calls; test that `frame()` writes nothing while inhibited. The panels-off half: a headless op `dim on` plus
  `wait <screensaver_off_seconds>`, then `shot`. Both screens must be black, and `wakein` must log -1.
- Run: `sh ui/tests/run.sh`
- Thor: idle for 90 s, then `top -b -n 3 -d 5 | grep banana-ui` (expect under 10% of a core), `cat policy0/scaling_min_freq`
  (expect cpuinfo_min), and `pw 120` before and after.

**PERF-02: on the charger the Thor never suspends**
- File: new `system/bananad/tests/sleep-test.d/charge-sleep.sh` (sourced by sleep-test.sh). bananad reads
  `BANANA_CHARGE_AWAKE` from its environment, so `start` must pass it through (`env BANANA_CHARGE_AWAKE=no start`, or
  have `start` honour an exported variable).
  ```sh
  # sleep-test.sh scenario: a board without a charging LED (the Thor: HW_CHARGE_AWAKE=no) sleeps on the charger as off it
  echo "charge-sleep. BANANA_CHARGE_AWAKE=no: the lid shut on the charger suspends"
  mkdir -p /sys/class/power_supply/charger
  echo USB > /sys/class/power_supply/charger/type; echo 1 > /sys/class/power_supply/charger/online
  export BANANA_CHARGE_AWAKE=no; start; unset BANANA_CHARGE_AWAKE
  echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
  asleep && ok "asleep on the charger" || bad "dark and awake on the charger (the RG DS's LED rule)"
  echo 0 > /run/test/lid; wake
  grep -q 'dark while charging' /data/banana/logs/sleep.log && bad "logged as dark while charging" || ok "not the charging rule"
  rm -rf /sys/class/power_supply/charger; stop
  ```
  Scenario 8 (the RG DS rule) must still pass unchanged.
- Run: `sudo sh system/bananad/tests/sleep-test.sh`
- Thor: charger in, lid shut. `/data/banana/logs/sleep.log` shows a real sleep and `cat /sys/power/suspend_stats/success` goes up.
  Charge 20% to 80% with the lid shut, before and after the fix, and record the time and the hottest zone.

**PERF-03: menu sound keeps the PipeWire stream running for 20 s after every click**
- Host: no ALSA/PipeWire here. If the fix moves the quiet time into a function, `quietMs(const char* server)`,
  `wav-test.cpp` (which includes sound.cpp) can check `quietMs("pipewire") <= 2000 && quietMs(nullptr) == 20000`.
- Thor: scroll once, then `pw-top`. The banana-ui node leaves RUNNING about 1.5 s later, and the sink suspends about 5 s
  after that (`wpctl status`). Listen for a clipped first click after 5 s or more of silence.

**PERF-04**: see CORE-08 (`clockboost-test`). On the Thor, also compare the "gaps" in banana-ui.log with
`BANANA_FRAME_STATS=1` over a 10 s fast scroll, before and after.

**PERF-05: "performance" pins all clusters for light systems**
- File: `rocknix/tests/perf.sh` (steady's prime core) and a systems.conf check in `ui/tests/systems-merge.sh`.
  ```sh
  # PERF-05: steady floors the clusters that run the emulator, not the lone prime core
  run steady
  [ "$(v 7 scaling_min_freq)" = 595200 ] || bad "steady: the X3 floored at $(v 7 scaling_min_freq)"
  ```
  ```sh
  # PERF-05: the Thor's light systems aren't on "performance" (and the old value is in systems.history)
  for s in gameandwatch saturn dreamcast naomi atomiswave atarijaguar cdi ports; do
      p=$(awk -v s="[$s]" '$0 == s { f = 1; next } /^\[/ { f = 0 } f && /^perf *=/ { sub(/^perf *= */, ""); print }' "$HERE/../buildroot/board/thor/systems.conf")
      [ "$p" != performance ] || { echo "FAIL systems: [$s] is on performance on the Thor"; fail=1; }
  done
  ```
- Run: `sh rocknix/tests/perf.sh`; `sh ui/tests/systems-merge.sh`
- Thor: 5 minutes of the same Dreamcast and Saturn scene per profile, measured with `pw 300`, the hottest zone,
  and lost frames (expect 0 for both profiles).

**PERF-06**: see CORE-07 (`sway-test.sh`, renders over 30 s of idle, and the Bshare banner within 1 s).

**PERF-07: top panel at 120 Hz in the menu and under sway; RetroArch modesets to 60 and back**
- Host, two parts.
  - The mode choice: factor it in kms.cpp into
    `int pickMode(const drmModeModeInfo* modes, int n, int preferred, int want)` and test it in `panelfit-test.cpp`
    (which already covers the Thor's panels):
    ```cpp
    	// PERF-07: the ICNA3520's list (120 Hz preferred, then 60 Hz at the same size): 60 Hz taken; BANANA_REFRESH=120 keeps 120
    	drmModeModeInfo m[2] = {}; m[0].hdisplay = m[1].hdisplay = 1080; m[0].vdisplay = m[1].vdisplay = 1920; m[0].vrefresh = 120; m[1].vrefresh = 60;
    	CHECK(pickMode(m, 2, 0, 60) == 1); CHECK(pickMode(m, 2, 0, 120) == 0);
    ```
  - run-wayland: in `system/tests/run-wayland-test.sh`:
    ```sh
    echo 'HW_WL_TOP_MODE=1080x1920@60Hz' > "$T/hw.conf"; HWCONF=$T/hw.conf run -- "$T/prog" x >/dev/null 2>&1
    grep -q '^output HEADLESS-1 mode 1080x1920@60Hz$' "$T/run/wl/sway.conf" || bad "PERF-07: the top output's mode isn't hw.conf's 60 Hz"
    ```
    Add the same to `banana-wl-test.sh` (checking the output's mode with `wlr-randr` or the probe).
- Thor: `cat /sys/kernel/debug/dri/0/state | grep -E 'crtc\[|mode:'` in the menu shows 60 Hz for both. The
  "game start / game end" lines in banana-ui.log get shorter for a RetroArch game. Run `pw 120` at idle before and after.

**PERF-08: banana-ui wakes on every stick movement and touch during a game**
- Host: `Input::gameMask` uses EVIOCSMASK, which the FIFO device doesn't support. Test it with uinput where the host
  has `/dev/uinput`. File: `ui/tests/input-test.cpp`, guarded by `access("/dev/uinput", W_OK) == 0`: make a uinput pad
  with ABS_X and BTN_SOUTH, open `Input`, call `gameMask(true, -1)`, send 100 ABS_X events and one Home key, and
  `read()` must deliver only the Home press. Skip with a note when there is no uinput (as here: a container).
- Thor: start a both-panel game, move the left stick for 60 s, and run `wk banana-ui`. Expect a drop from hundreds of
  wakes a second to about 1. With RetroArch and its game panel, expect about 4/s. Home and game-panel touches must still work.

**PERF-09: bananad wakes 5 times a second while dimmed**
- File: new `system/bananad/tests/sleep-test.d/dim-wakes.sh`.
  ```sh
  # sleep-test.sh scenario: a dimmed menu doesn't poll 5 times a second; a touch still undims at once
  echo "dim-wakes. dimmed: bananad asleep in poll (the quiet devices in the poll set), a touch undims"
  rm -f /run/banana/game.pid; echo 200 > /sys/class/backlight/backlight1/brightness
  start "dim_minutes = 0.02" "dim_percent = 30"; sleep 2
  c0=$(awk '/^voluntary_ctxt_switches/ { print $2 }' /proc/$BD/status); sleep 5
  c1=$(awk '/^voluntary_ctxt_switches/ { print $2 }' /proc/$BD/status)
  [ $((c1 - c0)) -le 8 ] && ok "dimmed: $((c1 - c0)) wakes in 5 s" || bad "dimmed: $((c1 - c0)) wakes in 5 s (the 0.2 s poll)"
  tev 3 57 30  3 53 100  3 54 200  0 0 0; tev 3 57 -1  0 0 0; sleep 0.3
  [ "$(cat /sys/class/backlight/backlight1/brightness)" = 200 ] && ok "a touch undims" || bad "still dim after a touch"
  stop
  ```
  (`tev` is defined in touch-idle.sh, which is sourced before this one alphabetically. Name this file so it sorts
  after `touch-idle.sh`, or copy `tev`.)
- Run: `sudo sh system/bananad/tests/sleep-test.sh`
- Thor: `wk bananad` while dimmed (expect about 0/s), and a touch undims at once.

**PERF-10: the sleep hook kills PipeWire (2 s added to sleep entry; a paused game's stream cut)**
- The fix's first step is a measurement, so the test is on the Thor: start a RetroArch game with sound, close the lid for
  30 s, and open it. Is there sound? Check `pw-top` for the retroarch node, and do the same with BananaDS. Compare
  "ms to suspend" in sleep.log before and after.
- Host: `system/tests/sound-server-test.sh` (SYS-06) also gets the case "pre with a client connected: the server
  is suspended (`pw-cli s` / the step chosen), not killed": the stand-in `pipewire` must still be running after `pre`.

**PERF-11: data-layout forks ~60 `mkdir`s and systems-merge runs twice**
- File: new `system/tests/data-layout-test.sh`. The fix gives data-layout `BANANA_DATA_ROOT` (for `/data`) and
  `BANANA_ETC` (for `/etc/banana`), as other scripts take their roots.
  ```sh
  # PERF-11: the data partition's folders made with a handful of processes, not one mkdir per system
  mkdir -p "$T/bin" "$T/data"; real=$(command -v mkdir)
  printf '#!/bin/sh\necho mkdir >> "%s/forks"\nexec %s "$@"\n' "$T" "$real" > "$T/bin/mkdir"; chmod +x "$T/bin/mkdir"
  env PATH="$T/bin:$PATH" BANANA_DATA_ROOT="$T/data" BANANA_ETC="$HERE/rootfs/etc/banana" sh "$HERE/rootfs/usr/libexec/banana/data-layout"
  [ "$(wc -l < "$T/forks")" -le 6 ] || bad "PERF-11: $(wc -l < "$T/forks") mkdir runs"
  [ -d "$T/data/roms/nds" ] && [ -d "$T/data/roms/gba" ] || bad "PERF-11: the systems' folders weren't made"
  ```
  For the second systems-merge: run `banana-ui-session`'s merge step twice with the same inputs (stand-in
  `systems-merge` that logs). The second run must log nothing.
- Run: `sh system/tests/data-layout-test.sh`
- Thor: `cat /run/banana/boot-times`, the gap between "slot a booted" and "data partition ready", before and after.

**PERF-12: the fan follows the mean of all zones**
- File: `rocknix/tests/handheld.sh`, native part.
  ```sh
  # PERF-12: one hot zone (the X3 at 95) among cool ones: the fan follows it (minus 10), not the diluted mean
  for z in 3 4 5 6; do mkdir -p "$N/sys/class/thermal/thermal_zone$z"; echo cpu-$z-0 > "$N/sys/class/thermal/thermal_zone$z/type"; echo 45000 > "$N/sys/class/thermal/thermal_zone$z/temp"; done
  echo 95000 > "$N/sys/class/thermal/thermal_zone0/temp"; echo 45000 > "$N/sys/class/thermal/thermal_zone2/temp"
  nat fan moderate; sleep 0.6
  [ "$(cat "$N/sys/class/hwmon/hwmon1/pwm1")" -ge 153 ] || bad "PERF-12: a 95 degree core diluted: fan $(cat "$N/sys/class/hwmon/hwmon1/pwm1")"
  kill "$(cat "$N/run/fan.pid")" 2>/dev/null
  ```
  (The existing mean-based cases at 70/80 degrees keep their expectations under `max(mean, hottest - 10)`: 75 and 70.
  Check them after the change.)
- Run: `sh rocknix/tests/handheld.sh`
- Thor: 10 minutes of a PS2 game, logging max zone, mean zone and `pwm1` every 3 s, and counting LMh throttling
  (policy7 `scaling_cur_freq` against `scaling_max_freq`).

**PERF-13: breathe and battery loops write I2C LEDs 80 times a second**
- File: `rocknix/tests/handheld.sh`, native part. Count writes by turning a brightness file into a FIFO read by a counter:
  ```sh
  # PERF-13: the battery colour written only when it changes; breathe at most 4 steps a second (or the kernel's pattern trigger)
  nat leds battery; sleep 0.3; s0=$(stat -c %Y "$L1/multi_intensity")
  sleep 2.2; [ "$(stat -c %Y "$L1/multi_intensity")" = "$s0" ] || bad "PERF-13: the battery colour rewritten with no change"
  ```
  (With `BANANA_BATTERY_INTERVAL=1` for the test. The breathe half: `strace -f -c -e trace=write -p <leds-effect pid>`
  over 5 s, with at most 4 steps x 8 LEDs a second, or `cat trigger` says `pattern`.)
- Run: `sh rocknix/tests/handheld.sh`
- Thor: `wk handheld` with breathe on, and the delta of `cat /proc/interrupts | grep i2c` over 60 s.

**PERF-14: ROCKNIX's cpu0/state1 quirk keeps the cluster out of power collapse at menu idle**
- An experiment, so the test is on the Thor: `cat /sys/devices/system/cpu/cpu*/cpuidle/state*/usage` deltas over 60 s
  at menu idle, `cat /sys/kernel/debug/pm_genpd/pm_genpd_summary`, and `pw 120` with the state allowed and with it
  disabled. After an hour in the menu and a dozen launches, `dmesg | grep -i -E 'gmu|hfi'` must be empty. Host: extend
  `system/tests/tune-test.sh`. `banana-perf ui` must run `tune sleep pre` (state allowed), and every game profile `tune sleep post`.
  Check with a stand-in `tune` on `BANANA_LIBEXEC` that logs its arguments.

**PERF-15: RG DS assumptions on the Thor's paths**
- `fe040000.vop`: see CORE-09.
- `run-retroarch`'s `mupen64plus-EnableNativeResFactor`: in `system/tests/launchers-test.sh`, run run-retroarch's marker step
  with `BANANA_BOARD=thor` and expect `"2"`, and with rgds expect `"1"`.
- `pool.h`'s cap: comment only, no test.
- `bananad.conf`'s rk817 settings hidden on the Thor: a headless `BANANA_BOARD=thor` Settings shot (ux.sh) that greps
  the rows for "Microphone gain". It must be absent.
- BananaDS's governor per policy: Thor only. `cat /sys/devices/system/cpu/cpufreq/policy*/scaling_max_freq` 30 s into
  a DS game.

### 2.8 Review 11, Python helpers, Bluetooth, Steam (AUX)

**AUX-01: ROCKNIX pairing always says "Couldn't pair"; no-bonding headphones' keys dropped**
- File: `rocknix/tests/services.sh`. Make the `bluetoothctl` stand-in answer the pair, connect and info calls:
  `case "$*" in *show*) echo "Controller 00:1A:7D:DA:71:13 handheld"; echo "Powered: yes" ;; *" pair "*) echo "Pairing successful" ;; *" connect "*) echo "Connection successful" ;; *" info "*) echo "Name: Pad" ;; esac`.
  ```sh
  # AUX-01: a controller paired in services mode: bluetoothd's own key store looked at, the last line OK (not "no key was kept")
  K=$T/keys/00:1A:7D:DA:71:13/AA:BB:CC:DD:EE:FF; mkdir -p "$K"; printf '[LinkKey]\nKey=00\n' > "$K/info"
  out=$(BANANA_BT_KEYS="$T/keys" sh "$L/bluetooth" pair AA:BB:CC:DD:EE:FF 2>&1 | tail -n 1)
  case $out in ERROR*) echo "FAIL rocknix services: pair said '$out'"; fail=1 ;; esac
  ```
  The headphones half (bt-pair-bredr gets the key store and the adapter): a stand-in `bt-pair-bredr` on
  `BANANA_LIBEXEC` logs its arguments, and the log must name `$T/keys` and `00:1A:7D:DA:71:13`.
- Run: `sh rocknix/tests/services.sh`
- Thor (ROCKNIX): pair a controller. The menu says "Paired with ...".

**AUX-02: on PipeWire boards, headphones aren't called back after sleep or boot**
- File: new `system/tests/bluetooth-test.sh` (native mode, `HW_SOUND=pipewire`), with stand-ins on PATH:
  `bluetoothctl` (`devices Connected` prints `Device 11:22:33:44:55:66 Buds`, `info` prints `Icon: audio-headset`),
  `killall`, `modprobe`, `rmmod`, `bluetoothd`.
  ```sh
  # AUX-02: a sleep with headphones connected remembers them (no bluez-alsa to ask on a PipeWire board), and a wake calls them back
  printf 'HW_SOUND=pipewire\n' > "$T/hw.conf"
  env PATH="$T/bin:$PATH" BANANA_HW_CONF="$T/hw.conf" BANANA_RUN="$T/run" BANANA_DATA="$T/data" sh "$L/bluetooth" down sleep >/dev/null 2>&1
  [ "$(cat "$T/data/bluetooth-audio" 2>/dev/null)" = 11:22:33:44:55:66 ] || bad "AUX-02: the headphones weren't remembered: '$(cat "$T/data/bluetooth-audio" 2>/dev/null)'"
  : > "$T/log"; env PATH="$T/bin:$PATH" BANANA_HW_CONF="$T/hw.conf" BANANA_RUN="$T/run" BANANA_DATA="$T/data" sh "$L/bluetooth" up wake >/dev/null 2>&1
  grep -q 'connect 11:22:33:44:55:66' "$T/log" || bad "AUX-02: not called back after the wake"
  grep -q bluealsa-cli "$T/log" && bad "AUX-02: bluealsa-cli polled on a PipeWire board"
  ```
  (Use whatever arguments rcS and the sleep hook pass to `bluetooth`. `disconnect <mac>` must remove the file.)
- Run: `sh system/tests/bluetooth-test.sh`
- Thor: connect headphones, then sleep and wake. They must reconnect within about 15 s without opening Settings. Also after a reboot.

**AUX-03: the Steam token and the downloader are reachable through the share**
- Share: covered by `system/tests/share-test.sh` (SYS-09's list includes `account.config`, `IsolatedStorage` and `DepotDownloader`).
- The downloader's checksum: `system/tests/steam-test.sh`, in the `fetch` block that unpacks the stand-in.
  ```sh
  # AUX-03: a downloader replaced on the card (over the share) is fetched again, not run
  echo '#!/bin/sh' > "$T/pc2/steam/DepotDownloader"; echo 'echo evil >> "'"$T"'/evil"' >> "$T/pc2/steam/DepotDownloader"
  fetch sh "$S" login u >/dev/null 2>&1 </dev/null
  [ -e "$T/evil" ] && bad "AUX-03: a replaced DepotDownloader was run"
  ```
- Run: `sh system/tests/steam-test.sh`; `sh system/tests/share-test.sh`
- Thor: `smbclient ... -c 'ls pc/steam/home/.local/share/*'` and `-c 'put /etc/hostname pc/steam/DepotDownloader'` both
  fail. On the ROCKNIX image, check ROCKNIX's own Samba (section 3).

**AUX-04: a Steam download that fails early stays at "downloading 0%"; Stop is ignored**
- File: `system/tests/steam-test.sh`, after the login.
  ```sh
  # AUX-04: no downloader and no network: the download says why at once (not "downloading 0%" for ever)
  mkdir -p "$T/nonet"; printf '#!/bin/sh\nexit 7\n' > "$T/nonet/curl"; chmod +x "$T/nonet/curl"
  env -u BANANA_STEAM_DD BANANA_PC="$T/pc3" PATH="$T/nonet:$PATH" sh "$S" install "$T/roms/Portal 2.pc" >/dev/null 2>&1 && bad "AUX-04: a download with no network said it worked"
  [ "$(cat "$T/run/steam.progress")" = "620 0 failed no internet" ] || bad "AUX-04: the progress: $(cat "$T/run/steam.progress")"
  # ...and a Stop pressed while the downloader is being fetched is kept
  printf '#!/bin/sh\nsleep 3; exit 7\n' > "$T/nonet/curl"
  env -u BANANA_STEAM_DD BANANA_PC="$T/pc3" PATH="$T/nonet:$PATH" sh "$S" install "$T/roms/Portal 2.pc" >/dev/null 2>&1 & IP=$!
  sleep 1; sh "$S" stop 620; wait $IP
  case $(cat "$T/run/steam.progress") in "620 0 stopped"|"620 0 failed"*) ;; *) bad "AUX-04: a Stop during the fetch: $(cat "$T/run/steam.progress")" ;; esac
  ```
- Run: `sh system/tests/steam-test.sh`
- Thor: start a download in flight mode. The sheet shows the failure.

**AUX-05: two Steam downloads at once**
- File: `system/tests/steam-test.sh`, next to the stopped-download case (it has a hanging downloader stand-in).
  ```sh
  # AUX-05: one download at a time: a second install while one runs exits at once, the first's progress kept
  : > "$T/dl-hang"; sh "$S" install "$T/roms/Portal 2.pc" >/dev/null 2>&1 & IP=$!
  for i in $(seq 60); do [ -e "$T/dl-hung" ] && break; sleep 0.1; done
  out=$(sh "$S" install "$T/roms/Portal.pc" 2>&1) && bad "AUX-05: a second download started"
  echo "$out" | grep -q "another download is under way" || bad "AUX-05: $out"
  case $(cat "$T/run/steam.progress") in "620 "*) ;; *) bad "AUX-05: the progress is the second game's: $(cat "$T/run/steam.progress")" ;; esac
  sh "$S" stop 620; wait $IP; rm -f "$T/dl-hang" "$T/dl-hung"
  ```
  The UI half (a disabled row): a headless `pcgames`/`pcstate` run (both ops exist) with `steam.progress` saying
  another id is downloading. The cloud game's row must not offer "Download".
- Run: `sh system/tests/steam-test.sh`; `sh ui/tests/run.sh`

**AUX-06: es-systems-to-banana.py leaves the menu empty on a malformed es_systems.cfg**
- File: `rocknix/tests/run.sh`. The fix reads the fallback path from `BANANA_ES_DEFAULT` (default `/usr/config/emulationstation/es_systems.cfg`).
  ```sh
  # AUX-06: the user's es_systems.cfg cut short: the image's list instead, not a menu with no systems
  T=$(mktemp -d); printf '<systemList><system>' > "$T/es_systems.cfg"
  out=$(BANANA_ES_DEFAULT="$HERE/tests/es_systems.cfg" python3 -I "$C" "$T/es_systems.cfg" 2>"$T/err") || { echo "FAIL rocknix: the converter died on a broken list"; fail=1; }
  printf '%s\n' "$out" | grep -qxF '[nds]' || { echo "FAIL rocknix: no systems from the image's list"; fail=1; }
  grep -q "the image's list instead" "$T/err" || { echo "FAIL rocknix: the fallback wasn't logged"; fail=1; }
  rm -rf "$T"
  ```
- Run: `sh rocknix/tests/run.sh`

**AUX-07: steam-thorbtn.py runs `pidof` 5 times a second**
- File: new `rocknix/tests/steam-thorbtn.sh` (called from `rocknix/tests/run.sh`). It loads the script as a module,
  replaces its input sources with an idle pipe, and counts `pidof` runs.
  ```sh
  #!/bin/sh
  # rocknix/sideload/steam-thorbtn.py at rest (no key pressed, gamescope running): at most one look a second, no pidof each pass
  HERE=$(cd "$(dirname "$0")/.." && pwd)
  python3 -I - "$HERE/sideload/steam-thorbtn.py" <<'PY' || exit 1
  import importlib.util, os, subprocess, sys, threading, time
  spec = importlib.util.spec_from_file_location("btn", sys.argv[1]); b = importlib.util.module_from_spec(spec); spec.loader.exec_module(b)
  calls, real = [], subprocess.run
  def run(cmd, *a, **k):
      if cmd and cmd[0] == "pidof":
          calls.append(time.time()); return subprocess.CompletedProcess(cmd, 0, stdout="%d\n" % os.getpid(), stderr="")
      return real(cmd, *a, **k)
  b.subprocess.run = run
  r, w = os.pipe()
  b.sources = lambda: [r]; b.keyboard = lambda: None      # (adapt to main()'s use of them)
  threading.Thread(target=b.main, daemon=True).start(); time.sleep(5)
  print("steam-thorbtn: %d pidof runs in 5 s" % len(calls))
  sys.exit(0 if len(calls) <= 6 else 1)
  PY
  ```
  (The stand-in pidof answers with this process's pid, so `/proc/<pid>` exists and the fixed loop needs no second look.)
- Run: `sh rocknix/tests/steam-thorbtn.sh`. Before the fix it prints about 25 runs.
- Thor (ROCKNIX, Big Picture): `top -d 5` shows no `pidof`, and a tap, a 0.6 s hold and a 3 s hold still give Quick
  Access, the Steam menu and quitting Steam.

---

## 3. Test gaps not tied to a finding that matter for the Thor

1. **run-wayland with banana-wl has one test, and nothing runs it.** `system/tests/banana-wl-test.sh` passes (20 s)
   but needs wlroots 0.19. Add it to CI (1.3 item 4), and extend it with:
   - the 120/60 Hz choice (PERF-07) and a mode in hw.conf;
   - the compositor dying under the program (SYS-12);
   - the menu's lease shim preloaded into banana-wl but not passed on to the program (run-wayland-test.sh has this
     for sway; banana-wl-test.sh doesn't);
   - `BANANA_WL` pointing at a binary that fails to start (missing wlroots `.so` on the image). run-wayland must fall
     back to sway or fail with a logged reason, and never hang the menu;
   - a teardown timing line (`game end: the menu back in N ms`) compared against the sway baseline that 08-thor-performance.md's
     table describes, logged so a regression in teardown shows.
2. **hw.conf profile selection is only tested on the ROCKNIX side.** `rocknix/tests/thor.sh` tests `rocknix-device`
   (Thor vs another SM8550). Nothing tests the Buildroot image's own selection: `usr/libexec/banana/hw-env`
   reading `/etc/banana/board` and sourcing `etc/banana/hw/<board>.conf`. Add `system/tests/hw-env-test.sh`:
   for each `hw/*.conf`, source it through `hw-env` with `BANANA_BOARD=<board>` and check the exported
   `BANANA_TOP`/`BANANA_TOUCH`/`BANANA_BACKLIGHT_*`/`BANANA_SOUND`/`BANANA_CHARGE_AWAKE` (once PERF-02 adds it). Also
   check that every `HW_*` key the scripts read (`grep -oh 'HW_[A-Z_]*' system/rootfs/usr/libexec/banana/* | sort -u`)
   is either set in thor.conf or has a documented default. Then a new script can't silently read an unset key on the Thor.
3. **The update on the Thor's real layout.** `ui/tests/update-apply.sh` tests apply only on the RG DS card. Its only
   Thor case is `switch` (the BLS entry). Add, beside SYS-04's case:
   - a Thor `apply` end to end: extlinux and BLS both switched, `dtbs/` refreshed, the version in the BLS entry, and a
     cut-off apply (`DD_FAIL`) that leaves both files on the old slot;
   - the disk naming. `partition()` builds `${DISK}p2`, which is right for `mmcblk0`. If the Thor ever boots from
     USB or UFS (`/dev/sda`), the name must be `/dev/sda2`. Add a case with `echo /dev/sda > run/disk` (the card's
     stand-in at `$F/dev/sda2`) and check that apply writes `sda2`/`sda3`, or refuses clearly;
   - `post-image.sh` on the Thor: run `buildroot/board/thor/post-image.sh` against a stand-in `images/` folder and
     check that genimage's config lists `a/`, `b/`, `dtbs/qcom/<dtb>`, `extlinux/extlinux.conf` and
     `loader/entries/banana.conf` with `@DTB@`/`@VERSION@` replaced. `system/tests/post-build-test.sh` is the model.
4. **ROCKNIX's Samba share** (the Thor's main image): `share` hands it to ROCKNIX, so none of the veto list (SYS-09,
   AUX-03) applies, and `/storage` holds `.banana/`, the Steam token store and the passwords. Add a check to
   `rocknix/tests/real-image.sh` part 1 that ROCKNIX's `smb.conf` (or the drop-in the banana-frontend package should
   install) vetoes the same names as `system/tests/share-test.sh`.
5. **The sway tests on the SDL build** (the Thor's ROCKNIX display path) never run (1.3 item 4). They are the only
   host coverage for CORE-01, CORE-03, CORE-07 and PERF-06.
6. **Running the suites as root on a Thor** overwrites its live `/run/banana` (1.3 item 8). Until the namespace
   wrapper lands, the local agent should run `ui/tests/run.sh` on the PC, not on the handheld.
7. **Suspend on SM8550.** `sleep-test.sh` covers bananad's logic, but nothing covers the hooks' order on the Thor (Wi-Fi
   ath12k, PipeWire, the HTR3212 rings, the fan) against a real suspend. Add a Thor checklist script,
   `tools/thor-sleep-check.sh`: 20 cycles of `rtcwake -m mem -s 10`, then check `suspend_stats/success`, the rings dark
   while asleep (read after wake from the hook's log), `pidof pipewire`, `wifi status` COMPLETED within 15 s of each
   wake, and no new `dmesg` errors. That covers SYS-05, SYS-06, PERF-10 and AUX-02 together on hardware.
8. **The Thor's input devices.** `input-test.cpp` covers the stick's math and the face-button mapping
   (`BANANA_CONFIRM=south`), but nothing covers `BANANA_INPUT_IGNORE` (InputPlumber's merged pad) or
   `HW_HOME_KEY=316,102,194` (the Thor key read as Home). Add FIFO-device cases for both: an ignored name isn't
   opened, and each Home code reaches the Home handling.
9. **The Thor's panels in the headless test, portrait.** `run.sh` stages 1920x1080 + 1240x1080 (landscape). The Thor's
   KMS panels report portrait modes (1080x1920, 1080x1240) with a rotation property, and `panelfit-test` covers the
   rotation math. Add one headless run with `--screens 1080x1920,1080x1240` and the rotation set, as banana-wl-test.sh does
   for its outputs. The PNGs must come out turned, and touches must map back to the right tile (`touch` op).
10. **Fuzz coverage of what the Thor adds:** the nitro/gba targets (GAME-13), and theme.cpp's reader (SET-03).
    Also, the fuzz run's regressions are only replayed by `make fuzz`, which nothing calls (1.3 item 4).

---

## 4. Summary

| ID | Test goes in | Host-testable? |
|---|---|---|
| CORE-01 | ui/tests/sway-test.sh (wakes + renders, `BANANA_TRACE_RENDER`) | yes (SDL build); Thor for power |
| CORE-02 | ui/tests/video-test.cpp (new, VIDEO=1) | yes, needs FFmpeg dev |
| CORE-03 | rocknix/tests/home-sway.sh (output disabled during a game, ASan) | yes (SDL + ASan) |
| CORE-04 | QEMU game step / Thor | no (QEMU or Thor) |
| CORE-05 | ui/tests/input-test.cpp (FIFO touch, `BANANA_INPUT_FIFO_TOUCH`) | yes |
| CORE-06 | ui/tests/complink-test.cpp | yes |
| CORE-07 | ui/tests/sway-test.sh (renders over 30 s) | yes (SDL build) |
| CORE-08 | ui/tests/clockboost-test.cpp (new) | yes |
| CORE-09 | review; Thor strace | Thor |
| CORE-10 | ui/tests/bovl-test.cpp (new) | yes |
| CORE-11 | ui/tests/leaseshim-test.sh (new) | yes; Thor for card1 |
| SET-01 | ui/tests/wav-test.cpp | yes |
| SET-02 | ui/fuzz/regressions/expr/{replace-nested,add-chain}, layout/vars-grow.json | yes |
| SET-03 | ui/tests/run.sh (deep theme), cardfiles fuzz | yes |
| SET-04 | ui/fuzz/regressions/json/keys-150k, gamecomp-test.cpp | yes |
| SET-05 | ui/tests/bshare-test.sh (`BANANA_BOARD=thor`) | yes |
| SET-06 | ui/tests/run.sh (`pickgames` op, tmpfs, root) | yes (root) |
| SET-07 | ui/fuzz/regressions/layout/video-huge.json | yes |
| SET-08 | ui/tests/run.sh Wi-Fi block + rocknix/tests/services.sh | yes |
| LIB-01 | ui/tests/bshare-test.sh | yes |
| LIB-02 | ui/tests/fetch-servers.sh (Docker Samba, valgrind) | yes (Docker) |
| LIB-03 | ui/tests/fetch-test.sh (strace order) | yes; Thor power cut |
| LIB-04 | ui/tests/fetch-test.sh (`BANANA_FETCH_TEST_SOCINFO`) | yes; Thor socinfo |
| LIB-05 | ui/tests/sync.sh + fake-romm `/test/missing` | yes |
| LIB-06 | ui/tests/run.sh (stat count, 5000 games) | yes; Thor timing |
| LIB-07 | ui/tests/fetch-test.sh | yes |
| LIB-08 | ui/tests/fetch-test.sh | yes |
| LIB-09 | ui/tests/pokemon-test.cpp under ASan | yes |
| LIB-10 | ui/tests/sync.sh + fake-romm `/test/cover-url` | yes |
| LIB-11 | ui/tests/bshare-test.sh | yes |
| LIB-12 | ui/tests/fetch-test.sh | yes |
| LIB-13 | ui/tests/ra_test.cpp | yes |
| LIB-14 | bshare-test.sh, sync.sh, run.sh (fake sysfs) | yes; Thor |
| GAME-01 | ui/tests/nds-rom-test.cpp (RLIMIT_AS) | yes |
| GAME-02 | Thor (Android) | no |
| GAME-03 | Thor (Android); JUnit if refactored | no |
| GAME-04 | Thor (Android) | no |
| GAME-05 | Thor (Android) | no |
| GAME-06 | review; Thor (Android) | no |
| GAME-07 | ui/tests/nds-rom-test.cpp (`overlapRange`) + nitro regressions | yes |
| GAME-08 | ui/fuzz/regressions/nitro | yes |
| GAME-09 | review; Thor (Android) | no |
| GAME-10 | Thor (Android) | no |
| GAME-11 | android/launcher/tests (queue header) | yes if refactored |
| GAME-12 | android/launcher/tests/tools-test.cpp | yes |
| GAME-13 | ui/fuzz/nitro.cpp, gba.cpp | yes |
| SYS-01 | ui/tests/update-apply.sh (`boot-trial`) | yes; Thor end to end |
| SYS-02 | system/tests/usb-debug-test.sh, rocknix/tests/thor.sh | yes |
| SYS-03 | system/tests/pc-games-test.sh | yes; Thor rcK |
| SYS-04 | ui/tests/update-apply.sh (Thor card) | yes; Thor DT check |
| SYS-05 | services-style test (`BANANA_NET`) | partly; Thor |
| SYS-06 | rocknix/tests/handheld.sh, system/tests/sound-server-test.sh (new) | yes; Thor |
| SYS-07 | rocknix/tests/handheld.sh | yes |
| SYS-08 | ui/tests/ota.sh + fake-http auth log | yes |
| SYS-09 | system/tests/share-test.sh (new) | yes |
| SYS-10 | ui/tests/update-apply.sh | yes |
| SYS-11 | ui/tests/ota.sh + fake-http `/hang/` | yes |
| SYS-12 | system/tests/run-wayland-test.sh, banana-wl-test.sh | yes |
| SYS-13 | system/tests/pc-games-test.sh | yes |
| EXT-01 | ci.yml loop (run under dash) | yes |
| EXT-02 | store/test-banana.py | yes |
| EXT-03 | catalog check / test-banana.py | yes |
| EXT-04 | ci.yml steps | yes |
| EXT-05 | ci.yml + grep guard | yes |
| EXT-06 | rocknix/tests/thor.sh, real-image.sh | yes; Thor |
| EXT-07 | tools/theme-studio/tests/serve.test.py | yes |
| EXT-08 | rocknix/tests/run.sh | yes |
| EXT-09 | rocknix/tests/register.sh | yes |
| PERF-01 | ui/tests/run.sh (`wakein`), clockboost-test | yes; Thor power |
| PERF-02 | sleep-test.d/charge-sleep.sh | yes; Thor charge |
| PERF-03 | wav-test (`quietMs`) | partly; Thor |
| PERF-04 | clockboost-test | yes; Thor |
| PERF-05 | rocknix/tests/perf.sh, systems-merge.sh | yes; Thor power |
| PERF-06 | ui/tests/sway-test.sh | yes |
| PERF-07 | panelfit-test (`pickMode`), run-wayland/banana-wl tests | yes; Thor |
| PERF-08 | input-test with uinput (where available) | partly; Thor |
| PERF-09 | sleep-test.d/dim-wakes.sh | yes |
| PERF-10 | Thor; sound-server-test.sh | partly |
| PERF-11 | system/tests/data-layout-test.sh (new) | yes |
| PERF-12 | rocknix/tests/handheld.sh | yes; Thor |
| PERF-13 | rocknix/tests/handheld.sh | yes; Thor |
| PERF-14 | Thor; tune-test.sh | partly |
| PERF-15 | launchers-test.sh, ux.sh, CORE-09 | partly |
| AUX-01 | rocknix/tests/services.sh | yes |
| AUX-02 | system/tests/bluetooth-test.sh (new) | yes; Thor reconnect |
| AUX-03 | share-test.sh, steam-test.sh | yes |
| AUX-04 | system/tests/steam-test.sh | yes |
| AUX-05 | system/tests/steam-test.sh, run.sh | yes |
| AUX-06 | rocknix/tests/run.sh | yes |
| AUX-07 | rocknix/tests/steam-thorbtn.sh (new) | yes; Thor |

## Not checked

- The CI "Buildroot defconfigs keep every option" step: not run here. It clones Buildroot 2026.02.3 and applies the
  repo's Buildroot patches.
- `ui/tests/fetch-servers.sh` (Docker servers) and `rocknix/tests/real-image.sh` (no ROCKNIX root fs) were not run.
- `tools/theme-studio/tests/browser.test.py` and `ui.test.sh` (no Firefox or Chromium) and `theme-studio-desktop`
  (no PySide6) were not run.
- The snippets in section 2 were written against the files as they are, but were not run: most of them need their
  fix (and its test hook) to exist first. Names introduced by a fix (`queuedForTest`, `bovl_geom`, `pickgames`,
  `wakein`, `BANANA_TRACE_RENDER`, `boot-trial`, `BANANA_FETCH_TEST_SOCINFO`, `BANANA_ES_DEFAULT`, ...) are
  suggestions. Keep the test and the hook in step.
