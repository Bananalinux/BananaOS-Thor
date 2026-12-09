# ThorMenu: the Thor button's menu

The AYN Thor has one button of its own, under the bottom screen (gpio-keys `KEY_F24`, Android `KEYCODE_F24`). On
AYN's stock Android 13 firmware a press opens AYN's menu on the bottom screen, over whatever is running. ThorMenu is
that menu for our LineageOS 24.0 build: the same controls, over a running game, back to play with one press.

Code: `android/thormenu/` (app, overlays, tests). Product fragment: `android/product/gaming/thormenu.mk`.

The sources (`android/thormenu/src/org/hypnos/thormenu/`):

| Class | What |
|---|---|
| `App` | the persistent process; holds the one `Menu` |
| `Menu` | the Thor key's presses, the menu's model (tabs, rows), each change sent to its backend on the worker |
| `MenuActivity`, `MenuView` | the menu's window and its view (drawing, motion, the pad) |
| `Row`, `Options`, `Confirm` | one line of the menu; the choices' names on screen and in the backend, a dimmed row's reason; the asked-once question (Close game, X on an app) |
| `Controls`, `Sys`, `Hwd` | every control's backend; the hidden framework calls; hypnos-hwd's client |
| `KeyHandler`, `ThorKey` | the key in system_server; its presses as tap and hold |
| `Tasks`, `Foreground` | the game, the switcher, Home, close and clean; the foreground packages for hwd's profiles |
| `Profiles`, `PerfTile` | per-game refresh rate and DND; the Quick Settings performance tile |
| `Dock`, `DockActivity` | dock mode; its dark top panel |
| `Recorder`, `DeepSleep` | screen recording; opt-in deep sleep |
| `Theme17`, `Palette`, `Shapes` | the look: tokens, dynamic colour, shapes |
| `HubActivity`, `HubModel`, `Remap`, `PadArt`, `Guide` | HypnOS settings: the hub, the Controller page, the button guide ([settings.md](settings.md)) |

**Nothing here has run on a Thor or in a LineageOS build.** What was checked, and how, is at the end.

## What the stock menu has

Stock's menu was not available here to look at; it is put together from reviews and from a community
LineageOS-on-Thor project whose author read the stock APKs (S5). Sources:

| Id | Source |
|---|---|
| S1 | retrohandhelds.gg, "AYN Thor setup guide" (read) |
| S2 | Steam Deck HQ, "AYN Thor review" (read) |
| S3 | publish.obsidian.md, "Thoughts on the Ayn Thor" (read) |
| S4 | retrohandhelds.gg, "AYN Thor update fixes a bevy of issues" (firmware 1.0.0.293, Nov 2025) (read) |
| S5 | a community LineageOS-on-Thor project: its screen-panel notes and its AYN key daemon (read in its repository) |
| S6 | LineageOS `hardware/ayn` lineage-24.0: AynParts (`res/xml/ayn_panel.xml`, `res/values/arrays.xml`, `utils/DisplayUtils.kt`) |
| S7 | DROIX and Notebookcheck reviews, as quoted by a web search summary (the pages themselves timed out: weaker) |
| S8 | HypnOS's own Linux quick menu (`ui/src/settings_quick.cpp`) |

### The button

| Press | Stock | Source | ThorMenu |
|---|---|---|---|
| Short | opens the AYN menu on the bottom screen | S1, S2, S3, S5 | opens ThorMenu (bottom screen; top when the bottom is off); a second press closes it, back to the game |
| Long | turns the bottom screen off (and on again) | S1, S5 (stock's dual-screen app toggled the bottom panel on the button's broadcast) | the same, at 2 s **while held** (stock's time isn't published; 2 s is what that project's users chose, S5) |
| Screen off | wakes the screen (firmware 1.0.0.293) | S4 | wakes it (the key handler), opens nothing |

How stock did it (S5): AYN's modified PhoneWindowManager sent the broadcast `action.tcc.button.key.event`, and
stock's dual-screen app acted on it. LineageOS has neither; ThorMenu's key handler takes their place.

### The controls

Stock's menu has three tabs, **Mode**, **Task** and **Settings** (S1, S7; S5 also names an "Application" tab).

| Control | Stock (tab) | Source | ThorMenu | Backend |
|---|---|---|---|---|
| Screens: Dual-screen display / Only top screen / Only bottom screen (stock's words) | Mode | S1, S5 | Mode: Screens | device states 0/1/2 (`DeviceStateManager`), each dark panel's touch let go by hwd `TOUCH` |
| Top screen brightness | Mode | S1, S2 | Mode | `DisplayManager.setBrightness(display, %, BRIGHTNESS_UNIT_PERCENTAGE)` |
| Bottom screen brightness | Mode | S1, S2 | Mode | same, the bottom display |
| Volume (stock: per screen, "for multitasking") | Mode | S1, S5 | Mode: one Volume (music stream) | `AudioManager`. **Per-screen volume: not done** (Android has one media stream; no per-display audio routing in LineageOS) |
| Assign an app to a screen | Mode / Task | S7 | Task: each app shows which screen it is on; the switcher brings it back there | `startActivityFromRecents` |
| Open apps, on which screen; switch to one | Task | S1, S7 | Task tab (the switcher; Cocoon has none, agent 3) | `getRecentTasks` + `startActivityFromRecents` |
| Statistics: FPS, CPU temperature, fan %, CPU clock, GPU, power (W), RAM | Settings | S1, S2 | header line: CPU % and °C, GPU %, RAM, fan %, W, battery %; once a second while open | hwd `STATS` (+ Android's memory and battery). **FPS: not done** (below) |
| Auto-lock (which screen the controller follows) | Settings | S1, S2 | Settings: Auto-lock (follows touch / top / bottom) | `InputManager.addUniqueIdAssociationByDescriptor`, as AynParts' "gamepad display focus" (S6) |
| Performance mode: Standard / Medium / High | Settings | S1, S2 | Settings: Power saving (ours) / Standard / Medium / High | hwd `PERF SET` balanced / performance / superdrastic (+ `GPUBOOST on` for High) / powersave; a profiled game's profile instead (below) |
| Fan: Quiet / Smart / Sports (+ custom curve, max in custom) | Settings | S1, S4, S7 | Settings: Quiet / Smart / Sports / Max | hwd `FAN MODE` quiet / stock / aggressive / max. Custom curve: not in the menu (hwd's trips profiles stand for it) |
| Clean memory | Settings | S1, S2, S5 | Task and Settings: Clean memory (shows MB freed) | `removeTask` + `killBackgroundProcesses` for every recent app but the game |
| Handle style: Xbox layout / Standard layout / Ban on use | Settings | S1 | Settings: Handle style | hwd `PAD LAYOUT xbox|nintendo`, `PAD IGNORE fffff|0` (agent 5). "Standard" = the driver's `nintendo` layout: **unverified** against stock's meaning |
| L2/R2 mode (Thor Settings > Controller) | (Thor Settings) | S1 | Settings: L2/R2 mode | hwd `PAD TRIGGERS` |
| Direct power supply (charge bypass) | Settings | S1, S2 | Settings: Direct power supply | hwd `BYPASS on|off` (agent 5: `qcom-battery/charging_enabled`, held above a battery floor); else LineageOS charging control (limit mode) |
| Vibration | Settings | S1, S2 | Settings: Vibration | `haptic_feedback_enabled`. Stock wrote `vibrate_on`, which does nothing on LineageOS (S5) |
| Ambient LED (stick lights) | Settings | S1, S2 | Settings: Ambient LED (Off / On / Battery / Game system) + LED brightness | hwd `LEDS MODE`, `LEDS LEVEL` |
| Force landscape | Settings | S1 | Settings: Force landscape | `IWindowManager.setIgnoreOrientationRequest` + `freezeDisplayRotation` on the top display |
| 120 FPS mode (top screen 60/120 Hz) | Settings | S2, S3, S5 | Settings: Frame rate (every rate the top panel offers: the panel found by its physical address, not the default display, which is the bottom panel in "Only bottom screen"; dimmed, "Top screen is off", while it is off) | `peak_refresh_rate` and `min_refresh_rate` both, so the rate is held |
| Back to the game | (the button again) | S5 | the button, B, or "Return to game" | the game's task to the front (focus back to its screen) |
| Home | (Android's Home) | | "Home" | HOME intent on the top display: Cocoon |
| Close the game | (Clean memory, the task list) | S8 (HypnOS's "Quit game") | "Close game" (asks once: press again within 3 s) | `removeTask` |
| Screenshot | not in stock's menu (an AynParts button mapping: S6) | S6 | "Screenshot" | the menu closes, then `KEYCODE_SYSRQ` injected (the framework's screenshot key) |
| Screen recording | not found in stock's menu | | Mode: Screen recording (ours): Start, or the time and Stop; a notification with Stop while recording | an auto-mirroring virtual display (CAPTURE_VIDEO_OUTPUT) into `MediaRecorder`; below |
| Wi-Fi, Bluetooth | not found in stock's menu (Android's shade) | | Settings: Wi-Fi, Bluetooth (ours) | `WifiManager`, `BluetoothAdapter` |
| USB: charging only / file transfer | no | | Settings: USB (ours) | `UsbManager.setCurrentFunctions` |
| Dock mode (the game on the TV, panels dark) | no (stock has DP output when docked: S4) | | Mode: a fourth Screens choice, while the ROM has a device state named `DOCKED` (agent 5) and a TV is connected | device state 3 + dark top panel + SECONDARY_HOME on the TV; below |
| Deep sleep (forced Doze with the screen off) | no | | Settings: Deep sleep (ours), **off by default, marked risky** | `deviceidle force-idle deep` / `unforce`; below |

**FPS meter: in the in-game strip, not in the menu's header** (`hud.md`: the Quick tab's "In-game display" row; the
system's own per-task count, `WindowManager.registerTaskFpsCallback`; unverified on a Thor, hidden where it gives
nothing). What was written here before the strip existed: the game's frame rate lives in SurfaceFlinger (S5's project reads its frame timestamps
with root). A platform app has no public or hidden API for another app's frame times short of `dumpsys
SurfaceFlinger --latency`, which needs the `dumpsys` binary and a shell domain. Route for later: a small
SurfaceFlinger-reading helper in hypnos-hwd, or Android 17's `GameManager` frame-rate data if it exposes another
app's rate (not checked).

## The pad, touch and frame pacing

- **Pad**: up/down through the rows and on to the bar of four buttons (Return to game, Home, Screenshot, Close
  game); left/right change a row; A changes a choice/switch or runs an action; B closes (back to the game); L1/R1
  change tab. The sticks and the hat arrive as d-pad keys (ViewRootImpl's joystick-to-d-pad synthesis). X is Close
  game from anywhere, except on an app's row of the Apps tab, where it closes that app (`Menu.closeRow`, as the
  bottom screen's Running tab; the game's own row stays Close game). Both ask once (`Confirm`, one question at a
  time): Close game's button says "Press again"; an app's row says "Press X again" in the error color for 3 s and
  the foot says what will close; the foot shows "X Close" beside "A Select" on every app row X can close. A dimmed
  row says why on a second line under its label, always (`Options.offShort`: "Hardware service not answering", "Not
  on this device", "Screen is off", "Top screen is off", "Only one refresh rate", "Not reported by Android"), and in
  a whole sentence at the foot while it has the focus (`Options.offReason`); Close game with no game behind the
  menu says "Needs a game running" there. A held button's repeats act only for
  the d-pad (rows, a slider): A, B, X, Y, L1 and R1 act once per press, so a held X never answers Close game's
  question by itself. Unverified on device.
- **Touch**: tap a tab, a row, a button; drag a slider.
- **Light**: no libraries. The menu is one canvas-drawn view (`MenuView`): nothing is inflated or laid out when it
  opens; every string is made when its value changes, never in `onDraw`. The process is persistent (always warm).
  Backend reads and writes run on a worker thread; a dragged slider's writes are coalesced (only the last is
  applied). A job there that throws is logged and dropped, so it never ends the persistent process, which holds the
  screen state (dock mode, a screen turned off) for its life. Statistics: one hwd round trip a second at most (the
  next waits for the last answer), only while the menu is open.
- **No allocation per frame, checked**: `tests/build.sh` runs the unchanged `onDraw` on the host (`tests/preview`,
  Java2D stand-ins for Canvas/Paint/Path) for 950 frames covering every kind of motion (the entrance, focus moves, a
  press, tab changes, a choice and its wait, a switch's morph, a slider, the loading indicators, a page loading in,
  the exit), under `-Xint` so no JIT escape analysis can hide an allocation, and counts the thread's allocated bytes
  per frame: **0**. A control run with an allocating text measure reports about 2.6 MB, so the count isn't blind. It
  also checks that the view stops asking for frames once everything is at rest.
- **Motion**: below ("Motion"). Keys act on the model from the first frame; closing gives the game its focus back
  first (the overlay is made `FLAG_NOT_FOCUSABLE | FLAG_NOT_TOUCHABLE`, or the game's task comes to the front), then
  the exit plays. Not measured: the time from the key to the first frame; the bottom-screen activity path pays an
  activity start.
- **The game's window is never relaid out**: the overlay is `MATCH_PARENT`, provides no insets
  (`setFitInsetsTypes(0)`), `FLAG_ALT_FOCUSABLE_IM` with `SOFT_INPUT_STATE_ALWAYS_HIDDEN | SOFT_INPUT_ADJUST_NOTHING`
  (no input method, no resize), hardware-accelerated in its own surface. It is only added when the menu opens, and it
  must be focusable then (the pad has to reach it); the game's window only loses focus.
- **Size**: 68.4 KB APK (116 KB `classes.dex`) built here with d8, unshrunk; the ROM's build runs R8 on it
  (`Android.bp`), which only shrinks it.
- **The game keeps running**: on another screen, Android resumes the top activity of every display (multi-resume),
  so the game is neither paused nor stopped while the menu is up. On the same screen, the menu is an overlay window:
  the game's activity keeps running; only its window loses key focus (an app that pauses itself on focus loss will).

## The look: Material 3 (Android 17), the launcher's tokens

The menu matches the launcher (agent 6), which follows Material 3 Expressive as AOSP Android 17 ships it; nothing
comes from Pixel assets or fonts. Every value is in **`android/thormenu/src/org/hypnos/thormenu/Theme17.java`**, a
small pure-Java class with the same values as the launcher's `android/launcher/src/main/java/org/hypnos/launcher/Tokens.java`:

- **Color**: the Material 3 dark roles from `android.R.color.system_<role>_dark` (API 34+: primary, secondary and
  tertiary with their containers and on-colors, surface, surface_dim, the five surface containers, on_surface,
  on_surface_variant, outline, outline_variant, error, scrim), so the menu follows the wallpaper or theme colors.
  Always dark. Read by `Palette.java` when the menu opens and on a configuration change (a theme change is one),
  never per frame. Host fallback: the HypnOS violet, as the launcher (primary `D2BCFD`; `branding/hypnos/make-palette.py`).
- **Shape**: corners 4/8/12/16/20/28/32 dp; the rows' container 28; full-pill buttons and chips; rows are 16 dp
  tonal cards (surfaceContainerHigh) that morph to 28 when focused; tabs are a segmented button whose selection
  slides; Material 3 sliders (16 dp track, rounded active part, 4 dp handle, stop dot) and switches.
- **Focus** (the pad): one highlight that springs between items. The focused item scales to 1.06, fills with
  secondaryContainer, its text becomes onSecondaryContainer, and a 3 dp primary outline sits 3 dp outside it.
- **Type**: the M3 type scale in sp, `Typeface.DEFAULT` (400) and `sans-serif-medium` (500).
- **Motion**: Material 3 Expressive springs only (next section).

Previews: `tests/build.sh` with `PREVIEW_OUT` (and Roboto files in `FONT_REGULAR`/`FONT_MEDIUM`) renders the menu at
1240x1080 with the host fallback colors. They are host renders of the real `onDraw`, not device screenshots.

## Motion

One motion philosophy for the whole OS (the boot animation, `android/homeboot/bootanimation/make-bootanimation.py`,
and the launcher use the same): Android 17's Material 3 Expressive motion. Everything that moves is a spring
{damping ratio, stiffness}, never a duration and a curve. The tokens are in `Theme17.java`:

| Spring | {damping, stiffness} | Used for |
|---|---|---|
| spatial fast | {0.6, 800} | focus moves, a press's squeeze, a switch's thumb, focus emphasis |
| spatial default | {0.8, 380} | the panel rising in, the tab selection sliding |
| spatial slow | {0.8, 200} | (token) |
| standard spatial fast / default / slow | {0.9, 1400 / 700 / 300} | content rising in, a page's rows, a stepped slider's handle, the panel sinking out |
| effects fast / default / slow | {1, 3800 / 1600 / 800} | opacity and color: the scrim, fades, colors, the exit |
| morph | {0.6, 200} | shape morphs (Material 3's loading indicator spring) |

Spatial springs (position, size, rotation, shape) may overshoot a little; effects springs are critically damped and
never do (both checked in `HostTests`). Text and content fade (effects) and rise (standard spatial): they never hop or
bounce. The springs are evaluated in closed form (no state, no allocation per frame), and time is animator time: it
is divided by `ValueAnimator.getDurationScale()`, and with animations off (scale 0) every spring is at its end at once
and the loading indicator stands still. A spring given a new target while it is still moving keeps its speed
(`Theme17.Spring.kick()` and `speed()`): the highlight, the list's scroll, the tabs' selection, slider handles and the
in-game strip's width never pause when a key comes mid-move.

- **Entrance** (drawn by `MenuView`, starting with its first frame): the scrim fades in (effects default); the panel
  rises 64 dp from the bottom edge, the Thor key's edge, and grows from 0.92 (spatial default, scaled about the bottom
  centre); then, staggered, each on its own spring: the tabs (30 ms), the title and statistics chip (60 ms), each
  visible row 35 ms after the one above (from 90 ms), the bar's buttons 35 ms apart (from 120 ms). Each fades in
  (effects default) and rises 12 to 16 dp (standard spatial default). At rest in about 0.6 s; keys work throughout.
- **Exit** (effects-led, about 215 ms): everything fades out on effects default while the panel sinks 24 dp and
  shrinks to 0.96 (standard spatial fast, at rest first). The window goes when the fade is at rest (`animateOut`'s
  callback), or 300 ms after it would have if no frame is drawn (the screen went off).
- **The window never animates**: `MenuActivity` is started with `FLAG_ACTIVITY_NO_ANIMATION`, its theme has no
  window animations (`windowAnimationStyle @null`), it overrides its open and close transitions to none and finishes
  with `overridePendingTransition(0, 0)`; the overlay window has none either. So nothing animates twice.
- **Tabs**: the selection slides (spatial default), the labels' colors fade (effects default); the new page's rows
  come in from the side they are on (32 dp, standard spatial default), fading in, 25 ms apart.
- **Focus**: the highlight springs from where it is drawn to the new item (spatial fast), its card corner morphs from
  16 to 28 dp; landing next to a group heading, or on the bar's end buttons, its overshoot is held at the item's edge; its fill and the text's color fade (effects default). A focused switch's thumb grows 2 dp.
- **Press**: A, or a finger on a row or button, squeezes the item to 0.94 and back on spatial fast (a press at its
  down, a release at its up but at least 80 ms later; the two springs added are exactly a spring retargeted).
- **Switches**: turned on, the thumb moves and grows from 16 to 24 dp (spatial fast), the track and thumb colors fade
  (effects default), and the thumb's shape morphs from a circle to the HypnOS 9-sided cookie on the morph spring,
  turning a quarter turn as it does; off, back to the circle. **Sliders**: a step by the pad springs the handle to its
  new place (standard spatial fast); a finger drags it directly. **Choices**: the new value fades in and slides in
  from the side it came from.
- **Loading indicator** (`Shapes.loading`, Material 3's): it morphs soft burst, 9-sided cookie, pentagon, pill,
  sunny, 4-sided cookie, oval, every 650 ms on the morph spring (progress overshooting past 1), a quarter turn per
  morph, and the whole turns once every 4666 ms. Shown wherever the menu waits, once the wait lasts 150 ms (so a quick
  answer shows nothing), fading in and out on effects default: a switch or choice being applied (a game's profile,
  hwd, a radio) beside its value; Clean memory while it cleans; the statistics chip before the first statistics; the
  switcher's page while its list loads (its rows then come in staggered).

**Shapes** (`Shapes.java`, the same design as the launcher's): Material 3's shapes as outline radius functions
r(theta) normalised to a largest radius of 1, the same definitions as the boot animation's: circle, the 9-sided cookie
(`branding/hypnos/make-logo.py` cookie_radius: 9 lobes, 0.11 deep, valleys rounded by 0.06, a tip up), soft burst
(a 10-point star, inner 0.78, rounded), pentagon (rounded), sunny (an 8-point star, inner 0.86), the 4-sided cookie,
and pill and oval on the diagonal. Worked out once (180 samples); a morph mixes two shapes' radii by its progress (past
1 allowed) into a Path the caller keeps (`rewind`, so its storage is reused): no allocation per frame.

**Checked** (`tests/build.sh`): `HostTests` checks the springs (effects never overshoot, spatial a little, standard
no visibly, the morph spring passes 1, the exit's spring rests in 200 to 250 ms) and the shapes (largest radius 1,
the cookie's tips and valleys as the logo's, a morph's ends and overshoot, the indicator's order); `Preview motion`
runs the real `onDraw`: the entrance at rest in 0.3 to 1 s, the exit letting go at 180 to 260 ms and asking for no
frame after, keys no longer taken while leaving, frames while a switch morphs and while a wait lasts, nothing moving
at duration scale 0 (closed on the next frame), and the exit twice as long at scale 2. `PREVIEW_OUT` renders
`thormenu-motion-*` PNGs mid-motion (the entrance at 40/100/180/320 ms, the exit, a tab change, a switch mid-morph and
enlarged, the loading indicators, a busy row, a press, the shape library); `PREVIEW_FILM=<dir>` renders the menu
opening, focus moving, a slider stepped, a tab change, a choice applied with its wait, a switch turned on, and closing,
at 60 fps as numbered PNGs. Host renders, not device recordings.

Not ours to animate: the Quick Settings tile (`PerfTile`: SystemUI draws it), dock mode's black panel
(`DockActivity`) and the apps the switcher, Home and Close game bring to the front (the system's own transitions).

## How the key reaches ThorMenu

1. **Key handler in system_server** (`KeyHandler.java`): LineageOS's PhoneWindowManager loads each class in
   lineage-sdk's `config_deviceKeyHandlerClasses` from the APK in `config_deviceKeyHandlerLibs` and gives it every
   key in `interceptKeyBeforeQueueing`, before any window; null consumes it (frameworks/base lineage-24.0
   `services/core/java/com/android/server/policy/PhoneWindowManager.java`, `dispatchKeyToKeyHandlers`; lineage-sdk
   `lineage/res/res/values/config.xml`). `ThorMenuLineageOverlay` lists ThorMenu's first and keeps LineageOS's default
   (LineageParts' gestures handler) second, since an overlay replaces a whole array. Nothing else in the Thor's
   product registers a handler (hardware/ayn, device/ayn/odin2thor, device/ayn/qcs8550-common at lineage-24.0:
   searched). LineageParts' handler only acts on touchscreen-gesture scancodes, and the Thor has no touchscreen
   gesture HAL, so it passes `F24` on either way. The handler consumes `KEYCODE_F24` (the game never sees it), and
   sends each edge as a broadcast to ThorMenu's persistent process, receivable only from a sender holding
   `INJECT_EVENTS` (system_server). With the screen off it wakes the screen instead.
2. **hypnos-hwd** (fallback): `EVENT home down|tap|release` (PROTOCOL.md), for a ROM without the overlay. Once the
   key handler has spoken, hwd's edges are ignored, so one press is never two (`ThorKey.java`, tested). If the
   daemon's connection ends mid-press (a restart), or Android cancels the key in the menu's window (the focus gone
   mid-press), that press is forgotten: no tap, no hold for a key that may be up, and the next press is not taken
   for an echo (tested).
3. **The pad's APP_SWITCH** (moorechip key 580): the key handler takes it too, whichever launcher is HOME (Cocoon or
   HypnosLauncher): a tap opens the menu on its Task tab (the switcher), a hold (500 ms) goes to the last app.
   Passed on, it would do nothing during play (PhoneWindowManager treats it as the recents key, and a launcher isn't
   focused while a game runs). A launcher's own switcher is still reachable from inside that launcher; agent 3's
   long-press overlay stays as a harmless fallback. With the screen off the key is passed on.

## Where the menu is drawn

Always on a lit display, chosen from the device state and each display's power state (`Options.menuDisplay`, 18
host checks): the bottom panel (stock), the top panel when the bottom one is off, the TV when docked, else whatever
is lit. The panels are told apart by their physical addresses (odin2thor `configs/display`: top
`4630946441858561667`, bottom `4630946482288158084`), not by display id: in "Only bottom screen" the bottom panel is
logical display 0 (`display_layout_configuration.xml`). Game on the other screen (the usual case): `MenuActivity`, a
translucent activity on the bottom display: launching it moves key focus to that display, so the pad drives the
menu; leaving brings the game's task to the front, which moves focus back. Game on the same screen: a
`TYPE_APPLICATION_OVERLAY` window over it, which takes that display's focus while up.

## hypnos-hwd commands ThorMenu sends

From `android/system/hwd/PROTOCOL.md`: `CAPS`, `STATS`, `PERF`, `PERF SET <p>`, `GPUBOOST on|off`, `FAN`,
`FAN MODE <m>`, `LEDS`, `LEDS MODE <m>` (the row's fifth choice, "Follow the screen", is `screen`: the colour the
launcher last sent with `LEDS SCREEN`), `LEDS LEVEL low|medium|high`, `LEDS FOLLOW <0-255>` (when the top screen
brightness row changes: the lights' level follows it), `SUSPEND` and `RESUME` (the screen going off and on:
the lights out so they don't keep the SoC awake), `SUBSCRIBE`.

The event connection (`Hwd.subscribe`): one that was up and ended is opened again at once (the daemon is restarted
by init at `vendor.post_boot.parsed=1`), and `PROFILE FOREGROUND` is sent again then; only a connection that never
opened, or was closed as it opened, waits 10 s (`Options.hwdRetryMs`). A Thor key event the daemon reports while the
screen is off is not a press of the menu's, nor is its release (`ThorKey.hwdLine(line, screenOn)`): waking the Thor
with its button opens nothing. With a profiled game in front whose profile sets the fan, the Fan row sends
`PROFILE SET <pkg> fan=..` as the Performance row does (`Options.fanLine`); a `PERF` reply of `steady` shows as
Balanced.

HypnOS settings' Controller page sends `PAD M1|M2 <function>`, `PAD THRESHOLD <name>`, `PAD REMAP`,
`PAD REMAP SET <words>` and `PAD REMAP RESET` ([settings.md](settings.md)).

Agent 5's parity commands (as in its `android/system/hwd/parity.c`): `PAD` → `OK layout=.. triggers=.. ignore=..
...`; `PAD LAYOUT xbox|nintendo`; `PAD TRIGGERS both|analog|digital`; `PAD IGNORE <hex>|all|none`;
`TOUCH top|bottom ON|OFF`; `BYPASS` → `OK on|off ...`; `BYPASS ON|OFF`. `CAPS` has `pad` and `bypass` where the
Thor has them.

Agent 9's per-game profiles: ThorMenu sends `PROFILE FOREGROUND <pkg> [<pkg>...]` (resumed packages, top screen
first) on every task change (a `TaskStackListener`, no polling), and on each reconnection to hwd; reads
`PROFILE ACTIVE`; while a profiled game is active the performance row sends `PROFILE SET <pkg> perf=.. gpuboost=..`
instead of `PERF SET`. It applies the events `EVENT profile <pkg> fps=N dnd=on|off` / `EVENT profile none`: the top
screen's refresh held at N Hz, Do Not Disturb (priority) on, both put back to the owner's own values after (DND
access is granted at first boot by `ThorMenuFrameworkOverlay`, `config_defaultDndAccessPackages`). The owner's
refresh rates are recorded as they were, a setting never set as "unset", which is put back by deleting the setting
(not by writing 0, a value the display-mode code reads); an older record's 0 is taken as unset. Other rows (fan, lights) stay global during a game: hwd keeps such a change when the game's profile leaves that key unset, and undoes it when the game leaves if the profile sets it (gaming.md, "Per-game profiles"); no menu change is needed for that.

The game is never a launcher: the packages answering HOME and SECONDARY_HOME are looked up when first wanted and
again after any package is installed, updated, changed or removed (`Tasks.forgetHomes`).

## Permissions and SELinux

Platform-signed, privileged, `/system_ext/priv-app/ThorMenu/ThorMenu.apk` (the key handler's path), no shared user
id: it runs as `platform_app`. Agent 10 checked the compiled policy: `platform_app` may connect to hwd's socket,
and `system_server` may read `ThorMenu.apk` (the key handler's class loader). It writes no sysfs node. Signature
permissions it uses (levels read in frameworks/base `core/res/AndroidManifest.xml`): CONTROL_DEVICE_STATE,
CONTROL_DISPLAY_BRIGHTNESS, ASSOCIATE_INPUT_DEVICE_TO_DISPLAY, INJECT_EVENTS, SET_ORIENTATION, MANAGE_ACTIVITY_TASKS,
REMOVE_TASKS, NETWORK_SETTINGS, and for the in-game strip INTERNAL_SYSTEM_WINDOW and ACCESS_FPS_COUNTER (`hud.md`);
privileged ones are in `privapp-permissions-org.hypnos.thormenu.xml`.

## Dock mode

The Thor's device states (device/ayn/odin2thor `configs/display/device_state_configuration.xml`) are 0 DUAL_SCREEN,
1 TOP_SCREEN_ONLY, 2 BOTTOM_SCREEN_ONLY; agent 5 adds 3 `DOCKED` (docs/gaming-lineage/parity.md, "Dock": the bottom
panel off, the top panel kept as the default display, the TV extended). ThorMenu's part (`Dock.java`):

1. Offered while the ROM has a state named `DOCKED` and an external display is connected and lit
   (`Options.dockOffered`; `Display.getType() == TYPE_EXTERNAL`, a hidden getter).
2. The state is requested (a base-state override, held by the persistent process) and the previous one requested
   again on leaving, or when the TV goes away (a `DisplayListener`; a TV gone before the listener was in place is
   caught by a look right after it, and dock mode is not begun).
3. The top panel is made dark: brightness 0, a full-screen black `DockActivity` (OLED), hwd `TOUCH top OFF`
   (`Options.touchFor`); all undone on leaving.
4. The launcher's SECONDARY_HOME is started on the TV; the menu's Home button, and Close game once the game is
   closed, go there while docked. The menu opens on the TV.
5. The switcher brings apps back onto the TV (`startActivityFromRecents` with the TV as the launch display: that it
   moves an existing task there is AOSP's behaviour as read, not seen on a device).

The Thor key held while docked goes back to both screens (stock's hold: the way out of dock without a menu).

## Screen recording

No prompt and no MediaProjection: ThorMenu is platform-signed, so it holds `CAPTURE_VIDEO_OUTPUT` (protection level
`signature`), and DisplayManagerService lets it create an auto-mirroring virtual display
(`createVirtualDisplayInternal`: "Requires ADD_MIRROR_DISPLAY, CAPTURE_VIDEO_OUTPUT or ... MediaProjection",
frameworks/base lineage-24.0 `services/core/java/com/android/server/display/DisplayManagerService.java`). Its surface
is a `MediaRecorder`'s: H.264 in MP4, the screen's size with the long side at most 1920, 60 fps, about 15 Mbit/s at
1080p, saved to `Movies/ThorMenu` through MediaStore. The game's screen is mirrored
(`VirtualDisplayConfig.Builder.setDisplayIdToMirror`, hidden, by reflection; else the default display). The menu
closes first. Recording stops when the screen goes off, and when the recorder gives up by itself (an encoder error,
the storage full: `MediaRecorder`'s error and info listeners), so the row and the notification never go on saying it
records. Unverified on device.

- **Video only.** Game audio needs `AudioPlaybackCaptureConfiguration`, which needs a MediaProjection, plus a
  MediaCodec/MediaMuxer pipeline. Not done. (`REMOTE_SUBMIX` with CAPTURE_AUDIO_OUTPUT was not used: it can divert
  the speaker's audio.)
- **Indicator**: no system privacy chip shows for this path, so ThorMenu posts an ongoing "Recording the screen"
  notification with Stop (`POST_NOTIFICATIONS`, granted by `default-permissions-org.hypnos.thormenu.xml`).
- Windows marked `FLAG_SECURE` record black, as in any capture.

## Deep sleep (opt-in, risky)

Agent 6's design (docs/gaming-lineage/perf.md, "Deep sleep"). A Settings switch, **off by default**, its hint "Risky:
messages and downloads wait until wake". With it on, the screen going off forces Doze into deep idle at once; the
screen coming on (or ThorMenu restarting) unforces it. `DeepSleep.java` sends `force-idle deep` / `unforce` to the
`deviceidle` binder as a shell-command transaction (`'_CMD'`, the parcel `Binder.onTransact` reads), the same as
`cmd deviceidle ...` without a shell. DeviceIdleController checks only `DEVICE_POWER` (`signature|role`) for both
(`apex/jobscheduler/service/java/com/android/server/DeviceIdleController.java`). Deep idle must be enabled:
vendor/lineage's overlay sets `config_enableAutoPowerModes` true. **Unchecked**: SELinux must let system_server use
ThorMenu's pipe (`fd use`, `fifo_file write` on `platform_app`); if not, the command fails and is logged, nothing
else changes.

## Checked here, and not

Checked without a Thor:

- `tests/build.sh`: compiles every source with `javac -Xlint:all -Werror` against the API 37 SDK `android.jar`
  (platform-37.0_r02) plus compile-only stand-ins (`tests/stubs`, copied signatures) for the hidden classes; runs
  231 host checks (`tests/host`: the motion tokens and shapes, the tap/hold machine with both key sources, their
  echoes and hwd's restart mid-press, the backend name tables, hwd replies, rows, a dimmed row's reason and its short
  form, the asked-once question, profile events and the owner's rates recorded "unset", the PROFILE FOREGROUND
  line, the stats line, touch per screen state, the menu's display per state, the panels by address, dock
  offering, recording sizes) and 93 `ChordsTest` checks; runs the no-allocation and motion checks of `onDraw`
  (above, and "Motion"; 950 frames, including a row asking and dimmed rows with their reasons; 21 motion checks,
  with X asking then closing on an app's row, its 3 s window, and a held button's repeats); packages a real APK with aapt2, d8, zipalign and
  apksigner (build-tools 37); links both overlays.
- Every framework call, permission and protection level was read in frameworks/base lineage-24.0; the device
  states, keylayout and AynParts in device/ayn and hardware/ayn; hwd's commands in agent 5's and agent 9's code.

Not checked (needs the ROM build and a Thor):

- That Soong builds it (`platform_apis: true`, R8 with `proguard.flags`), and that system_server loads the key
  handler from the APK (log: "Could not instantiate device key handler" if not).
- That the menu activity on the bottom display leaves the top game resumed, and that "Return to game" moves key
  focus back (multi-resume and `moveTaskToFront` behave so in AOSP; not seen on this hardware).
- `requestBaseStateOverride` turning a panel off on the Thor (the device-state layouts are LineageOS's own), and
  whether a disabled display's digitiser is already ignored without hwd's grab.
- Per-display brightness really being independent per panel (S5's project needed a module to decouple them on an
  older LineageOS).
- Force landscape's rotation choice (the top panel is portrait-native: `ROTATION_90` unless already landscape).
- The menu's look on the panel itself (host previews only, above), and the system palette's real colors.
- The time from the key press to the menu's first frame, on either path.
- Dock mode end to end (needs agent 5's state, a TV, and SECONDARY_HOME from the launcher); that
  `startActivityFromRecents` with a launch display moves the task to the TV.
- Recording: that the auto-mirror display mirrors the game's display (the hidden setter) and the encoder takes the
  panel's sizes; the file in Movies/ThorMenu.
- Deep sleep: the SELinux rule above, and Doze's effect on the Thor's sleep.
- Stock details only reviews give: "Standard layout" = `nintendo`; per-screen volume; the long-press time.
