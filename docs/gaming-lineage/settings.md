# HypnOS settings: the hub, the Controller page, the button guide

The one place for HypnOS's own options (structure.md's roadmap R2, R3 and R5). It is on the bottom screen, drawn by
the Thor menu's own view, and is two levels deep: a list of pages, each with a value at its right; A opens a page,
which is the same kind of list; B goes back, and from the list closes.

**Nothing here has run on a Thor.** It was built and tested on a PC: `android/thormenu/tests/build.sh` compiles it
against the SDK, runs the host tests and draws it with the real drawing code. What needs a device is at the end.

Code: `android/thormenu/src/org/hypnos/thormenu/`

| Class | What |
|---|---|
| `HubActivity` | the window (a translucent activity, as the menu's), and the device's side: hypnos-hwd, the launcher's bridge, the properties, the storage |
| `HubModel` | the pages' rows, the navigation, what each change sends. Pure Java, tested on the host |
| `Remap` | "Remap a button": its two questions as a state machine, and the list it sends |
| `PadArt` | the drawing of the pad: beside the Controller page's rows, and the Help page itself |
| `Guide` | the Help page's words, from structure.md 3.2 |
| `MenuView` | the same view as the Thor menu, in a hub mode (`setHub`, `setPage`, `setArt`) |

and in the launcher, `HubBridge` (one file): what the hub asks the launcher, and the options sheet's call.

## Opening it

| From | How |
|---|---|
| Home, top screen | START, "HypnOS settings" (the options sheet's third row; `HubBridge.open`) |
| The Thor menu | Device tab, System group: "HypnOS settings". Controller group: "More controller settings" opens the Controller page |
| Anything else | the intent `org.hypnos.settings.OPEN` to `org.hypnos.thormenu`, extra `page` = `library`, `emulators`, `controller`, `screens`, `updates`, `help` or `about` (none: the list) |

`adb shell am start -a org.hypnos.settings.OPEN --es page controller`

The activity puts itself on the screen the Thor menu would open on (the bottom one; the top one when the bottom is
off; the TV when docked), so a caller needs no display logic. Structure.md also asks for a tile at the head of the
Apps grid: not done, the launcher's views are being reworked by someone else.

## The pad

| Button | Does |
|---|---|
| Up, down | move; past the last row to the bar (Back, Android settings), and round |
| Left, right | change the focused row (a slider, a choice); move along the bar |
| A | open a page; flip a switch; run an action |
| B | back one level; from the list, close |
| L1, R1 | on Help only: its three pages |
| X, Y | nothing here (in the Thor menu they are Close game and Screenshot, which have no meaning in settings) |
| Home, Thor | as everywhere: Home goes Home, Thor opens its menu |

The foot line says what the focused row is and what the pad does to it, as in the Thor menu. A row that only shows
a fact (a version, a folder) offers nothing at the foot and does nothing on A.

## The pages, and where each value comes from

A row exists only where something real backs it. What structure.md's R2 lists and nothing backs yet is left out, not
drawn as a dead row: the tabs' order, hidden systems, what the TV shows, external display on connect, choosing the
emulator from the screen, a stick calibration entry.

| Page | Rows | Backend |
|---|---|---|
| **Library** | Games folder (shown); Rescan games, with the count; Game backdrops; Box art: how many games have none | the launcher: `HubBridge` `state`, `rescan`, `backdrop on\|off` (`Core.roms`, `Core.reload`, the `backdrop` preference) |
| **Emulators** | one row per system that has games: the app that starts it, and "not installed" or "No emulator set" | the launcher's launch table and settings.conf (`launch.<id>`, `core.<id>`), and the package manager. Shown, not changed |
| **Controller** | below | hypnos-hwd |
| **Screens and dock** | Navigation bar on the top screen (after a restart); the screens now: size, refresh rate, off | `persist.hypnos.navbar` (settable by `platform_app`: `android/homeboot/sepolicy`); `DisplayManager` |
| **Updates** | This build. With an OTA feed in the build (`lineage.updater.uri` set and the Updater installed): Check for updates. Without: how to update, in four steps (RELEASE.md, "Updating") | the build's properties |
| **Help** | the button guide, below | none |
| **About** | HypnOS version, edition, Android, device, controller firmware, memory, internal storage, SD card | `ro.lineage.version` (else the build's display id), `ro.hypnos.edition`, `Build`, hypnos-hwd `PAD`, `StatFs` |

The screen modes, the refresh rate, "Controller plays on" and the face-button layout stay in the Thor menu (they
change in play, or were there already): no setting is in two places.

Without the launcher's bridge (Cocoon mode, or the launcher not running) Library and Emulators are dimmed on the list
and say why. Without hypnos-hwd the Controller page's rows are dimmed and say why, as the Thor menu's are.

## Controller

A drawing of the pad takes the left third of the page; the controls the focused row is about are lit on it (a color
fade and a small swell, on the menu's springs).

| Row | Kind | Line sent | Lit |
|---|---|---|---|
| Back button left, right | choice: Nothing, A, B, X, Y, L1, R1, L2, R2, L3, R3, Start, Select, Home, Screenshot, Volume up/down, Brightness up/down | `PAD M1 <function>`, `PAD M2 <function>` | the back button |
| Swap A/B and X/Y | switch | `PAD REMAP SET abxy=0\|1` | A B X Y |
| D-pad and left stick | choice: Normal, Swapped, D-pad is the stick, Stick is the D-pad | `PAD REMAP SET dpad=none\|swap\|to_stick\|from_stick` | both |
| Remap a button | the flow below | `PAD REMAP SET remap=<from>:<to>,...` | the button being changed |
| Stick dead zone | slider, 0 to 50 % in steps of 2 | `PAD REMAP SET deadzone=<n>` | both sticks |
| Stick response | slider, 50 to 300 % in steps of 10 (100: even) | `PAD REMAP SET curve=<n>` | both sticks |
| Invert left/right stick, sideways / up and down | four switches | `PAD REMAP SET invert=<lx,ly,rx,ry \| none>` (all four each time: they are one word) | that stick |
| Trigger point | choice: Quarter, Half, Three quarters, Full | `PAD THRESHOLD quarter\|half\|three_quarters\|full` | L2, R2 |
| Hold Home to go Home | switch | `PAD REMAP SET home_guard=300\|0` | Home |
| Mouse mode | switch | `PAD REMAP SET mouse=0\|1` | right stick, L1, R1 |
| Mouse mode shortcut | choice: Select + R3, L3 + R3, Select + L3 | `PAD REMAP SET mouse_combo=<codes>` | those buttons |
| Pointer speed | slider, 400 to 2400 px/s | `PAD REMAP SET mouse_speed=<n>` | right stick |
| Reset controller settings | action, asks once ("Press A again") | `PAD REMAP RESET` | |

The values shown are read from `PAD` and `PAD REMAP`. A switch or choice is sent at once; a slider's last value 200 ms
after it stops moving (each `PAD REMAP SET` restarts the daemon's layer, which a held d-pad would feel). A line the
daemon refuses makes the page read everything again, so the row shows what the daemon really holds. Rows need CAPS'
`remap` (the layer), `pad_m1` / `pad_m2` (the back buttons) or `pad` (the trigger point); without it a row is dimmed.

The outer radius (`outer=`), the fan curve and the lights' colour have no row: R3 does not list them.

### Remap a button

1. A on "Remap a button". The row reads **Press the button to change**.
2. Press it. It lights on the drawing, and the row reads **Now press what X should be**.
3. Press the button whose job it should have. Done: the row lists the changes ("X is L1").

Pressing the same button twice gives it back its own job. Buttons that can be changed, and be a target: A, B, X, Y,
L1, R1, L2, R2, L3, R3, Start, Select.

- **Home and Thor can never be remapped.** They are not among the buttons the flow listens to and cannot be a
  target, so Home always goes Home and Thor always opens its menu: there is always a way out.
- B can be remapped, so B does not cancel here. The flow ends by itself after 8 seconds without a press, on Back, on
  the bar's Back (a touch), and when the page goes away. Cancelled, nothing changes.
- While it listens, the d-pad is swallowed (the focus must not move) and a held button's repeats are ignored.
- How the buttons are told apart: the daemon looks its list up after its own A/B X/Y swap, and the pad's keys reach
  the app already remapped. So the flow first sends `remap=none` (the list is kept in the app), listens, and then
  sends the whole new list; cancelled, it sends the old one back. A key is taken by its kernel scan code, or by
  Android's key code when the event has none.

## Help: the button guide

The pad drawn in the middle, a label for each button on either side joined to its control by a line (A, B, X and Y
carry their letter instead). L1 and R1 page through **At Home**, **In a game** and **In the Thor menu**; the words
are structure.md 3.2's. A button with no job in a place has no label there. The chip under the tabs says what is not
on the drawing (Power and the lid; that HypnOS never takes Start or Select in a game).

The drawing is a diagram: the controls' places are schematic, not measured on a Thor. If the real layout differs
(which side of the screen the d-pad is on, where Select and Start sit), `PadArt.CX` / `CY` are the only numbers to
change.

## Look and motion

The Thor menu's, unchanged (thormenu.md): Theme17's tokens and springs, the same rows, focus highlight and bar. What
the hub adds:

- a page opens with its rows coming in from the right, staggered, and leaves to the left on B (the tab change's
  motion); its name fades and rises in;
- the pad's lights: a color fade (effects default) and a swell past its size and back (spatial fast);
- Help's pages slide like a tab's rows.

`onDraw` still allocates nothing: `HubPreview alloc` walks the hub (the entrance, a page opening, the lights, a
switch, a slider, the remap flow, Help's three pages, back, the exit) at 120 Hz and counts 0 bytes over about 2650
frames; a control run proves the count sees an allocation. Text contrast: every color pair the hub adds is 4.5:1 or
more on the HypnOS violet palette (`HubTests.contrast`), and a lit control is 3:1 or more against the body and
against a control at rest.

## Permissions and SELinux

- ThorMenu's manifest gains one line: `org.hypnos.launcher.permission.HUB`, a **signature** permission the launcher
  declares for `HubBridge`. Both apps are signed with the platform key, so it is granted with no privapp entry.
- `persist.hypnos.navbar`: `set_prop(platform_app, hypnos_homeboot_prop)` was already in
  `android/homeboot/sepolicy/private/property.te`, written for this switch.
- hypnos-hwd's socket: as before (`platform_app`).
- `HubActivity` is exported with no permission: opening a settings screen is what Android's own Settings allows
  any app. Nothing is changed by the intent itself.

No new SELinux rule. Unverified on a device, as the rest: that the property write and the provider call pass.

## Tests

`ANDROID_JAR=.../android.jar sh android/thormenu/tests/build.sh`

- `HubTests` (559 checks): `Remap`'s list rules; the hub's navigation (every page opens and comes back to its row,
  no page has a third level, the bar, a page named by the intent, Help's tabs); every Controller row's exact line,
  checked against the protocol's grammar; a held slider sent once; a refused line read back; the values read from the
  daemon; the remap flow (each state, the list lifted and put back, the timeout, Back, the page going away, B taken
  as a button, Home and Thor refused); Reset asking once; the other pages' rows; a device without the daemon, the
  layer, the back buttons or the launcher; the guide's labels; contrast.
- `HubPreview alloc | control`: 0 bytes per frame, above.
- `HUB_OUT=<dir>` renders the pages (`hub-r3-*.png`); `HUB_FILM=<dir>` a walk through it at 60 fps.

## Not done, and to check on a Thor

| What | Why |
|---|---|
| The pad's real layout on the drawing | drawn from descriptions; see Help |
| The scan codes of the built-in pad's buttons | `Remap.button` expects the usual `BTN_SOUTH` .. `BTN_THUMBR` (304-318) from the "Hypnos Pad" uinput device and the real pad; check `getevent -l` |
| L2 and R2 as buttons to remap | they arrive as keys only when the Thor menu's Triggers row is "both" or "digital" |
| The layer stopping while the flow listens | with no other remap setting, `remap=none` lets the pad go and the real pad's device takes over for a moment; a press in that gap may be lost (press again) |
| `persist.hypnos.navbar` set from the app; the launcher's provider reached from ThorMenu | policy and permission are there, never run |
| The tile in the Apps grid; choosing an emulator; hidden systems; tab order; "Calibrate sticks" (the device's wizard has no activity name known here) | no backend yet, or the launcher's views are in another change |
| Emulators still installing at first boot | `org.hypnos.gamesetup`'s status is not read; the row says "not installed" until the package is there |
| The screen reader | the view is drawn, as the Thor menu is: no labels |
