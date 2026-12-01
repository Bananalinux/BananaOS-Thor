# 04: Upstream fix for Wine: the Wayland driver reports a rotated output unrotated

## The bug (measured with Wine 11.0 on the Thor, `WINEDEBUG=+waylanddrv`)

sway's top output is a 1080x1920 portrait panel with transform 90, so its logical size is 1920x1080:

```
wayland_output_done name=DSI-2 logical=0,0+1920x1080
wayland_output_done mode 1080x1920 @ 120000 *
```

winewayland builds the Windows display modes from the `wl_output.mode` (the panel's own, pre-transform size), not
turned by the output's transform. Windows programs therefore see a **1080x1920 portrait monitor**. A Unity game (DUSK)
picked 1080x1080 and drew into a corner of the landscape output. BananaOS works around it by using Wine's X11 driver
through Xwayland (which reports 1920x1080).

## The fix

In `dlls/winewayland.drv/wayland_output.c`: keep the `wl_output.geometry` transform; when it is 90/270 (or
flipped-90/270), swap width and height of each mode (and of the current mode) before handing them to win32u, so the
Windows modes match the logical (xdg-output) orientation. Check how a mode change request maps back (a Windows mode
set → the scaling/viewport the driver applies) so a game asking for 1920x1080 gets the whole output.

## Deliver

- A patch against current Wine master (and a note if it applies to 11.0), in Wine's style, with a commit message
  suitable for wine-devel / Wine's GitLab MR.
- A test: Wine's own test style if feasible (a conformance test is hard for compositor state); otherwise a headless
  reproduction with a nested compositor that supports output transforms (e.g. `sway` headless or `weston --backend=
  headless` with a transformed output), a tiny Windows test program printing `EnumDisplaySettings` and
  `GetSystemMetrics(SM_CX/CYSCREEN)`: 1080x1920 before, 1920x1080 after.
- Branch `cloud/04-wine-wayland` of this repo under `docs/upstream/wine-wayland-transform/` (patch + test + README).
  The owner decides about sending it upstream.
