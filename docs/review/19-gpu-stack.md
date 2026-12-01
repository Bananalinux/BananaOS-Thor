# Review 19: the GPU driver stack on the AYN Thor (Adreno 740): a Thor-tuned build, and the plan past it

Scope: the open driver stack the Thor already uses, tuned for this one device. That is the kernel's drm/msm with
Adreno 740 support, Mesa's Turnip (Vulkan) and freedreno (GLES). A new GPU driver written from scratch would be slower
and less correct than these for years. They are the base, and every change below is to them or to how BananaOS uses
them.

Read first: `buildroot/configs/banana_thor_defconfig` (firmware and Mesa options), `buildroot/buildroot-patches`,
`buildroot/patches/mesa3d`, `buildroot/package/thor-gpu-firmware`, `buildroot/board/thor` (kernel config, patches,
device tree), docs THOR-EMULATORS, THOR-TUNING and THOR-OS, reviews 06 and 08, the GPU launchers (`run-dolphin`,
`run-ppsspp`, `run-vita3k`, `run-azahar`, `run-armsx2`, `run-xemu`, `run-flycast`, `run-pc` with `pc-games`,
`run-retroarch`), and the thor-bringup and rocknix-sync skills.

Nothing here has run on a Thor. What was checked on a PC is listed under "Verification". The rest is reasoning from
the sources, and each such item names the measurement that settles it on the handheld (the checklist at the end).

## What changed

| File | Change |
|---|---|
| `buildroot/buildroot-patches/0004-mesa3d-bump-to-26.2.8.patch` (new) | Mesa 26.2.6 → 26.2.8 (hash from Mesa's release notes). It brings the 26.2 branch's three Turnip autotuner lifetime fixes, and others listed below. |
| `buildroot/buildroot-patches/0005-mesa3d-add-shader-cache-size-and-overlay-layer-options.patch` (new) | Two Buildroot options for Mesa: `BR2_PACKAGE_MESA3D_SHADER_CACHE_MAX_SIZE` (→ `-Dshader-cache-max-size`) and `BR2_PACKAGE_MESA3D_VULKAN_LAYER_OVERLAY` (→ `-Dvulkan-layers=overlay`, the fps/frame-time overlay used to measure). |
| `buildroot/patches/mesa3d/0004-tu-autotune-Correct-the-estimates-with-measured-rend.patch` | Refreshed for 26.2.8: one hunk's context changed, because 26.2.8's GCC 11 fix made `rp_histories` a `unique_ptr` in the constructor's initialiser list. The code is the same. The other four patches apply to 26.2.8 unchanged. |
| `buildroot/board/thor/turnip-drirc.conf` (installed as `/usr/share/drirc.d/01-banana-turnip.conf`) | Keeps `tu_autotune_flags=adapt` for Turnip. Adds `disable_explicit_sync_heuristic` for freedreno in the two compositors, `banana-wl` and `sway` (see "Per-application driver configuration"). |
| `system/rootfs/etc/banana/hw/thor.conf` | `HW_ENV` gains `MESA_DISK_CACHE_DATABASE=1`: Mesa's shader cache as 50 database files, not one file per shader on the card's exFAT. |
| `system/rootfs/usr/libexec/banana/pc-games` (`wine_env`) | Two defaults, each overridable from a game's `env =`. `tu_override_uncached_as_cache_coherent=true` (Turnip's option for x86 code run by an emulator). `MESA_SHADER_CACHE_MAX_SIZE=1G` for the PC games' cache in the ext4 image. |
| `system/tests/gpu-config-test.sh` (new) | Checks three things. The drirc file is well-formed and names only options Mesa declares (with `MESA_SRC=` it is also checked against Mesa's DTD). hw-env exports the cache setting. A launcher's own value still wins. |

Not edited, as the brief asked: the defconfig, `buildroot/Config.in`, `run-wayland`, and the clock and governor
settings. The defconfig lines are below, and the clock advice for banana-thermald is in its own section.

### Defconfig lines for the coordinator (banana_thor_defconfig, next to the Mesa block)

```
# Mesa's on-disk shader cache: each program's cache (one per emulator: their XDG_CACHE_HOME) drops its oldest entries
# past 512 MB instead of Mesa's 1 GB (pc-games sets 1G for its own, in the PC games' image) (buildroot-patches/0005)
BR2_PACKAGE_MESA3D_SHADER_CACHE_MAX_SIZE="512M"
# Mesa's Vulkan overlay layer: fps and frame times over a game, only where VK_INSTANCE_LAYERS=VK_LAYER_MESA_overlay asks
# for it (the Thor's GPU measurements, docs/review/19-gpu-stack.md); 1.7 MB, nothing loads it otherwise
BR2_PACKAGE_MESA3D_VULKAN_LAYER_OVERLAY=y
```

These two need no other change. Checked with `make defconfig` in a Buildroot 2026.02.3 tree with all five
buildroot-patches applied: both lines survive, and `printvars` gives `MESA3D_VERSION=26.2.8` and
`MESA3D_CONF_OPTS=... -Dvulkan-layers=overlay -Dshader-cache-max-size=512M ...`. Nothing else changes.

## The Mesa patches the Thor carries (buildroot/patches/mesa3d)

All five are ROCKNIX's (patches 0013-0017 at ROCKNIX 6cf94dba) and concern only Turnip's autotuner. The autotuner
decides, for each render pass, whether to render in GMEM (tiles in the GPU's 3 MB on-chip memory, with a binning pass
first) or in sysmem (straight to DRAM).

| Patch | What it does | Upstream |
|---|---|---|
| 0001 tu/autotune: Track binning pass for RP duration | Adds the binning pass's own timestamps to a GMEM pass's measured time. Without them GMEM looked cheaper than it is, and the profiled algorithm leaned towards it. | Mesa MR 42953, merged 2026-07-22 as `79e16e72`. In **mesa-26.3.0** and 26.3.1, not in any 26.2.x. |
| 0002 tu/autotune: Stabilize RP hash for replays | Hashes a render pass by a per-image creation counter instead of its GPU address. The same pass then gets the same key in every run of the same call sequence, which a persisted history would need (plan item P6). | MR 42953 (`af16b1ce`), **mesa-26.3.0** and later. |
| 0003 tu/autotune: Estimate GMEM and sysmem time from per-GPU costs | Replaces the fixed byte-count weights with a time model. It uses per-GPU costs measured on retail devices (a table with an **A740 row measured at 680 MHz**) and VSC visibility sizes. `TU_AUTOTUNE_CALIB=off` gives the old heuristic. | ROCKNIX's own (sunshineinabox), "Upstream-Status: Pending". No MR found in Mesa's GitLab (searched "autotune", all states). |
| 0004 tu/autotune: Correct the estimates with measured render pass times | `TU_AUTOTUNE_FLAGS=adapt`, or the `tu_autotune_flags` drirc option **that this patch adds**, times each pass and corrects the estimate per pass. Passes close to a tie sometimes run in the other mode, so both modes get measured. | ROCKNIX's own, pending. |
| 0005 tu/autotune: Add a probe that measures the costs on the GPU | `TU_AUTOTUNE_CALIB=force` measures the cost table at device creation, `export=<path>` writes it, and `log` prints the per-pass bandwidth decisions. This is how a Thor-measured row is made (plan P4). | ROCKNIX's own, pending. |

When Mesa moves to 26.3: drop 0001 and 0002, then rebase 0003-0005 onto 26.3's autotuner. 26.3 also has `df96a4da`
"Log autotune's overrides as reasons" and `f5f84133` `TU_DEBUG=gmem_warmup`.

### Why 26.2.8 (buildroot-patches/0004)

The 315 commits between 26.2.6 and 26.2.8 are on the stable branch only. Those that touch the Thor's drivers:

- **Turnip's autotuner**, which the Thor runs in `adapt` mode by default:
  - "Take one RP history reference per RP decided", "Remove latency tracking entries once their spikes are old",
    "Order dropping an RP history reference before its reaping" (MR 46099). These are use-after-free and leak fixes
    in the code the five patches build on. In 26.2.7.
  - The GCC 11 build fix (MR 46491). In 26.2.8.
- **Turnip**: "Disable LRZ for imported depth images", "Lower UBO access sizes before lowering inline uniform blocks",
  "Skip zero sized inline uniform blocks", "Properly wait for mem writes to finish in emit_copy_query_pool_results"
  (occlusion-query results, used by emulators), "Update input attachment idx when MSRTSS internal is used", "mark
  dynamic descriptor sizes of empty shaders unknown".
- **ir3, the shader compiler shared by both drivers**:
  - "count half registers when deciding to double the thread size": a wrong choice here costs occupancy.
  - "don't emit alias.rt for relative const movs".
  - "don't read past the end of user constant buffers".
  - "wait for the indirect grid copy before loading it".
- **freedreno**: "Don't double-close imported syncobj fd", plus the gallium threaded-context render-pass-info fixes
  (`util/tc`, ten commits) that freedreno uses.
- **WSI**: "vulkan/wsi: Preserve the swapchain image type", "egl/wayland: clear back after buffer allocation fails".

ROCKNIX's own image is on Mesa **26.2.4** (`packages/graphics/mesa/package.mk` at both ROCKNIX pins). So the autotuner
it ships in `adapt` mode by default lacks the 26.2.7 lifetime fixes. That is worth reporting to ROCKNIX (see the
ROCKNIX section).

How the bump stays compatible with the Makefile's patch step: the Makefile applies each buildroot patch unless
`git apply --reverse --check` says it is already in. If 0004 edited 0002's version line, 0002 would then neither
reverse-check nor apply, and the next run of that step would fail. So 0004 sets `MESA3D_VERSION` (and
`MESA3D_HEADERS_VERSION`) a second time, further down the `.mk`, and appends the 26.2.8 hashes. Checked in three
cases: a fresh Buildroot (0001-0005 apply), a second run (all five "already applied"), and a Buildroot that has only
0001-0003 from before (they stay, 0004 and 0005 apply).

If the coordinator would rather stay on 26.2.6: delete buildroot-patches/0004 and restore patches/mesa3d/0004 from
git. Everything else here holds on 26.2.6. Every option named in this review was checked against both trees.

## Mesa built for this device only

What Buildroot gives the Thor's Mesa, from `make printvars` with the Thor's defconfig and these patches:

| Concern | Setting | Notes |
|---|---|---|
| Drivers | `-Dgallium-drivers=freedreno -Dvulkan-drivers=freedreno` | Exactly freedreno and Turnip. No swrast, zink, panfrost or others. `-Dfreedreno-kmds=msm` is Mesa's default (no kgsl, virtio). |
| APIs and platforms | `-Dplatforms=wayland -Degl=enabled -Dgles1/gles2=enabled -Dgbm=enabled -Dglx=disabled -Dglvnd=disabled -Dopengl=true` | Wayland only, no X11. `opengl=true` is required by Mesa for GLES (Buildroot's comment). No libGL is installed without GLX. |
| Release flags | `--buildtype=release` (Buildroot's pkg-meson, as `BR2_ENABLE_RUNTIME_DEBUG` is off), so `b_ndebug=if-release` means NDEBUG | Asserts are off. The optimisation is the defconfig's `-O2` (`BR2_OPTIMIZE_2`), which comes after meson's own `-O3` on the command line, so `-O2` is what applies. |
| CPU | `-mcpu=cortex-a710+nosve+nosve2`, from the toolchain wrapper (`external.mk` sets `GCC_TARGET_CPU`) | Correct for all four core types (X3, A715, A710 and A510 are all ARMv9.0 with SVE fused off). **Checked**: GCC 13 at `-O2 -mcpu=cortex-a710` vectorises a plain loop with SVE (16 SVE instructions in two loops). With `+nosve+nosve2` there are none. The aarch64 build of Mesa below has no SVE instruction anywhere. ROCKNIX uses `-mcpu=cortex-x3+...+nosve+nosve2`: same ISA, X3 scheduling. A Mesa-only `-mtune=cortex-x3` was considered and left out. The driver's CPU work runs on whichever core the emulator's render thread is on, and the tuning model difference is not measurable without a Thor. |
| LTO | **Off** | Mesa 26.2 refuses to configure with `b_lto` unless `-Dallow-broken-lto=true` ("Building Mesa with LTO is not supported", meson.build:51). Not worth a driver that breaks at random. |
| Shader cache | `-Dshader-cache=enabled` (default), `-Dshader-cache-max-size=512M` (new option), `-Dzstd=enabled` (the Thor has `BR2_PACKAGE_ZSTD`) | The cache lives where each launcher's `XDG_CACHE_HOME` says: `/data/<emulator>/cache` on the card, or `/data/banana/cache` from `HW_ENV`. pc-games uses `MESA_SHADER_CACHE_DIR` in its ext4 image with a 1 GB cap. The format is the database one, from `HW_ENV` (next section). |
| Driver config | `xmlconfig` on (expat is a dependency), drirc files in `/usr/share/drirc.d` | Mesa installs `00-mesa-defaults.conf`, `00-turnip-defaults.conf` and `00-msm-defaults.conf`. Ours, `01-banana-turnip.conf`, is read after them. |
| Measuring | `-Dvulkan-layers=overlay` (new option) | `VK_INSTANCE_LAYERS=VK_LAYER_MESA_overlay VK_LAYER_MESA_OVERLAY_CONFIG=fps,frame_timing,gpu_timing,output_file=/data/banana/logs/ovl.csv` (the variable name is checked against the layer's source: it is not `MESA_VK_OVERLAY_CONFIG`). |
| Not built | perfetto (`-Dperfetto=false`: it needs the perfetto SDK, which Buildroot doesn't have) and freedreno's tools (`-Dtools=freedreno`: fdperf, cffdump) | Plan item P8. `MESA_GPU_TRACES=print_csv MESA_GPU_TRACEFILE=<file>` works without perfetto (u_trace, checked in `u_trace.c`). |

**Zink or freedreno for desktop GL?** Keep freedreno, and don't build Zink.
- The menu, RetroArch's cores, the DS emulators, SuperDrastic and the compositors all use GLES. freedreno does GLES
  natively, and Zink would put a GL-to-Vulkan translation layer in their way. THOR-TUNING already records this
  difference from ROCKNIX, which forces Zink for desktop-GL emulators that BananaOS doesn't ship.
- Wine and Box64 draw Direct3D through DXVK and VKD3D-Proton, which is Vulkan straight to Turnip. Only
  `d3d = wined3d` games and native desktop-GL programs would need desktop GL, and this Mesa installs no libGL or
  libOpenGL (no GLX, no glvnd).
- If such a program has to run: first add libglvnd (`BR2_PACKAGE_LIBGLVND`, so Mesa builds `-Dglvnd=enabled` and
  installs libOpenGL) and try it on freedreno. Use Zink (`BR2_PACKAGE_MESA3D_GALLIUM_DRIVER_ZINK`, run per program
  with `MESA_LOADER_DRIVER_OVERRIDE=zink`) only where freedreno measurably fails.

## Per-application driver configuration

### The drirc file (`board/thor/turnip-drirc.conf` → `/usr/share/drirc.d/01-banana-turnip.conf`)

| Driver | Program | Option | Why |
|---|---|---|---|
| turnip | all | `tu_autotune_flags=adapt` | ROCKNIX's choice, kept: each render pass's GMEM/sysmem choice is corrected by its measured time. The option exists only with patch 0004. |
| msm (freedreno) | `banana-wl`, `sway` | `disable_explicit_sync_heuristic=true` | See below. |

Why the compositor entries:
- run-wayland's compositors draw with freedreno's GLES. For clients on linux-drm-syncobj, such as Mesa's Vulkan WSI,
  wlroots' GLES renderer waits on the client's acquire fence through `EGL_ANDROID_native_fence_sync`
  (wlroots-0.19.2 `render/gles2/pass.c:206`).
- freedreno's submit path takes the first in-fence or out-fence as the sign that the process does explicit sync. It
  then sets `no_implicit_sync` on the pipe for good (`freedreno_ringbuffer_sp.c:363`).
- From then on, a client that relies on implicit sync could be sampled before its rendering finishes. That client
  could be an EGL program, Qt's own window beside Azahar's Vulkan ones, or WPE's browser. wlroots' GLES renderer
  does not extract implicit fences itself; only its Vulkan renderer does.
- Mesa turns the heuristic off for Xwayland for exactly this mix (`00-msm-defaults.conf`).

The cost is the implicit sync that every process that never uses fences already has. **To be confirmed on the
Thor**: checklist G7.

**Checked against Mesa's own parser.** A small program linked against the built `libxmlconfig.a` read Mesa's three
installed defaults plus this file (DRIRC_CONFIGDIR). It got:
- `adapt` for any Turnip program, including a DXVK game. That game also keeps Mesa's own
  `tu_autotune_algorithm=prefer_sysmem`.
- `disable_explicit_sync_heuristic=1` for `banana-wl`, `sway` and (Mesa's) `Xwayland`, and 0 for others such as
  `retroarch`.
- An environment variable `tu_autotune_flags=` (empty) overriding the file ("ATTENTION: option value ... ignored").

**Left out on purpose:**
- **Per-emulator GMEM/sysmem overrides** (`tu_autotune_algorithm`, `TU_DEBUG=gmem/sysmem`). `adapt` measures each
  pass, and a fixed choice would override what it measured. They are A/B items instead (checklist G4).
- **Concurrent binning** (`tu_allow_concurrent_binning`). Off in Mesa by default because "it regresses performance on
  desktop games". It is untested on emulators, so A/B with `TU_DEBUG=forcecb` (G5) before setting it for any
  executable.
- **glthread** for GL emulators (`mesa_glthread_app_profile`). It could help CPU-bound GL cores such as GLideN64, but
  it is unmeasured on freedreno. A/B with `mesa_glthread=true` (G6).

Options the brief suggested that do not exist in Mesa 26.2.6 or 26.2.8 for this stack:
- `vk_xwayland_wait_ready`: not declared anywhere in `src/util/driconf.h`, `drirc_gen.py` or the WSI. It would be an
  Xwayland matter, and the Thor runs no X client by default.
- A present-mode drirc option for Turnip: none. The present mode can only be forced with the environment
  (`MESA_VK_WSI_PRESENT_MODE=fifo|relaxed|mailbox|immediate`, `wsi_common.c:278`).

Turnip's full driconf list (from `tu_drirc_gen.py` with the patches) has 32 names.

### Environment

| Where | Setting | Effect | Risk |
|---|---|---|---|
| `thor.conf` `HW_ENV`, so every program unless its launcher sets its own | `MESA_DISK_CACHE_DATABASE=1` | Mesa's default cache is one file per entry in 256 folders (`MESA_DISK_CACHE_MULTI_FILE`). On the card's exFAT each file takes a whole cluster (128 KB at the usual formatting, more on big cards). A 10,000-shader cache of ~4 KB entries would take ~1.3 GB of card for ~40 MB of data, and Mesa's size cap counts only the bytes written. The database mode keeps 50 files per cache, each capped at 1/50 of the maximum size (`mesa_cache_db_multipart.c`). Fewer file creations too, which are slow on exFAT. | It is not Mesa's default. Its file locking (flock) works on any local Linux filesystem. Check G2: `du` of the cache and the second start's stutter, compared with the multi-file mode. |
| `pc-games` `wine_env` | `tu_override_uncached_as_cache_coherent=true` | Turnip's own option ("only useful under x86 emulation"). Host-visible memory asked for uncached comes back cached and coherent; the A740 has the cached-coherent type. Box64's x86 code reading mapped buffers (VKD3D-Proton's upload heaps, native x86 Vulkan games) then reads cached memory instead of write-combined memory, whose reads crawl. DXVK already prefers cached memory on Turnip (its `tilerMode` sets `preferCachedMemory`), so DXVK games gain least. | GPU reads of coherent memory snoop the CPU caches. Coherent means no correctness risk. A/B in G8. A game's `env = tu_override_uncached_as_cache_coherent=false` turns it off. |
| `pc-games` `wine_env` | `MESA_SHADER_CACHE_MAX_SIZE=1G` | Large D3D games make thousands of pipelines. In the 6 GB ext4 image there is room, and fewer evictions mean fewer recompiles (stutter). | none |

`pc-games` also sets `TU_DEBUG=noconform`. On the A740 that is a no-op: the flag only exposes multiview on GPUs
without hardware multiview (`tu_device.cc:183`), and the A740 has it. Harmless, so it was left in.

No other launcher was changed. Per emulator, the settings that matter are the emulators' own (present mode and
vsync, internal resolution, shader compilation mode), and each launcher already keeps its Mesa cache on the card.
The run-* launchers pass their environment through to the program, so all the A/B variables in the checklist can be
tried over SSH (`TU_DEBUG=forcecb /usr/libexec/banana/run-dolphin game.rvz`) without an image rebuild.

### Present modes and latency (Wayland under banana-wl)

- banana-wl offers wp_presentation, tearing-control and linux-drm-syncobj, and (since its phase 2) its own
  `wp_fifo_v1` and `wp_commit_timing_v1` (`system/banana-wl/pacing.c`), which Mesa 26.2's Wayland WSI uses when present.
  Correction: wlroots 0.19 does NOT ship managers for these (they arrived in 0.20), so banana-wl implements them on
  0.19's surface commit locks (docs/review/09-compositor.md, "Phase 2")
  (`wsi_common_wayland.c:1527-1533`).
- Without them, Turnip's FIFO throttles on frame callbacks. MAILBOX never blocks: the compositor shows the newest
  frame at its next refresh.
- For emulators that pace themselves (Dolphin, PPSSPP, Flycast and Azahar all throttle on emulated time or audio),
  MAILBOX gives the lowest latency without tearing. FIFO adds up to one refresh (8.3 ms at the top panel's 120 Hz).
- This should be set in each emulator's own vsync or present setting, not forced. `MESA_VK_WSI_PRESENT_MODE` would
  also hit programs that rely on FIFO to pace, such as Wine games.
- Done: banana-wl implements both protocols itself (wlroots 0.19 has no managers for them); Mesa's use of them is
  still to be checked on a Thor with the overlay layer.

### DXVK and VKD3D-Proton on Turnip

Checked against the sources pc-games downloads (DXVK v3.1.1 `src/dxvk/dxvk_device.cpp`,
`src/util/config/config.cpp`, `dxvk.conf`; VKD3D-Proton v3.0.1 `libs/vkd3d/device.c`):

- **Both detect Turnip by driver ID.** DXVK turns on `tilerMode` (`preferRenderPassOps`, `preferCachedMemory`) for
  `VK_DRIVER_ID_MESA_TURNIP` (dxvk_device.cpp:725). It also skips its constant-array lowering for Turnip (:827).
  VKD3D-Proton turns on `tiler_renderpass_barriers` and `tiler_suspend_resume` (device.c:3822-3831). Nothing has to
  be forced, and `dxvk.tilerMode` should stay `Auto`.
- **Mesa's own defaults for DXVK and vkd3d engines** (00-turnip-defaults.conf) stay in force:
  - `prefer_sysmem` autotune;
  - D3D rounding of texture coordinates;
  - alpha-to-coverage emulation;
  - fast border colours;
  - softfloat32 for vkd3d (SM 6.2 denorms).
- **Per-game options that matter on the Thor**, all in DXVK 3.1.1's dxvk.conf. Set them through a game's `env =`, as
  `DXVK_CONFIG="key=value;key=value"`, which DXVK reads after `dxvk.conf` (config.cpp:1756):
  - `dxgi.maxFrameLatency = 1`: one frame queued instead of DXVK's default, for input latency in GPU-bound games;
  - `dxgi.syncInterval = 0` with the emulator-style pacing above;
  - `dxgi.customVendorId = 10de`, for games that refuse Qualcomm's vendor ID (0x5143);
  - `dxgi.maxDeviceMemory`, which pc-memory already sets from the RAM;
  - `dxvk.numCompilerThreads` (0 is all eight cores). Try 4, so that shader compiles stay off the X3 and A715s while
    Box64's JIT runs there;
  - `d3d11.cachedDynamicResources = "a"` only for a game that reads back dynamic buffers (CPU readbacks crawl through
    Box64).
  - None of these should be global: each is per game, measured.
- **VKD3D_CONFIG**: no Turnip-specific flag is needed. `VKD3D_SHADER_CACHE_PATH` is already set (pc-games).
  VKD3D-Proton's `VKD3D_FEATURE_LEVEL` can stop a game from refusing a missing D3D12 feature.

## Kernel side (drm/msm, Adreno 740)

Checked against Linux 7.2's sources (`drivers/gpu/drm/msm`, `arch/arm64/boot/dts/qcom/sm8550.dtsi`) with ROCKNIX's
patches as the Thor applies them.

| Item | Finding | Proposal |
|---|---|---|
| Firmware names | The catalog entry for chip 0x43050a01 asks for `a740_sqe.fw` and `gmu_gen70200.bin`. `adreno_request_fw` tries `qcom/<name>` first. The zap shader comes from the device tree: `firmware-name = "qcom/sm8550/a740_zap.mbn"` (qcs8550-ayn-common.dtsi). thor-gpu-firmware installs exactly `qcom/a740_sqe.fw`, `qcom/gmu_gen70200.bin` and `qcom/sm8550/a740_zap.mbn`. | Matches; nothing to do. The firmware is requested at the first open of the DRM device (`msm_open` → `load_gpu`), after the root is mounted, so `DRM_MSM=y` built in is fine. (Review 06 already notes `REDISTRIBUTE = NO` is wrong for LICENSE.qcom.) |
| Preemption | A740 has `ADRENO_QUIRK_PREEMPTION`, and `enable_preemption=-1` (auto) gives 4 rings. wlroots asks for a high-priority EGL context (`EGL_IMG_context_priority`), and freedreno maps it to a high-priority submit queue. So the compositor's frame can preempt a long emulator frame. | Keep it on. Check G9 (the compositor's frames on time while a GPU-bound game runs). `msm.enable_preemption=0` on the command line is the fallback if the GPU hangs on preemption. |
| IFPC (inter-frame power collapse) | Not upstream for A740. ROCKNIX's `2-linux-0004` adds `ADRENO_QUIRK_IFPC` and the A750 reglist ("Same as overclocked Adreno 741"). It applies to 7.2 (checked; a cosmetic "patch ends in middle of line" warning). The GMU then power-collapses the GX rail between frames. | Keep it: idle power between frames at 60 fps. This is the riskiest GPU patch the Thor carries. A740 is not A750, and upstream enables IFPC only where it was validated. Watch for `gmu` timeouts or "hang" in dmesg (G10). If they appear, drop 0004 in the board's own patches first, before suspecting Mesa. |
| GMU rails | ROCKNIX `0120` (GPU_CC needs CX/MX/MXC) and `0121` (rpmhpd keeps gfx/gmxc at their lowest working corner until sync_state, so the GMU's first ramp and ACD calibration work). | Needed; keep both. They are why the GPU comes up at all on some boots. |
| GEM | ROCKNIX `0505` fixes a race in `msm_gem_close` versus `msm_gem_vma_put` (`LIST_POISON` in `drm_gpuvm_bo_find`). | Keep. It's a crash fix that matters with many short-lived BOs (DXVK, emulators reallocating). |
| OPP table | `sm8550.dtsi` lists 220, 295, 348, 401, 475, 550, 615 and **680 MHz**, with the comment "Speedbin needs more work on A740+, keep only lower freqs". There is no `opp-supported-hw` and no speed-bin nvmem cell, so `a6xx_read_speedbin` finds no fuse and reports 0xffff. Qualcomm's own kernel has a higher level only on the "for Galaxy" bin (719 MHz on SM8550-AC). The Thor's part (QCS8550 in the device tree's name) is not known to be that bin. | **Don't add frequencies.** 680 MHz is the top that is safe on every part. Adding 719 MHz needs the speed-bin fuse wired in (DT nvmem cell + the catalog's `speedbins` for 0x43050a01) and the bin confirmed. On the Thor's stock Android: `cat /sys/class/kgsl/kgsl-3d0/gpu_available_frequencies` and `.../gpu_model` (G11). ROCKNIX's "gpu_overclock 1 GHz" is past every bin's corner. THOR-TUNING already says BananaOS doesn't offer it. |
| msm module parameters (built in, so on the kernel command line as `msm.<name>`) | All defaults are right for the Thor: `enable_preemption=-1`, `enable_eviction=1` (GEM buffers can go to zram under pressure: right for 8 GB with PC games), `num_hw_submissions=8`, `address_space_size=0` (the a7xx default, a large per-process VA), `hang_debug=0`, `disable_acd=0` (ACD stays on: it lowers voltage margins). | None to set. For bring-up only: `msm.hang_debug=1` when chasing a GPU hang. |
| Kernel config | `DRM_MSM=y`, `DRM_MSM_GPU_STATE=y` (devcoredump), `QCOM_LLCC=y` (the GPU's system-cache slices), `ARM_SMMU_QCOM=y` (per-process page tables), `SM_GPUCC_8550=y`, `DEVFREQ_GOV_SIMPLE_ONDEMAND=y`, `SYNC_FILE=y`, `DEVFREQ_THERMAL=y`. `FTRACE` is **off**, so msm's GPU tracepoints (and perfetto's kernel side) are not available. | Nothing for the release image. For a measurement image, a fragment with `CONFIG_FTRACE=y CONFIG_FUNCTION_TRACER=n CONFIG_GPU_TRACEPOINTS` would let the plan's perfetto item see the msm submit and retire events. It costs a little everywhere, so it stays out of the default. |
| Thermal | `sm8550.dtsi`'s `gpuss-*` zones throttle the GPU through devfreq cooling at 85 °C (passive) and are critical at 110 °C. The Thor's dtsi adds fan trips at 70, 75 and 80 °C. | No change; banana-thermald's fan follows the hottest `gpuss*` zone. |
| ROCKNIX's series for a7xx | Of the 71 patches, the ones for the GPU itself are 0004 (IFPC), 0120/0121 (rails), 0505 (GEM race) and 0122 (sm8550 interconnect QoS, which also governs the GPU's DRAM path). The rest of the msm ones are display (DPU: inline rotation 0066 and 7.2-0013/0018, qseed, DSC, `hw_done` before the flip event). | All carried already. None to add. |

No kernel patch or fragment was added. Each change considered either has a cost or risk the PC can't measure (FTRACE,
IFPC, a 719 MHz OPP) or is already right.

## GPU clocks: recommendations for banana-thermald (not changed here)

msm's devfreq is `simple_ondemand` with `upthreshold=50`, `downdifferential=10` and **50 ms polling**
(`msm_gpu_devfreq.c:124,155`). It also boosts when userspace waits on a fence, and the GPU suspends after 66 ms idle.
The OPPs are 220 to 680 MHz (above).

1. **The menu**: leave the GPU alone. The menu draws in software, and the GPU is runtime-suspended while it is up.
   `powersave` changes nothing there.
2. **Heavy emulators** (GameCube/Wii, PS2, Vita, 3DS at 2x+, Xbox, PC games): keep `simple_ondemand` and raise
   **`min_freq` to 401-475 MHz** for the game's duration. A 50 ms poll at 16.7 ms frames means a scene change runs
   three frames at the old clock before the clock rises: visible stutter. A floor removes most of that at little
   power cost. Alternatively, `polling_interval` 50 → 20 ms (devfreq sysfs, if it is writable on this kernel).
3. **"performance" (680 MHz fixed)** only for the systems that need it. Review 08's PERF-05 already found it wasted
   on light systems.
4. **Never above 680 MHz**: there is no OPP, and see the OPP row above.
5. **The autotuner's model is calibrated at the GPU's maximum** (`pdev->max_freq`, the top OPP, not the devfreq cap).
   A thermald cap below 680 MHz makes its GPU-cycle costs optimistic. `adapt` corrects this with measured times, but
   a GPU capped for long would be better served by a Thor calibration at that clock (plan P4).
6. **Measure with**: `/sys/class/devfreq/3d00000.gpu/{cur_freq,trans_stat}`; per-process GPU busy from DRM fdinfo
   (`grep drm- /proc/<pid>/fdinfo/<fd of /dev/dri/card0>`: `drm-engine-gpu` ns and `drm-cycles-gpu`, which msm
   reports); `gpuss-*` temperatures.

## What applies to the ROCKNIX image (rocknix/, the primary route)

ROCKNIX builds its own Mesa: 26.2.4 at both pins, with its own patches including these five autotune ones, its
pre-rotation patches and `01-rocknix-turnip.conf` (`adapt`). Its own kernel config and firmware also apply. So:

| Change here | On ROCKNIX |
|---|---|
| Mesa 26.2.8 and the Buildroot options | Doesn't apply. **Report to ROCKNIX**: 26.2.4 lacks the three autotuner lifetime fixes of 26.2.7 (MR 46099). Those are in the code their `adapt` default runs, so a bump to 26.2.8 is worth it. Their 0004 needs the same one-hunk refresh as here. |
| drirc compositor entries | Would apply to ROCKNIX's sway. First check whether ROCKNIX's sway runs on freedreno or on Zink (`095-force_zink`): `tr '\0' '\n' < /proc/$(pidof sway)/environ \| grep MESA`. On freedreno, the banana-frontend package could ship the `msm` section as its own `/usr/share/drirc.d/02-banana.conf`. Not done here, because it changes ROCKNIX's compositor. |
| `MESA_DISK_CACHE_DATABASE` | Not needed: ROCKNIX's `/storage` is ext4, and `thor.conf` isn't used there (the package has its own `hw-thor.conf`). |
| pc-games' `tu_override_uncached_as_cache_coherent` and cache size | **Applies**: pc-games is shared, runs in ROCKNIX's sway in folder mode, and both options exist in Mesa 26.2.4 (checked in its `tu_drirc_gen.py`). |
| Kernel findings, clocks | The same kernel patches and device tree, so everything in those two sections applies. |

## Verification (on this PC, x86-64, 4 shared cores, `-j2`)

| Check | Result |
|---|---|
| Mesa 26.2.8 tarball | sha256 and sha512 match Mesa's release notes (`docs/relnotes/26.2.8.rst` on the 26.2 branch). |
| Five Turnip patches on 26.2.6 and 26.2.8 (`patch -p1 -F0`, as Buildroot does) | 26.2.6: all apply. 26.2.8: 0004 needed the refresh; then all five apply with `-F0`, and the result is identical to applying the old 0004 with the one hunk placed by hand. |
| Buildroot's own patch step | `make mesa3d-patch` in Buildroot 2026.02.3 with the Thor's defconfig and the five buildroot-patches: downloads 26.2.8, checks its hash, applies all five patches. |
| Buildroot patches 0001-0005 | Apply on a fresh tree, are all "already applied" on a second run, and 0004/0005 apply on a tree that had 0001-0003. |
| Kconfig and make variables | Both new options in `.config`, and `MESA3D_CONF_OPTS` carries `-Dvulkan-layers=overlay -Dshader-cache-max-size=512M`. |
| x86-64 build of 26.2.8 + patches with the Thor's options (freedreno + Turnip, Wayland, EGL/GLES/GBM, no GLX/LLVM, release, NDEBUG, overlay layer, cache size), plus `-Dbuild-tests=true` | `libvulkan_freedreno.so` (18 MB), `libgallium-26.2.8.so`, `libEGL`, `libgbm` and `libVkLayer_MESA_overlay.so` build with no errors. The string `512M` is in the Turnip driver: the compiled-in cache cap. |
| Mesa's unit tests for these drivers | `meson test`: ir3_disasm, ir3_delay_test, fd5_layout, fd6_layout, "tu symbols check", check-xml-includes, xmlconfig, "drirc xml validation": **8/8 OK**. Turnip has no host-runnable unit tests beyond the symbols check, and none of these exercise the autotuner (it needs a GPU). |
| aarch64 cross build (`aarch64-linux-gnu-gcc` 13, `-mcpu=cortex-a710+nosve+nosve2 -O2`, release; expat, zlib and libdrm from Mesa's wraps, no Wayland) | `libvulkan_freedreno.so` (15.8 MB), `libgallium-26.2.8.so` and the overlay layer build with no errors. **0 SVE instructions** in all three: `objdump` searched for z/p registers, `while*` and `ptrue`. The same search finds 16 in a test file built with plain `-mcpu=cortex-a710`. ARMv8.1+ LSE atomics are used (`ldaddal`, `casal`, `swpal`: 341 sites), as they should be on this CPU. |
| drirc file | Valid against Mesa's `driconf.dtd` (`xmllint --dtdvalid`). Every option name is declared for its driver in 26.2.6 and 26.2.8 (Turnip's list from `tu_drirc_gen.py` with the patches; freedreno's from `driinfo_freedreno.h` plus `driinfo_gallium.h`). Mesa's parser gives the values listed above. |
| system/tests | `gpu-config-test.sh` (new): 5/5, and 6/6 with `MESA_SRC`, in sh and busybox ash. `pc-games-test.sh`, `launchers-test.sh`, `post-build-test.sh` and `tune-test.sh` pass. |

Not checkable here:
- Anything that needs the GPU: the autotuner's decisions, the drirc's effect on frame times, the overlay on screen,
  preemption, IFPC.
- The Wayland platform in the aarch64 build: there are no aarch64 Wayland libraries on this PC. The x86 build
  covers that code.

The scratch trees, build logs and the drirc checker (`tools/check_drirc.py`, `tools/drirc_check.c`) are in the
reviewer's scratch directory, not in the repository.

## The bigger plan, ranked by expected FPS (or latency) gain per effort

Estimates, not measurements. Each item names its measurement.

| # | Work | Expected gain | Effort | Measure on the Thor |
|---|---|---|---|---|
| P1 | **A/B the cheap Turnip and freedreno knobs per emulator**: `TU_DEBUG=forcecb` (concurrent binning), `TU_AUTOTUNE_FLAGS=` (adapt off) vs `adapt`, `TU_AUTOTUNE_ALGO=prefer_sysmem/prefer_gmem`, `mesa_glthread=true` for GL cores. Then write the winners into the drirc per `executable=`. | 0-15% per title where a mode was wrong. Concurrent binning helps when binning, not the fragment work, is on the critical path (many draws, low resolution). | Hours (no code: environment and the drirc) | The overlay's frame times over a fixed 60 s scene (checklist G4-G6), three runs each. |
| P2 | **GPU clock floor for heavy emulators** (banana-thermald, above). | Fewer 50 ms ramp stalls: frame-time spikes at scene changes, not average FPS. | An hour (thermald profile) | 1% low frame times in the overlay's CSV; `trans_stat`. |
| P3 | **Pre-rotated presentation and direct scan-out on the portrait panels.** Mesa's Wayland WSI to offer `VK_SURFACE_TRANSFORM_ROTATE_90` (ROCKNIX's Mesa pre-rotation patches) and set `wl_surface.set_buffer_transform`. banana-wl then scans the client's buffer out without composing. This needs the DPU to take that buffer (UBWC, plane size), and ROCKNIX's DPU inline-rotation patches are the other way to get there. | Removes one full-screen composition pass per frame per panel. At the top panel that is 8.3 MB read plus 8.3 MB write per frame, about 1 GB/s at 60 fps, and roughly 0.3-0.6 ms of GPU per frame: a few % FPS when GPU-bound. **One frame less latency** where direct scan-out lands. | Days to weeks (Mesa WSI patches, banana-wl scan-out policy, testing every emulator) | `cat /sys/kernel/debug/dri/0/state` (whose buffer is on the plane); a 240 fps camera on an LED plus button press; GPU busy % from fdinfo with and without. |
| P4 | **A Thor-measured autotune row and a per-clock calibration** with patch 0005's probe: `TU_AUTOTUNE_CALIB=force,export=/data/banana/logs/calib-<mhz>.txt` at 680, 475 and 401 MHz (devfreq min=max). Then send the row to ROCKNIX and upstream. | The model's first guesses right from the first frame and at capped clocks. Matters most for short scenes, before `adapt` has measured. | A day on the device, then a one-line table change | `TU_AUTOTUNE_CALIB=log` decisions vs the forced-mode frame times. |
| P5 | **Emulator hot paths in Turnip.** Profile CPU time in the driver while a game runs (`perf record -g` on the X3 core): command-buffer recording, descriptor updates, pipeline creation and ir3 compiles (Dolphin's and PPSSPP's pipeline churn, DXVK's GPL links). Patch where Turnip is the bottleneck, upstream first. | Unknown until profiled. Shader-compile stutter is the usual one, and where it dominates, gains there are large. | Weeks, case by case | `perf` (needs `BR2_PACKAGE_LINUX_TOOLS_PERF` in a measurement image); `MESA_GPU_TRACES=print_csv` per-render-pass GPU times. |
| P6 | **Persist the autotuner's history per program** (keyed by patch 0002's stable hashes) in the program's cache folder, so `adapt` starts from the last session's measurements instead of from the model. | The first minute of every game: fewer wrong-mode passes before the history fills. | A week (Turnip patch, file format, invalidation by Mesa build ID), better done upstream | Frame times of the first 60 s, first vs second start. |
| P7 | **banana-wl: wp_fifo_v1 and wp_commit_timing_v1** (done in banana-wl's pacing.c; wlroots 0.19 has no managers for them). | Correct FIFO pacing for Vulkan clients, without frame-callback throttling. Smoother 60-on-120 Hz. | An hour (banana-wl owner) | The overlay's frame-time variance with FIFO. |
| P8 | **A measurement image**: Mesa `-Dtools=freedreno` (fdperf for the GPU's counters, needs ncurses and libconfig), `-Dperfetto=true` with Buildroot packaging of the perfetto SDK and `pps-producer`, and a kernel fragment with FTRACE for msm's tracepoints. | None by itself; it's how P3 and P5 get measured properly. | Days (Buildroot packaging) | n/a |
| P9 | **Upstream the Thor-relevant bits**: the A740 calibration row; ROCKNIX's 0003-0005 as a Mesa MR (as MR 42953 was for 0001/0002); the compositor heuristic (a fix in freedreno's heuristic, so wlroots compositors are covered without drirc entries); the speed-bin table for 0x43050a01 in drm/msm once the fuse values are known. | Maintenance: nothing to rebase at each Mesa or kernel bump. | Ongoing | n/a |

GMEM versus sysmem at the Thor's two panel sizes:
- The A740 has 3 MB of GMEM.
- A 1920x1080 colour+depth target (RGBA8 + D24S8, 8 bytes per pixel, no MSAA) is 16.6 MB, so at least 6 bins. The
  bottom panel's 1240x1080 is 10.7 MB, at least 4 bins. 4x MSAA multiplies both by four.
- Only the final passes run at panel size: the emulator's output blit and Wine games rendering at the panel's mode.
  Emulators render at their internal resolution, so their render-pass costs depend on that setting, not the panels.
- That is why per-pass measurement (`adapt`) beats a per-panel rule, and why P4 calibrates the costs rather than
  fixing modes.

## Thor test checklist (for the agent with the handheld)

Over SSH (thor-bringup skill). Logs go to `/data/banana/logs`. Each item: what to run, and what pass looks like.

- **G1. The driver loads.**
  - Run: `vulkaninfo --summary` (if vulkan-tools is on the image), or start Dolphin and read `/data/banana/logs/dolphin/last.log`.
  - Also: `dmesg | grep -iE 'adreno|gmu|a740|zap'`.
  - Pass: Turnip reports "Turnip Adreno (TM) 740" and Mesa 26.2.8; dmesg shows the zap shader loaded and no GMU errors.
- **G2. The shader cache.**
  - Run: start a Dolphin game twice. After the first run: `ls /data/dolphin-emu/cache/mesa_shader_cache_db/` (50 `part*` folders) and `du -sh` of it.
  - Then quit, run `MESA_DISK_CACHE_DATABASE=0` once into a fresh `XDG_CACHE_HOME`, and compare `du -sh` with `du -sh --apparent-size`.
  - Pass: the database form uses far fewer clusters for the same entries, and the second start has no compile stutter.
- **G3. The overlay works.**
  - Run: `VK_INSTANCE_LAYERS=VK_LAYER_MESA_overlay VK_LAYER_MESA_OVERLAY_CONFIG=fps,frame_timing,gpu_timing,output_file=/data/banana/logs/ovl-%p.csv /usr/libexec/banana/run-ppsspp <game>`.
  - Pass: an overlay on the top panel, and a CSV with frame times. This is the tool for G4-G8.
- **G4. Autotune A/B.**
  - Run: the same 60 s scene in Dolphin (a GameCube game at 2x), PPSSPP (3x), Azahar and Flycast, each with the
    default (`adapt`), `TU_AUTOTUNE_FLAGS=` (empty: adapt off), `TU_AUTOTUNE_ALGO=prefer_sysmem` and
    `TU_AUTOTUNE_ALGO=prefer_gmem`.
  - Also: `TU_DEBUG=startup` logs the autotune config at start.
  - Pass: `adapt` is within noise of the best fixed mode for each. If a fixed mode wins by >5%, add an `executable=` entry to the drirc.
- **G5. Concurrent binning.**
  - Run: the same scenes with `TU_DEBUG=forcecb` and with `TU_DEBUG=nocb`.
  - Pass: no rendering errors. Report the frame-time difference, and enable `tu_allow_concurrent_binning` per executable where it wins.
- **G6. glthread for GL cores.**
  - Run: RetroArch with Mupen64Plus-Next (GLideN64), with `mesa_glthread=true` and without, on a CPU-heavy N64 scene.
  - Pass: report FPS. If it is better and there are no glitches, add `mesa_glthread_app_profile=1` for `retroarch` under `msm`.
- **G7. The compositor sync fix.**
  - Run: Azahar (Qt window plus Vulkan screens) and the browser under run-wayland. Look for flicker or half-drawn frames.
  - Then compare with the drirc entry removed: `DRIRC_CONFIGDIR=/tmp/empty`, or `disable_explicit_sync_heuristic=false` in banana-wl's environment via run-wayland.
  - Pass: no artefacts with the entry. Report whether they appear without it, which shows whether the entry is needed.
- **G8. Box64 cached-coherent memory.**
  - Run: a D3D12 game (VKD3D-Proton) and a D3D11 game with `env = tu_override_uncached_as_cache_coherent=false` and without (the default is now true). Same scene, `hud = fps`.
  - Pass: equal or better with the default. Report the D3D12 numbers especially.
- **G9. Preemption.**
  - Run: a GPU-bound game under banana-wl with the overlay's `present_timing`. Watch for missed compositor frames while `cat /sys/class/devfreq/3d00000.gpu/cur_freq` stays at 680.
  - Also: `dmesg | grep -i preempt` should show no errors.
- **G10. IFPC.**
  - Run: an hour of mixed play and menu, then `dmesg | grep -iE 'gmu|hang|fault|recover'`.
  - Pass: nothing. Any GMU timeout: try a kernel without ROCKNIX 0004 before anything else.
- **G11. GPU bin.**
  - Run: on the Thor's stock Android (adb shell, root not needed on most builds): `cat /sys/class/kgsl/kgsl-3d0/gpu_available_frequencies`.
  - Pass: report the list. If it tops at 719 MHz, the Thor is the AC bin, and plan item P9's speed-bin work becomes worth doing.
- **G12. Clock ramp.**
  - Run: Dolphin through a scene change with the overlay CSV, with devfreq `min_freq` at 220 MHz (default) and at 475 MHz (`echo 475000000 > /sys/class/devfreq/3d00000.gpu/min_freq`, restored after).
  - Pass: report the 1% low frame times and the battery power (review 08's `pw`). This is the data banana-thermald's profiles need.
- **G13. Calibration** (plan P4).
  - Run: `TU_AUTOTUNE_CALIB=force,export=/data/banana/logs/calib-680.txt` with any Vulkan program, at 680 MHz fixed, then at 475.
  - Pass: two files. Attach them to the report.
