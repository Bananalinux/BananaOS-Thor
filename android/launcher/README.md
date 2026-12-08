# HypnosLauncher

The gaming LineageOS ROM's own launcher for the AYN Thor. Package `org.hypnos.launcher`:

- `.HomeActivity` is HOME on the top screen (display 0).
- `.BottomActivity` is SECONDARY_HOME on the bottom screen (display 1), and on a TV.

Plain Java views drawn in the style of Android 17 (Material 3 Expressive, dynamic color). There is no native code
and there are no libraries. Design, performance rules, permissions and what is not verified:
`docs/gaming-lineage/launcher.md`.

**State: compiled and tested on a PC, never built in a LineageOS tree, never run on a device.**

## Files

| Path | What |
|---|---|
| `Android.bp` | Soong: the app, the manifest genrule, the privapp xml, the frameworks overlay (`config_secondaryHomePackage`) |
| `../../Android.bp` | filegroups that put `systems.conf` and `launch.conf` at the top of the APK's assets |
| `build.gradle` | the same app with Gradle, for a sideloaded copy |
| `src/main/java/org/hypnos/launcher/` | `HomeActivity`/`TopView` (top; `GamePage`: the game page's facts, its Performance, Emulator and Hide, and the Recently added rule), `BottomActivity`/`BottomView` (bottom), `Tokens`/`Spring`/`Draw`/`Shapes`/`Entrance` (the look and its motion: springs, shape morphing, the entrance), `Core`/`Library`/`LaunchTable`/`Games`/`PlayClock`/`Art`/`RomProvider` (games; `RomProvider` hands a game's file to its emulator as a `content:` URI), `Apps`/`Switcher`/`Lru`/`TaskRules` (apps and running tasks), `Hwd`/`Status`/`Keys`/`ThorButton`, `App` (the process: starts `Core`) and `Tile` (one card as the views draw it) |
| `overlay/Frameworks/` | the runtime resource overlay on `android` |
| `privapp-permissions-org.hypnos.launcher.xml` | its privileged permissions |
| `tests/` | `run.sh`: the launch-table and library tests (`java/ModelTest.java`, the rescan's folder stamp among them), the apps, switcher, dock-pin and play-time tests (`java/run.sh`), and, with `ANDROID_JAR` set, a compile of every source. `preview.sh`: the two views on a PC through Java2D stand-ins (`preview/`): the per-frame allocation check, the focus check (a reload keeps the focus; covers asked for only near the view), the contrast check and, with `PREVIEW_OUT=<dir>`, preview PNGs; with `PREVIEW_FILM=<dir>`, the motion as 60 fps PNG frames of both screens |

## Building

In the ROM: `HYPNOS_LAUNCHER=hypnos` (the default in `lineage_hypnos_thor.mk`) installs it through
`android/product/gaming/launcher.mk`. With Gradle: `gradle assembleRelease` here (compileSdk 35); it copies the two
data files into its assets first.

## Testing

```
android/launcher/tests/run.sh
ANDROID_JAR=/path/to/android.jar android/launcher/tests/run.sh   # also compiles the app
android/launcher/tests/preview.sh                                # onDraw allocates nothing; focus; contrast
PREVIEW_OUT=/tmp/shots android/launcher/tests/preview.sh         # and renders the previews
PREVIEW_FILM=/tmp/film android/launcher/tests/preview.sh         # and renders the motion film (frames, screens.txt)
# (each script builds in a folder of its own, made with mktemp -d and removed at its end: runs can go side by side)
```
