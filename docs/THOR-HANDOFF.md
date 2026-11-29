# Carrying on the Thor-against-Android work

> **Status:** this is a plan or history document. What the Thor actually runs and what works on it is in
> [THOR-STATUS.md](THOR-STATUS.md) (2026-11-29), which wins where the two disagree.

**The next plan is `docs/THOR-VS-ANDROID-2.md`** (round 2: prove on the handheld, carry over to ROCKNIX, go past
Android, measure). Since 2026-11-23 this work is merged with the build the owner's Thor runs and installed there; the
rows below that say "nothing has run on a Thor" are from before that.

The work in `docs/THOR-VS-ANDROID.md` was done by four parallel streams (A display, B power, C controls, D system),
merged on `claude/intelligent-pasteur-1876yo` (PR #1). This page is for whoever continues it, person or AI: where it
stands, how the code is laid out for it, and what to do first on a real Thor.

**Nothing has run on a Thor.** Every item was checked on a PC only. The plan's rows say, item by item, what is
unverified and what to look at on the handheld.

## Where it stands

- Every item of the plan has left "open": 17 **done here**, 20 **partly** (each row says what is left), 4 that
  BananaOS already had, 1 **not possible** (C9, the gyro).
- The 12 problems found while planning (F1-F12) are fixed, each row saying how.
- Three independent reviews found 22 bugs in the new code; all are fixed, each with a test.
- `make test`, all of `system/tests/*-test.sh`, `rocknix/tests/run.sh`, bananad's sleep test and the Android layer's
  tests pass; CI's `checks` job is green and now runs every system test and the Android tests.

## What is left (the "partly" rows)

| Row | What is left, in short (the row has the detail) |
|---|---|
| A1 Night light | in games: only where the menu leases the panels (the CTM route); never under sway |
| A2 Brightness | adaptive brightness (no light sensor) |
| A3 Refresh rate | games that set their own mode outside RetroArch and run-wayland |
| A4 Screens | per-game (per-system and per-game-tile only) |
| A5 External display | a game given both panels (`leaseBoth`) onto the monitor |
| A6 Screenshots | buffers with a modifier (UBWC) or other formats are refused |
| A7 Recording | sound; games are never recorded (leased, likely compressed buffers) |
| A8 OLED care | measured burn-in risk on the real panels |
| A9 Colour filters | the corrections are approximations in sRGB |
| A10 Text size | the home screen and the setup's choice rows |
| B1 Charge limit | shows only where the kernel has `charge_control_end_threshold`; no bypass charging exists |
| B10 Stand-by | cores taken offline (not proven safe on SM8550) |
| C8 Pads and keyboards | keyboard layouts other than US |
| D1 Notices | Bshare's and Files' own notices not moved to the notice center; none over a two-screen game |
| D2 Date & time | ROCKNIX route (own image only) |
| D4 USB connection | `umtprd` never run; a release image must set `HW_USB_MODE=charge` and drop `HW_USB_DEBUG` |
| D5 Network | the hotspot is local only (no NAT in the kernel) and never built |
| D6 Backup | to a server (banana-fetch has no upload) |
| D7 Sound | balance and mono unverified on the image's WirePlumber |
| D12 Moonlight | the package is written and its sources verified, never built; hidden on the Android route |

## First things to check on a Thor

Run `usr/libexec/banana/hw-probe` and compare with these assumptions:

1. The hardware profile (`etc/banana/hw/thor.conf`):
   - the top connector (`DSI-2`);
   - the touch bus;
   - the backlight names;
   - the Home keys `316,194` (the pad's `BTN_MODE` and the AYN key's `KEY_F24`);
   - the pad's input name `AYN Odin2 Gamepad` (`HW_ANALOG_TRIGGERS`).
2. The battery's properties (`charge_control_*`, the sign of `power_now`); the thermal zones' names; `fan1_input`.
3. Whether the display driver offers a colour matrix (CTM) on the CRTCs (the night light in games), and whether
   the leased game's buffers are linear (screenshots of games).
4. The remapper's bind mount over `/dev/input/event*`, its uinput clone and force-feedback; the stick-as-mouse
   pointer under sway; `EVIOCSABS` calibration; the haptics gain.
5. Stand-by's real battery draw over a night; the lock after a wake; ROCKNIX's resume keeping the saver's lights off.

## How the code is laid out for this work

These conventions keep parallel work mergeable; keep using them.

- **Shared files carry a marker line per stream** (`(stream A: ...)` to `(stream D: ...)`) at each place new code
  hooks in: `enum Page` and the declarations in `ui/src/settings.h`; `subpages()`, the rows in `build()`, `save()`'s
  dispatch, the PAGE rows, `press()`/`renderPage()` in `settings.cpp`; the quick menu's rows in
  `settings_quick.cpp`; `KEYS[]` in `settings_defaults.cpp`; the pages opened by name and the script verbs in
  `main.cpp`; `SRC +=` in `ui/Makefile` and `android/launcher/native/CMakeLists.txt`; `etc/banana/settings.conf`
  and `thor.conf`. New lines go directly under the marker of the area they belong to.
- **New pages are new files** (`ui/src/settings_<name>.cpp`), added to both build lists.
- **Rows that exist only on the Thor** check `board_() == "thor"` or a capability probe; the RG DS's menus and its
  compared pictures (640x480, 1024x768) must not change.
- **Around a game**: the menu runs `usr/libexec/banana/game-hook <start|end|held|resumed> <system> <rom>`, which
  runs each executable of `game.d/` in name order (20-29 display, 30-39 power, 40-49 controls, 50-59 system). A
  feature that does something around a game is a file there, not a change to the launch code. Hooks must return
  in milliseconds.
- **Tools find each other through `BANANA_LIBEXEC`**, and the run directory through `BANANA_RUN`, so tests can pass
  stand-ins. bananad does not run on the ROCKNIX route: what must work there is done by the menu or a hook.
- **A new tool for the ROCKNIX route** goes in `rocknix/extra-tools.list`.
- **A new tile in `buildroot/board/thor/systems.conf`** needs an entry in `android/system/launch.conf` too, even if
  only `package = none` (hidden on the Android route): CI's Android launcher test fails on a tile without one.
- **Temporary screen levels** go through `backlight push <who> <top> <bottom>` / `backlight pop <who>`; only the
  owner's own change uses `backlight set`.
- **Notices**: `usr/libexec/banana/notify [--icon <glyph>] [--game] <title> [text]`.

## Testing

- Build the menu headless: `make ui`. Run everything: `make test` (about 5 minutes; it stops at the first failing
  script).
- One stream's checks alone, after a build: `sh ui/tests/thor-run.sh a` (or `b`, `c`, `d`, `smoke`).
- Tests reach a Settings row by its key, never by counting presses: `section <S>; rowkey <key>; rowstate`. Quick-menu
  tiles by name: `quicktile <name>`.
- The Thor's stand-in `/sys` for tool tests: `system/tests/thor-sys.sh <dir>` (backlights, clusters, the GPU, the
  fan, the stick rings, the thermal zones, the battery).
- bananad's sleep test needs root and namespaces: `sudo system/bananad/tests/sleep-test.sh`.
- The Android layer: `sh android/launcher/tests/run.sh` and `sh android/system/hwd/tests/hwd-test.sh`.
- Every item has a test that fails without it; keep that rule.
