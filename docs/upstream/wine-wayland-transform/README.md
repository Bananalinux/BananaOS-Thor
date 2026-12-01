# Wine's Wayland driver on a turned output (patch for Wine)

Upstream fix for [guide 04](../../cloud/04-wine-wayland-rotated-output.md). **Not sent upstream**: the owner decides
whether and how it goes to Wine's GitLab (an MR) or wine-devel.

| File | What |
|---|---|
| `0001-winewayland-Report-output-modes-in-the-output-s-tran.patch` | the patch, `git format-patch` against Wine master `26df2000ed4a` (2026-12-01, after wine-11.23), with its commit message |
| `test/modes.c` | `modes.exe`: prints `GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN)`, the current mode and every mode `EnumDisplaySettings` lists; `fullscreen` sets the current mode with `ChangeDisplaySettings(CDS_FULLSCREEN)` and opens a monitor-sized popup like a game; `wait <ms>` only stays up |
| `test/run-test.sh` | headless reproduction under sway (no Xwayland, pixman renderer), red before / green after |
| `test/results/*.log` | the two runs below |

## The bug

`wl_output.mode` gives the panel's own (untransformed) size. On the Thor the top panel is 1080x1920 turned 90°, so sway's
logical output is 1920x1080, but winewayland built the Windows modes straight from `wl_output.mode` and ignored the
transform that `wl_output.geometry` carries. Windows programs saw a **1080x1920 portrait monitor**:

- `GetSystemMetrics` and the current mode were 1080x1920, and every mode win32u lists (its emulated modes are built
  from the native one) was portrait: 480x640 ... 1050x1680.
- A game setting the mode it was offered as current (`ChangeDisplaySettings` 1080x1920) got `DISP_CHANGE_BADMODE` (-2).
- Its monitor-sized fullscreen window was not the output's 1920x1080. sway laid it out as 1080x1920 (transform 90 or
  270) or **1080x1080** (flipped-90). 1080x1080 is also the size DUSK picked on the Thor.

## The fix

In `dlls/winewayland.drv/wayland_output.c` (plus one field in `waylanddrv.h`):

- `output_handle_geometry` keeps the transform in the pending output state (it was an empty handler).
- `wayland_output_done` stores the modes in the **logical** orientation: when the transform is 90/270 or
  flipped-90/270, width and height of each new mode, the current one included, are swapped.
- If the transform changes later between turned and not turned (sway `output ... transform`), the modes the driver
  already holds are swapped too (`wayland_output_state_swap_modes`). Otherwise a stale, unturned copy would stay in
  the list, because modes are only ever added.

Everything else in the driver already works in the logical orientation: the monitor rectangle, the `logical_w/h`
fallback, overlap resolution in `display.c`, and the fullscreen size the compositor sends. Once the modes match it, the
Windows side and the Wayland side agree.

**How a mode set maps back.** win32u lists the native mode and its emulated modes. The driver has no mode setting of
its own: a fullscreen window is given the compositor's fullscreen size and scaled with `wp_viewport`. With the fix the
native mode is 1920x1080, so a game asking for 1920x1080 gets the native mode (`ret=0`). Its 1920x1080 window matches
sway's fullscreen configure and covers the whole output (`1920x1080+0+0` in sway's tree, checked by the test). Lower
modes go through win32u's emulation and the driver's existing viewport scaling. The patch doesn't touch that path, and
the test doesn't cover it.

**Wine 11.0.** `wayland_output.c` is byte-identical in wine-11.0 and in master, and the `waylanddrv.h` struct is the
same. The patch applies to wine-11.0 with `git apply` (header hunk offset -12 lines). It was built and run on master
only.

## Test: red before, green after

```
# Wine master built for x86-64 with the Wayland driver (configure --enable-win64 --without-x --with-wayland ...),
# sway >= 1.9 and swaymsg, python3, x86_64-w64-mingw32-gcc
x86_64-w64-mingw32-gcc -O2 -o modes.exe test/modes.c -luser32 -lgdi32
test/run-test.sh <wine-build>/wine modes.exe        # CASES="90:1080x1920" for one case, SKIP_LIVE=1 to skip the live one
```

Each case starts a headless sway with one output whose logical size is 1920x1080 and a fresh prefix. The prefix is
copied from one made without a display, because win32u keeps the last display settings in the registry and would
carry them into the next case. The cases are: `normal` 1920x1080 (control), `90`, `270` and `flipped-90` on a
1080x1920 mode, and `180` on 1920x1080 (control). Each case checks:
`GetSystemMetrics` = 1920x1080, current mode = 1920x1080, no portrait mode listed, and the fullscreen window in sway's
tree = `1920x1080+0+0`. The last case turns the output **while Wine runs** (90 → normal → 90). It reads the running
process's `+waylanddrv` trace and checks that the driver then holds exactly one mode, current and turned the right
way: 1080x1920, then 1920x1080.

Results (this container, x86-64, sway 1.9, Wine master `26df2000ed4a`; full logs in `test/results/`):

| | before (master) | after (master + patch) |
|---|---|---|
| normal / 180 (controls) | ok | ok |
| 90, 270, flipped-90: screen / current mode | 1080x1920 | 1920x1080 |
| ... portrait modes listed | 14 | 0 |
| ... `ChangeDisplaySettings(current)` | -2 (BADMODE) | 0 |
| ... fullscreen window in sway | 1080x1920 / 1080x1080 | 1920x1080+0+0 |
| live 90 → normal → 90, driver's modes | `1080x1920*` both times (second wrong) | `1080x1920*`, then `1920x1080*` |
| total | **FAIL (13 checks)** | **PASS** |

Also checked by hand under weston 13 (`--backend=headless --width=1080 --height=1920 --transform=rotate-90`):
`screen 1920x1080`, `mode 1920x1080 @ 60000 *`.

One detail for reviewers: sway's `transform 90` reaches clients as `WL_OUTPUT_TRANSFORM_270`, while weston's
`rotate-90` arrives as `WL_OUTPUT_TRANSFORM_90`. Both are handled the same way, since only "turned or not" matters for
the size.

Why not a Wine conformance test: `dlls/user32/tests` can't set up a compositor's output transform, and the result
depends on compositor state. So the test is this headless reproduction.

## What the owner checks on the Thor

The Thor runs aarch64. This patch must go into an aarch64 Wine build, for example the Wine 11 that guide 00 builds
(`tools/wow-wine/`), whose `wayland_output.c` is the same file. Then, under the real sway with Wine's Wayland driver
(`HKCU\Software\Wine\Drivers` `Graphics=wayland`; BananaOS now goes through X11/Xwayland as a workaround):

1. `WINEDEBUG=+waylanddrv`: `wayland_output_done name=DSI-2 logical=0,0+1920x1080 transform=...` followed by
   `mode 1920x1080 @ 120000 *` (was `1080x1920`).
2. DUSK (or `modes.exe fullscreen`) fills the whole top screen instead of a 1080x1080 corner.
3. The bottom screen (DSI-1, 1080x1240 turned) is reported as 1240x1080.

Whether to switch `pc-games` from X11 back to the Wayland driver is a separate decision. The pad and Xwayland notes in
guide 00 still apply.

## Open

- Lower modes (for example 1280x720 on the turned output) go through win32u emulation and viewport scaling. They
  should behave as on an unturned output, but the test doesn't cover them.
- When the output is turned while Wine runs, the driver updates its modes (tested). win32u then keeps a mode set
  earlier while it is still valid, which is win32u's policy and outside this patch.
- Upstream submission (MR on gitlab.winehq.org, authorship/sign-off) is the owner's call.
