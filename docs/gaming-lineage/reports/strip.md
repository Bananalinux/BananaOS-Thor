# Report: minimizing the base system (agent 2)

## What was made

| Path | What |
|---|---|
| `android/product/gaming/strip.mk` | product fragment, inherited by `banana.mk` (wiring left to the integration agent). Sets the edition switch `BANANA_EDITION=lite\|full`, plus `BANANA_STRIP_AGGRESSIVE`, `BANANA_STRIP_EXTRAS` and `BANANA_OTA_URI`, and the property `ro.banana.edition` |
| `android/product/strip/Android.mk` | rewritten. Six override-only modules, one per switch, with a reason for every removed package |
| `android/product/strip/provision/` | `BananaProvisionOverlay`, an RRO on SettingsProvider: `def_device_provisioned` and `def_user_setup_complete` are true |
| `android/product/strip/check-overrides.sh` | after a sync: lists override names no Android.bp/Android.mk defines |
| `docs/gaming-lineage/strip.md` | inventory with a KEEP/REMOVE/ASK-OWNER verdict for each package, dependencies, a RAM table, owner questions |

## Changes from the earlier strip

* **Fixed:** removing LineageSetupWizard does not restore Provision. `build/make/core/main.mk` collects overrides
  from the unfiltered list, and the wizard's own `overrides: ["Provision"]` still counts, so nothing would have
  marked the device set up (HOME and the notification shade stay in setup mode). `BananaProvisionOverlay` fixes it.
* Newly removed: SecureElement (a persistent process; the Thor has no SE HAL), Launcher3Go, Launcher3Overlay,
  Launcher3ResCommon, DualScreenLauncher3ResCommon (RROs on the removed launcher), AudioFX (insurance).
* No longer removed, for parity: Jelly (a browser is needed for link intents), and calculator, clock, gallery and
  Canvas (now opt-in via `BANANA_STRIP_EXTRAS`; none runs at idle).
* Updater stays when `BANANA_OTA_URI` is set: `lineage.updater.uri`, HTTPS only, verified in Updater's source.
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
  full without vendor/gapps. The test found and fixed one bug (an empty `ro.banana.edition`).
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
* **Ordering:** plain switches (`TARGET_EXCLUDES_AUDIOFX`, `PRODUCT_NO_*`) set in banana.mk or a fragment are
  read after the upstream makefiles that test them (inherit-product is deferred, depth-first). banana.mk's
  `TARGET_EXCLUDES_AUDIOFX` line does nothing.
* **Manifest:** add MindTheGapps (`vendor/gapps`, branch cinnamonbun). For full builds, set `WITH_GMS=true` in
  the environment.
* banana.mk should inherit `gaming/strip.mk`; its own `BananaStrip` / `BananaStripAggressive` lines then become
  redundant. docs/THOR-LINEAGE.md still describes the two-module strip.
* QTI vendor daemons that may be idle weight on a modem-less device (mmid/factory HAL, diag-router, qmipriod) can't
  be removed from a product makefile. That is future work, which needs the vendor tree or an init override and a
  Thor to test on.

## Needs the owner's PC or a Thor

A full build (confirms the override pattern, the RRO and the MindTheGapps integration). A first boot, to see that
it lands set up in Cocoon. `dumpsys meminfo` at idle on stock vs lite vs lite+aggressive vs full, to replace the
estimates. And the ASK-OWNER list in strip.md: first-run wizard, OTA feed, extras, EQ/printing/accent colours,
Seedvault, which Google apps to keep.
