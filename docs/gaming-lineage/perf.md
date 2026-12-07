# Memory and responsiveness on the gaming LineageOS (AYN Thor)

This page covers what HypnOS changes on top of LineageOS 24.0 to make the Thor use less RAM and feel faster: Home,
game launches, app switches, resuming play, and the Thor menu over a game. It also lists what was checked and left
alone, and why. The files:

| Path | What it is |
|---|---|
| `android/product/gaming/perf.mk` | the fragment: packages, properties, dexpreopt list, the `HYPNOS_PERF_*` switches |
| `android/perf/Android.bp` | defines `init.hypnos.perf.rc` and `HypnosPerfFrameworksOverlay` |
| `android/perf/init/init.hypnos.perf.rc` | `/product/etc/init/`: the zram compressor, optional MGLRU |
| `android/perf/overlay/HypnosPerfFrameworks/` | framework values: pinned files, cached-process limit, launch blur |

`perf.mk` is not yet included by the product. The lead adds
`$(call inherit-product, vendor/hypnos/android/product/gaming/perf.mk)` to `hypnos.mk`.

**Status: nothing on this page has been built, booted or measured.** All of it was written against the
lineage-24.0 sources named in each section (shallow clones), and every number about the device comes from those
sources, not from a Thor. "Expected effect" is a prediction for the bench harness (tools/gaming-lineage/bench) to
confirm or refute.

## Contents

- [What the Thor already does (sources read)](#what-the-thor-already-does-sources-read)
- [Changes](#changes)
- [Checked and left alone](#checked-and-left-alone)
- [Performance profiles: SM8550 backend for hypnos-hwd](#performance-profiles-sm8550-backend-for-hypnos-hwd)
- [Deep sleep (opt-in, not built)](#deep-sleep-opt-in-not-built)
- [How to measure](#how-to-measure)
- [Unverified](#unverified)

## What the Thor already does (sources read)

This baseline matters because several of the requested items already exist on the device. Adding them again would
duplicate them or make them fight each other.

| Area | What LineageOS for the Thor already does | Source |
|---|---|---|
| zram | `zram.ko` loads from system_dlkm at early-init. At `sys.boot_completed=1`, `/vendor/bin/init.kernel.post_boot.sh` sizes zram0 at 50 % of RAM capped at 4096 MB, runs `mkswap` and `swapon -p 32758`, and sets swappiness 100, `compaction_proactiveness` 0, THP off and `min_free_kbytes` 11584 on 8 GB+. `page-cluster` 0 is set in `init.qti.kernel.rc`. **So the fstab needs no zram line.** (`docs/THOR-LINEAGE.md`'s Memory section says the same since the strip follow-up; it used to say there was no swap.) | qcs8550-common `modules/modules.load.system_dlkm`; TheMuppets `proprietary_vendor_ayn_qcs8550-common` `proprietary/vendor/bin/init.kernel.post_boot.sh`, `proprietary/vendor/etc/init/hw/init.qti.kernel.rc` |
| CPU scheduling | WALT governor on all three clusters (policy0 3x A510, policy3 4x A715/A710, policy7 X3). Floors are 556.8 / 537.6 / 748.8 MHz. Background and system-background cpusets are limited to CPUs 0-2. top-app colocation is on. Kernel input boost is 1228.8 MHz on the little cluster for 100 ms per touch or key. | `init.kernel.post_boot-kalama_default_3_4_1.sh`, `init.qti.kernel.rc` (same vendor repo) |
| Launch and touch boosts | The QTI PowerHAL (`android.hardware.power-service-qti`) turns `Mode::LAUNCH` into `VENDOR_HINT_FIRST_LAUNCH_BOOST` and `Boost::INTERACTION` into an interaction hint, both through the proprietary perf HAL. `perfboostsconfig.xml` defines a 2 s launch boost (0x1081) and per-fps scroll/interaction boosts for kalama. | LineageOS `android_vendor_qcom_opensource_power` `Power.cpp`, `power-common.c`; vendor `etc/perf/perfboostsconfig.xml`; qcs8550-common `common.mk` (Power, Perf) |
| Refresh rate | `config_defaultPeakRefreshRate` 120 and `config_defaultRefreshRate` 0 (device overlay), `ro.surface_flinger.game_default_frame_rate_override=120`, `use_content_detection_for_refresh_rate=true`. SurfaceFlinger phase durations are vendor-tuned (`debug.sf.early/late.*`). | odin2thor `overlay/Frameworks-Thor-Overlay`, `properties/vendor.prop`; qcs8550-common `properties/vendor.prop` |
| Pinner | Pins core-oj, core-libart, framework.jar, services.jar, surfaceflinger and SystemUI.apk. The HOME app is pinned too (60 MB, framework default). | hardware/ayn `overlay/qssi/AynFrameworksResCommon`; frameworks_base `config.xml`, `PinnerService.java` |
| Dexopt | SystemUI is compiled with `speed`, both at build time and on the device. | vendor/lineage `config/common.mk` |
| Freezer and compaction | Cached-app freezer and app compaction are both on by default (`DEFAULT_USE_FREEZER`, `DEFAULT_USE_COMPACTION` = true), with a 10 s freeze debounce. | frameworks_base `CachedAppOptimizer.java`, `config_defaultFreezerDebounceTimeout` |
| Dalvik heap | `phone-xhdpi-6144-dalvik-heap.mk`: start 16m, growth limit 256m, largeHeap 512m. The `init.target.rc` density triggers (560/640) don't fire at 320 dpi. This is the largest heap profile in frameworks/native/build. | qcs8550-common `common.mk`, `init/init.target.rc`; frameworks/native `build/` |
| Kernel | `CONFIG_ZRAM=m`, `CONFIG_CRYPTO_LZ4/LZO/ZSTD=y`, `CONFIG_LRU_GEN=y` (not enabled at boot), `CONFIG_PSI=y`, `CONFIG_UCLAMP_TASK_GROUP=y` | LineageOS `android_kernel_ayn_qcs8550` `arch/arm64/configs/gki_defconfig` (+ `vendor/kalama_GKI.config`: `SCHED_WALT=m`) |

## Changes

Each change lists what it does, the expected effect, how the bench harness measures it, and the risk. A switch name
means the change is opt-in or can be reverted at build time (set it in the environment before `breakfast`).

### 1. zram compressor: lz4 (`HYPNOS_PERF_ZRAM_COMP`, default `lz4`, `none` = kernel default)

- **What.** `init.hypnos.perf.rc` writes `/sys/block/zram0/comp_algorithm` `on boot`. That is before the vendor
  script sets `disksize` at boot completion; after that, the compressor can no longer change. The size (50 %,
  max 4 GB) is the vendor's and is kept: 50 % on an 8 GB Thor, 25 % on 16 GB. Least invasive: qcs8550-common is not
  forked, the fstab gets no zram line, and the vendor script is not overridden.
- **Expected effect.** Faster swap-in when resuming a game or the launcher after their pages were compressed (lz4
  decompresses several times faster than lzo-rle), at a slightly lower compression ratio (somewhat less effective
  swap).
- **Measure.** `cat /sys/block/zram0/comp_algorithm` should show `[lz4]`. `cat /sys/block/zram0/mm_stat` gives
  orig/compr size (ratio). Resume time of a game after N other apps were opened (see the harness), lz4 vs
  `HYPNOS_PERF_ZRAM_COMP=none`.
- **Risk.** Low. If the kernel rejected the algorithm, init logs the failed write and the default stays. SELinux:
  init may write `sysfs_zram` (system/sepolicy `private/init.te`).

### 2. lmkd: kill cached apps earlier (`HYPNOS_PERF_LMKD_STOCK=true` reverts)

- **What.** `ro.lmk.thrashing_limit=50` (default 100) and `ro.lmk.swap_free_low_percentage=15` (default 10).
  Together with hypnos.mk's existing `ro.lmk.kill_heaviest_task=true`. lmkd reads them in `update_props()`
  (system/memory/lmkd `lmkd.cpp`, android-17.0.0_r1), and `lmkd.reinit` at boot completion (`init.qcom.rc`)
  re-reads them.
- **Why this protects the game and the launcher.** lmkd kills from the highest oom adj down. The thrashing and low-swap
  paths stop at adj 201 (`PERCEPTIBLE_APP_ADJ + 1`) unless thrashing passes `thrashing_limit_critical` or memory
  falls below the min watermark. The game is foreground (adj 0) and the launcher is HOME (adj 600, below every cached app
  at 900+ and the previous app at 700). So cached apps and the previous app die first.
- **Expected effect.** Fewer hitches from file-cache thrashing in asset-streaming games (PS2/Switch/PC emulation)
  and from a nearly full zram. Cached apps are killed sooner, so they cold-start more often.
- **Measure.** `adb logcat -b events -s lmkd:*` / `killinfo` (kill reasons and counts). Frame pacing (jank % and
  99th-percentile frame time) over a 10-minute play session in a heavy game with 5+ apps in the background. Compare
  with `HYPNOS_PERF_LMKD_STOCK=true`.
- **Risk.** Low to medium: more cold starts of background apps. Neither value can kill the foreground app sooner.

### 3. At most 32 cached processes (overlay `config_customizedMaxCachedProcesses`)

- **What.** The default is 1024, i.e. unlimited, leaving it to lmkd and the freezer. 32 restores AOSP's former
  default.
- **Expected effect.** Lower used RAM and zram after a day of use. Idle RAM after boot changes little.
- **Measure.** `dumpsys activity lru | grep -c 'cch'`, `dumpsys meminfo` (Used RAM, ZRAM line), after the harness's
  "open 20 apps" script.
- **Risk.** Low. Only cached processes count; foreground, HOME, previous and visible apps are never cached.

### 4. Pinned files (overlay `config_defaultPinnerServiceFiles`)

- **What.** AYN's six files, plus SystemUI's odex and vdex (its compiled code; SystemUI is speed-compiled), plus the
  Thor menu's APK, odex and vdex (`/system_ext/priv-app/ThorMenu/`: android/thormenu/Android.bp builds it as a
  privileged system_ext app named ThorMenu). The HOME app (HypnosLauncher, or Cocoon) is pinned already, as
  HOME.
- **Expected effect.** The shade and the Thor menu open without page faults to storage even after a game has pushed
  the page cache out. Pinned memory comes out of free RAM (estimate: SystemUI odex is a few tens of MB; check
  `dumpsys pinner`).
- **Measure.** `dumpsys pinner` (files and sizes). Thor-menu open latency (input event to first frame, perfetto)
  after a 10-minute heavy game, with and without the overlay.
- **Risk.** Low. Pinned bytes are capped at 10 % of RAM (`config_pinnerMaxPinnedMemoryPercentage`). A wrong path is
  skipped. If the ThorMenu module is renamed or moved, fix its three lines.

### 5. The launcher and ThorMenu compiled with `speed` (`HYPNOS_PERF_SPEED_APPS`)

The default is `HypnosLauncher ThorMenu`, or `Cocoon ThorMenu` when `HYPNOS_LAUNCHER=cocoon`: the HOME app of the
build, and the Thor menu.


- **What.** `PRODUCT_DEXPREOPT_SPEED_APPS` (build/make `core/product.mk`, `dex_preopt_config.mk`). SystemUI is
  already on LineageOS's list.
- **Expected effect.** First open after boot without JIT warm-up. No JIT code cache, which is anonymous, unshared
  memory in each process; AOT code is clean, file-backed pages.
- **Measure.** `adb shell pm art dump <pkg>` (or `dumpsys package dexopt`) shows `[status=speed]`. Cold start of
  the launcher after reboot (`am start -W`, TotalTime). Its PSS (`dumpsys meminfo <pkg>`, the "Other dev / .oat /
  JIT" lines).
- **Risk.** Larger odex on /system_ext or /product. ART service keeps `speed` code: it only re-compiles when the
  current code is worse than its target, and its target for the HOME app is speed-profile (art
  `libartservice/.../Dexopter.java`). An update of the launcher from outside the image is compiled speed-profile,
  which is fine. A module name that is not in the build is ignored, so a renamed module silently loses `speed`.

### 6. No blur (`HYPNOS_PERF_KEEP_BLUR=true` keeps it)

- **What.** `persist.sysui.disableBlur=true` (read in SystemUI `BlurUtils.kt`) and `config_enableAppLaunchBlur=false`
  (overlay).
- **Expected effect.** Pulling the shade over a running game no longer adds a full-screen blur pass to every frame,
  and app launches skip a GPU blur. Steadier frame times when the shade opens and during launches.
- **Measure.** `dumpsys gfxinfo com.android.systemui framestats` while opening the shade over a game.
  SurfaceFlinger frame timeline in perfetto.
- **Risk.** Cosmetic only. A user can restore blur with `setprop persist.sysui.disableBlur false` + reboot.

### 7. Child processes of emulators are not killed (`persist.sys.fflag.override.settings_enable_monitor_phantom_procs=false`)

- **What.** Turns off ActivityManager's phantom process killer, which kills child processes of apps beyond 32 in
  total (`PhantomProcessList.trimPhantomProcessesIfNecessary`, `DEFAULT_MAX_PHANTOM_PROCESSES` = 32). This is the
  same switch as Developer options > "Disable child process restrictions". A Settings.Global value still overrides
  it.
- **Expected effect.** Wine/Box64-based PC game layers and Termux-based tools no longer die with "signal 9" after a
  while. This is a capability gain, not a speed gain.
- **Measure.** Run a Wine-based launcher for 30 minutes and check `logcat | grep -i phantom` (no "Kill" lines).
- **Risk.** Low. A misbehaving app can keep more child processes; lmkd still accounts for their memory.

### 8. MGLRU (`HYPNOS_PERF_MGLRU=true`, default off)

- **What.** `persist.hypnos.perf.mglru=1` makes init write `y` to `/sys/kernel/mm/lru_gen/enabled`. The kernel
  feature is built in but off. init may write that node (`sysfs_lru_gen_enabled`, `private/init.te`).
- **Expected effect.** Less kswapd CPU under memory pressure and better working-set protection. Possibly fewer
  hitches when a game streams assets.
- **Measure.** kswapd CPU time (`/proc/<kswapd pid>/stat`) and `pgscan`/`pgsteal` in `/proc/vmstat` during the
  heavy-game session; frame pacing. On a userdebug build, A/B with
  `adb root; adb shell setprop persist.hypnos.perf.mglru 1` (or `0`), then reboot.
- **Risk.** Medium-unknown. It changes the kernel's reclaim on a vendor kernel not tested with it. That is why it is
  off.

### 9. USAP pool (`HYPNOS_PERF_USAP=true`, default off)

- **What.** `dalvik.vm.usap_pool_enabled=true` (frameworks_base `ZygoteConfig.java`): Zygote keeps pre-forked
  processes.
- **Expected effect.** A few ms off every cold app start, at the cost of a few MB of RAM per pooled process.
- **Measure.** `am start -W` TotalTime for 10 cold starts; idle "Used RAM".
- **Risk.** Higher idle RAM, which works against the release criterion. Off by default.

### 10. perfetto's daemons on demand (`HYPNOS_PERF_TRACED=ondemand`, default `always`)

- **What.** `persist.traced.enable=0` in /product. AOSP sets it to 1 (build/make
  `target/product/base_system.mk`, system partition), and external/perfetto's `perfetto.rc` starts `traced` and
  `traced_probes` on that value; they sit idle waiting for a trace. The /product value is read later and wins, so
  both stay stopped until something sets the property to 1.
- **Expected effect.** Two fewer resident native daemons: a few MB of PSS (estimated 3-8 MB together; their
  buffers are allocated only while tracing). Small, but free at idle and in game.
- **Measure.** `adb shell ps -A | grep traced` (none), `dumpsys meminfo` Used RAM against the same build with
  `always`; `adb shell getprop persist.traced.enable` reads 0.
- **Keeps every capability.** `adb shell setprop persist.traced.enable 1` starts them (shell may set the property:
  system/sepolicy `private/shell.te`, `set_prop(shell, traced_enabled_prop)`). The bench harness does that around
  each perfetto trace and sets 0 again after (`Session.traced_on`, test in `bench/tests/test_measure.py`), so RAM
  runs still see the build as shipped.
- **Risk.** The System Tracing Quick Settings tile and on-device traces need the property set first. Opt-in.
  **Unverified on a Thor.**

### Proposed, not built: swappiness for a handheld (`vm.swappiness`)

The vendor post-boot script sets `vm.swappiness` 100 and the `bg` memory cgroup 140 (qcs8550-common
`init/init.qcom.rc`; `init.kernel.post_boot.sh`). A higher global value (Android allows up to 200; 150-160 is
common on 8-12 GB phones) moves more idle anonymous pages of cached apps and system services into zram (lz4, about
2.5:1), which lowers Used RAM at idle and leaves more page cache for a game's assets. **Expected effect:** tens of MB
lower Used RAM after a day of use, more swap-in on app switches (CPU time, a little latency). **Measure:**
`dumpsys meminfo` Used RAM and the ZRAM line, `/proc/vmstat` `pswpin`/`pswpout` over the bench's switch scenarios.
Not built because the write must come after the vendor script (which runs asynchronously from
`sys.boot_completed=1`, so a plain trigger on that property races it) and the service name that would give a
`property:init.svc.<name>=stopped` trigger was not confirmed on a Thor. Recipe once it is: a
`HYPNOS_PERF_SWAPPINESS=N` switch writing `/proc/sys/vm/swappiness` in `init.hypnos.perf.rc` on that trigger.

## Checked and left alone

- **Cached-app freezer and app compaction.** Both are already on by default in Android 17 (see the table). Nothing
  to add. Verify with `dumpsys activity settings | grep -E 'use_freezer|use_compaction'`.
- **Launch and touch boosts.** They already exist (QTI PowerHAL, perf HAL launch boost, kernel input boost). A
  second boost path would fight the perf HAL's locks.
- **top-app uclamp and cpusets.** Vendor post-boot already puts background on the little cores and colocates
  top-app under WALT. A raised `cpu.uclamp.min` for top-app belongs to a profile (below), not to the default:
  always on, it costs heat and battery in every app.
- **Refresh rate.** Already handled. Top panel: peak 120 Hz (device overlay) with content detection; games get
  120 Hz by default (`game_default_frame_rate_override`). The bottom panel can only use the modes its panel reports
  (unknown here). Its policy follows the same peak, and per-display limits would need a fork of the device's
  `display_id_*.xml`. SurfaceFlinger durations are vendor-tuned and were not touched without a measurement.
- **Dalvik heap.** It is a per-app ceiling, not a reservation; the 6144 profile is the largest frameworks/native
  ships, and one image serves 8/12/16 GB. Emulators allocate mostly native memory. A bigger growth limit would let
  every app grow its Java heap before GC (more RAM, no speed). Unchanged.
- **The launcher as a persistent app.** Not needed (and not possible for Cocoon: `android:persistent` is honoured
  only for system apps that declare it in their own manifest, and Cocoon is a third-party APK whose manifest we
  don't edit). As the HOME app it already sits at adj 600 while a game runs: never cached, never frozen (the
  freezer only takes adj 900+), and killed only after every cached and previous app. It is also pinned (HOME pin) and speed-compiled.
- **Ambient display / doze.** AOD is off by default on the device (`config_dozeAlwaysOnEnabled=false`, hardware/ayn).
  Removing the doze component would remove a stock capability. Unchanged.
- **Animation scales.** Already at 50 % in `android/product/overlay/HypnosSettingsProvider` (window, transition).
  There is no SettingsProvider default for the animator scale to overlay.
- **Lock screen and wallpaper.** Already handled by `android/product/overlay` (lock screen off; wallpaper service off
  in the aggressive set).
- **ART's madvise of odex/vdex files** (`dalvik.vm.madvise.{vdex,odex}file.size`, 100 MB in build/make
  `runtime_libart.mk`). It reads compiled code ahead into the page cache: file-backed and reclaimable, so not in
  Used RAM, and it shortens launches. Unchanged.
- **logd buffers.** 256 KB per buffer by default (`ro.logd.size` unset in the Thor's tree); `logcat -g` shows them.
  At most a few MB at stake, and the bench's logcat reads need them. Unchanged.
- **SurfaceFlinger's framebuffer count** (`ro.surface_flinger.max_frame_buffer_acquired_buffers`). Fewer buffers
  would save one full-screen buffer per panel (about 8 MB each) at the cost of dropped frames under load: the
  wrong trade on a gaming handheld. Unchanged.
- **statsd.** Resident (estimated 5-10 MB) but used by the framework's own pulled atoms and battery attribution; stopping it
  is not a supported configuration. Unchanged.
- **Boot-time services.** The lists of what to remove are strip.mk's (docs/gaming-lineage/strip.md). Nothing is
  disabled by property here; `perfconfigstore.xml` (qcs8550-common) already turns off the perf HAL's memory daemons
  (`vendor.debug.enable.lm`, `memperfd`).

## Performance profiles: SM8550 backend for hypnos-hwd

The Thor menu (ThorMenu) maps the stock modes onto hypnos-hwd's `PERF SET` names: **powersave**, **balanced**
(Standard), **performance** (Medium/High), **superdrastic** (+ `GPUBOOST`; the "Max" profile). hypnos-hwd
writes the nodes. This section is the specification of what each should write on the Thor's vendor kernel.
All node names come from the vendor post-boot script quoted above; frequency tables are not known here, so every
value is "the nearest available step at or under/over", as `hw.c`'s `cluster()` already computes.

`android/system/hwd/hw.c` (`hwd_perf()`, `cluster()`) implements this, with two more profiles: `ui` (= balanced,
between games) and `steady` (55 % floors); android/system/hwd/PROTOCOL.md has its table. Two points of the
specification are how it is built:

1. **The governor stays `walt`.** A profile asks for `walt` wherever the kernel offers it (`base_governor()`), and
   only superdrastic puts policy3 and policy7 on `performance`. The vendor's input boost, colocation and perf-HAL
   boosts are tuned for `walt` (`init.kernel.post_boot-kalama_default_3_4_1.sh` sets it on all three policies).
   Mainline kernels without `walt` get `schedutil`.
2. **The vendor floors are kept.** hypnos-hwd starts in `class main`, before the vendor script runs at boot
   completion, so it cannot read the vendor's floors from the kernel. They are in `hwd.conf` instead
   (`cpu_floor_khz = policy0:556800 policy3:537600 policy7:748800`), and no profile writes a `scaling_min_freq`
   under them.

The table below is the specification as first written (the "~" shares are what `hw.c` uses):

| Profile | CPU (policy0 / policy3 / policy7) | GPU (`/sys/class/kgsl/kgsl-3d0/devfreq`) | top-app `cpu.uclamp.min` (`/dev/cpuctl/top-app/`) | Intent |
|---|---|---|---|---|
| powersave | `walt`. max: policy0 full (the A510s are the efficient cores; capping them slows the UI), policy3 ~70 %, policy7 ~60 % of top. Floors: vendor's. | governor `msm-adreno-tz`, `max_freq` ~ 70 % of top | 0 | battery, 2D/retro |
| balanced | `walt`, full range, vendor floors (556800 / 537600 / 748800) | `msm-adreno-tz`, full range | 0 | = LineageOS stock behaviour |
| performance | `walt`, full range. Floors at the vendor's `hispeed_freq` (1267200-1344000 / 1536000-1555200 / 1593600-1728000 depending on SoC revision, from the same script). | `msm-adreno-tz`, `min_freq` ~ 50 % of top | 10 | sustained 3D: GameCube/PS2/Switch |
| superdrastic | governor `performance` on policy3 and policy7, `walt` with hispeed floors on policy0 | governor `performance` (+ `GPUBOOST`: `max_freq` 1 GHz where offered) | 20 | max clocks while the fan keeps up; thermal-engine still throttles |

SELinux types of every node the table writes, on lineage-24.0 (hypnos_hwd is a coredomain on system_ext and may only
touch these labelled types: no unlabelled `sysfs`, no DAC_OVERRIDE):

| Node | Type | Source |
|---|---|---|
| `/sys/devices/system/cpu/cpufreq/policy*/scaling_{governor,min_freq,max_freq}` (and `cpuinfo_*`, `scaling_available_*`) | `sysfs_devices_system_cpu` | system/sepolicy `private/genfs_contexts` (`/devices/system/cpu`); no vendor relabel in device/qcom/sepolicy_vndr sm8550 or qcs8550-common |
| `/sys/class/kgsl/kgsl-3d0/devfreq/{governor,min_freq,max_freq,available_*}` (real path `/sys/devices/platform/soc/3d00000.qcom,kgsl-3d0/devfreq/3d00000.qcom,kgsl-3d0/`) | `vendor_sysfs_kgsl` | LineageOS android_device_qcom_sepolicy_vndr, branch lineage-24.0-caf-sm8550, `generic/vendor/kalama/file_contexts` |
| `/sys/class/kgsl/kgsl-3d0/*` (kgsl's own nodes, e.g. `max_gpuclk`, `min_pwrlevel`) | `vendor_sysfs_kgsl`, except `gpuclk` = `vendor_sysfs_kgsl_gpuclk`, `gpubusy` = `vendor_sysfs_kgsl_gpubusy`, `gpu_model` = `vendor_sysfs_kgsl_gpu_model` | same file |
| `/sys/class/kgsl` itself (the symlink directory) | `vendor_sysfs_kgsl` | same repo, `generic/vendor/common/genfs_contexts` |
| `/dev/cpuctl/top-app/cpu.uclamp.min` | `cgroup` (the v1 cpu controller AOSP mounts at /dev/cpuctl) | system/sepolicy (cgroup fs); every non-app domain may write it (`private/domain.te`: `cgroup:dir w_dir_perms`, `cgroup:file w_file_perms`), so no Hypnos rule is needed |

**SELinux types** hypnos_hwd needs for this spec: `sysfs_devices_system_cpu` and `vendor_sysfs_kgsl`, which
android/system/sepolicy grants (`vendor_sysfs_kgsl` through the `hypnos_hwd_sysfs_rw` attribute), and `cgroup`,
which system/sepolicy grants every non-app domain.

- `vendor_sysfs_kgsl_gpuclk` is not needed: STATS reads the GPU clock from devfreq's `cur_freq`
  (`vendor_sysfs_kgsl`) and falls back to `kgsl-3d0/gpuclk` only on a kernel without devfreq.
- Nothing else. `max_gpuclk`, `min_pwrlevel` and `max_pwrlevel` are `vendor_sysfs_kgsl` but are not needed:
  devfreq `min_freq`/`max_freq` cover them.

The kgsl labels come from file_contexts, not genfs, so ueventd applies them when the device appears. Read the
node's real label on a Thor with `ls -Z` before trusting this table.

The nodes `init.hypnos.perf.rc` writes are allowed for init: `sysfs_zram` (rw) and `sysfs_lru_gen_enabled` (w), in
system/sepolicy android-17.0.0_r1 `private/init.te`; labels from `private/genfs_contexts` (`/devices/virtual/block/zram0`,
`/kernel/mm/lru_gen/enabled`). `/sys/block/zram0` is a symlink into the former.

Notes for the implementation:

- The perf HAL's boosts go through freq-QoS (msm_performance) and so stack with these floors and caps. A boost can
  lift a cap for its duration, as PROTOCOL.md already says.
- `cpu.uclamp.min` takes a percentage (`"10"` or `"10.00"`); hw.c writes it only where the file exists.
- Values marked "~" are not measured. The bench harness should log `PERF` output, temperatures and frame times per
  profile.

## Deep sleep (opt-in, not built)

A "deep sleep" option freezes background apps while the screen is off. Android's own mechanism for that is Doze.
Forcing deep Doze when the Thor sleeps (`cmd deviceidle force-idle deep`) defers background jobs, alarms, network and
wakelocks of every non-exempt app, without hand-made cgroup freezes. Cached apps are already frozen by the
framework's freezer. Proposed interface, for the Thor menu and hypnos-hwd. **Off by default; risky: messengers and
downloads stop until wake.**

- Setting `deep_sleep=0|1` in hypnos-hwd's settings file, a toggle in the Thor menu or a Quick Settings tile.
- On screen off (hypnos-hwd's SUSPEND path) with `deep_sleep=1`: `cmd deviceidle force-idle deep`. On wake:
  `cmd deviceidle unforce`.
- This needs binder access from hypnos-hwd to system_server's `deviceidle` service, or the menu app (privileged,
  `DEVICE_POWER`) doing it. Neither is built.

## How to measure

Run every comparison on the same Thor, same apps, same settings, release-keys build vs the switch flipped:

| What | Command |
|---|---|
| idle RAM | `adb shell dumpsys meminfo` (Total/Free/Used RAM, ZRAM), 5 min after boot, screen on in the launcher |
| zram state | `adb shell cat /sys/block/zram0/comp_algorithm /sys/block/zram0/disksize /sys/block/zram0/mm_stat` |
| lmkd kills | `adb logcat -b events | grep -E 'killinfo|lmk'` |
| cached apps | `adb shell dumpsys activity lru` |
| freezer/compaction | `adb shell dumpsys activity settings`; `dumpsys activity | grep -i frozen` |
| pinned files | `adb shell dumpsys pinner` |
| compile state | `adb shell pm art dump <package>` |
| launch time | `adb shell am start -W -n <component>` (TotalTime), 10 runs, cold (`am force-stop`) and warm |
| frame pacing | `adb shell dumpsys gfxinfo <package> framestats`; perfetto with `gfx`, `view`, `sched`, `freq` |
| profiles | `hypnos-hwc PERF`, `/sys/devices/system/cpu/cpufreq/policy*/scaling_{governor,min_freq,max_freq}` |
| tracing daemons | `adb shell getprop persist.traced.enable; adb shell ps -A | grep traced` |

## Unverified

- Nothing was built into an image: `perf.mk` was parsed by GNU make with every switch combination;
  tools/gaming-lineage/validate compiles and links the overlay with the SDK's aapt2 and checks
  `init.hypnos.perf.rc` against init's own keyword tables (not `host_init_verifier`).
- That the vendor zram setup actually runs on a Thor (it depends on the proprietary script being shipped and on
  `/sys/block/zram0` existing). Check `cat /proc/swaps` on a device; if it is empty, the fallback is a zram line in
  a product-side fstab, which this tree doesn't do.
- The kernel's default zram compressor (assumed lzo-rle).
- Cocoon's install path (it is a prebuilt; ThorMenu's is android/thormenu/Android.bp's).
- All profile frequency fractions.
