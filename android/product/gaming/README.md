# android/product/gaming: the gaming product's fragments

`lineage_hypnos_thor` is LineageOS's own Thor product (`device/ayn/odin2thor/lineage_odin2thor.mk`) on LineageOS's
mini wifi-only tablet base, plus `android/product/hypnos.mk`. `hypnos.mk` holds what the whole product depends on
(`hypnos-hwd`, the emulators, the overlays, `ro.hypnos.*` properties) and then inherits one
fragment per area from this directory, always in this order:

| # | Fragment | Area |
|---|----------|------|
| 1a | `launcher.mk` | HypnOS's own launcher (`HypnosLauncher`), the default HOME on both screens, when `HYPNOS_LAUNCHER=hypnos` (default) |
| 1b | `cocoon.mk` | Cocoon as the HOME app when `HYPNOS_LAUNCHER=cocoon` (an option: not shipped by default, no licence) |
| 1c | `navkeys.mk` | Navigation keys for either launcher: a nav bar without the recents button, long-press APP_SWITCH = last app |
| 2 | `strip.mk` | What is removed from the LineageOS base (override modules), the lite/full edition package sets |
| 3 | `home-boot.mk` | Boot straight into the launcher, the Home key on both screens, immersive and rotation defaults |
| 4 | `thormenu.mk` | The Thor button menu (AYN's quick menu): in-game, back to play; its Quick Settings tiles |
| 5 | `parity.mk` | Every capability of the stock Thor: controller, sticks, fan, lights, both screens, docking |
| 6 | `perf.mk` | Memory and responsiveness tuning: zram compressor, lmkd, cached-process limit, pinned and speed-compiled apps (the clock profiles themselves are hypnos-hwd's `PERF SET`) |
| 7 | `gamemode.mk` | What changes while a game runs; emulator and RetroArch defaults, storage access for ROMs |
| 8 | `bench.mk` | On-device measurement tools for the stock-versus-ours release criteria |
| 9 | `branding.mk` | The HypnOS brand: the default wallpaper, which also makes the system colours violet |

Each file's header names its area. The area that owns a fragment is the only one that edits it.

## Rules for a fragment

- It is a **product makefile**: `PRODUCT_*` assignments, `$(call inherit-product, ...)` and conditionals. It is
  inherited with `inherit-product`, so it must exist (the build stops on a missing fragment).
- **Packages**: `PRODUCT_PACKAGES += <module>` where the module is defined in this repository (`android/...`) or
  in a repository the manifest (`android/manifest/hypnos.xml`) or LineageOS's own manifest syncs. If the module
  lives in a Soong namespace (an `Android.bp` with `soong_namespace {}`), add the directory to
  `PRODUCT_SOONG_NAMESPACES` too.
- **Removals** never filter `PRODUCT_PACKAGES` (it cannot shrink across inherited products); they go through the
  override modules in `android/product/strip/` and are owned by `strip.mk`, which also adds `HypnosStrip` (until it
  does, check-product.sh reports Launcher3QuickStep as installed).
- **Prebuilt APKs** fetched by a script (not kept in git) must be guarded so a tree without them still parses:
  Soong parses every Android.bp, installed or not. check-product.sh reports them as "APK not fetched".
- **Properties**: two layers assigning the same property in the same partition with `=` and different values is a
  build error (`found duplicate sysprop assignments`, `build/make/tools/post_process_props.py`). Use `prop?=value`
  for a default another layer may override, and never set in a fragment what an earlier one sets.
- **Fragments are independent.** No fragment reads a variable another fragment sets, and none relies on another
  having been read first. Reason: the build reads a product makefile in full, then the files it inherits,
  depth-first, each once, **alphabetically by path** (`build/make/core/node_fns.mk`, `_import-node` and
  `get-inherited-nodes`), not in `inherit-product` line order; only the `PRODUCT_*` lists are assembled in line
  order. The fragments are therefore read bench, cocoon, gamemode, home-boot, launcher, navkeys, parity, perf, strip,
  thormenu, after
  all of `hypnos.mk` and `lineage_hypnos_thor.mk`. Shared values are defined in `lineage_hypnos_thor.mk`.
- **Switches go in `lineage_hypnos_thor.mk`, before its inherits.** Anything that steers an inherited makefile
  (LineageOS's `TARGET_EXCLUDES_*`, `WITH_GMS`, `WITH_*`, a device or AOSP switch, and HypnOS's own
  `HYPNOS_*` switches are listed there) is set there: it is the only file read before every other one.
  Set in `hypnos.mk` or a fragment it is too late for `build/make/*` and `device/ayn/*`, which are read earlier. A
  fragment that needs a new switch asks for it there, with its reason.
- **Launcher**: `HYPNOS_LAUNCHER` (`hypnos` default, or `cocoon`) is set and checked in `lineage_hypnos_thor.mk`.
  `launcher.mk` adds its HOME app only for `hypnos`, `cocoon.mk` only for `cocoon`; nothing else adds a HOME
  activity. check-product.sh requires exactly the chosen one installed and the stock launchers overridden.
- **Editions**: `HYPNOS_EDITION` is `lite` (default: no Google apps; the build every measurement is taken on) or
  `full` (Google apps from MindTheGapps for parity with the stock Thor's Play Store). `strip.mk` is its one source:
  it checks the value, sets `ro.hypnos.edition`, stops if `vendor/gapps` is missing (the optional manifest
  `android/manifest/hypnos-gapps.xml` syncs it) and inherits `vendor/gapps/arm64/arm64-vendor.mk`.
  `lineage_hypnos_thor.mk` only derives LineageOS's `WITH_GMS := true` from it. Other fragments test it with
  `ifeq ($(HYPNOS_EDITION),full)` and never set it.
- Every package, removal and property gets a one-line reason next to it.

## Checking without a LineageOS tree

`tools/gaming-lineage/check-product.sh` follows the product's inherit chain through a directory of shallow clones
(or a real checkout). It reports missing makefiles, modules our files add that nothing defines, modules in a Soong
namespace the product doesn't list, our own modules whose source files are missing, clashing property assignments,
drift from `lineage_odin2thor.mk`, and manifest pins that differ from the clones. It is a cheap stand-in for
`lunch`, not a replacement: it does not run Kati or Soong.
