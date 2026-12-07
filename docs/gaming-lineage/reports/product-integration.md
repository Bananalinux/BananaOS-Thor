# Product integration and manifest: report

Area: the gaming LineageOS product for the AYN Thor (`lineage_hypnos_thor`), its local manifests, the fragment
skeleton, and the host-side product checker. Nothing here was built, booted or measured: no LineageOS tree, no
Thor. Everything below was checked against shallow clones of the pinned repositories, on 2026-12-06.

## What was made

| Path | What |
|------|------|
| `android/manifest/hypnos.xml` | Every Thor tree re-pinned to its `lineage-24.0` tip of 2026-12-06; `vendor/hypnos` now syncs `JorreFog/BananaOS-Thor` |
| `android/manifest/hypnos-gapps.xml` | New, optional: MindTheGapps `vendor_gapps` (`cinnamonbun`, 68db0aa) for the full edition only |
| `android/product/lineage_hypnos_thor.mk` | The switches block before the inherits: lists every `HYPNOS_*` switch; full edition sets `WITH_GMS := true` |
| `android/product/hypnos.mk` | No launcher of its own: launcher.mk or cocoon.mk per `HYPNOS_LAUNCHER`; HypnosStrip lines and `ro.hypnos.edition` moved out (strip.mk owns removals); a dead `TARGET_EXCLUDES_AUDIOFX` removed; inherits the 8 gaming fragments, in literal lines |
| `android/product/gaming/{launcher,cocoon,strip,home-boot,thormenu,parity,perf,gamemode,bench}.mk` | Placeholders naming their area (strip, perf, home-boot now the owners'); the owners replace them |
| `android/product/gaming/README.md` | The fragment rules |
| `android/product/AndroidProducts.mk` | Comments: how the product is found, `breakfast` = `lunch lineage_hypnos_thor-cp2a-userdebug`, naming |
| `android/launcher/Android.bp` → `Android.bp.disabled` | HypnosLauncher, plus its two permission-xml modules, out of Soong's parse (README says how to re-enable) |
| `tools/gaming-lineage/fetch-clones.sh` | Lays out the manifest's pinned trees + build/make, vendor/lineage, hardware/qcom-caf/common as shallow, partly sparse clones (~160 MB) |
| `tools/gaming-lineage/check-product.sh`, `check_product.py` | The product checker, a stand-in for `lunch` |
| `tools/gaming-lineage/tests/test_check_product.py` | 17 tests on a fake tree, using the real product files |

## Pins (git ls-remote, then fetched by commit with fetch-clones.sh)

| Tree | Old pin (2026-11-14) | New pin | What moved |
|------|---------|---------|------------|
| device/ayn/odin2thor | 239aa70 | ebbd45d (2026-11-30) | inherits `hardware/ayn/overlay/dualscreen/dualscreen.mk`; no longer copies `mcuapp_firmware.txt`; sensor fixup removed; displays' brightness unlinked |
| device/ayn/qcs8550-common | de86751 | 9223cd8 (2026-11-22) | SSC sensors through `sensors.ayn`; no software Codec2; QTI BT audio policy module |
| hardware/ayn | 73eedc7 | 3f7b4c7 (2026-12-01) | dualscreen overlays, sensors sub-HAL, mcuapp txt generator |
| kernel/ayn/qcs8550 | 5646ff2 | 5646ff2 | unchanged |
| kernel/ayn/qcs8550-devicetrees | 9b2d195 | e6b822d (2026-12-06) | Thor speaker L/R swap |
| kernel/ayn/qcs8550-modules | efe02f6 | 263cce3 (2026-12-01) | hynitron touch fixes |
| kernel/ayn/common-modules | 8a706e5 | 1a6f0aa (2026-11-24) | moorechip-joystick: trigger/center defaults from dtsi, probe deferred until the 2nd panel |
| TheMuppets odin2thor | 556875d | 8577753 (2026-12-01) | ships `mcuapp_firmware.txt` itself; same stock firmware Thor.20260112.215904 |
| TheMuppets qcs8550-common | 00fa869 | 72d467d (2026-12-01) | follows the common tree |

**The pins must move together.** The new device tree needs hardware/ayn's dualscreen.mk (missing at the old
hardware pin: the build would stop) and relies on the new vendor tree for the MCU firmware note.

## Verified (how)

- Every manifest project exists at its pin and every inherit path resolves: `fetch-clones.sh` fetched each pinned
  commit; `check-product.sh` followed the product's whole inherit chain (55 makefiles, list in `-v` output) with
  one unresolved makefile, `frameworks/native/build/phone-xhdpi-6144-dalvik-heap.mk`, whose repository was not cloned.
- `lineage_hypnos_thor.mk`'s device lines match `lineage_odin2thor.mk` at ebbd45d (checker's device-line check).
- `vendor/lineage/config/common_mini_tablet_wifionly.mk` exists on lineage-24.0 (1696e9a) and chains
  `common_mobile_mini.mk` → `common_mobile.mk`, `tablet.mk`, `wifionly.mk`. The full variant adds Camelot, Etar,
  Profiles, Recorder, Seedvault, Twelve, AudioFX and the GoogleSansFlex font (`common_mobile_full.mk`).
- `TARGET_EXCLUDES_AUDIOFX` is read only in `common_mobile_full.mk`, so it was dead under mini.
- `build/make/core/board_config.mk` still has `-include vendor/extra/BoardConfigExtra.mk`, so the linkfile hook works.
- Products are found through `out/.module_paths/AndroidProducts.mk.list` (`build/make/core/product_config.mk`), so
  the depth of `vendor/hypnos/android/product` doesn't matter.
- Only `android/` holds Android.bp/Android.mk files in this repository, so syncing the whole repository to
  vendor/hypnos adds no stray modules.
- **Read order** (`build/make/core/node_fns.mk`): `_import-node` includes a file in full, then imports its
  inherited files sorted by `get-inherited-nodes` (`$(sort ...)`), depth-first, once each; only the PRODUCT_* values
  keep line order (`_expand-inherited-values`). The checker models this and shows the order
  (device/* < vendor/hypnos/* < vendor/lineage/*; fragments alphabetical).
- **Duplicate sysprops**: `build/make/tools/post_process_props.py` (`override_optional_props`) fails the build on
  two `=` assignments with different values unless `BUILD_BROKEN_DUP_SYSPROP`; LineageOS and the Thor trees don't set it.
- `HypnosLauncher` is the only module that referenced the launcher package; no sepolicy or init rc names it.
- `ro.lmk.kill_heaviest_task` exists in lmkd (AOSP `system/memory/lmkd` main, `lmkd.cpp`); not checked on LineageOS's branch.
- MindTheGapps `cinnamonbun` exists (ls-remote) and has `arm64/arm64-vendor.mk` (shallow treeless clone at 68db0aa).

Current checker result on the real clones, after merging the lead branch (agent 2's strip.mk, agent 6's perf.mk,
agent 8's home-boot.mk), for both launcher choices and with the aggressive/extras/bootanimation/perf switches on:
**1 error, the chosen HOME app is not installed** (`HypnosLauncher` for `HYPNOS_LAUNCHER=hypnos`, `Cocoon` for
`cocoon`), until agent 6's `launcher.mk` plus the from-source `android/launcher/Android.bp` and agent 3's `cocoon.mk`
are merged. Launcher3, Launcher3QuickStep and DualScreenLauncher3ResCommon are overridden by strip.mk's
HypnosStrip. No duplicate sysprops: `ro.hypnos.edition` is set only by strip.mk. Warnings: the 11 emulator APKs
not fetched.

## Sepolicy dirs are board variables; Soong must skip test fixtures (lead branch at 30b0aec)

- `PRODUCT_PRIVATE_SEPOLICY_DIRS` is a board variable on lineage-24.0: not declared in build/make
  core/product.mk, exported by core/soong_config.mk:249, listed in core/product_validation_checks.mk's
  known_board_variables. The home/boot property policy (android/homeboot/sepolicy/private) moved from
  gaming/home-boot.mk to android/product/BoardConfigHypnos.mk. No other fragment sets a sepolicy dir.
  check-product now fails on BOARD_*, *_SEPOLICY_DIRS or TARGET_KERNEL_* set in our product makefiles.
- The whole repository is synced to vendor/hypnos, so Soong parses every Android.bp in it, including agent 10's
  deliberately broken fixtures under tools/gaming-lineage/validate/tests/fixtures/. Added a `.find-ignore` there:
  soong_ui's finder prunes a directory holding it (build/soong ui/build/finder.go, pruneFiles, lineage-24.0
  e25cd8c). check-product prunes the same way.
- validate/run.sh (agent 10, offline cache): names, scripts, xml, bp, mk, props, overlays, aapt2, tests pass.
  initrc fails on hypnos-hwd.rc's DAC_OVERRIDE (hwd area). sepolicy fails on
  android/homeboot/sepolicy/private/property_contexts:1 "malformed context 'shown'": a validator bug, it takes the
  LAST field as the context, but property_contexts lines are `name context [exact|prefix] [type [values...]]`
  (`exact enum hidden shown` is valid). The homeboot dir also needs a `private repo android/homeboot/sepolicy/private`
  line in validate/sepolicy-dirs.txt so its type is compiled with the rest.

## navkeys.mk and Cocoon merged (lead branch at bfd1a3a)

- `gaming/navkeys.mk` (Cocoon area, launcher-neutral: nav bar without recents, long-press APP_SWITCH = last app):
  placeholder here, inherited by hypnos.mk after cocoon.mk; read order now bench, cocoon, gamemode, home-boot,
  launcher, navkeys, parity, perf, strip, thormenu.
- check-product treats a module with a top-level `enabled:` (Cocoon's `select(soong_config_variable(...))`) as
  guarded: a missing source of a guarded, uninstalled module is INFO, not a warning.
- Result on the clones: `HYPNOS_LAUNCHER=hypnos`: 1 error, HypnosLauncher not defined (agent 6's module not merged
  yet). `HYPNOS_LAUNCHER=cocoon`: cocoon.mk's own `$(error)` because `prebuilt/Cocoon.apk` isn't fetched (as
  designed); with `HYPNOS_COCOON_ALLOW_MISSING=true` 1 error, Cocoon not installed (expected without the APK).
  Warnings: 11 emulator APKs not fetched.

## Launcher choice (owner decision: Cocoon can't ship without a licence)

- `HYPNOS_LAUNCHER ?= hypnos` (hypnos or cocoon, anything else stops with an error) in `lineage_hypnos_thor.mk`.
- `hypnos.mk` no longer adds a launcher itself; it inherits `gaming/launcher.mk` (HypnOS's launcher, agent 6;
  placeholder here) and `gaming/cocoon.mk` (agent 3), each gated on the switch.
- `check-product.sh` requires exactly the chosen HOME module installed, errors if the other one is installed too,
  and still forbids the stock launchers unless overridden.
- `android/launcher/Android.bp.disabled` is left as is for agent 6 to replace.
- perf.mk's `HYPNOS_PERF_SPEED_APPS` default is still `Cocoon ThorMenu`; it should name `HypnosLauncher` (agent 6).

## After the merge

- `HYPNOS_EDITION` has one source, `gaming/strip.mk` (checks the value, sets `ro.hypnos.edition`, inherits
  vendor/gapps). `lineage_hypnos_thor.mk` lists every `HYPNOS_*` switch and only derives `WITH_GMS := true` for
  full, because `vendor/lineage/config/BoardConfigReservedSize.mk` reads it (without it /product keeps 1188036608
  bytes empty under Virtual A/B). strip.mk's header says so (it used to ask for WITH_GMS in the
  environment; build-rom.sh still exports it for the full edition, harmless).
- The aggressive strip: `HypnosStripAggressive` from strip.mk, `HypnosFrameworksOverlayAggressive` from hypnos.mk
  (both under `HYPNOS_STRIP_AGGRESSIVE=true`).
- Fragments test the edition with `ifeq ($(HYPNOS_EDITION),full)`: unset means lite, and nothing sets a default
  outside strip.mk.

## build-rom.sh: empty folder to a signed, flashable build

`tools/gaming-lineage/build-rom.sh` runs these steps in order: preflight, repo init lineage-24.0 --git-lfs, local
manifests (hypnos.xml; hypnos-gapps.xml for `--edition full`), sync with 3 tries, links, the LFS pointer check, the
APK fetch scripts, the release keys, `breakfast hypnos_thor` + `m bacon`, collecting the zip, boot, dtbo, vbmeta,
vendor_boot and recovery images with SHA256SUMS into `--dist`, and printing the flashing steps.

- Re-runs resume: each finished step leaves a stamp in `TOP/.hypnos-build` keyed by its inputs, and a re-run skips
  that step; `--force` runs every step again.
- By default vendor/hypnos is a symlink to this checkout, and the manifest's vendor/hypnos project is filtered out
  (`--hypnos-from github` keeps it).
- Keys follow the wiki's recommended path: the lineage-priv template copied to vendor/lineage-priv/keys, then
  `./keys.sh`. Upstream's `-include vendor/lineage-priv/keys/keys.mk` picks them up. They are backed up to `--keys`,
  restored from there, and a mismatch stops the build.
- keys.sh is non-interactive: make_key.sh deletes the password prompt with sed (read in LineageOS/scripts main,
  not run).
- `--dry-run` prints every command and writes nothing.
- `tools/gaming-lineage/tests/test-build-rom.sh`: 84 checks, all pass. They cover the dry-run output for 5 option
  sets, 15 bad-option cases (exit 2), `--help`, and stamp skip, `--force` and a changed key.
- After the merge, check_product evaluates `$(or)`/`$(and)` and knows external/exfatprogs (fsck.exfat,
  mkfs.exfat). 24/24 tests pass.

Unverified for build-rom.sh:
- no sync, build, signing or flash was run;
- the image names in `$OUT` for odin2thor (vendor_boot.img and recovery.img are assumed from the wiki's boot-stack
  list);
- whether the recovery accepts the owner-signed zip on a first install;
- whether flashing vbmeta needs `--disable-verity`/`--disable-verification` (the steps flash it as built);
- whether the 300 GB disk check is enough with ccache.

## Unverified

- No `lunch`/Kati/Soong run. The checker is a model: it doesn't evaluate `$(shell)`, Android.mk "required",
  override chains of overridden modules, or modules in repositories that weren't cloned (569 upstream modules
  are listed as INFO only).
- That `HYPNOS_EDITION` from the environment reaches Kati's product config (as `HYPNOS_STRIP_AGGRESSIVE` already
  assumed).
- That `WITH_GMS` set in the product makefile is seen by `BoardConfigReservedSize.mk` at board-config time (both run
  in the same Kati evaluation, as far as the build code read shows).
- That cinnamonbun is MindTheGapps' Android 17 branch: inferred from the dessert name (baklava = 16) and its
  2026-11-27 commit.

## Risks

- **Product naming.** `LINEAGE_BUILD` becomes `hypnos_thor`: the zip is `lineage-24.0-*-UNOFFICIAL-hypnos_thor.zip`,
  and `breakfast hypnos_thor` runs roomservice in dependencies-only mode, which looks for a project named
  `android_device_*_hypnos_thor`, finds none and only prints a notice (vendor/lineage/build/tools/roomservice.py).
  `vendor/lineage/build/envsetup.sh`'s `eat`/`dopush` compare the device's `ro.lineage.device` with
  `hypnos_thor`; where that property is set, and so what LineageOS's Updater asks its server for, was not found in
  the clones (unverified). `ro.product.device` stays odin2thor, from `PRODUCT_DEVICE`.
- **64-bit only.** `core_64_bit_only.mk` (LineageOS's choice for the Thor): no 32-bit zygote, so 32-bit-only APKs
  (older games and emulators) will not install. Turning it off costs a second zygote (~100-150 MB idle, against
  the RAM goal).
- **ships_fw.** TheMuppets' vendor tree puts abl, xbl, tz, modem... in `AB_OTA_PARTITIONS`: every install writes
  AYN's stock firmware of Thor.20260112.215904 on both slots (and removes OpenABL). LineageOS requires stock Android
  13 firmware underneath before the first install. The radio images are Git LFS: git-lfs must be installed before
  syncing.
- **Secondary-HOME overlay follows the launcher.** `android/product/overlay/HypnosFrameworks` sets
  `config_secondaryHomePackage` to one fixed package (`org.hypnos.launcher` when last read). With a launcher
  switch, the value must come from per-launcher overlays (one in launcher.mk, one in cocoon.mk), or the bottom
  screen's HOME is wrong for one of the two choices. Owners: the launcher and Cocoon areas.
- **Google SetupWizard** comes with MindTheGapps' full set; strip.mk's HypnosProvisionOverlay and
  `ro.setupwizard.mode=DISABLED` (hypnos.mk) should make it skip, which is unverified.
- **Prebuilt APKs**: Soong parses every Android.bp. A module whose APK isn't fetched can fail the parse even if not
  installed, so the emulator and Cocoon imports must be guarded by their areas.

## Needs the owner's PC / Thor

- A real sync (`repo init` lineage-24.0 + hypnos.xml, plus hypnos-gapps.xml for full) and `breakfast hypnos_thor`
  on a 300 GB / 32 GB machine; then `m bacon` for both editions.
- On a Thor: the chosen launcher (HypnosLauncher by default) as the default HOME on both screens, first boot without a wizard, adb on first boot.
