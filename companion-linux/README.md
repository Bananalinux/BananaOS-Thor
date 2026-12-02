# dsf-companion-linux (staging)

**An unofficial Linux port of DS-Forever's bottom-screen companion.** It runs DS-Forever's own Kotlin, unchanged, on a
desktop JVM, with a small "Android on Skia" shim in place of the Android framework. Nothing of the companion is rewritten:
the same screens, layouts, touch handling, add-on link and features, built from upstream's source at a pinned commit.

This directory is the staging place for the repo the guide asks for (`dsf-companion-linux`,
[docs/cloud/01-ds-forever-companion-linux.md](../docs/cloud/01-ds-forever-companion-linux.md)); it moves there as is once
that repo exists.

## Credits and licence

- **DS-Forever** (https://github.com/Jreese702/DS-Forever), GPL-3.0-or-later, and everything it credits: WoW Forever for
  Android, GameNative, Pluvia, Winlator and their contributors. Its LICENSE, NOTICE, THIRD_PARTY_NOTICES and
  SOURCE_PROVENANCE files are part of the pinned checkout (`upstream/`) and ship with any build of this port.
- This port is GPL-3.0-or-later as well (see `LICENSE`, the GNU GPL v3 text from upstream).
- Skiko / Skia (Apache-2.0 / BSD-3-Clause), LWJGL + SDL3 (BSD-3-Clause / zlib), JNA (Apache-2.0 / LGPL-2.1), org.json.
- Fonts: Roboto (Apache-2.0), Noto Serif and the Noto family (OFL-1.1), Droid Sans Mono (Apache-2.0), taken from Robolectric's
  `nativeruntime-dist-compat` jar (`fetch-fonts.sh`, SHA-256 pinned) so text matches upstream's reference renders.
- DS-Forever's withheld-source binaries and its Wine package are never used. No Blizzard files are in this tree.

## Layout

| Path | What |
|---|---|
| `UPSTREAM`, `fetch-upstream.sh` | the pinned DS-Forever commit; checked out into `upstream/` (git-ignored, never edited) |
| `shim/src/main/java` | the hand-written Android framework (graphics on Skia, view, text, widget, os, content, app) |
| `shim/src/gen/java` | generated skeletons for the rest of the API the companion uses (bodies throw `shim: not implemented`) |
| `shim/src/androidx/java` | the four androidx bits the companion imports |
| `api-used.txt`, `apiscan/`, `androidref/`, `gen.sh` | the exact Android API the companion and its tests use, and the skeleton generator |
| `companion/` | the build of upstream's companion (+ dsforever glue) against the shim, and upstream's tests on it |
| `robolectric-compat/` | Robolectric's test API (runner, ShadowLooper, ShadowSystemClock, ActivityController...) on the shim |
| `host/` | the Linux launcher seam: the window (SDL3), touch and keys, game input (XTest), the HostShell activity |
| `tools/` | `parity.py` (pixel parity sheets), `shot-env.sh` (the shot directories for both runs) |
| `parity/` | the recorded reference outcomes and parity reports |

## Build and test

Needs JDK 17+ (21 used), Gradle 8.x, Python 3 with Pillow + NumPy for the parity report.

```sh
./fetch-upstream.sh            # DS-Forever at the pinned commit -> upstream/
./fetch-fonts.sh               # Robolectric's fonts -> fonts/
gradle :companion:test         # upstream's plain-JVM suite (dsforever/src/test) on the shim
gradle :companion:appTest      # upstream's Robolectric suite (app/src/test) on robolectric-compat + the shim
gradle :host:installDist       # the launcher: host/build/install/dsf-companion
```

Pixel parity against upstream's own Robolectric renders (see `parity/README.md` for how the reference is made):

```sh
BASE=/tmp/shots/shim . tools/shot-env.sh && gradle :companion:appTest
python3 tools/parity.py /tmp/shots/ref /tmp/shots/shim /tmp/shots/report
```

Regenerating the API list and skeletons after an upstream bump needs an Android SDK platform jar (`ANDROID_JAR=.../android-36/android.jar ./gen.sh`).

## Launching (for run-wow, guide 05)

The companion is one process with one borderless window titled `DS Forever` (SDL app id `dsf-companion`). The launcher
starts it once the game's session is up and stops it after:

```sh
DSF_GAME_DIR="/path/to/WoW Forever" \
DSF_GAME_DISPLAY=:1 \
DSF_ON_QUIT="run-wow --stop" \
host/build/install/dsf-companion/bin/dsf-companion --fullscreen
```

| Variable | Meaning | Default |
|---|---|---|
| `DSF_GAME_DIR` | the game folder (with `.build.info` and `_forever_/Logs/General.log`): the companion's `game_path` | unset (the companion asks) |
| `DSF_GAME_DISPLAY` | the X display the game (Wine on Xwayland) is on, for game input through XTest | `$DISPLAY` |
| `DSF_GAME_WINDOW` | part of the game window's name to aim clicks at, instead of the whole X screen | unset |
| `DSF_WIDTH` / `DSF_HEIGHT` / `DSF_DENSITY` | the bottom screen as DS-Forever sees it | `1240` / `1080` / `1.0` |
| `DSF_DATA` | the app's private storage (prefs, files, cache) | `$XDG_DATA_HOME/dsf-companion` |
| `DSF_EXTERNAL` | what Android calls shared storage (`/storage/emulated/0`) | `$DSF_DATA/storage` |
| `DSF_FONTS` / `DSF_ASSETS` | the fonts folder / upstream's assets folder | next to the install |
| `DSF_ON_QUIT` | a shell command run when the companion's menu closes the game | unset |
| `DSF_GAME_EXE` | comma-separated process names that mean "the game runs" | `Wow.exe,WowClassic.exe,...` |

On the Thor (sway): put the window on the bottom output and keep it fullscreen there, e.g.

```
for_window [app_id="dsf-companion"] move to output DSI-1, fullscreen enable
for_window [title="^DS Forever$"] move to output DSI-1, fullscreen enable
```

(`app_id` under Wayland, the title under XWayland.) Touch on the bottom panel reaches the window as SDL finger events
(multi-touch); the touch-to-panel mapping is the compositor's (guide 07).

The controller: the companion never asks for root (as in DS-Forever's no-root fork). It reads the pad through SDL3's gamepad
API without grabbing it (the game gets every press too, and the companion reads it while the game has the focus) and hands each
change to upstream's own `PadFeed`, the fork's launcher-pad path, so the wheels, Home's keys and Cast's layers work unchanged.

Headless (no display; renders the companion for N seconds and saves the last frame): `dsf-companion --headless --shot out.png --seconds 3`.

## Replay harness

The same recorded session can be played into the companion on any host and compared:

```sh
dsf-companion --headless --shot out.png --seconds 30 \
  --replay General.log --replay-speed 4 \
  --touch-trace touches.jsonl \
  --record-input commands.txt
```

- `--replay`: a recorded game log, played into a game folder of its own at its own pace (`--replay-speed` times faster); a
  replay runs on fresh app data of its own (`$DSF_DATA/replay`), so the real install's settings are never touched;
- `--touch-trace`: `{"t":ms,"a":"down|move|up","x":px,"y":px,"id":n}` per line;
- `--record-input`: the game-input commands the companion sends (`<ms> key 36 down`, `<ms> tap fx fy`, ...).

`Replay.documents(log)` gives what upstream's own `Wcb1Assembler` makes of a log (one JSON document per line), to diff
between hosts. `host/src/test/kotlin/dsf/host/ReplayTest.kt` checks the three parts.

## Memory

See `parity/memory.md` (about 200 MB PSS on the start screen with `bin/dsf-companion`'s JVM options; the guide's limit is 400 MB).

## Results

`parity/results.md` (the latest run, every test class in a JVM of its own on both sides): upstream's plain-JVM suite all
green (3973); upstream's Robolectric suite 873 of 889 pass, every one of the 889 with the same outcome as on Android's
Robolectric; 532 of 2871 shots within the guide's pixel bar, the median shot 1.39 % off, mostly glyph-edge anti-aliasing (text
placed and shaped as Android's, smoothed by a different rasterizer).

## Progress

The progress list lives in the PR description (what is ported, what is left) and `parity/report.md`.
