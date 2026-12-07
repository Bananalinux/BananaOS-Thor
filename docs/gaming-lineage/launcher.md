# HypnosLauncher: the gaming ROM's own launcher

`android/launcher`, package `org.hypnos.launcher`. HOME on the top screen (`.HomeActivity`, display 0, 1920x1080),
SECONDARY_HOME on the bottom screen (`.BottomActivity`, display 1, 1240x1080) and on a TV when one is plugged in.
Plain Java views drawn in the style of Android 17 (Material 3 Expressive). There is no native code and there are no
libraries. It is built from source by Soong (`android/launcher/Android.bp`), and the same sources build with Gradle
for a sideloaded copy.

**State: compiled and tested on a PC, never built in a LineageOS tree, never run on a Thor or any Android device.**
The checks that were made are listed under "Verified" below.

## Switch

`HYPNOS_LAUNCHER` in `lineage_hypnos_thor.mk` (`?= hypnos`, the default) picks it. `android/product/gaming/launcher.mk`
installs `HypnosLauncher`, its privapp xml and `HypnosLauncherFrameworksOverlay`, and compiles it with `speed`.
`HYPNOS_LAUNCHER=cocoon` installs Cocoon instead (`cocoon.md`); then nothing of HypnosLauncher is built.
`perf.mk`'s speed-compiled app list follows the same switch. The product needs nothing more than that one line.

## Look

Both screens are dark by default and take their colors from the system's dynamic palettes
(`android.R.color.system_*_dark`, API 34 and later: the wallpaper's or the theme's seed). `Tokens.java` maps them to the
Material 3 roles: primary, on-primary, primary/secondary/tertiary containers, surface and the five surface-container
levels, on-surface, on-surface-variant, outline. On a PC, or with no palette, a fixed fallback is used: the HypnOS
violet scheme (`branding/hypnos/make-palette.py`). On the device the default wallpaper gives the same violet
(`android/product/gaming/branding.mk`).

- Shapes: 28dp containers, full pills for buttons, the dock and the search field, 8dp chips. Cards are 16dp and grow
  to 28dp when focused (the expressive "shape morph").
- Type: one scale (display, headline, title, label, body) in the system font. See "Visual design" below.
- Motion: Material 3 Expressive, as Compose Material 3 implements it, the same as the boot animation and the Thor
  menu. See "Motion" below.
- Focus: a 3dp primary ring with a 3dp gap, plus a 1.06x scale. The ring springs from card to card. It is the same
  for gamepad and touch (a tap moves it, then opens).

### Top screen (HomeActivity, `TopView`)

- A header with the time and date on the left and a status pill on the right (battery, Wi-Fi).
- A hero under it for whatever is focused: its name in the display size, a filled pill that says what A does
  ("Play" for a game, "Open" for an app; a tap on it does the same), chips with the system and the play time, and
  the focus's place in its row ("3 / 12"). The area behind it is tinted with the focused picture's color. A game
  that has a screenshot (`media/snap/<name>.png|jpg` beside its file, where `media/box` has its cover, else its
  title screen in `media/title`) also gets it there, dim, on the right, once the focus has rested on it. A game
  without one looks as before: the layout does not change.
- "Jump back in": the most recently played games as large 16:9 cards. A wide picture fills the card under a scrim
  with the title and the system. Box art is shown whole at the left, with the title and the system beside it.
- One shelf per system that has games, with the number of games in its header: 3:4 cards with the title under them
  on up to two lines. The focused row sits right under the hero; at rest the hero, "Jump back in" and one whole
  shelf of covers are on screen.
- A dock of pinned apps, in a pill. It waits below the bottom edge (a small handle shows where) and comes up when
  the focus goes to it: R1, down from the last shelf, or a tap on the handle. Defaults: Settings, Files, the camera
  (Aperture or Camera2), music, the store and RetroArch, whichever are installed, at most six. X or a long press on
  an app in the bottom screen's Apps grid (held 0.4 s, taking effect when let go) pins or unpins it. A seventh pin
  is refused with a toast (it used to be kept but never shown), and the list kept holds only installed apps
  (`TaskRules.dockShown`, `togglePin`, host-tested).
- With no games at all, a panel where the shelves would be says where games go; games copied there appear on their
  own (the folders are looked at every 5 s while Home shows no games).
- Keys: the D-pad moves (the left stick too, through the framework's joystick-to-D-pad translation), L1 jumps to the
  first row and R1 to the dock, A opens. A held D-pad repeats; a held pad button acts once (`Keys.repeat`, both
  screens: a held A no longer starts a game twice, a held X no longer pins and unpins). Touch: tap, and swipe a
  shelf sideways or the page up and down.

### Bottom screen (BottomActivity, `BottomView`)

- A button group with two tabs, Apps and Running (with a badge for how many), the time and battery. The selected
  tab is a full pill; the other is squarer on the side where they meet, and the shape follows the selection.
- Apps: a search pill on top (Y, or a tap, opens the keyboard) and an alphabetical grid of round icons, five per row,
  labels on up to two lines. The focused cell gets a plate as well as the ring.
- Running: one card per task with its snapshot, and a foot with its label and a close button. X closes, and
  "Close all" is under the cards. A on a card brings the task back on the display it was on. The list is polled
  every 3 s, but only while the tab is visible; a poll asks for snapshots only for new cards (the others keep theirs,
  and get fresh ones when the launcher comes back or the tab is opened). With nothing running, a glyph and two lines say so.
- L1/R1 switch the tabs. The buttons that do things are drawn where they apply (L1, R1, Y, A, X).
- On a TV (display aspect above 1.5) BottomActivity shows the top screen's layout instead.

## Visual design

The rules the two views follow. The values are in `Tokens.java`; the drawing is in `Draw.java`.

- Grid: everything sits on 8dp, with 4dp steps inside a component. Side margins are 48dp on the top screen and 24dp
  on the bottom one. Cards in a row are 16dp apart.
- Type ramp (the system font; medium weight where marked): display medium 45sp medium for the hero's name (headline
  large 32sp when the name is too long, then an ellipsis); headline small 24sp medium for the clock; title large
  22sp for row headers and empty states; title medium 16sp medium for card titles and the action; label large 14sp
  for names under cards, chips, counts and tabs; label medium 12sp medium for a card's system and button badges.
- Titles are never cut in the middle of the screen's main line: names under cards and icons break between words
  onto two lines and only the second line may end in an ellipsis; the hero shows the whole name.
- Color: only the Material 3 roles from the system's dynamic palette. Text is on-surface or on-surface-variant on a
  surface level, or the "on" role of the container it is on. Every pair the views draw is 4.5:1 or more; the
  preview's `contrast` mode checks them in two palettes.
- Hero: the backdrop is `HERO_TINT` (50%) of the focused picture's average color over the surface, faded into the
  surface to the right and downwards by two fixed gradients. A bright picture gets less, so the tint's luminance
  stays under 0.085 and the text on it keeps its contrast. The color is worked out once when the focus moves and
  crossfaded by an effects spring. Nothing reads a bitmap while drawing, and there is no blur.
- Screenshot backdrop: over the tint, from 30% of the width (`BACKDROP_LEFT`) to the right edge, center-cropped, at
  no more than 32% opacity (`BACKDROP_ALPHA`: an all-white screenshot at that still leaves the hero's text 4.5:1, and
  `contrast` checks it). Its opacity rises from nothing over the first half of its width, so it has no left edge, and
  the downward gradient returns it to the surface before the rows. It is asked for 140 ms after the focus stops
  (`BACKDROP_DELAY_MS`; scrolling through a shelf decodes nothing), decoded on the art thread and crossfaded by an
  effects spring. No blur. Off with the preference `backdrop` = false, or `backdrop = off` in the card's
  `settings.conf`.
- Focus, visible without color: a 3dp primary ring with a 3dp gap, a 1.06x scale, corners going from 16dp to 28dp,
  a stepped shadow under the card, the name under it in medium weight, and the hero changing to it. On the bottom
  screen's grid a plate also sits behind the focused cell.
- Covers: box art comes in every proportion. One within 15% of its card's shape is cropped to it; any other is shown
  whole, centered, on a dark tone of its own color.
- Placeholders: a tile without a picture is a plate in a tonal container (primary, secondary or tertiary; a game's
  follows its system, so a shelf without covers is one color) with an emblem: a disc a tone lighter and the first
  letter of the title.
- Scrims and edges: white text on a picture sits on a black gradient that reaches 80% at the foot. Content that
  scrolls under something fades into the background with a gradient instead of ending at a hard edge.
- Motion: spatial springs for position, size and corners; effects springs (no overshoot) for color and opacity.

## Motion

One philosophy for everything in the OS that moves (the boot animation, `android/homeboot/bootanimation`, is the
reference): Android 17's Material 3 Expressive motion as Compose Material 3 implements it.

- **Springs only.** Everything that moves is a spring {damping ratio, stiffness} (`Spring.java`), never a duration
  and a curve. Tokens (`Tokens.java`): spatial fast {0.6, 800}, default {0.8, 380}, slow {0.8, 200} for position,
  size, scale, corners and shape, which may overshoot a little; standard spatial {0.9, 1400 / 700 / 300} for calmer
  movement (content rising into place); effects {1.0, 3800 / 1600 / 800} for opacity and color, which never
  overshoot. Text and content fade (effects) and rise (standard spatial); they never hop or bounce. Groups of things
  that each need their own spring released at a different time (a shelf's cards at the entrance, the loading
  indicator's morphs) use the closed form of the same spring (`Spring.at`): no object per item.
- **Shape morphing** (`Shapes.java`): Material 3's shapes as outline radii r(theta) on 180 angles, largest radius 1,
  computed once: the 9-sided cookie (the HypnOS mark, `branding/hypnos/make-logo.py`'s `cookie_radius`), soft burst,
  pentagon, pill, sunny, 4-sided cookie, oval, and a circle, with the boot animation's definitions (its `_shapes`).
  Two shapes morph radially, `r = a + (b - a) * p`, with p from a spring, so it may pass 1 and the outline goes a
  little beyond the target and back. A morph refills one Path the caller keeps: nothing is allocated per frame.
  - The loading indicator: from the moment a game or app is chosen until the launcher is hidden (`onStop`), its
    start fails, or 10 s pass, its card (or dock icon) dims under a scrim and Material 3's loading indicator morphs
    on it in the primary color: soft burst, cookie, pentagon, pill, sunny, 4-sided cookie, oval, a new shape every
    650 ms on the {0.6, 200} spring, a quarter turn per morph, one slow turn every 4666 ms on top. It pops in on a
    spatial spring and fades on an effects one.
  - Focus on small round things: a dock icon and a drawer icon morph from a circle into the 9-sided cookie (turning a
    lobe's width as they do) on the focus's spatial spring, and back when the focus leaves; the dock's focus ring
    follows the same outline. The bottom screen's tabs change their corners with the selection.
- **Focus.** The ring glides on spatial fast springs; the focused card grows to 1.06x and rounds its corners from
  16dp to 28dp, and the card the focus left shrinks back on its own spring (no cut). Row headers, names and card
  colors follow the focus through mixes on springs.
- **Press.** A (or a tap) squeezes the focused card or icon to 0.94 on the spatial fast spring, which springs back
  as soon as it is nearly there: one short squeeze, not a bounce animation.
- **The hero.** A new name fades in (effects) and rises 12dp into place (standard spatial) while the one before
  fades out; the backdrop's tint and screenshot crossfade on effects springs.
- **Tabs (bottom screen).** The new tab's content fades in and slides 32dp in from its side; the one before fades out
  at twice the rate.
- **The entrance** (`Entrance.java`): only at the launcher's first appearance after its process starts (after a
  boot, or a restart), never when coming back Home. At a boot the first window is drawn black under the boot
  animation, which then fades to black over 133 ms; the launcher waits for it to be gone (`service.bootanim.completed`,
  `init.svc.bootanim`, else `sys.boot_completed`, polled every 50 ms for 8 s at most, asking for no frame meanwhile),
  then, each group on its own springs: the background out of black (slow effects), the hero at 60 ms (fading in,
  its text rising 16dp), the shelves from 140 ms row by row (70 ms apart) and card by card (35 ms apart, rising
  32dp), the dock and the status last at 420 ms. Settled at 870 ms. The bottom screen does the same: the search,
  the grid row by row and icon by icon, the tabs and status last. It costs only multiplied alphas and offsets (no
  layers): `Draw.fade` scales the opacity of everything drawn.
- **Animator duration scale** (Developer options) is read in `onResume` (`ValueAnimator.getDurationScale()`) and
  divides every spring's time: at 2x everything is twice as slow, at 0 nothing animates (the entrance is skipped and
  the loading indicator stands still).

## Performance

| Rule | How it is met |
|---|---|
| No allocation per frame | `onDraw` uses only fields: cached `Paint`, `Path` and `RectF`. Titles are cut to width once and cached on the `Tile` (`cut`/`cutFor`). The clock, battery percentage and tab labels are strings built when they change, not when drawn. Springs are plain floats. |
| Nothing drawn at idle | `postInvalidateOnAnimation()` is called only while a spring moves (and while the loading indicator shows, at most 10 s). In the host render the springs settle in 7 to 42 frames, the entrance in 0.87 s, then no frame is asked for. While the entrance waits for the boot animation no frame is asked for either. The clock changes on `TIME_TICK`, once a minute. |
| No work at idle | There is no timer except the Running tab's 3 s poll, and that only while the tab is shown. Status comes from broadcasts and a network callback. |
| Bounded memory | Covers are decoded only for the cards near the view (`TopView.Listener.showing`: a screen's width each side, a row above and below), with `inSampleSize` to the card size, on one background-priority thread, into a 24 MB `LruCache`; at most 160 cards hold a cover (the least recently near the view lets go first; a cover decoded after its card let go is not given to it), whatever the library's size. A card asked for again while its cover is on the way waits on the same decode (`Art.cover`), so a fast scroll queues no duplicates. Icons are held by agent 3's `Apps` model. A Running card's snapshot is kept at most 320dp wide (`Switcher.Task.thumbnail(maxW)`: the low-resolution snapshot of a top-screen task is half of 1920 pixels, about 2 MB, for a 264dp card). The hero's screenshot is not in that cache: it is decoded in RGB_565 and sampled down to at most the view's width by 320dp, so 1920 x 640 x 2 bytes = 2.4 MB at most on the Thor's top panel; the view holds the one shown and, while they crossfade, the one before (4.9 MB at worst), and recycles the rest. No WebView, no Compose, no AndroidX. |
| Few waits on the main thread | The library, covers, icons and snapshots are made on workers. Back to the game (B, Home, the Thor button), a Running card brought back or closed, the game's end check and the Running list read the task list and move tasks on threads of their own, and take the outcome on the main thread. Starting a game or an app from a card is still done on the main thread (its running task looked for, then `startActivity`), since the card's loading state follows from the result. |
| Fast start | It is compiled with `speed` (`PRODUCT_DEXPREOPT_SPEED_APPS`) and not shrunk (a few dozen classes). |

Target: idle PSS at most 150 MB for both panels together. **Not measured** (no device). On a device:
`adb shell dumpsys meminfo org.hypnos.launcher` after a minute at the home screen. Check for idle frames with
`adb shell dumpsys gfxinfo org.hypnos.launcher reset`, wait 10 s, run it again: the frame count should not move.

## Why the native core was dropped

The first version of this launcher was BananaOS's Buildroot menu (`ui/`, C++) built with the NDK, driven over JNI,
and drawn by its own software renderer into two surfaces. It compiled, but it was dropped when the owner asked for a
launcher "heavily inspired by the look of Android 17":

- The look. That menu draws its own fixed theme. Android 17's look is the system's: dynamic color, its type, its
  shapes and motion. Drawing those natively would mean redoing what the platform already provides in Java.
- Cost. A software renderer copies whole screens into `ANativeWindow`s. Android's views draw with the GPU through
  hwui, and draw nothing when nothing changes.
- The build. Soong would have to build `ui/` with its dependencies (FreeType, image decoders) for Android, and a
  prebuilt `.so` would have to be updated by hand. Plain Java builds from source with nothing extra.
- Safety. A crash in native code takes down HOME on both screens with no Java stack.

What was kept of it: the launch table format (`android/system/launch.conf`, its expansion rules ported to
`LaunchTable.java` with the same tests), the systems list (`buildroot/board/thor/systems.conf`), the card layout
(`settings.conf`, `playstats.tsv`, `media/box`) and the hypnos-hwd protocol. `ui/` itself is untouched.

## How a game starts

`Library` reads the systems list and the card's roms folders (depth 2 unless a system is flat; `media`, `images`,
`videos` and `manuals` are skipped), on a worker thread, together with the card's `settings.conf`. Each folder's
`media/box` is listed once, not looked up per game and extension, and covers match whatever the case of their names,
as the card's FAT does (`Library.names`, host-tested). The storage is picked again (and everything read again) when a
volume is mounted or removed, since the persistent launcher often starts before the card is mounted, and when
all-files access is granted after the first start. Games copied while the launcher runs (over USB, with a file
manager) are found when Home comes to the front again, and every 5 s while it shows no games: `Core.rescan` compares
the times of the folders the last read listed and of their `media/box` (two stats a folder, `Library.stamp`,
host-tested) and reads the library again only if one changed (a game or a cover). After a game only the play stats are
read again (`Core.played`, `Library.withStats`: the same games with new counters), unless a folder changed.
`LaunchTable` finds the system's entry (with a variant, if `settings.conf` sets one) and expands `%ROM%`, `%CORE%`,
`%ROMTEXT%` and `%ROMKEY:k%` (these two read no more than the file's first 64 KB). `Games.launch` builds the intent (its URI grants and flags) and starts it with
`ActivityOptions.setLaunchDisplayId` on the panel it was picked from. If the same game is still running it is resumed
instead. It then sends `GAME START <system> <perf>` (the system's `perf` from systems.conf, else `balanced`) to
hypnos-hwd and records the play in `playstats.tsv` (the play time, measured on the monotonic clock, is added when the
launcher comes back, and again for each stretch after the game is brought back with B, Home or its card, or past the
launcher from ThorMenu's switcher, seen as Home leaves the top screen with the game's task visible:
`Games.launcherLeft`; `PlayClock`, host-tested). The file is rewritten through a temporary that is synced to the card
before it replaces the old one, so a battery pulled mid-write never leaves it empty. When the launcher comes back and
the game's task is gone (closed from the Thor menu, quit from the emulator, killed), `Games.endCheck` sends `GAME
END`, so the clock profile returns to the menu's instead of staying at the game's (hwd keeps it across reboots).
The records and the GAME lines go out one at a time, in order, on one thread, so a game's `GAME END` never lands
after the next game's `GAME START`. Docked, the TV's games screen (`BottomActivity` on the TV) does all of this when
it comes back or goes out of view, since the top panel's Home stays hidden under the dark panel then; before, a game
played on the TV had no play time recorded and no `GAME END`. Unverified on device. The table is read from the APK's assets, then `/vendor/etc` and `/system_ext/etc` if present,
then `banana/launch.conf` on the card, with later entries winning.

A start that fails says why in a toast: no emulator set up for the system, the game's file gone (the library is
read again), the emulator not installed, or installed without a screen that takes the game. A game whose task is
gone when the launcher comes back within 5 s of the start (`Games.earlyExitCheck`: a refused ROM, a missing BIOS,
a crash) is reported as closed as it started, since the emulator may have said nothing. Unverified on device.

## Dock duties (`parity.md`)

- SECONDARY_HOME on the bottom screen and on an external display: `HypnosLauncherFrameworksOverlay` sets
  `config_secondaryHomePackage` to this package and `config_useSystemProvidedLauncherForSecondary` to true. It is
  installed only with HypnosLauncher (its `required`), so in Cocoon mode only Cocoon's overlay exists.
  `config_recentsComponentName` is not set: recents stay with the system.
- Games are launched on the display they were picked on.
- Stick lights: on focus change, `LEDS SCREEN <rrggbb>` with the focused card's average art color, at most every
  250 ms (a quicker move is sent when the 250 ms are up, so the lights end on the focused card; one thread
  sends them and keeps only the newest request). It follows the launcher's picture, not a game's. `LEDS FOLLOW` is
  ThorMenu's, since the launcher never changes brightness.
- The buttons: the pad's Home key is Android's HOME (the launcher comes forward; pressed again at Home, back to the
  game). B at Home's root goes back to the running game too, and does nothing without one (`Keys.back`, on the release
  of a press whose down no view took; on the bottom screen once its search is closed; the game comes back on the
  display it is on, so a TV's game stays on the TV). The Thor button (the AYN key, `KEY_F24`; hwd's `EVENT home`) is
  ThorMenu's: with ThorMenu installed the launcher neither takes the key nor subscribes to hwd, so one tap never both
  opens the menu and brings the launcher over the game. Only without ThorMenu does `ThorButton` act on it (a tap: the
  launcher, or back to the game); the pad's mode button does the same while the launcher has the focus. A press
  whose release hwd never sent (the daemon restarted mid-press) or that Android cancelled (the focus gone mid-press)
  is forgotten without a tap, so the next press still taps. A hold and
  APP_SWITCH are ThorMenu's. Unverified on device.
- `SUSPEND`/`RESUME` for the lights: **not done**. They are not sent by the launcher.

No SELinux change is needed: it runs as `platform_app` and talks to hypnos-hwd through the socket that
ThorMenu already uses (agent 5's policy).

## Permissions

The manifest asks for `MANAGE_EXTERNAL_STORAGE` (the card's roms; asked for at the first start),
`READ_EXTERNAL_STORAGE` (up to API 32), `QUERY_ALL_PACKAGES`, `REAL_GET_TASKS`, `START_TASKS_FROM_RECENTS`,
`REORDER_TASKS`, `REMOVE_TASKS`, `READ_FRAME_BUFFER` (task snapshots), `START_ACTIVITIES_FROM_BACKGROUND`,
`ACCESS_NETWORK_STATE` and `ACCESS_WIFI_STATE`. The platform certificate grants the signature ones. The privileged
ones are allowed in `privapp-permissions-org.hypnos.launcher.xml`. `NETWORK_SETTINGS` and
`CONTROL_DISPLAY_BRIGHTNESS` were removed, because the launcher changes neither.

## Not done or not checked

- Never built in a LineageOS 24 tree. The Soong module was checked by reading against Soong's sources (`assets` with
  a filegroup `path`, the manifest genrule, `runtime_resource_overlay`), not by running Soong.
- Never run. The hidden APIs reached by reflection (`ActivityTaskManager.startActivityFromRecents`, `removeTask`,
  task snapshots) may have moved in Android 17. They fail soft: the Running tab falls back to the label and icon.
- PSS, frame times and the start time have not been measured.
- Play time is followed from the launcher's side only: a stretch begins when the game starts or is brought back (by
  the launcher, or past it, seen when Home leaves the top screen) and ends when Home comes back (docked: the TV's
  games screen, for both). Time spent in another app opened over the game (Settings from the Thor menu) counts as
  play until Home comes back. Never checked against a device's own task events.
- The first-run hook (agent 8's `content://org.hypnos.firstrun`, method `state`) is not read yet. It is optional.
- The screenshots below are not from a device. See the next section.
- The new look has not been seen on a Thor: the hero tint's gradients on the real panels (banding), the sizes at
  arm's length and on a TV, and frame times with the two extra full-width gradient passes are all unmeasured.
- The motion has been seen only in the host film. On a device: whether the boot animation's system properties are
  readable from `platform_app` (if not, the entrance waits for `sys.boot_completed`, or 8 s), that the entrance
  follows the boot animation's fade without a gap or overlap, the cost of a 180-point Path per morphing shape, and
  whether `onStop` comes soon enough after a game starts to end the loading indicator. A Running card closed, or
  apps filtered by the search, still leave or arrive without motion.
- The screenshot backdrop has not run on a device: how long a decode takes from the card, the memory figures above
  (they are arithmetic, not a measurement), and the cost of its opacity rise, which draws the picture through 25
  clipped strips each frame it is shown or fading.

## Screenshots

`launcher-design-*.png` are made on a PC by `android/launcher/tests/preview.sh` with `PREVIEW_OUT` set. The
launcher's real `TopView` and `BottomView` (their `onDraw`, key handling and springs) are compiled against small
Java2D stand-ins for `android.graphics`, `android.view` and a few more (`tests/preview/shim`, never packaged), and a
driver (`tests/preview/org/hypnos/launcher/Preview.java`) presses keys and saves frames at the panels' sizes,
density 2. The palettes are the fallback (no wallpaper colors) and one made-up blue "system palette" read through
`Tokens.from`. The games and apps are made up and their pictures are generated. The font is Roboto from the PC, for
the renders only. Android's own text rendering and antialiasing differ: these are previews, not device screenshots.

With `PREVIEW_MEDIA=<dir>` the script renders a second set (`-media`) whose games come from a folder of your own
(`<dir>/<System>/<Title>.png` covers, `<Title>.snap.png` screenshots for the hero's backdrop and the running cards), to see the launcher with
a real collection. Such a folder, and anything rendered from it, stays outside the repository.

With `PREVIEW_FILM=<dir>` it renders the motion as a film: about 16 s at 60 fps as numbered PNGs of both screens
composed as the Thor is held (the top screen above the bottom one at their real sizes, a 24 px dark hinge between),
and a `screens.txt` with the sizes, positions, frame count and the entrance's first frame. The script: 12 frames of
black (the boot animation's end), the entrance, a rest, moves along "Jump back in", down and along two shelves, R1
to the dock and along it, back up; the bottom screen's grid, its Running tab and back; then a game chosen (the press
and the loading indicator for about 1.5 s). Only frames the views ask for are drawn, as on a device. It uses
`PREVIEW_MEDIA`'s games when set. No video is made, and the frames stay outside the repository.

The same script runs three checks without rendering: `onDraw` allocates 0 bytes per frame while the springs move and
asks for no frame once they settle; the contrast of every text and surface pair is 4.5:1 or more; and the focus
check: when the lists change under it (a reload reorders the games played last or adds their row, a task comes
forward or is closed, an app is uninstalled) the focus stays on its game, app or task, every key and the dock's
handle work with no games at all, and a tap opens an app while a long press pins it.

## Verified

- `android/launcher/tests/preview.sh`: both views allocate 0 bytes per frame over 920 frames each with their springs
  moving (counted under `-Xint`; a control run with an allocating text measure shows the count is not blind), ask
  for no frame while the entrance waits or once settled, and pass the contrast check. The measured frames include
  the entrance, screenshot backdrops arriving and crossfading, focus moves with the shrink of the card left and the
  dock's and drawer's circle-to-cookie morph, the tab crossfade, presses (the squeeze) and the loading indicator
  morphing and fading out.
- `android/launcher/tests/run.sh`: the launch-table checks ported from the C++ tests, library fixtures (the backdrop's `media/snap`, `media/title` and none among them), and the real
  `launch.conf` against the real `systems.conf` (55 systems). Then agent 3's model tests (`tests/java/run.sh`), then,
  if `ANDROID_JAR` is set, all sources compiled against `android.jar` (platform 37.2). All pass.
- The manifest was linked with aapt2 37. The overlay's names were checked against `android` with
  `tools/gaming-lineage/overlay-compile.sh`.
- `tools/gaming-lineage/validate/run.sh` (see `reports/launcher.md`).
