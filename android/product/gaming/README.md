# android/product/gaming: the gaming product's fragments

`lineage_banana_thor` is LineageOS's own Thor product (`device/ayn/odin2thor/lineage_odin2thor.mk`) on LineageOS's
mini wifi-only tablet base, plus `android/product/banana.mk`. `banana.mk` holds what the whole product depends on
(Cocoon as the only launcher, `banana-hwd`, the emulators, the `BANANA_EDITION` switch) and then inherits one
fragment per area from this directory, always in this order:

| # | Fragment | Area |
|---|----------|------|
| 1 | `cocoon.mk` | Cocoon, the only launcher: the `Cocoon` module's companions, default HOME, second-screen HOME |
| 2 | `strip.mk` | What is removed from the LineageOS base (override modules), the lite/full edition package sets |
| 3 | `home-boot.mk` | Boot straight into Cocoon, the Home key on both screens, immersive and rotation defaults |
| 4 | `thormenu.mk` | The Thor button menu (AYN's quick menu): in-game, back to play; its Quick Settings tiles |
| 5 | `parity.mk` | Every capability of the stock Thor: controller, sticks, fan, lights, both screens, docking |
| 6 | `perf.mk` | Performance profiles (Max / Normal / Power save) and their backends, memory tuning |
| 7 | `gamemode.mk` | What changes while a game runs; emulator and RetroArch defaults, storage access for ROMs |
| 8 | `bench.mk` | On-device measurement tools for the stock-versus-ours release criteria |

Each file's header names its area. The area that owns a fragment is the only one that edits it.

## Rules for a fragment

- It is a **product makefile**: `PRODUCT_*` assignments, `$(call inherit-product, ...)` and conditionals. It is
  inherited with `inherit-product`, so it must exist (the build stops on a missing fragment).
- **Packages**: `PRODUCT_PACKAGES += <module>` where the module is defined in this repository (`android/...`) or
  in a repository the manifest (`android/manifest/banana.xml`) or LineageOS's own manifest syncs. If the module
  lives in a Soong namespace (an `Android.bp` with `soong_namespace {}`), add the directory to
  `PRODUCT_SOONG_NAMESPACES` too.
- **Removals** never filter `PRODUCT_PACKAGES` (it cannot shrink across inherited products); they go through the
  override modules in `android/product/strip/` and are owned by `strip.mk`.
- **Properties**: two layers assigning the same property in the same partition with `=` and different values is a
  build error (`found duplicate sysprop assignments`, `build/make/tools/post_process_props.py`). Use `prop?=value`
  for a default another layer may override, and never set in a fragment what an earlier one sets.
- **Read order is not line order.** The build reads a product makefile in full, then the files it inherits,
  depth-first, each once, **alphabetically by path** (`build/make/core/node_fns.mk`, `_import-node` and
  `get-inherited-nodes`); only the `PRODUCT_*` lists are assembled in `inherit-product` line order. So the
  fragments are read as bench, cocoon, gamemode, home-boot, parity, perf, strip, thormenu, all after `banana.mk`
  (they all see `BANANA_EDITION`), but a plain variable set in one fragment is not reliably seen by another, and
  `device/ayn/*` and `build/make/*` are read before `vendor/banana/*`. Switches that steer LineageOS's, AOSP's or
  the device's makefiles (`TARGET_EXCLUDES_*`, `WITH_*`, ...) go in `lineage_banana_thor.mk` itself; ask for them
  there.
- **Editions**: `BANANA_EDITION` is `lite` (default: no Google apps; the build every measurement is taken on) or
  `full` (adds Google apps for parity with the stock Thor's Play Store). Test it with `ifeq ($(BANANA_EDITION),full)`.
- Every package, removal and property gets a one-line reason next to it.

## Checking without a LineageOS tree

`tools/gaming-lineage/check-product.sh` follows the product's inherit chain through a directory of shallow clones
(or a real checkout). It reports missing makefiles, modules our files add that nothing defines, modules in a Soong
namespace the product doesn't list, our own modules whose source files are missing, clashing property assignments,
drift from `lineage_odin2thor.mk`, and manifest pins that differ from the clones. It is a cheap stand-in for
`lunch`, not a replacement: it does not run Kati or Soong.
