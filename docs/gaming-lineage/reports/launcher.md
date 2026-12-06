# Report: BananaLauncher (agent 6)

The design is in [../launcher.md](../launcher.md). This report covers what was made, what was checked and how, and
what still needs a Thor. Agent 6 also did the memory and responsiveness tuning ([perf.md](perf.md)).

## What was made

- `android/launcher/`: BananaLauncher rewritten as plain Java views in the style of Android 17. Dynamic color
  roles, 28dp containers, pills, a spring-driven focus ring and shape morph, dark by default.
  - Top screen: "Jump back in", one shelf per system, and a dock of pinned apps.
  - Bottom screen: Apps (a search pill and an alphabetical grid of round icons) and Running (task cards with close
    and "Close all").
  - Gamepad and touch.
- The launch table and game library ported from C++ to Java (`LaunchTable`, `Library`, `Games`), with the same file
  formats on the card.
- Agent 3's apps and switcher models (`Apps`, `Switcher`, `Lru`, `TaskRules`) merged and wired in. Their tests run
  from `android/launcher/tests/run.sh`.
- Soong from source:
  - `android/launcher/Android.bp`: the app, the manifest genrule, the privapp xml and `BananaLauncherFrameworksOverlay`
    (SECONDARY_HOME).
  - Two filegroups in the root `Android.bp` that put the data files into the assets.
  - `android/product/gaming/launcher.mk` behind `BANANA_LAUNCHER=banana`.
  - `perf.mk`'s speed-compiled apps follow the switch.

### Removed, each for one reason

- The JNI core: `native/`, `Core`'s native methods, `Platform`, `ScreenView` and `QuickSheet`. The Android 17 look is
  drawn by the platform's views, and a software renderer in a `.so` would redraw whole screens and need a prebuilt or
  an NDK build in Soong (`launcher.md`, "Why the native core was dropped").
- `root/` and the default-permissions xml: they were only needed by the native core's shell tools.
- `tests/launch-test.cpp`, `tools-test.cpp` and `host/`: they tested the C++ code that is gone. The launch-table
  cases were ported to `tests/java/ModelTest.java`.
- `NETWORK_SETTINGS` and `CONTROL_DISPLAY_BRIGHTNESS` (privapp xml and manifest): the launcher changes neither
  (agent 10).

## Verified, and how

- `android/launcher/tests/run.sh` passes:
  - the launch-table checks;
  - the library fixtures;
  - the real `launch.conf` against the real `systems.conf` (55 systems);
  - agent 3's 28 checks;
  - a compile of all sources against `android.jar` from platform 37.2.
- The manifest links with aapt2 37. The overlay's resource names exist in `android` (`overlay-compile.sh`).
- `tools/gaming-lineage/validate/run.sh`:
  - names, xml, bp, props, overlays and initrc: 0 errors;
  - the launcher's tests pass;
  - remaining errors are outside the launcher's paths and listed below.
- No per-frame allocation in `onDraw` (by reading the code). Nothing is drawn at idle: in a host render the springs
  settle in 7 to 42 frames, then no further frame is requested.
- Screenshots (host renders, not a device): the real `onDraw` on Java2D stand-ins with the fallback palette. See
  `launcher.md`, "Screenshots".

## Not verified

- Never built with Soong or in a LineageOS 24 tree. Never run on any Android device.
- Idle PSS (target at most 150 MB for both panels), frame times and the start time have not been measured.
- The hidden APIs used by the Running tab (reflection) on Android 17.
- SECONDARY_HOME on the bottom panel and on a TV, the launch display of games, and `LEDS SCREEN`, all on a Thor.

## Open

- The first-run hook (agent 8's `content://org.bananaos.firstrun`, `state`) is optional and not read.
- `SUSPEND`/`RESUME` to banana-hwd for the lights are not sent (`parity.md` lists them).
- Validator errors outside the launcher, for their owners:
  - `android/homeboot/sepolicy/private/property_contexts:1` has a malformed context.
  - `tools/gaming-lineage/tests/test_check_product.py` fails (11 of 24). Every case first hits `gamemode.mk`'s
    `BANANA_EMULATORS` `$(error)`: `$(or $(BANANA_EMULATORS),core)` is apparently not evaluated by the checker's
    make reader (unconfirmed). The undefined `fsck.exfat`/`mkfs.exfat` errors come from the same file.
