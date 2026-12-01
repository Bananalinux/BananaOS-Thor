# 07: The Thor's bottom-screen touch is "very misaligned": find it with tests

**Owner's report (2026-12-01):** on the Thor, touching the bottom screen in the menu (theme Peel) is "very
misaligned". Not yet measured on the device. Your job: find the cause from the code with tests that use the Thor's
real numbers, fix it, and leave a device check for the owner's local session.

## The Thor's numbers

- Bottom touchscreen `bottom_touchscreen`: evdev multitouch, `ABS_MT_POSITION_X` 0..1239, `ABS_MT_POSITION_Y`
  0..1079 (and the same `ABS_X/ABS_Y` ranges) — i.e. already landscape.
- Bottom panel DSI-1: mode 1080x1240 (portrait), sway transform 90 → logical 1240x1080. Top DSI-2: 1080x1920,
  transform 90 → 1920x1080.
- Under ROCKNIX the menu runs as a Wayland client of sway (SDL's Wayland video driver, one fullscreen window per
  output), but it **reads the touchscreens itself from evdev**, not from SDL/sway (sway's own touch handling is masked
  in the sideload — check `rocknix/sideload/`).
- Earlier finding (keep in mind, may or may not be the cause): `ui/src/input.cpp` scales a touch with
  `pw/ph` passed to `Input::open(touch, disp.width(), disp.height())` — check whether that is the **bottom** screen's
  size or the top's under the SDL/sway backend, and how `touchToCanvas` / `mapTouch` (`ui/src/main.cpp` `openInput`,
  `ui/src/panelfit.cpp` `PanelFit::touchToCanvas`, `ui/src/kms.h`) apply when the display is SDL-on-sway rather than
  KMS: `disp.fitted()` / `be.staged(s)` decide whether any mapping is installed at all.
- The Peel theme lays out the bottom screen on its own canvas (`rnds::themeFiles.setLayout`, "screen" layouts) — a
  canvas size different from 1240x1080 needs the touch mapped through the same fit as the picture.

## Do

1. A headless test (C++ with the menu's own classes, or the existing `ui/tests` harness) that feeds evdev-style
   touches at known raw coordinates (the centres of Peel's bottom tiles, corners, edges) with the Thor's ranges and
   checks which canvas point / which tile the menu resolves. It must fail now if the mapping is wrong (red).
2. Find and fix the cause; the test passes (green); other devices' tests (RG DS, RG DS Plus: their own ranges/
   rotations) still pass.
3. A device check script for the owner's local session: inject taps at tile centres on the bottom touchscreen's
   evdev node (`/dev/input/event4` on the Thor; write raw `EV_ABS`/`EV_KEY`/`SYN` events) and read back which tile is
   selected (the menu's log or a bottom-panel grab). Never tap anything that would start a game.

Draft PR against `thor/integ-pr3`.

## Result (cloud agent, 2026-12-01)

**Cause.** Not the `pw/ph` scaling (a touch is a fraction of its range by the time it is mapped, and the stage is
undone correctly). Under ROCKNIX, sway maps `bottom_touchscreen` to DSI-1 (`111-sway-init`: `map_to_output`), and
wlroots 0.19 turns every touch on a mapped output by **the output's transform** before any client sees it
(`types/wlr_cursor.c`, `apply_output_transform`; ROCKNIX's own comment for the Odin/Mangmi says the same). DSI-1 is
`transform 90`, so the evdev numbers are in the panel's frame *before* that turn, even though the device tree's
`touchscreen-swapped-x-y` gives the range a landscape shape: a point at fraction (lx, ly) of the upright screen comes
from the touchscreen as (ly, 1 - lx). The menu read the same evdev numbers as already upright: every tap landed a
quarter turn about the screen's centre (the centre itself right, the corners far off).

**Fix.** The menu turns its touches as sway does: `PanelFit::touchTurn` + `outputTouch` (`ui/src/panelfit.*`, wlroots'
table), set per screen from sway's `get_outputs` `transform` in the SDL display (`ui/src/kms_sdl.cpp`; banana-wl's
`get_outputs` reports it too), only where the board's touchscreens are mapped to their outputs (sway's IPC doesn't
say): `BANANA_TOUCH_OUTPUT_TURN=1`, which `start_banana.sh` sets on the Thor. Active outputs only, read again when a
window's size changes (an output turned after the menu's start). `BANANA_TOUCH_TRANSFORM=<top>,<bottom>` (sway's
names; one name: both) overrides it by hand. The Controls test page's dot is turned too. KMS (the own image without a
compositor) is unchanged.

**Tests.** `ui/tests/touch-thor.sh` (in `run.sh`): Peel's eight home tiles, the hint bar's gear and an empty spot,
tapped as raw evdev events with the Thor's range through the real reader and the device's mapping chain (headless
`evtouch`); RG DS / RG DS Plus raw numbers stay the canvas's own. `ui/tests/panelfit-test.cpp`: the transform table,
the names, the override. `ui/tests/sway-test.sh`: a real headless sway with the Thor's outputs (1080x1920, 1080x1240,
both `transform 90`): both screens' touches turned. Device: `tools/thor-touch-check.py` (see its header; `--finger`
checks the frame itself).
