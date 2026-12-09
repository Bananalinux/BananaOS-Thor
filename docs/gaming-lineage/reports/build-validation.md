# Report: build validation, sepolicy, CI, release packaging (agent 10)

## What was made

| Path | What |
|---|---|
| `tools/gaming-lineage/validate/run.sh` | One entrypoint. It fetches sparse, shallow clones of the lineage-24.0 / android-17.0.0_r1 sources it checks against (`upstream.lock`, `fetch.sh`), builds the tools (`build-tools.sh`), then runs the checks. Options: `--offline`, `--only`, `--skip`, `--no-tests`, `--repo`, `--cache`. Exits 1 on any FAIL. |
| `validate/bpcheck/` | A Go program around AOSP's own Blueprint parser (copied from build/blueprint at android-17.0.0_r1). It reports parse errors, the bpfmt diff, and modules as JSON. `select()` is understood. |
| `validate/lint.py` | The checks, listed below this table. |
| `validate/sepolicy_check.py`, `sepolicy-dirs.txt` | Compiles the whole monolithic policy as Soong does: AOSP, LineageOS, QCOM, sepolicy_vndr, hardware/ayn, qcs8550-common, odin2thor, and ours. It uses Soong's file order and m4 defines, with checkpolicy 3.7 built from LineageOS external/selinux. It runs for both userdebug and user, so every neverallow is checked. It also checks: our contexts files declare their types; our services' binaries are labelled; every `ro/persist.hypnos.*` property has a context; every policy directory in the repo is wired in a makefile (`BoardConfigHypnos.mk`). |
| `validate/known-modules.txt` | Upstream modules the sparse clones do not contain, each with its source. |
| `validate/tests/validate-test.sh` + `fixtures/bad/` | Self-test. A tree with one planted fault per check must produce 23 specific findings. `fixtures/.find-ignore` keeps Soong from parsing them. |
| `.github/workflows/gaming-lineage.yml` | Runs `run.sh` on pushes and PRs that touch the Android side. The clones and built tools are cached on `upstream.lock` and the tool sources. The header explains why there is no ROM build: about 300 GB of sources and 3-6 h on 32 GB of RAM, beyond hosted runners' 14 GB disk and 6 h limit. |
| `android/system/sepolicy/` | Policy for hypnos-hwd. It follows the Treble pattern hardware/ayn's AynParts uses: vendor types join attributes we declare in public policy. Also `hypnos_prop` / `hypnos_settings_prop` for `ro.hypnos.*` / `persist.hypnos.*`, and `hypnos_parity_data_file` for the DOCKED state copies under `/data/system/{devicestate,displayconfig}`. `README.md` holds the design: per-node rules, how to add a node, and app access to the socket. |
| `docs/gaming-lineage/BUILD.md` | The owner's build: the PC, sync, keys (LineageOS lineage-priv template), `breakfast hypnos_thor` + `m bacon`, the release zip, updating, what CI covers, and optional root (Magisk, never shipped). Points to agent 1's `build-rom.sh` as the one-command route. |
| `docs/gaming-lineage/RELEASE.md` | Versioning (`VERSION`, tag `thor-lineage-v<VERSION>`, pin `vendor/hypnos` to it), the release checklist (validator, own keys, bench PASS against stock on lite, parity rows, by-hand checks), flashing, updates, the way back to stock, and editions (never publish full). |

`lint.py` runs these checks:
- **names:** the forbidden-name rule, with the pattern built from pieces.
- **scripts:** `sh -n` / `bash -n` / `py_compile`.
- **xml:** privapp and default-permissions against the framework's protection levels.
- **bp:** module types registered by Soong, Blueprint or vendor/lineage; files and module references resolve;
  duplicates; privapp coverage; the non-privileged rules.
- **mk:** balance, includes, `PRODUCT_PACKAGES`, `PRODUCT_COPY_FILES`.
- **props:** duplicate or conflicting sysprops against vendor/lineage, device and build/make, per partition, as
  `post_process_props.py` decides.
- **overlays:** each overlay resource exists in its target with the same type.
- **initrc:** init builtins and service options from system/core, AIDs, capabilities, no DAC_OVERRIDE.
- **aapt2:** agent 6's `overlay-compile.sh` on every RRO.
- **tests:** every host test in the repo, found by name.

## Policy faults the validator found and fixed

- `typeattribute hypnos_hwd dac_override_allowed` did not parse: it is an m4 list, not an attribute. hypnos-hwd now
  runs without DAC_OVERRIDE, and the rc lint forbids it.
- hypnos-hwd broke three core-domain neverallows:
  - files under `sysfs_leds`
  - unlabelled `sysfs` files
  - `sysfs_batteryinfo` reads

  The fix is to use the vendor labels (`vendor_sysfs_ayn_leds_type`, `vendor_sysfs_joystick_type`, kgsl, battery
  supply through our attributes) and a new `hypnos_sysfs_fan` type.
- The hypnos properties had no context.

## Verified (on this PC, not on a Thor)

- **The merged tree passes.** On the lead branch merged with mine (`claude/keen-tesla-06awx9` 2a6cf18 + this
  branch), every check passes: names, scripts, xml, bp, mk, props, overlays, initrc, sepolicy (user and userdebug),
  aapt2, and every host test but one. The exception is `tools/gaming-lineage/tests/test_check_product.py`, which
  agent 1 is fixing. Its `check_product.py` does not evaluate `$(or ...)` in gamemode.mk, and does not know
  `fsck.exfat`/`mkfs.exfat`, which are real modules in LineageOS external/exfatprogs.
- **Agent 5's branch passes.** Merged with the lead before this, all checks passed.
- **The self-test passes:** 23/23.
- **Access questions, answered from the compiled policy:**
  - ThorMenu (platform_app) may connect to the hwd socket.
  - system_server can read `/system_ext/priv-app/*.apk`.
  - Agent 9's HypnosGameSetup needs no privapp entry: every permission it uses is signature-granted or normal.
  - hypnos-hwd's `EVIOCGRAB`: `input_device:chr_file` has no `allowxperm` or `neverallowxperm` rule, so the ioctl
    permission covers it.
  - init may create and relabel `hypnos_parity_data_file`.

## Not verified

- **No ROM build.** Soong and Kati never ran, and nothing was booted, flashed or measured. The validator catches
  what can be seen without them, but the first real build will find more.
- **The CIL split is not checked.** Only the monolithic policy is compiled, not the platform/vendor CIL split and
  its compat mapping. A vendor-policy rule that needs a public type could pass here and fail `treble_sepolicy_tests`.
- **The fan's genfs path is a guess.** The hwmon path in `vendor/genfs_contexts` comes from the device tree
  naming, not from a running Thor's sysfs. Check it with `ls -Z` on the device.
- **CI has not passed on GitHub yet.** Its first run on PR #20 fetched the clones and built bpcheck, then failed
  building secilc: `sepol/cil/cil.h` was only found here through the system's libsepol-dev. That is fixed in
  b772d86, and the fix was reproduced from an empty cache with the system headers hidden. No green run on GitHub has
  been seen yet.
- **The way back to stock is unverified.** It rests on community material: a full OTA zip from an XDA thread, and
  the stock "Run script as root" for partition dumps. No official image or firehose was found.
- **build-rom.sh and the bench** are other agents' work, described as their authors reported them.

## Risks

- **A clean validator is not a working build.** Every check is a re-implementation of part of Soong, Kati, init or
  SELinux tooling, and can drift from the real thing. The upstream clones track the lineage-24.0 branches, so the
  validator sees upstream changes, but its own rules do not update themselves.
- **Restoring stock without a firehose is fragile.** A hard brick in the bootloader chain cannot be recovered, so
  RELEASE.md forbids flashing those partitions by hand.
- **The release keys are the single point of failure for updates.** BUILD.md and RELEASE.md both say to back
  them up twice.

## What the owner's PC and Thor must do

1. Run `build-rom.sh --dry-run`, then a real build. Fix whatever Soong or Kati reports, in this repository.
2. Before the first flash, dump every partition on the stock Thor (RELEASE.md section 5).
3. On the Thor, check `ls -Z` of the fan hwmon node, `getenforce`, and `dmesg | grep avc` for our domains.
4. Run the bench against stock on lite, then work through the release checklist.

## Notes worth remembering (learned in this session, from the sources named)

- Ubuntu's checkpolicy 3.5 cannot compile Android 17 policy (`functionfs_seclabel`). Build 3.7 from LineageOS
  external/selinux.
- `dac_override_allowed` is an m4 list, not an attribute (system/sepolicy private/domain.te).
- `post_process_props.py` fails only on different values in the same partition. Same-value duplicates pass.
- Soong skips any directory containing `.find-ignore`. vendor/hypnos is this whole repository, so every
  Android.bp in it is parsed.
