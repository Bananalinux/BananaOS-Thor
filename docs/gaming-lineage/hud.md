# The in-game strip: frame rate, temperature, battery, time

Roadmap R9 (`structure.md`). A thin pill in the top right corner of the top screen while a game plays there. Three
modes, chosen on the Thor menu's Quick tab with one row, "In-game display": **Off** (the default), **Battery and
time**, **Full** (frame rate, temperature, battery, time). Kept across boots (ThorMenu's device-protected preferences,
key `hud`).

Code, all in ThorMenu (`android/thormenu/src/org/hypnos/thormenu/`): `HudModel.java` (what shows and its text, plain
Java), `HudView.java` (the drawing), `Hud.java` (the window, the sources). In `Menu.java`: the field, its
construction, `hud.start()` and the row.

It lives in ThorMenu because everything it needs is already there: a persistent process, which task is the game
(`Tasks.game()`), which display is the top panel (`Controls.topDisplay()`), hypnos-hwd's client, the palette.

## What it must never do

| Requirement | How |
|---|---|
| Never take focus | `FLAG_NOT_FOCUSABLE`; the window is never asked to be focused |
| Never take input | `FLAG_NOT_TOUCHABLE` and no input channel at all (`inputFeatures |= INPUT_FEATURE_NO_INPUT_CHANNEL`): the window cannot receive an event |
| Never block the touches under it | a trusted overlay (`LayoutParams.setTrustedOverlay()`, `INTERNAL_SYSTEM_WINDOW`), so Android's untrusted-touch rule does not apply. If the flag can't be set, the window is drawn at 0.8 opacity, the most an untrusted window may have while touches still pass under it |
| Never move the game's window | it provides no insets (`setFitInsetsTypes(0)`), lays out in the screen and the cutout, has no animations |
| Cost about nothing while Off | nothing is registered, no window exists, no timer runs (`Hud.stop()`). The only cost is the three classes' code |
| Cost little while on, with no game in front | one task-stack listener (it runs when a task changes, never on a timer). No window, no tick |
| Redraw at most once a second | one tick a second (`HudModel.TICK_MS`) while shown and the screen is on; the view is invalidated only if `HudModel.format()` says the text changed. "Battery and time" is redrawn once a minute and when the percent changes |
| Allocate nothing per frame | the text is one `char[]` kept by the model, drawn and measured in place (`Canvas.drawText(char[], ...)`); the view never animates and never asks for a frame itself |
| Allocate nothing per tick | the time is arithmetic on the clock and a kept `TimeZone`; the battery arrives by its sticky broadcast; the frame rate is two volatile fields written by the callback |

The window is 288 x 28 dp at the top right, 8 dp from the edges: one small layer for the compositor to blend over
the game. Whether that layer costs the game its direct composition on the Thor's panel is not measured (below).

Full asks hypnos-hwd for `STATS` every third tick, on the worker thread (a socket round trip and one short string;
the hotter of `cpu_c` and `gpu_c`). `STATS`'s `cpu` is "since the last call", so with the strip in Full the menu's
own header reads the CPU load of a shorter interval. Nothing else changes.

The strip shows when: the mode is not Off, `Tasks.game()` is a task on the top panel's display, and that display is
on. It goes when Home comes forward, the game is closed, the screen turns off (the tick stops; it starts again when
the screen is on), or the mode becomes Off. A game on the bottom screen gets no strip.

## The frame-rate source

What was looked at, for a platform-signed app on Android 17 without root:

| Source | Readable? | Verdict |
|---|---|---|
| `WindowManager.registerTaskFpsCallback(taskId, executor, TaskFpsCallback)` | a system API since Android 13 (in the pinned frameworks/base: `core/java/android/window/TaskFpsCallback.java`, `WindowManagerService.registerTaskFpsCallback`). Needs `ACCESS_FPS_COUNTER`, `signature\|privileged`: granted to ThorMenu by the platform key and listed in its privapp file. No SELinux rule: it is a binder call to system_server, which every app may make | **used.** It is the count SurfaceFlinger's `FpsReporter` keeps for the task's layers, the one Android's own game dashboard showed. Per task, pushed to us, nothing to parse |
| `dumpsys SurfaceFlinger --latency <layer>` through `IBinder.dump` | possible: `DUMP` is `signature\|privileged\|development`, and SELinux lets a binder service write to an app's pipe. But it wants the game's exact layer name (another dump, `--list`, to find it), returns 127 frame timestamps as text to parse every second, and its arguments changed with SurfaceFlinger's layer rewrite | not used: more work per second, and more ways to break, for the same number |
| `/sys/class/drm/*/` vblank or frame counters | the panel's refresh, not the game's frames; and a `platform_app` may not read vendor sysfs without a new rule | not a frame rate |
| hypnos-hwd | it is not a binder client and holds no Android permission; it could only read sysfs | no |
| `GameManager` | sets a game's frame-rate override and mode; reports no measured rate | no |

So: `Hud` keeps one `TaskFpsCallback` and registers it for the game's task when the strip shows in Full
(`registerTaskFpsCallback` by reflection: the public SDK does not have the method), with a direct executor. The
framework reports about twice a second while the task draws.

**Unverified on device.** The API and the permission were read in the pinned source, compiled against a stand-in
(`tests/stubs/android/window/TaskFpsCallback.java`), and never run. Not known until a Thor runs it: that the
callback fires for a game drawing into a `SurfaceView` (emulators do), what it reports for a game that renders at 30
inside a 60 Hz loop, and whether LineageOS 24's SurfaceFlinger still feeds it.

**The fallback is built in.** If the method is missing, the permission is refused or the task is gone, the
registration fails, it is logged once per show (`hud: no frame-rate source`), and the frame rate is not shown: Full
is then temperature, battery and time. The same if it registers but never reports, or stops reporting for 2.5 s
(`HudModel.STALE_MS`: a paused game): the field goes and comes back with the next report. The strip never shows a
number it does not have. The picture `overlay-r3-full-no-fps.png` is that state.

## Permissions

Two more in ThorMenu's manifest, both granted by the platform signature:

- `android.permission.ACCESS_FPS_COUNTER` (`signature|privileged`; also in
  `privapp-permissions-org.hypnos.thormenu.xml`, as the validator's privapp check requires),
- `android.permission.INTERNAL_SYSTEM_WINDOW` (`signature|module|recents`; no privapp entry), for the trusted
  overlay. The launcher holds it for the same reason (`gestures.md`).

No SELinux rule was added: the frame rate and the window are binder calls to system_server; the temperature goes
through hypnos-hwd's socket, which `platform_app` may already use (`thormenu.md`, "Permissions and SELinux").

## Tests and pictures

`sh android/thormenu/tests/hud-test.sh` (found by the validator's host tests): 42 checks of the model and the view
(each mode's fields, the frame rate hidden without a source and once stale, every field's text at its edges, a
change told from none, when the strip is on screen, hwd's `STATS` parsed, the clock, the longest text fitting the
window, Off drawing nothing); 0 bytes allocated over 10800 ticks and 6870 redraws (an hour in each mode, every value
changing), with a control run; "Battery and time" redrawn 10 times in 10 minutes. With `ANDROID_JAR`, all of ThorMenu
compiles with every warning an error. `PREVIEW_OUT=<dir>` renders `overlay-r3-*.png`: the strip over a made-up game
frame at the top screen's size, and its states enlarged. Host renders, not device screenshots.

`Hud.java` itself (the window, the listeners) needs a device: it is compiled, not run.

## Not checked on a device

- The frame-rate callback (above).
- That a trusted, untouchable overlay leaves a game's touches and its focus alone on both screens, and under the
  Thor menu's own overlay (both are `TYPE_APPLICATION_OVERLAY`; the menu's is added later and is above).
- What the extra layer costs: whether the game keeps the composition path it had, at 60 and 120 Hz.
- `cpu_c` and `gpu_c` from hypnos-hwd under the Thor's SELinux labels (a missing key hides the field).
- The strip against the top screen's rounded corners and any cutout (8 dp from the edges).
