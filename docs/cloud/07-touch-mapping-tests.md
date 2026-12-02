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
