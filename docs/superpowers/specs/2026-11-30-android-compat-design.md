# Android apps on the Thor's Linux: design (android-compat)

State: **DESIGN GATE**: waiting for the owner's answers. Nothing is built into BananaOS or deployed to the Thor.
Written 2026-11-30 by the android-compat agent. Store, install and update UX belongs to the `aurora-store` agent; this
doc covers the runtime underneath it.

Owner's request: *"get a compatibility layer working for Android apps, making them run near identical on the device
compared to Android OS."*

## 1. What "near identical" means here

The yardstick is the Thor's own stock Android (AYN 377, Android 13), which is still on the internal UFS. An app is
"near identical" when it has:

| # | Criterion | Stock Android on the Thor |
|---|---|---|
| G | GPU: full GLES 3.2 + Vulkan, hardware accelerated | Adreno blob driver (KGSL) |
| D | Displays and touch: both panels, touch on each | Two displays; apps can use the second one (Presentation API) |
| C | Controller: the built-in pad and a DualSense show up as Android gamepads | yes |
| A | Audio: speakers and headphones, low latency | yes |
| P | Performance: native ARM64 code, no CPU emulation | yes |
| S | Play-Services apps: Google sign-in, push messages, Play Integrity | GMS (the owner disables Google) |
| I | Integration: launch from the menu, sleep/resume, Wi-Fi, storage | yes |

## 2. What the Thor gives us today (checked on the device, read-only, 2026-11-30)

| Fact | Evidence | Matters for |
|---|---|---|
| ROCKNIX nightly 20261113 (`BUILD_ID 71c63101`), kernel **7.2.0** (gcc 16.2), running from the **internal UFS** (`/flash` = sda18, `/storage` = sda19, 61 GB free). The SD card (`mmcblk0p1`, exFAT) holds games only | `/etc/os-release`, `mount` | where things go |
| **No binder**: `# CONFIG_ANDROID_BINDER_IPC is not set`, no `/dev/binder*`, no binderfs. This is also true of ROCKNIX `next` today (kernel 7.3.5) | `/proc/config.gz`; `projects/ROCKNIX/devices/SM8550/linux/linux.aarch64.conf` | Waydroid, Lepton, Redroid, Anbox all need it |
| **No KVM**: `CONFIG_KVM=y` but `kvm [1]: HYP mode not available`, no `/dev/kvm`. EL2 belongs to Qualcomm's hypervisor (Gunyah) | `dmesg` | rules out every VM route |
| Modules load freely: `CONFIG_MODULES=y`, **no** module signing, **no** MODVERSIONS, **no** LoadPin or lockdown, `kptr_restrict=0` (root can read every symbol's address) | `/proc/config.gz`, `/proc/sys/kernel/kptr_restrict` | an out-of-tree binder module is possible (§4.1) |
| Container basics are there: all namespaces, cgroup2, seccomp, `memfd_create` (Android 12+ needs no ashmem), PSI=y (lmkd), FUSE, ext4, loop, overlayfs/bridge/veth/tun/nf_tables/xt_MASQUERADE as modules. **No device-mapper, no EROFS, no SELinux** | `/proc/config.gz`, `/lib/modules/7.2.0` | Waydroid's needs are met apart from binder; SELinux off is normal for Waydroid |
| 32-bit apps possible: `CONFIG_COMPAT=y`, `allow_mismatched_32bit_el0`, AArch32 on CPUs 0-2, 5-6 | `/sys/devices/system/cpu/aarch32_el0` | older 32-bit-only APKs |
| GPU: msm DRM, `/dev/dri/renderD128`; host Mesa **26.2.4** (freedreno + Turnip) | `/usr/lib/libgallium-26.2.4.so` | Android's Mesa must know Adreno 740 |
| Sway 1.11, PipeWire + pipewire-pulse, inputs: `AYN Odin2 Gamepad`, `top_touchscreen`, `bottom_touchscreen`, InputPlumber, DualSense | `sway --version`, `/sys/class/input` | display, audio, input plumbing |
| 7.4 GB RAM (~4-6 GB available when idle), 7.4 GB swap | `/proc/meminfo`, `free` | an Android container costs ~1.5-2 GB |
| **Stock Android 13 is still on the UFS**: `super` (LP metadata, slot a: system 952 MB, vendor 1.6 GB, product 1 GB, all **ext4**; they are **fragmented** and still have `-cow` snapshot partitions), userdata 24 GB, OpenABL v1.2 (Vol Up at power-on picks Android or Linux) | `/sys/class/block/*/uevent`, super metadata parsed on the PC (`/data2/android-compat/probe/super-head.bin`) | route F and the "real Android" fallback (§3) |

## 3. Routes compared

Scores: ✅ like Android · 🟡 works with limits · ❌ missing or not possible.

| Route | Kernel needs | G | D | C | A | P | S | Verdict |
|---|---|---|---|---|---|---|---|---|
| **A. Waydroid** (LXC container running a full LineageOS 20 = Android 13; the official arm64 images) | binder + binderfs | ✅ Mesa 26.0.8 freedreno + Turnip, knows FD740 (checked in the 2026-10-22 vendor image) | 🟡 Android sees **one** display. Each app can be its own sway window on either panel ("multi-window"), and touch works where the window is | 🟡 evdev gamepad passthrough (needs testing with InputPlumber) | 🟡 via pipewire-pulse, more latency than Android | ✅ native ARM64, container overhead only | 🟡 GAPPS image: Google sign-in after registering the device as uncertified; Play Integrity **fails** (banking, some DRM, a few games). VANILLA + Aurora Store: no Google at all | **Best general route.** Closest to a real Android that runs alongside the menu |
| **B. Lepton** (Valve's Waydroid fork for the Steam Frame, open source since 2026-09, MIT + GPL-3.0) | binder + binderfs (its `binderctl` mounts binderfs) | ✅ maps the host's Mesa into the container; built for Adreno 7xx under Linux, like ours | 🟡 hides the Android window by default, one app per container | 🟡 Steam input | 🟡 | ✅ | ❌ cuts Android services on purpose, no general apps, no Google | Interesting **for games only**, later. No prebuilt image (needs a full Android build), Steam-centred, podman |
| **C. Android Translation Layer (ATL)** (reimplements the Android framework on Linux, GTK4; Alpine edge/testing has an aarch64 package from 2026-10-24) | **none** | 🟡 uses the host's Mesa directly (GLES via EGL) | 🟡 one Wayland window per app, any panel | 🟡 partial | 🟡 | ✅ | ❌ no Play Services, many APIs missing | **Not near identical**: runs a small list of simple apps and games. The only route that needs no kernel change at all. Fallback if binder is refused |
| **D. Virtual machine** (crosvm/QEMU + virtio-gpu/Venus, like Cuttlefish) | KVM | ❌ | | | | | | **Not possible**: no EL2 (`HYP mode not available`). Without KVM it would be pure CPU emulation: far too slow |
| **E. Anbox / Redroid** | binder (+ ashmem for Anbox) | 🟡 / ❌ Redroid shows the screen over VNC/scrcpy | ❌ | ❌ | 🟡 | ✅ | 🟡 | Anbox is abandoned (2023); Redroid is for servers. Both worse than A |
| **F. Run the Thor's own stock Android userspace** (`super` partitions) in a container | binder; plus the system images copied out of `super` (no device-mapper) | ❌ AYN's vendor blobs need the downstream kernel's KGSL, QMI audio, sensors; mainline has none of that | | | | | 🟡 GMS is in AYN's system image, but Play Integrity would still fail | **Not workable** for the vendor half. Mixing AYN's system with Waydroid's vendor is an untested GSI-style experiment with no gain over A |
| **G. Boot the real Android** (already installed, OpenABL dual boot) | none | ✅ | ✅ both panels | ✅ | ✅ | ✅ | ✅ | **Identical by definition**, but it is a reboot, not a layer. Worth a "Restart into Android" item in the menu (see Q6) |

Sources: Waydroid OTA feeds (`ota.waydro.id/.../waydroid_arm64`: system lineage-20.0-20260927, vendor 20261022),
`gitlab.steamos.cloud/frame-public/lepton` (README, `compat_tool/liblepton/mounting.sh`, `binderctl`),
`pkgs.alpinelinux.org` (android-translation-layer, waydroid 1.6.3 for aarch64), ROCKNIX `next` tree.

## 4. Recommendation: Waydroid (A), started on demand, with binder from one of two sources

Waydroid gives the most Android for the least new code: a real Android 13 with its own package manager, so APK
installs, updates, Aurora Store and (if wanted) Google all behave as on a phone. Everything except binder is already
in the ROCKNIX kernel. **The owner has to choose where binder comes from** (Q1):

### 4.1 Binder as an out-of-tree module, loaded at runtime (no new kernel, no new card)

Binder is a `bool` in Kconfig, so it can't simply be built as a module, but its code is self-contained (no core-kernel
code depends on `CONFIG_ANDROID_BINDER*`, checked in the 7.2 tree). It needs 13 kernel functions that are not exported to
modules (`can_nice`, `file_close_fd`, `list_lru_del`, `lock_vma_under_rcu`, `put_ipc_ns`, the four
`security_binder_*` hooks, `task_work_add`, `__wake_up_pollfree`, `zap_vma_range`, `init_ipc_ns`). They are all in the
running kernel, and with `kptr_restrict=0` the loader can read their addresses from `/proc/kallsyms` and pass them as
module parameters.

**Feasibility build done on the PC** (`/data2/android-compat/binder-mod`): the 7.2 binder + binderfs sources with a
small shim (`ksyms.h`, `deps.c`), built against the Thor's kernel tree with the device's own `/proc/config.gz`:
`binder_linux.ko` links, `vermagic: 7.2.0 SMP preempt mod_unload aarch64` matches the running kernel's modules, and
**all 154 symbols it imports are exported by the running kernel** (checked against the device's `/proc/kallsyms`).
It has **not** been loaded on the Thor.

- Good: nothing on `/flash` changes; the module lives in `/storage`; a reboot removes it completely; it fits the
  "no kernel changes that need a new card" rule.
- Risks: a mistake in the shim can oops or panic the kernel (the cure is a reboot, the data is safe); it taints the
  kernel; **every ROCKNIX update needs a rebuild** of the module against that build's exact source (same version
  check as `banana-libcheck`: refuse to load when `BUILD_ID` differs); the final build must use ROCKNIX's own source at
  `71c63101` and ideally its gcc 16 toolchain (the test build used BananaOS's ROCKNIX-derived tree and gcc 14).
- A binder module can't be unloaded; "off" means a reboot.

### 4.2 Binder built into a rebuilt ROCKNIX kernel (clean, but a new kernel file)

- Config (in ROCKNIX's `projects/ROCKNIX/devices/SM8550/linux/linux.aarch64.conf`, or BananaOS's
  `buildroot/board/thor/linux-thor.fragment` for the BananaOS Thor image):
  ```
  CONFIG_ANDROID_BINDER_IPC=y
  CONFIG_ANDROID_BINDERFS=y
  CONFIG_ANDROID_BINDER_DEVICES=""
  ```
  Built-in only (Kconfig `bool`). The module ABI (`vermagic`) stays the same, so ROCKNIX's modules in `SYSTEM` keep
  loading.
- Build: ROCKNIX at `BUILD_ID 71c63101` (the running nightly), `PROJECT=ROCKNIX DEVICE=SM8550 ARCH=aarch64 make image`
  on `/data2` (hours; only `KERNEL` is used).
- Ship, smallest step: put the new kernel next to the old one on `/flash` (515 MB free): `KERNEL.new` copied, md5
  compared, old one kept as `KERNEL.nobinder`, then renamed into place (memory: boot-partition-write-check). OpenABL
  boots `/KERNEL` from `loader/entries/rocknix.conf`. Whether OpenABL also offers a second loader entry is not known
  (its source is private), so the plan does not rely on that.
- Recovery if it doesn't boot: hold Vol Up → boot ROCKNIX from a **USB stick or SD card** (OpenABL boots both), mount
  sda18, put `KERNEL.nobinder` back. The owner's SD card holds games, so a spare USB stick or card with a ROCKNIX image
  should be ready **before** the swap. Android on the UFS is not touched either way.
- Long term this is the right answer: the BananaOS Thor image (`docs/BUILD-THOR-IMAGE.md`) can carry the three
  lines from day one; a ROCKNIX update would bring back a kernel without binder (the same as it brings back
  `rocknix.conf`).

**My recommendation:** 4.1 for the prototype now (reboot undoes it, no boot files touched), and the three config lines
in the BananaOS Thor image's kernel when that image ships. 4.2 on the running ROCKNIX only if the module turns out
unstable.

### 4.3 How it would sit on the Thor (all reversible)

| Piece | Where | Removal |
|---|---|---|
| Host side: Alpine aarch64 rootfs with `waydroid`, `lxc`, `python3-gbinder`, `dnsmasq` (`apk.static`, nothing installed into ROCKNIX) | `/storage/android/host` (~300 MB) | `rm -rf` |
| Images: LineageOS 20 `system.img` (VANILLA 912 MB or GAPPS 1.3 GB) + `vendor.img` (422 MB, sha256 of the zip checked against the OTA feed) | `/storage/android/images` | `rm -rf` |
| Android's data (`/data` of the container) | `/storage/android/data` | `rm -rf` (= factory reset) |
| Binder module + loader (4.1) | `/storage/android/kmod/<BUILD_ID>/binder_linux.ko` | reboot |
| Starter: `banana-android start/stop/status/install <apk>/launch <package>/list` | `/storage/.banana/root/usr/bin` (overlay) | overlay file |
| Menu: an "Android" tile + one tile per app (Apps tab), Android stops when you go back to the menu (frees ~1.5-2 GB) | banana-ui | overlay file |

Networking: Waydroid's NAT bridge (`bridge`, `veth`, `nf_tables`, `xt_MASQUERADE` modules all exist). Sleep: the
container is frozen with its cgroup on suspend (to be tested).

### 4.4 What "near identical" will and won't be with route A

- **Will:** same APKs, real Android 13 framework and Play Store/Aurora behaviour, native ARM64 speed, hardware GL and
  Vulkan on the Adreno 740, touch on whichever panel the app's window is on, audio through PipeWire.
- **Won't (without big extra work):** apps that use the second screen (Android sees one display), Play
  Integrity-gated apps (banking, some streaming DRM, some games), Android's own low-latency audio path, the stock
  Adreno blob's exact driver behaviour (Mesa instead: emulators like Dolphin/Azahar Android already run on Turnip, but
  a few games hit driver bugs).

### 4.5 Next steps after approval (each with a device check under `/run/thor-panels.lock`, DSI error count 0 before and after, both panels grabbed)

1. Rebuild the module against ROCKNIX `71c63101` with its toolchain; load it on the Thor when idle; mount binderfs,
   create devices, run a binder ping (servicemanager + a client from the Waydroid image). Pass = no oops in `dmesg`.
2. Alpine host rootfs + Waydroid VANILLA in `/storage/android`; boot to the Android home screen on the top panel.
   Measure: boot time, RAM, GL/Vulkan renderer strings (`dumpsys SurfaceFlinger`, `vulkaninfo`), a GPU benchmark APK
   vs. the same APK on stock Android (numbers the owner has seen there).
3. Input and audio: built-in pad + DualSense as Android gamepads, touch on both panels, speaker/headphone switch,
   latency check.
4. Menu integration + `banana-android` CLI contract for the aurora-store agent; tests in `rocknix/tests`.
5. App list from Q3, each judged against stock Android with screenshots.

## 5. Owner questions

1. **Binder source** (§4): the runtime module (no new kernel or card; hacky, must be rebuilt per ROCKNIX update) or a
   rebuilt kernel with binder built in (clean; a new `KERNEL` file on `/flash`, with a USB/SD rescue stick ready
   first)? Or both: module now, built-in in the BananaOS Thor image later?
2. **Google**: VANILLA (no Google; Aurora Store anonymous, as the owner chose on LineageOS) or GAPPS (Google sign-in
   after an uncertified-device registration; Play Integrity still fails)? microG is a possible later middle way.
3. **Which apps matter?** "Near identical" is decided per app: name the ones to test first (e.g. Discord, Brave,
   specific Android games, emulators).
4. **Two screens**: is "each Android app in its own window on a panel you pick" fine, or do you want a whole Android
   desktop on the top panel (and the bottom one for something else)? Apps that use both screens like on stock Android
   are out of reach for now.
5. **Space and memory**: ~2.5-3 GB in `/storage` plus Android's data, and ~1.5-2 GB RAM while Android runs (stopped
   when you return to the menu). OK?
6. **Real Android** is still on the UFS. Also want a "Restart into Android" item (one reboot, everything identical)?
   That needs either holding Vol Up at power-on (no change) or writing OpenABL's boot setting from Linux (a
   bootloader-area write in `misc`: a separate decision).

## 6. Evidence and files

- Device facts: read-only ssh 2026-11-30 (no state changed, no lock needed). The Thor was running Azahar at the time;
  nothing was started, injected or grabbed.
- `/data2/android-compat/binder-mod/` - shim + feasibility build (`binder_linux.ko` sha256 `37941eed...`), not deployed.
- `/data2/android-compat/dl/vendor.zip` - Waydroid arm64 vendor 20261022 (sha256 `89d5fb9a...` = OTA id): Mesa 26.0.8,
  `vulkan.freedreno.so` and `libgallium_dri.so` both list FD740.
- `/data2/android-compat/probe/` - super metadata head, kallsyms names, ROCKNIX SM8550 config, Lepton docs.
- `/data2/android-compat/src/linux-7.2-thor/` - kernel tree (copy of the BananaOS Thor build) prepared with the
  device's config.
