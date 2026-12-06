# BananaLauncher: the gaming ROM's own launcher

`android/launcher`, package `org.bananaos.launcher`. HOME on the top screen (`.HomeActivity`, display 0, 1920x1080),
SECONDARY_HOME on the bottom screen (`.BottomActivity`, display 1, 1240x1080) and on a TV when one is plugged in.
Plain Java views drawn in the style of Android 17 (Material 3 Expressive). There is no native code and there are no
libraries. It is built from source by Soong (`android/launcher/Android.bp`), and the same sources build with Gradle
for a sideloaded copy.

**State: compiled and tested on a PC, never built in a LineageOS tree, never run on a Thor or any Android device.**
The checks that were made are listed under "Verified" below.

## Switch

`BANANA_LAUNCHER` in `lineage_banana_thor.mk` (`?= banana`, the default) picks it. `android/product/gaming/launcher.mk`
installs `BananaLauncher`, its privapp xml and `BananaLauncherFrameworksOverlay`, and compiles it with `speed`.
`BANANA_LAUNCHER=cocoon` installs Cocoon instead (`cocoon.md`); then nothing of BananaLauncher is built.
`perf.mk`'s speed-compiled app list follows the same switch. The product needs nothing more than that one line.

## Look

Both screens are dark by default and take their colors from the system's dynamic palettes
(`android.R.color.system_*_dark`, API 34 and later: the wallpaper's or the theme's seed). `Tokens.java` maps them to the
Material 3 roles: primary, on-primary, primary/secondary/tertiary containers, surface and the five surface-container
levels, on-surface, on-surface-variant, outline. On a PC, or with no palette, a fixed fallback with a banana-yellow
primary is used.

- Shapes: 28dp containers, full pills for buttons, tabs and the search field. Cards are 16dp and grow to 28dp when
  focused (the expressive "shape morph").
- Type: one scale (display, headline, title, label, body) in the system font.
- Motion: springs, not curves. Spatial specs fast {damping 0.6, stiffness 800}, default {0.8, 380}, slow {0.8, 200};
  effects specs are critically damped. The developer option "animator duration scale" is respected. At 0 nothing
  animates, and at 2x the motion is twice as slow.
- Focus: a 3dp primary ring with a 3dp gap, plus a 1.06x scale. The ring springs from card to card. It is the same
  for gamepad and touch (a tap moves it, then opens).

### Top screen (HomeActivity, `TopView`)

- A header with the time and date on the left and a status pill on the right (battery, Wi-Fi).
- "Jump back in": the most recently played games as large 16:9 cards with the art, the title and the system on a
  scrim strip.
- One shelf per system that has games: 3:4 box-art cards. A card without art gets a tonal plate (primary, secondary or
  tertiary container) with its title.
- A dock of pinned apps at the bottom, in a pill. Defaults: Settings, Files, the camera (Aperture or Camera2),
  music, the store and RetroArch, whichever are installed, at most six. X or a long press on an app in the bottom
  screen's Apps grid pins or unpins it.
- Keys: the D-pad moves (the left stick too, through the framework's joystick-to-D-pad translation), L1/R1 jump a
  row, A opens. Touch: tap, and swipe a shelf sideways or the page up and down.

### Bottom screen (BottomActivity, `BottomView`)

- A button group with two tabs, Apps and Running, and the time and battery.
- Apps: a search pill on top (Y, or a tap, opens the keyboard) and an alphabetical grid of round icons, five per row.
- Running: one card per task with its snapshot, label and a close button. X closes, and "Close all" is at the end.
  A on a card brings the task back on the display it was on. The list is polled every 3 s, but only while the tab is
  visible.
- L1/R1 switch the tabs.
- On a TV (display aspect above 1.5) BottomActivity shows the top screen's layout instead.

## Performance

| Rule | How it is met |
|---|---|
| No allocation per frame | `onDraw` uses only fields: cached `Paint`, `Path` and `RectF`. Titles are cut to width once and cached on the `Tile` (`cut`/`cutFor`). The clock, battery percentage and tab labels are strings built when they change, not when drawn. Springs are plain floats. |
| Nothing drawn at idle | `postInvalidateOnAnimation()` is called only while a spring moves. In the host render the springs settle in 7 to 42 frames, then no frame is asked for. The clock changes on `TIME_TICK`, once a minute. |
| No work at idle | There is no timer except the Running tab's 3 s poll, and that only while the tab is shown. Status comes from broadcasts and a network callback. |
| Bounded memory | Covers are decoded with `inSampleSize` to the card size, on one background-priority thread, into a 24 MB `LruCache`. Icons are held by agent 3's `Apps` model. No WebView, no Compose, no AndroidX. |
| Fast start | It is compiled with `speed` (`PRODUCT_DEXPREOPT_SPEED_APPS`) and not shrunk (a few dozen classes). |

Target: idle PSS at most 150 MB for both panels together. **Not measured** (no device). On a device:
`adb shell dumpsys meminfo org.bananaos.launcher` after a minute at the home screen. Check for idle frames with
`adb shell dumpsys gfxinfo org.bananaos.launcher reset`, wait 10 s, run it again: the frame count should not move.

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
(`settings.conf`, `playstats.tsv`, `media/box`) and the banana-hwd protocol. `ui/` itself is untouched.

## How a game starts

`Library` reads the systems list and the card's roms folders (depth 2 unless a system is flat; `media`, `images`,
`videos` and `manuals` are skipped). `LaunchTable` finds the system's entry (with a variant, if `settings.conf` sets
one) and expands `%ROM%`, `%CORE%`, `%ROMTEXT%` and `%ROMKEY:k%`. `Games.launch` builds the intent (its URI grants and
flags) and starts it with `ActivityOptions.setLaunchDisplayId` on the panel it was picked from. If the same game is
still running it is resumed instead. It then sends `GAME START <package>` to banana-hwd and records the play in
`playstats.tsv` (the play time is added when the launcher comes back). The table is read from the APK's assets,
then `/vendor/etc` and `/system_ext/etc` if present, then `banana/launch.conf` on the card, with later entries
winning.

## Dock duties (`parity.md`)

- SECONDARY_HOME on the bottom screen and on an external display: `BananaLauncherFrameworksOverlay` sets
  `config_secondaryHomePackage` to this package and `config_useSystemProvidedLauncherForSecondary` to true. It is
  installed only with BananaLauncher (its `required`), so in Cocoon mode only Cocoon's overlay exists.
  `config_recentsComponentName` is not set: recents stay with the system.
- Games are launched on the display they were picked on.
- Stick lights: on focus change, `LEDS SCREEN <rrggbb>` with the focused card's average art color, at most every
  250 ms. It follows the launcher's picture, not a game's. `LEDS FOLLOW` is ThorMenu's, since the launcher never
  changes brightness.
- The Home key: a tap brings the launcher back (`HomeButton`). A hold and APP_SWITCH are ThorMenu's.
- `SUSPEND`/`RESUME` for the lights: **not done**. They are not sent by the launcher.

No SELinux change is needed: it runs as `platform_app` and talks to banana-hwd through the socket that
ThorMenu already uses (agent 5's policy).

## Permissions

The manifest asks for `MANAGE_EXTERNAL_STORAGE` (the card's roms; asked for at the first start),
`READ_EXTERNAL_STORAGE` (up to API 32), `QUERY_ALL_PACKAGES`, `REAL_GET_TASKS`, `START_TASKS_FROM_RECENTS`,
`REORDER_TASKS`, `REMOVE_TASKS`, `READ_FRAME_BUFFER` (task snapshots), `START_ACTIVITIES_FROM_BACKGROUND`,
`ACCESS_NETWORK_STATE` and `ACCESS_WIFI_STATE`. The platform certificate grants the signature ones. The privileged
ones are allowed in `privapp-permissions-org.bananaos.launcher.xml`. `NETWORK_SETTINGS` and
`CONTROL_DISPLAY_BRIGHTNESS` were removed, because the launcher changes neither.

## Not done or not checked

- Never built in a LineageOS 24 tree. The Soong module was checked by reading against Soong's sources (`assets` with
  a filegroup `path`, the manifest genrule, `runtime_resource_overlay`), not by running Soong.
- Never run. The hidden APIs reached by reflection (`ActivityTaskManager.startActivityFromRecents`, `removeTask`,
  task snapshots) may have moved in Android 17. They fail soft: the Running tab falls back to the label and icon.
- PSS, frame times and the start time have not been measured.
- The first-run hook (agent 8's `content://org.bananaos.firstrun`, method `state`) is not read yet. It is optional.
- The screenshots below are not from a device. See the next section.

## Screenshots

`launcher17-top.png`, `-top-focus.png`, `-top-motion.png`, `-bottom-apps.png` and `-bottom-running.png` were made
on a PC. The launcher's real `TopView` and `BottomView` `onDraw` code was run on small Java2D stand-ins for
`android.graphics` (Canvas, Paint, Path, Bitmap), with the fallback palette (no wallpaper colors), density 2 and
made-up games and apps with generated art. Android's own text rendering and antialiasing differ. The stand-ins are
not in the repository.

## Verified

- `android/launcher/tests/run.sh`: the launch-table checks ported from the C++ tests, library fixtures, and the real
  `launch.conf` against the real `systems.conf` (55 systems). Then agent 3's model tests (`tests/java/run.sh`), then,
  if `ANDROID_JAR` is set, all sources compiled against `android.jar` (platform 37.2). All pass.
- The manifest was linked with aapt2 37. The overlay's names were checked against `android` with
  `tools/gaming-lineage/overlay-compile.sh`.
- `tools/gaming-lineage/validate/run.sh` (see `reports/launcher.md`).
