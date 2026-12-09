# Releasing the gaming LineageOS for the AYN Thor

This page decides when a build from [BUILD.md](BUILD.md) may be called a release, and how it is flashed, updated and
taken back off the Thor. It does not repeat other pages. It links to:
- [BUILD.md](BUILD.md) for building and signing
- [release-criteria.md](release-criteria.md) for the measured targets and the bench harness
- [THOR-LINEAGE.md](../THOR-LINEAGE.md) for background, risks and the LineageOS pins

**Status.** No release has been made. Nothing on this page has been run on a Thor. Everything about the device
(fastboot behaviour, the stock image, partition names) comes from LineageOS's odin2thor wiki data and community
guides, and is marked where it is unverified.

## Contents

1. [Versioning](#1-versioning)
2. [The release checklist](#2-the-release-checklist)
3. [Flashing (first install)](#3-flashing-first-install)
4. [Updating](#4-updating)
5. [Going back to AYN's stock Android 13](#5-going-back-to-ayns-stock-android-13)
6. [Editions and what may be published](#6-editions-and-what-may-be-published)

## 1. Versioning

- **The version** is the content of `VERSION` at the repository root, the same number HypnOS uses everywhere,
  for example `0.5.3.4`. Bump it in the release commit. Never reuse a number for a different build.
- **Tag** the release commit `thor-lineage-v<VERSION>`, for example `thor-lineage-v0.5.3.4`.
- **Pin the tree.** For a reproducible release, the release build must not use `revision="main"` for
  `vendor/hypnos`:
  - Set the `vendor/hypnos` project in `android/manifest/hypnos.xml` to `revision="refs/tags/thor-lineage-v<VERSION>"`, on a release branch or in your local copy in `.repo/local_manifests/`.
  - Every other project in that file is already pinned to a commit.
  - With `build-rom.sh`'s default `--hypnos-from local`, check out the tag in your clone instead.
- **The zip name** is `hypnos-thor-lineage-<VERSION>-lite.zip`. It comes from BUILD.md section 6 and has
  a `.sha256` next to it. The LineageOS name inside the zip (`lineage-24.0-<date>-UNOFFICIAL-hypnos_thor`) stays as
  the build made it.
- **Record** these in the release notes:
  - the LineageOS pins as synced: `repo manifest -r -o pinned.xml` in the tree
  - the build fingerprint: `ro.build.fingerprint`, as shown by the bench's `meta.json`

## 2. The release checklist

A build is a release only when every box is ticked. Keep the evidence (logs, the bench report) with the release.

**Source**
- [ ] `tools/gaming-lineage/validate/run.sh` passes on the tagged commit, and the GitHub Actions run of
      `.github/workflows/gaming-lineage.yml` for that commit is green. No new WARNs are left unexplained.
- [ ] `git grep` finds no `TODO(release)` and no test or debug switch left on in `android/product/`.
- [ ] `VERSION` is bumped. The tag is made. `hypnos.xml` (or your local copy) pins `vendor/hypnos` to the tag.

**Build**
- [ ] It is built from a clean `out/` (`m installclean` at least) after `repo sync` to the pins.
- [ ] Its edition is **lite** (`HYPNOS_EDITION` unset or `lite`). See [section 6](#6-editions-and-what-may-be-published).
- [ ] It is signed with **your own** release keys (BUILD.md section 4). Check this two ways:
  - LineageOS's `check_keys.py` reports no test-key-signed APK or APEX.
  - `unzip -p <zip> META-INF/com/android/otacert | openssl x509 -noout -subject` shows your subject, not
    Android's test key (`CN=Android, ... emailAddress=android@android.com`).
- [ ] The user build has no SELinux denials for our domains. On the Thor: `adb shell dmesg | grep 'avc: denied'` (or
      `logcat -b events | grep avc`) after a boot, a game session, a dock and undock, and the Thor menu.
      `getenforce` says `Enforcing`.

**Measured against stock, on the same Thor** ([release-criteria.md](release-criteria.md))
- [ ] Use the stock run of the same Thor (same RAM variant, same games and profiles) and ours on the lite edition.
- [ ] `bench report --stock ... --ours ...` exits **0 (PASS)**: every RAM, timing and frame-pacing limit holds.
      INCOMPLETE (exit 2) is not a release: settle what its verdict section lists (open parity rows, a limit with
      no data, `--quick` runs, mixed or identical builds, two RAM variants) and report again.
- [ ] Feature parity: every `parity` row of `tools/gaming-lineage/bench/parity.tsv` that passes on stock passes on
      ours (release-criteria.md, "The parity checklist"). The rows marked "confirm" have been settled on the stock
      Thor and corrected.
- [ ] Publish `release-report.md` / `.html` with the release. Name the goals that were not met.

**By hand on the Thor (no harness covers these)**
- [ ] First install by the steps of [section 3](#3-flashing-first-install). It boots to the launcher on both panels
      with no setup wizard.
- [ ] An update by sideload from the *previous* release keeps data (section 4).
- [ ] Charging, sleep and wake, dock (DisplayPort), both panels' touch, the pad and sticks, the stick lights, the fan,
      Wi-Fi, Bluetooth controllers, an exFAT card, and audio on speakers and headphones all work.

**Publish**
- [ ] Publish the zip, its `.sha256`, the boot stack (`boot.img dtbo.img vbmeta.img vendor_boot.img recovery.img`
      and `SHA256SUMS`), the bench report and the release notes. Release notes cover:
  - the changes
  - the known issues
  - the LineageOS pin date
  - the stock firmware version the install was tested over
- [ ] Back up the release keys (BUILD.md section 4) in two places. Without them, the next release cannot
      update this one without a wipe.

## 3. Flashing (first install)

These are LineageOS's odin2thor steps, as [THOR-LINEAGE.md, Flashing](../THOR-LINEAGE.md#flashing) gives them.
They are summarised here so the release notes can link one page:

1. **Start on stock Android 13**, with AYN's latest update. LineageOS's device data for odin2thor asks for firmware
   from Android 13. The zip writes its own firmware images, but the first install expects stock underneath.
2. **Back up first:**
   - your data
   - all partitions (see [section 5](#5-going-back-to-ayns-stock-android-13), "Before the first flash")
3. **Check the bootloader:**
   - Enter fastboot: power off, then hold **Volume Down + Power**.
   - Run `fastboot getvar unlocked`. If it says `no`, run `fastboot flashing unlock`. This **erases the Thor**.
4. **Flash the boot stack** from the release:
   ```
   fastboot flash boot boot.img
   fastboot flash dtbo dtbo.img
   fastboot flash vbmeta vbmeta.img
   fastboot flash vendor_boot vendor_boot.img
   fastboot reboot bootloader
   fastboot flash recovery recovery.img
   ```
5. **Recovery:** choose *Recovery Mode*, then *Factory reset* › *Format data / factory reset*.
6. **Install:** *Apply update* › *Apply from ADB*, then:
   ```
   sha256sum -c hypnos-thor-lineage-<VERSION>-lite.zip.sha256
   adb sideload hypnos-thor-lineage-<VERSION>-lite.zip
   ```
7. **Reboot.** The first boot takes several minutes.

Root (Magisk) is not part of a release and is off by default. BUILD.md, "Optional: root", explains how the owner can
add it to their own device.

## 4. Updating

- **The method.** Sideload the new release's zip from the recovery (*Apply update* › *Apply from ADB*). Do not format.
- **Keys.** It works only if both builds are signed with the same keys. The recovery checks the zip against the keys
  it was built with. A build with other keys needs the first-install path, including the format.
- **Downgrading.** Going back to an older release is not supported without a format. Android refuses data from a
  newer build.
- **Over-the-air updates.** These exist only when the build sets `HYPNOS_OTA_URI`. Otherwise LineageOS's Updater is
  removed (THOR-LINEAGE.md, Flashing).

## 5. Going back to AYN's stock Android 13

**No official AYN image was found.** No QFIL/EDL firehose for the Thor was found either. The way back therefore rests
on a backup you make yourself, or on a community copy of AYN's update. Read all of this before the first flash.

### Before the first flash: dump every partition

- **The dump.** Stock Thor firmware has *Run script as root* in its settings, which a community root guide
  describes (unverified). With it, a script can copy each partition from `/dev/block/by-name/` to the SD card with
  `dd`.
- **What to dump.** At least both slots of `boot`, `dtbo`, `vbmeta`, `vbmeta_system`, `vendor_boot`, `init_boot` (if
  present), `recovery` (if present) and `super`. Also `persist`, `modemst1`, `modemst2`, `fsg` and `fsc`.
- **Unique to your unit.** `persist`, `modemst1`, `modemst2`, `fsg` and `fsc` hold your Thor's calibration and
  Wi-Fi/BT addresses, and no other copy exists. Keep them safe and never flash anyone else's.
- **Check it.** Note `getprop ro.build.fingerprint` and the `sha256sum` of each dump.

### Restoring

1. **From your own dump** (preferred). In fastboot, flash the boot stack back for the active slot. Flash `super`
   (or its logical partitions from `fastbootd`: `fastboot reboot fastboot`). Then format data from the stock
   recovery, or with `fastboot -w`.
2. **From AYN's update file.** A full OTA, `Thor_20251120_ota.zip` (about 1.8 GB), circulates in the XDA thread
   "Ayn thor rooting guide" (post #5): https://xdaforums.com/t/ayn-thor-rooting-guide.4767974/.
   - **Unverified.** Nobody here has checked it against AYN's servers. Verify any hash the thread gives before using
     it.
   - **Extract it.** Pull `payload.bin` out of the zip and unpack it with `payload-dumper-go`.
   - **Flash the boot stack.** In the bootloader, flash `boot`, `dtbo`, `vendor_boot`, `vbmeta` and the other
     non-logical images.
   - **Flash the logical partitions.** In `fastbootd`, flash `system`, `system_ext`, `product`, `vendor`, `odm` and
     the others the payload contains.
   - **Finish.** `fastboot -w`, then reboot.
3. **Do not flash bootloader-chain images by hand:** `xbl`, `xbl_config`, `abl`, `tz`, `hyp`, `devcfg`, `keymaster`
   and `uefi`.
   - **Why.** Without a firehose, a bad write there cannot be recovered.
   - **Not needed.** The LineageOS zip already wrote AYN's own firmware for those (they come from the stock
     release the device tree extracts), and stock's OTA expects the same.
   - **OpenABL.** If you use OpenABL, note that the LineageOS zip writes AYN's ABL back (THOR-LINEAGE.md, Risks).
4. **Relocking.** Only relock the bootloader (`fastboot flashing lock`) on a fully stock image, if at all. Locking
   over a non-stock image can leave the Thor unbootable.

## 6. Editions and what may be published

- **lite** (default) has no Google apps. It is the edition that is measured, released and published.
- **full** (`HYPNOS_EDITION=full`; `lineage_hypnos_thor.mk` derives `WITH_GMS=true` from it) adds Google Play through MindTheGapps
  (`android/manifest/hypnos-gapps.xml`, [strip.md](strip.md)). The owner builds it for their own device. **Never
  publish a full zip.** Google's apps are not ours to redistribute.
- **Measuring full.** Release-criteria targets for full are reported for information only. A release is judged on
  lite.
