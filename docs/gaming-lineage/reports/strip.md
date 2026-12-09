# Report: minimizing the base system (agent 2)

## What was made

| Path | What |
|---|---|
| `android/product/gaming/strip.mk` | product fragment, inherited by `hypnos.mk` (wiring left to the integration agent). Sets the edition switch `HYPNOS_EDITION=lite\|full`, plus `HYPNOS_STRIP_AGGRESSIVE`, `HYPNOS_STRIP_EXTRAS` and `HYPNOS_OTA_URI`, and the property `ro.hypnos.edition` |
| `android/product/strip/Android.mk` | rewritten. Six override-only modules, one per switch, with a reason for every removed package |
| `android/product/strip/provision/` | `HypnosProvisionOverlay`, an RRO on SettingsProvider: `def_device_provisioned` and `def_user_setup_complete` are true |
| `android/product/strip/check-overrides.sh` | after a sync: lists override names no Android.bp/Android.mk defines |
| `docs/gaming-lineage/strip.md` | inventory with a KEEP/REMOVE/ASK-OWNER verdict for each package, dependencies, a RAM table, owner questions |

## Changes from the earlier strip

* **Fixed:** removing LineageSetupWizard does not restore Provision. `build/make/core/main.mk` collects overrides
  from the unfiltered list, and the wizard's own `overrides: ["Provision"]` still counts, so nothing would have
  marked the device set up (HOME and the notification shade stay in setup mode). `HypnosProvisionOverlay` fixes it.
* Newly removed: SecureElement (a persistent process; the Thor has no SE HAL), Launcher3Go, Launcher3Overlay,
  Launcher3ResCommon, DualScreenLauncher3ResCommon (RROs on the removed launcher), AudioFX (insurance).
* No longer removed, for parity: Jelly (a browser is needed for link intents), and calculator, clock, gallery and
  Canvas (now opt-in via `HYPNOS_STRIP_EXTRAS`; none runs at idle).
* Updater stays when `HYPNOS_OTA_URI` is set: `lineage.updater.uri`, HTTPS only, verified in Updater's source.
* New aggressive entries: cameraserver (a native daemon; the vendor framework matrix does not require it).
  CalendarProvider is now removed in lite only, because Google's calendar sync in full needs it.
* Full edition: MindTheGapps cinnamonbun, minus Velvet (the Google app) and AndroidAutoStub.

## Verified, and how

* Read in shallow lineage-24.0 clones: vendor/lineage config, build/make target/product and core
  (main.mk, product.mk, node_fns.mk), device/ayn/odin2thor, device/ayn/qcs8550-common (common.mk, vintf,
  proprietary-files), hardware/ayn, and the Android.bp files of Launcher3, SetupWizard, Telephony, Updater, NFC,
  frameworks/base packages and frameworks/av. Also read: AOSP SecureElement and build/release at
  android-17.0.0_r1, LineageOS's manifest, and MindTheGapps cinnamonbun.
* Every overridden name appears in an upstream PRODUCT_PACKAGES list in the Thor's chain, which LineageOS's
  enforce-product-packages-exist guarantees is a real module, or in its own Android.bp. check-overrides.sh was
  run against the extracted files.
* `gaming/strip.mk` was parsed with GNU make under every switch combination, with a stub inherit-product: it
  installs the right modules, sets the properties, and gives clear errors for a bad edition, an http OTA URI, or
  full without vendor/gapps. The test found and fixed one bug (an empty `ro.hypnos.edition`).
* `strip/Android.mk` was parsed with stub CLEAR_VARS/BUILD_PREBUILT: every module is uninstallable, none overrides
  itself, no name is listed twice. The overlay XML is well-formed.

## Unverified

* Nothing was built or booted. The override-module pattern has not been built on lineage-24.0.
* That the RRO's SettingsProvider defaults reach the first-boot database. This is expected (DatabaseHelper loads
  them, and static /product RROs are in place before), but it has not been seen working.
* That MindTheGapps cinnamonbun matches lineage-24.0's platform, and how Google's SetupWizard behaves on an
  already-provisioned device.
* Every RAM figure. They are estimates and have to be measured on a Thor.

## Open risks and hand-offs

* **Recents:** without Launcher3QuickStep, Android 17 has no recents UI (SystemUI has no RecentsActivity). App
  switching must come from Cocoon or the Thor menu (agents 3/4), e.g. by pointing `config_recentsComponentName`
  at it.
* **Ordering:** plain switches (`TARGET_EXCLUDES_AUDIOFX`, `PRODUCT_NO_*`) set in hypnos.mk or a fragment are
  read after the upstream makefiles that test them (inherit-product is deferred, depth-first). hypnos.mk's
  `TARGET_EXCLUDES_AUDIOFX` line does nothing.
* **Manifest:** add MindTheGapps (`vendor/gapps`, branch cinnamonbun). For full builds, set `WITH_GMS=true` in
  the environment.
* hypnos.mk should inherit `gaming/strip.mk`; its own `HypnosStrip` / `HypnosStripAggressive` lines then become
  redundant. docs/THOR-LINEAGE.md still describes the two-module strip.
* QTI vendor daemons that may be idle weight on a modem-less device (mmid/factory HAL, diag-router, qmipriod) can't
  be removed from a product makefile. That is future work, which needs the vendor tree or an init override and a
  Thor to test on.

## Needs the owner's PC or a Thor

A full build (confirms the override pattern, the RRO and the MindTheGapps integration). A first boot, to see that
it lands set up in Cocoon. `dumpsys meminfo` at idle on stock vs lite vs lite+aggressive vs full, to replace the
estimates. And the ASK-OWNER list in strip.md: first-run wizard, OTA feed, extras, EQ/printing/accent colours,
Seedvault, which Google apps to keep.

## Follow-up (second round)

* `docs/gaming-lineage/vendor-services.md`: every vendor init service in TheMuppets' qcs8550-common and odin2thor blobs
  and the device tree's init scripts, checked against the blob list: what starts on every boot, what it does, and
  KEEP/STOP. Result: almost no modem baggage actually runs. The modem services are either `disabled` or not shipped.
* `android/product/strip/vendor/`: opt-in `HYPNOS_STRIP_VENDOR=true` installs `/product/etc/init/
  init.hypnos.strip-vendor.rc`, which stops `vendor.diag-router` at `sys.boot_completed`. Why a /product script
  may do this is cited from system/core init (no subcontext for /product, `stop` is never subcontexted) and
  system/sepolicy (`allow init domain:process sigkill`). Expected gain: a few MB at most.
* `HypnosProvisionOverlay` was compiled and linked with aapt2 (agent 6's overlay-compile.sh). Its two names were
  checked against a stand-in SettingsProvider APK built from lineage-24.0's res/values. A deliberate misspelling
  is caught.
* The Android.bp files were parsed with agent 10's bpcheck (Blueprint's parser): they parse and are formatted the way
  bpfmt would print them. Both makefiles pass mk.py's continuation check. The `strip.mk` switch matrix was re-run
  with `HYPNOS_STRIP_VENDOR`.
* `docs/THOR-LINEAGE.md`: the strip section, build switches, first boot and updates, and Memory section are
  updated. The Thor *does* have zram: the vendor `init.kernel.post_boot.sh` sets half the RAM, capped at 4 GB, at
  `sys.boot_completed`, with swappiness 100. Links to `docs/gaming-lineage/` are added.
* Unverified: that the rc file passes host_init_verifier in a real build, and that stopping diag-router has no
  side effect on a Thor.
