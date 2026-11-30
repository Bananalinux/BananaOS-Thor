# android-compat: implementation plan

Approved 2026-11-30 (coordinator, owner's answers): binder as a runtime **module** built from ROCKNIX's exact source
(`71c63101`) with ROCKNIX's own gcc; LineageOS 20 **without GApps** (Aurora anonymous); each app its own window, full
screen, top panel by default; test Android-only games, media/other apps, Android emulators (ARMSX2/ARMSX3), streaming
(Moonlight/Artemis, Steam Link); ~3 GB + 1.5-2 GB RAM accepted; no "Restart into Android". Nothing written to `/flash`
or the bootloader. First `insmod`: one line to the coordinator first, under `flock /run/thor-panels.lock`, DSI 0
before/after, no game, dmesg recorded.

Scope: the runtime and its command line (`banana-android`). The Android tab, `run-android`, sync and Store UX belong
to the aurora-store agent (their R1-R13 are the acceptance list here).

## Layout in the repo (`rocknix/android/`)

| File | What |
|---|---|
| `binder/{Kbuild,ksyms.h,deps.c,build.sh}` | out-of-tree binder + binderfs: the 7.2 sources copied from the kernel tree at build time, 13 non-exported symbols resolved from `/proc/kallsyms` at load. `build.sh KDIR OUT` writes `binder_linux.ko` + `binder_linux.id` (ROCKNIX `BUILD_ID`, kernel release, sha256) |
| `binder-load` | device, busybox sh: refuses a module built for another `BUILD_ID`/release; reads the 13 addresses (exact names, one match each); `insmod`; mounts binderfs at `/dev/binderfs`; idempotent |
| `banana-android` | device, busybox sh: the CLI (contract in `~/Projects/thor-rocknix/agents-1130/android-compat.md`) |
| `waydroid-host/` | `build-rootfs.sh` (PC: Alpine v3.23 aarch64 rootfs with waydroid 1.6.0, lxc 6, dnsmasq, iptables, adb, built with apk.static `--usermode --no-scripts`), the session config |
| `../tests/android.sh` | PC tests: loader against fake kallsyms/os-release and a stub `insmod` (refuses wrong build, missing/duplicate symbols, passes all 13), CLI argument handling, `sh -n` |

On the Thor everything lives in `/storage/android/` (`host/`, `images/`, `data/`, `kmod/<BUILD_ID>/`); removal is
`banana-android purge` + reboot.

## Steps (each: PC check first, then device under the lock with DSI 0 before/after, both panels grabbed)

1. **Module from the exact source.** ROCKNIX `scripts/build linux` at `71c63101` on `/data2` (toolchain gcc 16.2 +
   patched 7.2 tree + the SM8550 config). Build the module against it; check vermagic, imports vs device exports, and
   that the tree's `.config` equals the device's `/proc/config.gz`. Tests for `binder-load`.
2. **First insmod** (coordinator told first). Pass: binderfs mounts, `binder-control` creates devices, no oops/WARN
   in dmesg, DSI 0. Then a binder smoke test (servicemanager from the Lineage image talking to a client).
3. **Waydroid host + images** in `/storage/android`: rootfs tar copied, busybox links made on the device; Lineage 20
   VANILLA system + MAINLINE vendor (sha256 from the OTA feed). `banana-android start` -> Android boots; record boot
   time, RAM, GL/Vulkan renderer.
4. **CLI contract** for aurora-store: install (single + split APKs), uninstall, list, launch, stop-app, pm/cmd
   passthrough, `setup` (device owner while no accounts), shared folders (R7), status/stop/purge.
5. **Windows**: multi-window mode, one sway window per app with a stable `app_id`; sway rule: full screen on DSI-2
   (top) unless asked otherwise.
6. **Input/audio**: pad + DualSense as Android gamepads, touch on both panels, PipeWire audio.
7. **App categories**: one open-source app per kind first (e.g. Moonlight, a FOSS game), then the owner's APKs
   (ARMSX2/ARMSX3) read-only from where they are, Steam Link via Aurora.
8. Status file + final gate (`quality_gate.py --profile final`).

Risks: a bad module panics the kernel (reboot, data safe); every ROCKNIX update needs a module rebuild (the loader
refuses a mismatch, Android then simply doesn't start); Mesa 26.0.8 inside the image vs 26.2.4 on the host.
