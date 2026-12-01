# Wine's Wayland driver on a turned output (patch for Wine)

Upstream fix for [guide 04](../../cloud/04-wine-wayland-rotated-output.md). **Not sent upstream**: the owner decides
whether and how it goes to Wine's GitLab (an MR) or wine-devel.

| File | What |
|---|---|
| `0001-winewayland-Report-output-modes-in-the-output-s-tran.patch` | the patch, `git format-patch` against Wine master `26df2000ed4a` (2026-12-01, after wine-11.23), with its commit message |
| `test/modes.c` | `modes.exe`: prints `GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN)`, the current mode and every mode `EnumDisplaySettings` lists; `fullscreen` sets the current mode with `ChangeDisplaySettings(CDS_FULLSCREEN)` and opens a monitor-sized popup like a game; `wait <ms>` only stays up |
| `test/run-test.sh` | headless reproduction under sway (no Xwayland, pixman renderer), red before / green after |
| `build-winewayland-11.0.sh` | builds the drop-in `winewayland.so` for the Thor's PC-games Wine (Wine 11.0 x86-64 + the patch; about a minute) |
| `test/results/*.log` | the runs below: Wine master and Kron4ek's Wine 11.0 (the one `pc-games` uses), each before and after |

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
  the list, because modes are only ever added. The swap moves the existing entries into a new tree, so it allocates
  nothing and the current mode stays the same entry.
- Without xdg-output, the logical size now follows the current mode on every done. Before the patch it was taken from
  the mode only once, so after a later turn it would keep the old orientation. sway and weston both have xdg-output,
  so the test doesn't reach this path.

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
same. The patch applies to wine-11.0 with `git apply` (header hunk offset -12 lines). Tested on 11.0 as the Thor
runs it: Kron4ek's `wine-11.0-amd64-wow64`, the build `pc-games` downloads (SHA-256 `39574efa...0314`), runs natively
on this x86-64 host. Only its `lib/wine/x86_64-unix/winewayland.so` was replaced with the one
`build-winewayland-11.0.sh` builds: same `NEEDED` libraries, same newest glibc symbol (`GLIBC_2.14`). Red before, PASS
after (below).

## Test: red before, green after

```
# A Wine for x86-64 with the Wayland driver: a build tree (configure --enable-win64 --without-x --with-wayland ...)
# or an unpacked binary tarball (<dir>/bin/wine); sway >= 1.9 and swaymsg, python3, x86_64-w64-mingw32-gcc
x86_64-w64-mingw32-gcc -O2 -o modes.exe test/modes.c -luser32 -lgdi32
test/run-test.sh <wine-build>/wine modes.exe        # CASES="90:1080x1920" for one case, SKIP_LIVE=1 to skip the live one
```

A code review (medium) of the patch and the harness found the following, now fixed:
- The swap could lose the current mode if an allocation failed.
- The logical size went stale without xdg-output.
- The harness didn't reach the wineserver of a build tree, so `wineserver -k` never ran.
- The live case could start before Wine held the first state.
- The harness gave no clear error when sway failed to start or the arguments were missing.

Each case starts a headless sway with one output whose logical size is 1920x1080 and a fresh prefix. The prefix is
copied from one made without a display, because win32u keeps the last display settings in the registry and would
carry them into the next case. The cases are: `normal` 1920x1080 (control), `90`, `270` and `flipped-90` on a
1080x1920 mode, and `180` on 1920x1080 (control). Each case checks:
`GetSystemMetrics` = 1920x1080, current mode = 1920x1080, no portrait mode listed, and the fullscreen window in sway's
tree = `1920x1080+0+0`. The last case turns the output **while Wine runs** (90 → normal → 90). It reads the running
process's `+waylanddrv` trace and checks that the driver then holds exactly one mode, current and turned the right
way: 1080x1920, then 1920x1080.

Results (this container, x86-64, sway 1.9; full logs in `test/results/`):

| | master `26df2000ed4a` | master + patch | Kron4ek 11.0 | 11.0 + patched `.so` |
|---|---|---|---|---|
| normal / 180 (controls) | ok | ok | ok | ok |
| 90, 270, flipped-90: screen / current mode | 1080x1920 | 1920x1080 | 1080x1920 | 1920x1080 |
| ... portrait modes listed | 14 | 0 | 14 | 0 |
| ... `ChangeDisplaySettings(current)` | -2 (BADMODE) | 0 | -2 | 0 |
| ... fullscreen window in sway | 1080x1920 / 1080x1080 | 1920x1080+0+0 | 1920x1080+0+0 | 1920x1080+0+0 |
| live 90 → normal → 90, driver's modes | second turn wrong | right both times | second turn wrong | right both times |
| total | **FAIL (13)** | **PASS** | **FAIL (10)** | **PASS** |

On 11.0, sway already gives a fullscreen window the whole output, because 11.0 handles fullscreen differently from
master. What fills it is still a 1080x1920 portrait desktop, though, which is what DUSK showed on the Thor.

Also checked by hand under weston 13 (`--backend=headless --width=1080 --height=1920 --transform=rotate-90`):
`screen 1920x1080`, `mode 1920x1080 @ 60000 *`.

One detail for reviewers: sway's `transform 90` reaches clients as `WL_OUTPUT_TRANSFORM_270`, while weston's
`rotate-90` arrives as `WL_OUTPUT_TRANSFORM_90`. Both are handled the same way, since only "turned or not" matters for
the size.

Why not a Wine conformance test: `dlls/user32/tests` can't set up a compositor's output transform, and the result
depends on compositor state. So the test is this headless reproduction.

## What the owner checks on the Thor

The Thor's PC games run **Kron4ek's x86-64 Wine 11.0 under Box64** (`pc-games`), not guide 00's aarch64 build. The bug
was measured with that Wine's own Wayland driver, so its libraries (libwayland-client, libxkbcommon, libxkbregistry,
through Box64) already work on the Thor. The patch only changes `winewayland.so`, so testing it on the device means
swapping one file. Nothing else needs building or installing.

Guide 00's WoW Wine (PR #8, aarch64) is built `--without-wayland`, because GE's Wayland-driver patches need
libxkbcommon >= 1.8. That doesn't matter for this check. For the patch to reach WoW's Wine too, #8 would need
`--with-wayland`, libxkbcommon >= 1.8 in its build root, and this patch applied after GE's (not tried: GE's tree may
change `wayland_output.c`).

Route: ROCKNIX with banana-ui (`docs/THOR-ROCKNIX.md`), a shell over SSH, PC games set up (`pc-games status` says
`ready`). `pc-games` is `usr/libexec/banana/pc-games`, under `/storage/.banana/root` on ROCKNIX, with the same
environment (`BANANA_DATA`, `BANANA_PC`...) the menu gives it.

1. **Build the drop-in** on any x86-64 Linux host (about a minute):
   `docs/upstream/wine-wayland-transform/build-winewayland-11.0.sh /tmp/ww`. It prints the SHA-256 of
   `/tmp/ww/winewayland.so`. Builds aren't bit-reproducible, so check the copy on the Thor against that printed value.
   Copy it to the Thor, for example `/storage/winewayland.so`.
2. **Swap it in.** The runtime is wherever `pc-games` keeps it: under systemd (ROCKNIX) the folder
   `$BANANA_PC/runtime/wine-11.0`, on the Buildroot image inside `pc.ext4` on `/run/banana/pc`. `pc-games shell` mounts it and puts its `bin` first on
   `PATH`, but it doesn't export `$WINE`, so the steps find the runtime through `wine`:
   ```
   pc-games shell sh -c 'd=$(dirname "$(dirname "$(command -v wine)")")/lib/wine/x86_64-unix && cd "$d" &&
       { [ -f winewayland.so.orig ] || cp winewayland.so winewayland.so.orig; } &&
       cp /storage/winewayland.so winewayland.so && pwd && sha256sum winewayland.so'
   ```
3. **Driver trace, Wayland driver forced.** `pc-games` sends Wine to X11 when Xwayland's socket exists, and
   `BANANA_PC_X11=` (empty) turns that off. The shell needs the session's Wayland socket: take `XDG_RUNTIME_DIR` and
   `WAYLAND_DISPLAY` from the running sway (`journalctl -u bananasway`, or `cat /proc/$(pidof sway)/environ | tr '\0' '\n'`).
   ```
   BANANA_PC_X11= WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=<sway's> \
       pc-games shell sh -c 'WINEDEBUG=+waylanddrv box64 "$(command -v wine)" cmd /c exit 2>&1 | grep output_done'
   ```
   Expect `name=DSI-2 logical=0,0+1920x1080 transform=...` then `mode 1920x1080 @ 120000 *` (was `1080x1920`), and
   for DSI-1 `mode 1240x1080 ... *` (was `1080x1240`).
4. **A game.** With the same `BANANA_PC_X11=` (and the session's Wayland variables), run DUSK from `pc-games run`, or
   build `test/modes.c` and run `modes.exe fullscreen`. Expect the picture to fill the whole top screen, not a
   1080x1080 corner. `modes.exe` should print `screen 1920x1080`, `set 1920x1080 ret=0`. Its window is solid red.
5. **Log it.** Add the trace lines, the `modes.exe` output and a photo to PR #13. If the top screen is right, try a game
   at a lower resolution (1280x720) too. The headless test doesn't cover that.
6. **Undo:** `pc-games shell sh -c 'cd "$(dirname "$(dirname "$(command -v wine)")")/lib/wine/x86_64-unix" &&
   mv winewayland.so.orig winewayland.so'`.

Whether `pc-games` should then stop preferring X11/Xwayland (the `x11=` block in `wine_env`) is a separate decision. It
depends on how games behave with the Wayland driver. The pad goes through SDL either way (`pads_sdl`).

## Open

- Lower modes (for example 1280x720 on the turned output) go through win32u emulation and viewport scaling. They
  should behave as on an unturned output, but the test doesn't cover them.
- When the output is turned while Wine runs, the driver updates its modes (tested). win32u then keeps a mode set
  earlier while it is still valid, which is win32u's policy and outside this patch.
- Two problems in the driver's output handling were already there before this patch. Neither is a turned-output
  issue, so they are left for a separate upstream change:
  - The current mode list only ever grows: a mode the output dropped stays listed.
  - With xdg_output older than version 3, `wl_output`-only changes wait until the next xdg_output done.
- Upstream submission (MR on gitlab.winehq.org, authorship/sign-off) is the owner's call.
