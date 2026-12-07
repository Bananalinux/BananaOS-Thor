# Window gestures: minimize, carry to the other screen, the tray

The owner's ask: "clever gesture controls for minimizing windows, move them to another screen, pulling up minimized
windows". This is the design and what was built: a small gesture vocabulary for the AYN Thor's two screens, the same
moves with the pad for players who never touch the screen, and a tray of minimized apps.

**State: compiled and host-tested (recognisers, tray model, feedback drawing, renders). Never run on a Thor or in a
LineageOS build.** The hidden APIs and the permissions that are not verified on a device are listed in
"Unverified on a device", each with its fallback.

## The device

| | Top screen | Bottom screen | TV (docked) |
|---|---|---|---|
| Panel | 6", 1920x1080, display 0 | 3.92", 1240x1080, display 1 | whatever is plugged in, an extended display |
| Touch | yes, `fts_ts` (odin2thor `configs/idc/fts_ts.idc`, `touch.displayId` the top panel) | yes, `fts_ts_secondary` (same, the bottom panel) | no |
| System bars | no navigation bar (`persist.hypnos.navbar=hidden`, home-boot.md), the status bar on its top edge | the 3-button navigation bar on its bottom edge | as Android gives it |
| Hinge side | its **bottom** edge | its **top** edge | |

Both panels have touch (parity.md, `display.touch_both`). Held as a clamshell, the top screen is above the bottom one,
the hinge between them: a finger moving *up* off the bottom screen's top edge is moving *towards* the top screen.

Android 17's own gestures here: there is no gesture navigation (it needs the QuickStep launcher, which the ROM
removes: home-boot.md), so no back swipe from the side edges and no home swipe from the bottom edge. What is left is
the status bar's pull-down on the top screen's top edge and the bottom screen's navigation bar buttons. Neither edge is
used below.

The keys (home-boot.md, thormenu.md):

| Name here | Button | Who has it now |
|---|---|---|
| **Thor** | the AYN key under the bottom screen (`KEY_F24`) | ThorMenu's key handler in system_server consumes it: a tap opens ThorMenu, a 2 s hold turns the bottom screen off (or on) |
| **Home** | the controller's Home (`KEY_HOME`, Android's HOME) | PhoneWindowManager: a tap goes home on the focused screen, a hold goes to the last app |

Games never receive either: Thor is consumed before any window, Home is a system key. So a chord that *starts* with
Thor or Home held can never be a game's input. That is the rule every pad gesture follows.

## The gesture map

### Touch

Every touch gesture starts in a thin strip at a screen edge. Nothing in the middle of a screen is watched, and a touch
that starts in a strip still reaches the game until it is recognised (then the game gets a cancel, as with Android's
own edge gestures).

| Gesture | Where | Does |
|---|---|---|
| **Pull from the hinge edge** | top screen: up from its bottom edge; bottom screen: down from its top edge (a 20dp strip, inside any system bar there) | the app lifts off its screen: it shrinks into a card under the finger and follows it. Then, on release: |
| ...then **throw it back over the hinge** | a flick towards the hinge, or let go back in the hinge strip | **move to the other screen**: the card flies through the hinge and grows to fill the other screen, which glows in the primary colour while the card heads for it |
| ...then **flick it away from the hinge** (or carry it past half the screen) | | **minimize**: the card shrinks into a chip in the tray |
| ...then **flick it sideways off a side edge** | only while a TV is connected | **send to the TV** |
| ...then let go anywhere else | | nothing: the card springs back and the app is as it was |
| **Two fingers** pulled from the hinge edge | as above, both fingers starting in the strip | **swap the two screens' apps** (both cards cross the hinge) |
| **Swipe in from a side edge** of the bottom screen | the left or right 16dp | **the tray** comes out: every minimized app as a pill-shaped chip (icon and name) along the bottom of the screen |
| In the tray: tap a chip | | **restore** it on the screen it was minimized from |
| In the tray: drag a chip up over the hinge | | restore it on the other screen |
| In the tray: flick a chip down | | close it (the task is removed) |
| In the tray: tap outside, or wait 4 s without touching | | the tray goes |

While the finger is in the hinge strip before it pulls, a drag handle shows at the edge: a small pill that morphs into
the HypnOS 9-sided cookie once the pull passes the grab distance (24dp), the moment the app lifts.

### Pad (Thor or Home held)

| Chord | Does |
|---|---|
| Thor + **L1** | **minimize** the focused app |
| Thor + **R1** | **the tray**, alt-tab style: it opens with the newest chip selected; R1 again steps to older ones, L1 back; **let go of Thor to restore** the selected one. A restores it at once, X closes it, B puts the tray away without restoring |
| Thor + **D-pad Up** | **move the bottom screen's app up** to the top screen |
| Thor + **D-pad Down** | **move the top screen's app down** to the bottom screen |
| Thor + **D-pad Left** | **swap** the two screens' apps |
| Thor + **D-pad Right** | **send the focused app to the TV** (when one is connected; else a "no TV" nudge) |

Home works as the modifier too, with one limit: Home's hold is "last app" (home-boot.md), so a Home chord must start
before that hold fires (Android's long-press time, about 0.4 s). Once a chord has started, the rest of that Home press
is consumed: it neither goes home on release nor goes to the last app. Thor chords have no time limit: a chord cancels
the Thor tap (ThorMenu does not open) and the 2 s hold (the bottom screen stays on).

While Thor is held every pad key is consumed, mapped or not: a game never sees half a chord. While Home is held only
the chord keys above are taken; the others pass as before.

"The focused app" is the front app of the screen that has the pad's focus (per-display focus, home-boot.md); when the
focus is on a launcher, the top screen's app. Up and Down need no focus: each names the screen the app comes from.

### What does not change

- Thor tap: ThorMenu. Thor held 2 s: the bottom screen off or on. Home tap: home. Home held: last app. The pad's
  APP_SWITCH: ThorMenu's switcher (tap) and the last app (hold). Each still works exactly so when no chord happens.
- The status bar's pull-down (top edge of the top screen) and the navigation bar (bottom edge of the bottom screen):
  the strips are placed inside the system bars' insets, so a bar keeps its own edge.
- A touch anywhere but in a strip: never seen by the launcher.

## "Minimized" on Android

Android has no minimized state for a full-screen task on a phone-style display. Here a minimized app is a task put
behind the launcher's home on its screen: the same state Home leaves a game in. Its activity is stopped, its process
alive (it stays in recents; lmkd may reclaim it under memory pressure as any background app, and then the tray brings
it back from its saved state, as recents does). What is added is a memory of which apps the player put away and from
which screen, so they can be pulled up again with one move. That list is the **tray**.

- At most 8 chips (the oldest drops off: its app is simply in recents like any other).
- Newest first. Minimizing an app already in the tray moves it to the front.
- A chip goes when its task is gone (closed, removed by the system), when it is restored, or when it is closed from
  the tray. The list is checked against the system's recents each time the tray opens (one IPC, no polling).
- It is kept in memory only: the launcher is a persistent process, and after a reboot there is nothing to restore.

## Where each part lives, and why

| Part | Where | Why |
|---|---|---|
| Touch strips, recognition, feedback, the tray, the window moves | **the launcher** (`android/launcher`, `org.hypnos.launcher`): `Gestures.java`, `EdgeGesture.java`, `GestureView.java`, `Tray.java`, `Moves.java` | It is already platform-signed, privileged and persistent (always warm, no extra process), owns both screens' homes, already lists and resumes tasks (`Switcher`), and has the motion system (springs, shapes, tokens) the feedback is drawn with |
| Pad chords | **ThorMenu's key handler in system_server** (`android/thormenu`, `Chords.java` + a marked hook in `KeyHandler.java`) | It is the only place that sees every key before any window and can *consume* one (return null), so the D-pad of a chord never reaches the game. hypnos-hwd reads the Thor key too, but only beside the game (it never grabs the pad), so it could not keep the D-pad from the game: hwd is unchanged |
| The chord's action | sent from the key handler to the launcher as a broadcast (`org.hypnos.launcher.action.WINDOW`, extra `do`), receivable only from a sender holding `INJECT_EVENTS` (system_server) | The launcher does all window work in one place, for touch and pad alike |
| ThorMenu's tap/hold cancelled by a chord | `ThorKey.cancel()`, sent as the key `thor_cancel` | the press that made a chord must not also open the menu or turn a screen off |
| The launcher's own Thor tap cancelled by a chord | the broadcast with `do=thor_chord`, and `do=thor_chord_end` when that press is let go; `ThorButton.tap()` asks `Gestures.takeChordTap()` (a marked one-line hook), which says yes for that press's tap only (`ChordTap`: while it is down and 600 ms after its release; without the end, at most `ThorButton.HOLD_MS` + 600 ms after the chord) | the launcher also hears the Thor key through hypnos-hwd (a tap brings it forward over a game); a press that made a chord is not a tap, and a later press must not be lost to it |

Nothing new runs at idle: the strips are windows that receive a touch only when a finger lands in them (no input
monitor of the whole display), the feedback windows are added once and hidden (their view `GONE`: no surface, no
frame, `FLAG_NOT_TOUCHABLE`) and only made visible during a gesture, the chord logic is a few fields in
the key handler, and the tray's list is checked only when it opens. No timer, no polling, no service.

## Motion (Material 3 Expressive, as launcher.md "Motion")

All springs from `Tokens`; the drawing allocates nothing per frame (checked on the host, below).

- **The handle**: appears at the touch point on the hinge edge (effects fast), a 32x6dp pill; as the pull reaches the
  grab distance it morphs into the 9-sided cookie on the `MORPH` spring {0.6, 200} (overshooting a little) and turns a
  quarter turn: the app has been picked up.
- **The lift**: the app's last picture (its task snapshot) is drawn over it at full size, then follows the finger on a
  spatial fast spring {0.6, 800}, its scale falling with the pull from 1 to 0.42 and its corners growing from 0 to
  28dp (the container shape); a scrim in the surface colour rises behind it (effects default) so the screen reads
  as "the app is in your hand".
- **Heading somewhere**: the outcome the release would have right now is shown while carrying: towards the hinge, the
  other screen glows (a primary-coloured edge light from the hinge side, effects default) and the card tilts its
  corners towards the cookie; towards the far edge, the tray's slot opens (a chip outline); sideways with a TV, a
  "TV" chip at that side.
- **Throw**: the card leaves through the hinge on spatial default {0.8, 380}, keeping the finger's velocity; on the
  other screen it enters from the hinge and grows to full size, corners going back to 0, while the glow fades.
- **Minimize**: the card shrinks into its chip on spatial default, its picture crossfading into the chip's icon and
  name (effects default); the chip then settles into the tray row with a small overshoot.
- **Cancel**: the card springs back to full size (spatial default), the scrim fades.
- **The pad's moves** (Thor + Up, Down, Right, L1) move as the touch gesture does (`GestureView.padLift`): the card
  lifts at full size, shrinks on the carry's springs to the scale of a pull 0.55 of the way, takes its corners and
  leans where it goes (to the hinge with its edge light while the other screen glows; centred for a minimize; the TV
  chip for the TV); a beat later (170 ms, animator time) it goes as a release would send it: out through the hinge
  as a flick (and in on the other screen from the card's own scale), into its chip, or out through a side. Thor +
  Left lifts both screens' cards, both screens glow, both leave through the hinge and a beat later each comes in on
  the other screen. The system's move starts at once; the beat is only the picture's.
- **The tray**: chips come out from the side the swipe came from, each 35ms after the one before, rising 12dp and
  fading in (standard spatial default + effects default, as the launcher's entrance). The selected chip (pad) is
  the focus style: 1.06x, secondaryContainer fill, a 3dp primary ring 3dp out.
- Animator duration scale divides every spring's time; at 0 nothing moves (the moves happen at once).

## The window moves (Moves.java)

| Move | First choice | Fallback |
|---|---|---|
| Find the apps | `ActivityManager.getRunningTasks` (with `REAL_GET_TASKS`: all apps' tasks), the front visible one per display, the launcher, ThorMenu, SystemUI and homes left out (`TaskRules.hide`) | (none needed: public API) |
| The focused app | `IActivityTaskManager.getFocusedRootTaskInfo()` (`MANAGE_ACTIVITY_TASKS`) | the top screen's front app |
| Move to a screen | `IActivityTaskManager.moveRootTaskToDisplay(taskId, displayId)` (`INTERNAL_SYSTEM_WINDOW`): the live task moves as it is | `startActivityFromRecents` with that launch display (Switcher.resume), as ThorMenu's dock mode does |
| Swap | the two moves above, the bottom app first (so each screen's home is never shown in between for long) | same fallback for each |
| Minimize | the screen's home brought forward over the app (HomeActivity on the top screen, BottomActivity elsewhere, with `setLaunchDisplayId`): the app is stopped, not killed | (`moveRootTaskToDisplay` cannot move a task to the display it is on: `RootWindowContainer.moveRootTaskToTaskDisplayArea` throws; a `WindowContainerTransaction.reorder` to the back was read but not chosen: its legacy path under shell transitions is not checked) |
| Restore | `Switcher.resume(taskId, displayId)`: `startActivityFromRecents` with the launch display, then `moveTaskToFront`, then the app's launch intent | (built in) |
| Close (tray) | `Switcher.close`: `removeTask` | |
| The TV | a display with `FLAG_PRESENTATION` that is not private (an HDMI/DP display) | none: the chord says so |

All of it runs on one worker thread; the overlay is told the result and finishes its animation.

## APIs and permissions

| What | API (Android 17, lineage-24.0 frameworks/base) | Permission | Level |
|---|---|---|---|
| The edge strips | a window with `LayoutParams.inputFeatures \|= INPUT_FEATURE_SPY` (hidden) and `TYPE_APPLICATION_OVERLAY`, trusted (`PRIVATE_FLAG_TRUSTED_OVERLAY`, hidden, through `setTrustedOverlay()`), so the touch also reaches the game below; `WindowManagerService.sanitizeInputFeatures` | `MONITOR_INPUT` | signature\|recents |
| Taking the touch from the game | `InputManager.pilferPointers(IBinder)` (hidden) with the strip's input token (`ViewRootImpl.getInputToken()`, hidden) | `MONITOR_INPUT` | |
| Overlays on any display | `TYPE_APPLICATION_OVERLAY` through `createWindowContext(display, ...)`; trusted, so they never block the game's touches (untrusted-touch occlusion) | `SYSTEM_ALERT_WINDOW`, `INTERNAL_SYSTEM_WINDOW` | signature\|setup\|appop\|...; signature\|module\|recents |
| Moving a task to a display | `IActivityTaskManager.moveRootTaskToDisplay` | `INTERNAL_SYSTEM_WINDOW` | |
| The focused task | `IActivityTaskManager.getFocusedRootTaskInfo` | `MANAGE_ACTIVITY_TASKS` | signature\|recents |
| Restoring, closing, snapshots, the task list | as the switcher (launcher.md, "Permissions") | `START_TASKS_FROM_RECENTS`, `REMOVE_TASKS`, `READ_FRAME_BUFFER`, `REAL_GET_TASKS` | already held |
| The chords | lineage-sdk `DeviceKeyHandler` (ThorMenu's, already loaded) | (system_server) | |
| The chord broadcast | `sendBroadcastAsUser` from system_server; the launcher's receiver requires the sender to hold `INJECT_EVENTS` | `INJECT_EVENTS` (sender) | signature |

Every new permission is signature-level, so the platform certificate grants it: **no privapp allowlist entry is
needed** (an allowlist entry is only for `privileged` permissions) and none was added. Protection levels were read in
frameworks/base `core/res/AndroidManifest.xml` at the pinned revision. No SELinux change: the launcher stays
`platform_app`, hwd is unchanged.

## Unverified on a device, and the fallbacks

| Not seen working | If it fails | Fallback built in |
|---|---|---|
| Spy windows from an app process (`INPUT_FEATURE_SPY` + `MONITOR_INPUT`, set by reflection on the hidden field) | `addView` throws `SecurityException` or the field is missing | the strips are added as ordinary touchable windows: the gesture works, but the game loses touches in the 20dp/16dp strips |
| That a spy window must also be a trusted overlay (from memory of the native input dispatcher, which rejects an untrusted spy window; not read at the pinned revision) | the spy strip is refused, or worse | `Gestures` sets the spy feature only when both `MONITOR_INPUT` and `INTERNAL_SYSTEM_WINDOW` are granted (`checkSelfPermission`), and always marks the strips trusted then; otherwise ordinary strips |
| `getRunningTasks` lists each display's tasks front to back, so the first one on a display is the app in front there | the wrong app is picked up or minimized | none built in. If it is wrong on a device, `TaskInfo.isVisible` or `getFocusedRootTaskInfo` per display would be the next things to try |
| `HomeActivity`/`BottomActivity` started with `REORDER_TO_FRONT` on a display come forward over the app there (minimize) | the app stays in front | none built in. The tray still lists it, and Home does the same thing |
| `pilferPointers` by reflection | the game also receives the drag that became a gesture | logged; the gesture still works |
| `setTrustedOverlay()` (hidden) | an untrusted overlay over the game: the game's touches under the feedback window would be blocked while it shows | the feedback window is `FLAG_NOT_TOUCHABLE` and up only during a gesture; still works |
| `moveRootTaskToDisplay` on the Thor's displays (and that the game keeps its surface: emulators may restart on a display change unless they declare `configChanges` for it) | the task restarts or does not move | `startActivityFromRecents` with a launch display |
| `getFocusedRootTaskInfo` by reflection | | the top screen's app |
| Whether a status bar exists on the bottom display in Android 17 (system decorations on a secondary display) | its pull-down and our strip would meet at the hinge edge | the strip is placed under the status-bar inset, so the bar keeps its edge |
| The key handler sees the controller's HOME in `interceptKeyBeforeQueueing` and can drop its repeats and release after a chord (read in PhoneWindowManager: `dispatchKeyToKeyHandlers` before the special-key switch; `DisplayHomeButtonHandler` only acts on the release) | a Home chord would also go home on release | Thor chords, which do not depend on it |
| Task snapshots for the lifting card | no picture | the card is the app's icon on a surface-container plate |
| That a hidden (`GONE`) overlay window made visible draws its first frame sooner than a window added then (it skips addWindow, the input channel and the renderer's set-up; it still needs a relayout for its surface) | the first frame or two of the lift without the card | none needed; the overlay is also made visible at touch-down, 24dp of pull before the lift, and the other screen's when the card lifts |

## Tests and renders

- `android/launcher/tests/java/run.sh` also runs `GestureTest`: the edge recogniser (zones, the grab distance, which
  way a release goes by position and velocity, two fingers, side swipes, a tap that stays the game's, a slow drag
  along the edge that is let go, which display is the other one) and the tray model (order, limit, dedupe, pruning,
  the pad's selection), and `ChordTap` (a chord swallows its own press's tap, not a later one's).
- `android/thormenu/tests/build.sh` also runs `ChordsTest`: every chord, what is consumed and what passes, the Thor
  tap and hold cancelled, the chorded press's end told once, the Home long-press window, keys released after the
  modifier, repeats.
- `android/launcher/tests/preview.sh` also runs `GestureView`'s allocation check (0 bytes per frame through a pull,
  a throw, a minimize, the tray coming out, the pad's selection, Thor + Up and Thor + Left) and the contrast of the chips' text, and with
  `PREVIEW_OUT` renders `gestures-*.png`: both screens composed as the Thor is held (top above bottom, a 24px hinge).
  `PREVIEW_FILM_GESTURES=<dir>` renders a throw at 60 fps, `PREVIEW_FILM_PAD=<dir>` Thor + Up then Thor + Left. Host renders of the real `onDraw`, not device screenshots.
