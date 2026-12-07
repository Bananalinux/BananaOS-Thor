# Building the gaming LineageOS for the AYN Thor

These are the owner's steps, on their own Linux PC, to go from this repository to a signed, flashable zip:
`lineage_hypnos_thor`, LineageOS 24.0 (Android 17) for `odin2thor`.

**Status.** Nothing here has been built. A LineageOS tree does not fit where this repository is developed. What
*is* checked on every push is listed under [What CI checks, and what it cannot](#what-ci-checks-and-what-it-cannot).
Expect the first real build to stop on something that only Soong or Kati can see. Fix the cause in this
repository, never only in the LineageOS tree.

The background is in [`docs/THOR-LINEAGE.md`](../THOR-LINEAGE.md) and is not repeated here: the Thor's trees, pins,
memory, hardware notes, risks and moving the pins. This page is the current procedure. Where the two differ, this
page wins, because the product has gained fragments, editions and signing since that page was written.

## The short way: one script

`tools/gaming-lineage/build-rom.sh` runs sections 2 to 6 for you:
- preflight
- `repo init` (lineage-24.0, Git LFS)
- the local manifests (gapps only for `--edition full`)
- sync with retries and the LFS firmware check
- the APK fetches
- your release keys, made once from LineageOS's lineage-priv template and backed up to `--keys`
- `breakfast hypnos_thor` and `m bacon`

```
tools/gaming-lineage/build-rom.sh --help           # every option
tools/gaming-lineage/build-rom.sh --dry-run        # prints each command, runs none: read it first
tools/gaming-lineage/build-rom.sh [--edition lite|full] [--launcher hypnos|cocoon [--cocoon-apk FILE]] \
    [--emulators core|all|none] [--aurora-store] [--set HYPNOS_X=V] [--dir DIR]
```

- **Where things go.**
  - The tree goes in `DIR`, default `~/android/hypnos-thor`. Give it the 300 GB and 32 GB of RAM from section 1.
  - The result goes in `DIR/hypnos-dist/<build>/` (or `--dist`, anywhere outside this checkout):
    - the signed OTA zip
    - `boot.img`, `dtbo.img`, `vbmeta.img`, `vendor_boot.img`, `recovery.img`
    - `SHA256SUMS`
  - At the end it prints the fastboot and sideload steps.
- **Resuming.** It resumes where it stopped. `--force` runs every step again. The build step is skipped only when
  the synced revisions, uncommitted changes in any synced project (`repo forall`: tracked edits and untracked
  files, Python caches left out), this checkout (commit and uncommitted changes), the fetched APKs, the options and
  the keys are what the last build used. One run per tree at a time: a second one in the same `DIR` stops at once.
- **Options are checked first.** A wrong value stops it before anything runs. `--set` takes only a switch that some
  file under `android/` reads, and not one that has its own option (`--edition`, `--launcher`, ...). A `HYPNOS_*`
  switch exported in your shell does not reach the build (it says which it left out): only the options do.
- **Keys.** The key backup (default `~/.hypnos-thor-keys`) is the one thing you must keep (section 4). The script
  makes it readable by you only, refuses a `--keys` inside this checkout, the tree's own key folder or the dist
  folder (what you publish), and never deletes a key: an unfinished set in the tree is moved aside to
  `vendor/lineage-priv/keys.unfinished-<date>`. A `vendor/lineage-priv/keys` that is a link to the `--keys` folder
  works too: the keys then live only there. LineageOS's `keys.sh` runs without a terminal (stdin `/dev/null`,
  `setsid`), so it can never wait for an answer; if it fails, or exits without every key the template makes (the
  platform's keys, every override in `keys.mk`, `avb`), the half-made set is moved aside, nothing is backed up and
  the script stops saying which keys are missing. Existing or restored keys with a gap only get a warning.
- **Tests.** Its host tests are `tools/gaming-lineage/tests/test-build-rom.sh`.
- **Unverified.** Like everything here, the script has not run a real sync, build or flash.

The manual sections below are what the script does, step by step. Use them to understand a failure, or to do one
step by hand. Section 6's renaming (the `hypnos-thor-lineage-<version>-lite.zip` release name) is not done by the
script. Do it when the build becomes a release ([RELEASE.md](RELEASE.md)).

## Contents

1. [The PC](#1-the-pc)
2. [Sync](#2-sync)
3. [Before the first build](#3-before-the-first-build)
4. [Your own release keys (do this once, before the first build you flash)](#4-your-own-release-keys)
5. [Build](#5-build)
6. [The release zip](#6-the-release-zip)
7. [Updating](#7-updating)
8. [What CI checks, and what it cannot](#what-ci-checks-and-what-it-cannot)
9. [Optional: root](#optional-root)

## 1. The PC

You need 300 GB free on an SSD, 32 GB of RAM, 8 or more cores, and 64-bit Ubuntu 22.04 or 24.04. The packages
are in [THOR-LINEAGE.md, Host requirements](../THOR-LINEAGE.md#host-requirements). Also install `git-lfs` and
Google's platform-tools (adb/fastboot 35+).

- **32 GB of RAM:**
  - add a 16-32 GB swap file anyway
  - Soong's and R8's peaks pass 20 GB
  - with only 16 GB, build with `m -j6` and 32 GB of swap, and expect it to be slow
- **ccache** saves hours on rebuilds:
  ```
  export USE_CCACHE=1 CCACHE_EXEC=/usr/bin/ccache
  ccache -M 50G
  ```
  It counts against the 300 GB.
- **Time.** The first sync takes 1-3 h, depending on the line. The first build takes 3-6 h on 8-16 cores. Later
  builds take 20-60 min.

## 2. Sync

```
mkdir -p ~/android/hypnos && cd ~/android/hypnos
repo init -u https://github.com/LineageOS/android.git -b lineage-24.0 --git-lfs --no-clone-bundle
mkdir -p .repo/local_manifests
cp /path/to/this/repo/android/manifest/hypnos.xml .repo/local_manifests/
#  full edition only (Google Play), see 5.:
cp /path/to/this/repo/android/manifest/hypnos-gapps.xml .repo/local_manifests/
repo sync -c -j8 --force-sync --no-tags
```

`hypnos.xml` adds three things on top of LineageOS's own manifest:

- the Thor's device, kernel and hardware trees, pinned
- TheMuppets' proprietary trees
- this repository at `vendor/hypnos`, with `vendor/extra/BoardConfigExtra.mk` linked to
  `android/product/BoardConfigHypnos.mk`

For a release, pin `vendor/hypnos` to a tag. See [RELEASE.md](RELEASE.md).

Then check that the firmware images are real files, not 130-byte LFS pointers:

```
ls -l vendor/ayn/odin2thor/radio/ | head          # several MB each
(cd vendor/ayn/odin2thor && git lfs pull)          # if not
```

## 3. Before the first build

Run these from `vendor/hypnos`, which is this repository:

```
cd vendor/hypnos
android/system/emulators/fetch.sh            # the emulator APKs, pinned and SHA-256-checked (not in git)
tools/gaming-lineage/validate/run.sh         # the same checks CI runs; must end with every check PASS
cd ../..
```

`run.sh` needs `go`, `m4`, `flex`, `bison` and a C compiler. It downloads about 500 MB of LineageOS sources and
Google's SDK build tools into `~/.cache`. Its failures name a file and line in this repository. Fix those before
spending hours on a build.

HypnosLauncher is built from source by the tree (`android/launcher/Android.bp`). If your checkout still has the
prebuilt variant, follow `android/launcher/README.md` to build the APK first.

## 4. Your own release keys

**Do not ship a test-key build.** A build signed with AOSP's public test keys has two problems:

- Its privileged, platform-signed apps can be impersonated by anything else signed with those public keys:
  HypnosLauncher, ThorMenu, the game setup app.
- Its recovery accepts any test-signed zip.

Use LineageOS's key template. Every key, APEX keys included, is generated once, and the build then signs with
them automatically. This follows LineageOS's wiki, `signing_builds.md`, "Generating keys using a template and
script" (read from the wiki's source, github.com/LineageOS/lineage_wiki). The hook is
`vendor/lineage/config/common.mk:305`, `-include vendor/lineage-priv/keys/keys.mk`.

```
cd ~/android/hypnos
mkdir -p vendor/lineage-priv
cp -r lineage/scripts/lineage-priv-template vendor/lineage-priv/keys
cd vendor/lineage-priv/keys
#  optional: edit the certificate subject in make_key.sh first
./keys.sh
croot      # or cd ~/android/hypnos
```

- **Back up `vendor/lineage-priv/keys`** offline, in two places. The keys have no password.
- **If you lose them,** no later build installs over your existing installs without a wipe, or without a
  migration build (`repopick -f 502462` on 24.0, from the same wiki page).
- **Never commit them.** `vendor/lineage-priv` is outside this repository on purpose.

After a build, check that every APK and APEX carries your keys:

```
pip3 install -r vendor/lineage-priv/keys/requirements.txt
vendor/lineage-priv/keys/check_keys.py $OUT
```

`com.android.apex.cts.shim.v1_prebuilt` is expected to carry another key. For the full edition, the Google APKs
stay signed by Google (`presigned`), which is correct.

`keys.sh` also makes an AVB key. Leave `WITH_AVB` unset. The Thor's LineageOS installs flash `vbmeta` themselves
(boot stack, below), and no `avb_custom_key` partition was found in the Thor's partition list.

## 5. Build

```
cd ~/android/hypnos
source build/envsetup.sh
#  switches: set before breakfast, all optional
#    HYPNOS_EDITION=lite|full   lite (default): no Google, the RAM-minimum build every measurement uses.
#                               full: + Google Play / Play Services (MindTheGapps, needs hypnos-gapps.xml synced;
#                               lineage_hypnos_thor.mk then sets WITH_GMS=true itself). Never publish a full zip
#                               (Google's apps aren't ours to redistribute).
#    HYPNOS_STRIP_AGGRESSIVE=true, HYPNOS_STRIP_EXTRAS=true, HYPNOS_BOOTANIMATION=..., HYPNOS_NAVBAR=...,
#    HYPNOS_PERF_*: see the switch list at the top of android/product/lineage_hypnos_thor.mk.
breakfast hypnos_thor
m bacon -j$(nproc)          # same as: brunch hypnos_thor
```

- **`breakfast hypnos_thor`** lunches `lineage_hypnos_thor-<release>-userdebug`. `<release>` is LineageOS's (see
  `vendor/lineage/vars/aosp_target_release`).
- **A `user` build** (no root shell, `ro.debuggable=0`): `lunch lineage_hypnos_thor-<release>-user`.
- **Output:** `out/target/product/odin2thor/`.
  - The install zip is `lineage-24.0-<date>-UNOFFICIAL-hypnos_thor.zip`. It is signed with your keys, through the
    template.
  - The boot stack: `boot.img`, `dtbo.img`, `vbmeta.img`, `vendor_boot.img`, `recovery.img`.
- **When it fails,** read the first error, not the last:
  ```
  grep -m1 -B5 'error:' out/error.log
  ```
  The usual first-build failures are:
  - a module name LineageOS doesn't have
  - a property set twice with different values (the validator checks this against the trees it reads; device trees
    can still surprise)
  - an SELinux neverallow from the device's vendor policy (the validator compiles AOSP + LineageOS + Qualcomm +
    AYN + ours, so this should not happen)
  - a Soong namespace

  Fix it in `vendor/hypnos`, run `tools/gaming-lineage/validate/run.sh` again, and rebuild with `m bacon`.

**SELinux on the first boot.** The policy is compiled by the validator but has never run. Run this on the device:

```
adb shell dmesg | grep 'avc:.*denied'
```

`android/system/sepolicy/README.md` says how to turn a denial into a rule.

## 6. The release zip

The release is one file: the install zip built in step 5 with your keys. Rename it and publish its checksum:

```
cd out/target/product/odin2thor
v=$(cat ~/android/hypnos/vendor/hypnos/VERSION)     # see RELEASE.md, Versioning
cp lineage-24.0-*-UNOFFICIAL-hypnos_thor.zip hypnos-thor-lineage-$v-lite.zip
sha256sum hypnos-thor-lineage-$v-lite.zip > hypnos-thor-lineage-$v-lite.zip.sha256
#  the boot stack, which the first install needs (see RELEASE.md, Flashing)
mkdir -p bootstack-$v && cp boot.img dtbo.img vbmeta.img vendor_boot.img recovery.img bootstack-$v/
```

[RELEASE.md](RELEASE.md) has the checklist a zip must pass before it is called a release.

**Why not `sign_target_files_apks` by hand?** That is LineageOS's other documented method: `mka
target-files-package otatools`, then `sign_target_files_apks` with about 70 `--extra_apks` / `--extra_apex_payload_key`
arguments for 24.0's APEXes, then `ota_from_target_files -k releasekey --block --backup=true`. It produces the
same result. The template does it inside the build and cannot forget an APEX, so it is the one used here. If you
still want target files for incremental OTAs, `m target-files-package` with the template keys in place gives
signed target files directly.

## 7. Updating

- **A new HypnOS version:**
  ```
  repo sync vendor/hypnos          # or: cd vendor/hypnos && git checkout <tag>
  ```
  Then `breakfast` and `m bacon`.
- **Following LineageOS:** see [THOR-LINEAGE.md, Moving the pins](../THOR-LINEAGE.md#moving-the-pins). After any
  pin move, run `tools/gaming-lineage/validate/run.sh` first. Its upstream clones follow
  `tools/gaming-lineage/validate/upstream.lock`, which tracks the `lineage-24.0` branches, so it sees what
  LineageOS changed.
- **Installing on the Thor:** sideload the new zip from the recovery. Same keys, no wipe. See RELEASE.md.

## What CI checks, and what it cannot

`.github/workflows/gaming-lineage.yml` runs `tools/gaming-lineage/validate/run.sh` on every push that touches
`android/`, `tools/gaming-lineage/`, these docs or any `Android.bp`. The upstream clones and built tools are cached,
and a newer push to the same branch cancels a run still going. It **does not build
the ROM**: a hosted runner has about 14 GB of free disk and 16 GB of RAM, against the 300 GB and 32 GB above. There
is no supported way to shrink a LineageOS build below that. A self-hosted runner on the owner's PC could run
`m bacon`, but that is not set up.

What the validator does (details in the header comment of each script in `tools/gaming-lineage/validate/`: `run.sh`,
`lint.py`, `sepolicy_check.py`):

| Check | Against | Catches |
|---|---|---|
| bp | Blueprint's own parser (build/blueprint, android-17.0.0_r1) and every module type lineage-24.0's Soong registers | parse errors, unknown module types, duplicate modules, missing source files, unresolved `defaults`/`required`/our own module names, privileged-permission allowlists, every Android.bp in the repository (Soong reads them all) |
| mk | the Make subset product makefiles use | unbalanced `ifeq`/`endif`, broken continuations, inherited files that don't exist, `PRODUCT_PACKAGES` that don't resolve |
| props | the product's inherit chain into vendor/lineage, build/make and the device trees | a property set twice with different values in one partition (the build's `post_process_props.py` stops on it), our fragments disagreeing |
| overlays | lineage-24.0 frameworks/base (core/res, SystemUI, SettingsProvider), Settings, lineage-sdk, LineageSettingsProvider, Wi-Fi resources; plus aapt2 compile and link | overlaid names that don't exist, wrong resource types |
| initrc | lineage-24.0 system/core/init (builtins, service options), android_filesystem_config.h | unknown commands and options, argument counts (each line read as init reads it: comments, quotes, escapes, line continuations), unknown users, groups and capabilities, duplicate services |
| sepolicy | AOSP + LineageOS + Qualcomm sm8550 + AYN + qcs8550-common + ours, compiled whole with checkpolicy 3.7, user and userdebug | syntax, undeclared types, every neverallow, unlabelled service binaries, unwired policy directories, HypnOS properties without contexts |
| xml, scripts, names | | XML that doesn't parse, privapp/default-permission entries, shell/Python syntax, forbidden names |
| tests | every host test under `android/` and `tools/gaming-lineage/` (in a `tests/` or `test/` folder, named `run.sh`, `run-tests.sh`, `*-test.sh`, `*_test.sh`, `test-*.sh`, `test_*.py` or `*_test.py`), side by side and alongside the other checks, plus the validator's own self-test (a tree of known mistakes) | a test that fails; a Python unittest file that runs no test; none found at all |

**What only a real build or a Thor can find:**

- **Soong's property-level semantics:** a misspelled property inside a known module type.
- **Kati's evaluation** of our makefiles with real variables.
- **Java and Kotlin compiled against the hidden platform APIs.**
- **The split-policy CIL** and the vendor/system compatibility checks.
- **Anything at runtime.**

## Optional: root

Root is not built in and is not on by default. A `userdebug` build already gives `adb root` for development. For
apps that want root on the device, the owner can install Magisk themselves after flashing:

1. Take `boot.img` from the same build (or `init_boot.img`: check which one the Thor's LineageOS uses with
   `adb shell ls /dev/block/by-name | grep boot`).
2. Patch it in the Magisk app.
3. `fastboot flash boot <patched>`.

- **Every update replaces it,** so re-patch after each sideload.
- **Root weakens the device's security** and some games refuse to run on a rooted device. Releases never ship it.
