# Report: memory and responsiveness tuning (agent 6)

## Made

- `android/product/gaming/perf.mk`: the fragment (not yet included; add
  `$(call inherit-product, vendor/hypnos/android/product/gaming/perf.mk)` to `hypnos.mk`).
- `android/perf/Android.bp`, `android/perf/init/init.hypnos.perf.rc`, and
  `android/perf/overlay/HypnosPerfFrameworks/`.
- `docs/gaming-lineage/perf.md`: each change, its expected effect, how it is measured and its risk; what was left
  alone and why; the SM8550 spec for hypnos-hwd's profiles; the deep-sleep design.

On by default: zram lz4; lmkd `thrashing_limit=50` and `swap_free_low_percentage=15`; at most 32 cached processes;
SystemUI and ThorMenu code pinned; Cocoon and ThorMenu compiled with `speed`; no SystemUI or launch blur; phantom
process killer off.
Off, behind switches: MGLRU, USAP pool. Revert switches: `HYPNOS_PERF_LMKD_STOCK`, `HYPNOS_PERF_KEEP_BLUR`,
`HYPNOS_PERF_ZRAM_COMP=none`.

## Key findings

- **The Thor already has zram.** The vendor's `init.kernel.post_boot.sh` sets it up at 50 % of RAM, max 4 GB, at
  boot completion, and zram.ko is loaded from system_dlkm. `docs/THOR-LINEAGE.md` ("no swap at all") needs
  correcting by its owner.
- The launch boost (perf HAL, 2 s), touch and key input boost (WALT, 100 ms), the cached-app freezer and app
  compaction all exist already. Nothing was duplicated.
- LineageOS already compiles SystemUI with `speed`. A second definition of `dalvik.vm.systemuicompilerfilter`
  would break the build.
- In hypnos-hwd (`android/system/hwd/hw.c`, agent 5): `balanced` switches the CPU governor from WALT to schedutil,
  and every profile resets the vendor's frequency floors. `perf.md` describes the fix.

## Verified, and how

Every upstream claim was read from shallow lineage-24.0 / android-17.0.0_r1 clones:
- device/ayn qcs8550-common and odin2thor, hardware/ayn, TheMuppets qcs8550-common (sparse checkout);
- frameworks_base, system/memory/lmkd, art libartservice, build/make, system/core, system/sepolicy (sparse);
- vendor/lineage, vendor/qcom/opensource/power, the kernel's defconfigs.

`perf.mk` was parsed with GNU make under every switch combination. The overlay XML is well-formed.

## Unverified / needs a Thor

Nothing was built or booted. Not checked: aapt2 compile of the overlay, `host_init_verifier` on the rc. On a Thor,
check that `/proc/swaps` shows zram0 and the comp_algorithm is lz4. All measurements are for agent 7 (commands are
in `perf.md`). The ThorMenu and Cocoon module names and paths must match agents 3 and 4. The profile frequency
fractions are not measured.
