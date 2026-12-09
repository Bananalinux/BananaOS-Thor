# Report: stock Thor feature parity (agent 5)

The checklist is docs/gaming-lineage/parity.md. Each row gives the stock behaviour, ours, the test on a Thor, the
state and the agent 7 parity.tsv id. This report covers what was done and what was not.

**Nothing ran on a Thor, and nothing was built in a LineageOS tree.** Everything below was tested on a PC against
stand-in `/sys` trees.

## Done

### hypnos-hwd (android/system/hwd)

**New commands.** All are documented in PROTOCOL.md under "Stock parity".

- **PAD**
  - Sets the moorechip driver's nodes: layout, triggers, threshold, M1/M2, ignore mask ("Ban on use") and
    calibration.
  - Keeps them in `hwd.state.parity` and writes them again at start. hypnos-hwd is the single writer.
  - Node names and value sets come from kernel/ayn common-modules `moorechip-joystick.c` and hardware/ayn AynParts.
- **PAD REMAP**, the remap layer.
  - `padmap.c` is pure. `pad.c` grabs the pad (EVIOCGRAB) and makes the uinput "Hypnos Pad" with the same ids, plus an
    optional "Hypnos Pad Mouse".
  - Features: radial dead zone, outer radius, response curve, axis inversion, D-pad/stick swap, ABXY swap, key remap
    and drop, Home guard, and mouse mode on a key combination.
- **TOUCH**: turns a digitiser off with EVIOCGRAB of its evdev node.
- **BYPASS**: writes `qcom-battery/charging_enabled` 0, with a 15 %/20 % battery floor. qti_battery_charger.c has no
  input-suspend node.
- **FAN CURVE** (mode custom), and stock's mode names smart and sports.
- **LEDS MODE screen**, **LEDS SCREEN** and **LEDS FOLLOW**. The caller sends the screen's colour and brightness; no
  backlight node is read.

**Clock profiles** are rewritten to docs/gaming-lineage/perf.md:

- walt is kept; only limits, floors and top-app `uclamp.min` change.
- Vendor floors come from `cpu_floor_khz`.
- `hypnos-hwd.rc` restarts the daemon on `vendor.post_boot.parsed=1`.

**SELinux design** (agent 10):

- `hypnos-hwd.rc` has no capabilities. It runs with groups `system input uhid`, and an `on boot` block chowns the
  nodes it writes.
- `hwd.conf` sets the backlights to `none`, so `BACKLIGHT` answers `ERR unsupported` on LineageOS.
- Panels off, dock and brightness are left to the framework.

**Per-game profiles** (agent 9) are on in every build. Agent 9's hwd-integration.patch is applied in merged form, and
`static_libs: ["libhypnos-gameprof"]` is in Android.bp.

**Tests:** `tests/hwd-test.sh` passes 207 checks with gcc, with clang, and with gcc under ASan/UBSan (no reports).
That includes agent 9's PROFILE checks and every error path of the new commands. `tests/padmap-test.c` also passes.

### Dock and screens

- **Device state 3 `DOCKED`** and its layout (top panel on as default, bottom off, the TV extended), in
  `android/product/gaming/thor-parity/`.
- **Why not PRODUCT_COPY_FILES:** device.mk comes first in the product's read order, and build/make keeps the first
  copy of each destination. So `hypnos-parity.rc` copies the files `on post-fs-data` to `/data/system/devicestate/`
  and `/data/system/displayconfig/`.
- **The framework reads those before `/vendor`, once, at system_server start.** This was read in frameworks/base
  lineage-24.0 `a50a09ec`: `DeviceStateProviderImpl.java` lines 104-106, 166-167 and 818-833, and
  `DeviceStateToLayoutMap.java` lines 65-69, 78 and 90-97. Both are constructed once.
- **Requesting the state:** `DeviceStateManagerService.requestStateInternal` accepts any state in the config,
  hardware trigger or not. `cmd device_state state 3` / `print-states` exist (DeviceStateManagerShellCommand).
- **Optional patch:** `android/patches/frameworks_base/0001-devicestate-docked-state-from-xml.patch`. It parses
  `PROPERTY_LAPTOP_HARDWARE_CONFIGURATION_DOCKED` so the framework's own docked layout applies (the TV becomes the
  default display) and turns every internal panel off. It applies cleanly; it is not built, and it needs the aconfig
  flag `change_default_display_lid_closed`.
- parity.md, "Dock", lists what ThorMenu (agent 4) and the launcher (agent 6) must do.

### Other

- `android/product/gaming/parity.mk`: the dock files, and the kiwi `amss20.bin` for 6 GHz Wi-Fi, copied only if the
  owner supplies it (it is absent from TheMuppets lineage-24.0; sha256 given).
- `android/patches/system_vold/0001-vold-exfat-fsck-timeout.patch`: exFAT's check gets 180 s instead of 45 s. It
  applies cleanly to lineage-24.0 `11d8982f`; not built.
- docs/THOR-LINEAGE-PARITY.md: stale rows fixed (zram, the fan, the lights, perf, dual-screen brightness and off).

### Validator

`tools/gaming-lineage/validate/run.sh` on the merged branch: my files raise no errors or warnings. The run still
fails on two things that are not mine:

- android/homeboot sepolicy `property_contexts:1` "malformed context 'shown'" (agent 8)
- `test_check_product.py`, which fails on gamemode.mk's `HYPNOS_EMULATORS` / fsck.exfat (agent 9)

## Not done, or gaps

- DC dimming, OLED protection and app auto-launch: gaps, with proposals in parity.md. No overlay was added; nothing
  was verified that would justify one.
- Rumble and the remap layer: the built-in pad has no force feedback (moorechip-joystick.c registers no EV_FF); the Thor's rumble is the system vibrator, which the layer doesn't touch. For a pad with force feedback, the uinput pad now passes effects through (padff.c, follow-up below).
- Whether games list both the grabbed original pad and "Hypnos Pad" is unverified.
- AynParts writes the same nodes and restores its own at boot. Resolved (follow-up below): hypnos-hwd puts back what it
  keeps, takes in a new calibration, and re-applies the lights after start.
- BYPASS and LineageOS Charging control write the same node: use one or the other.

## Needs from others

- **Agent 10** (SELinux):
  - `hypnos_hwd` → `uhid_device:chr_file rw_file_perms` (/dev/uinput)
  - `input_device` ioctl for EVIOCGRAB (`r_file_perms` has ioctl; check for allowxperm)
  - init writing `system_data_file` under `/data/system/{devicestate,displayconfig}`
- **Agent 7:** add the rows in parity.md's appendix to `tools/gaming-lineage/bench/parity.tsv`.
- **Agent 4 (ThorMenu) and agent 6 (launcher):** parity.md, "Dock" and "Screens".
- **Owner:** the stock `amss20.bin`.

## Memory

No memory facts were used.

## Follow-up (after the first merge)

1. **AynParts and one writer** (commit 4936e8e). AynParts, at hardware/ayn lineage-24.0 `3f7b4c7`, keeps its values in
   device-protected preferences:
   `/data/user_de/0/org.lineageos.settings.ayn/shared_prefs/org.lineageos.settings.ayn_preferences.xml`. It holds
   `<key>` plus `<key>:node` for each pad page, `joystick_calibration`, and the RGB settings. Its
   `LOCKED_BOOT_COMPLETED` receiver writes them back at boot, which races hypnos-hwd's start. What hypnos-hwd does now:
   - It watches the pad nodes with inotify and writes back at once any setting it keeps that another writer changed.
   - A new valid calibration from AynParts' wizard is taken in and kept instead.
   - At `reassert_ms` after start (10, 30, 60 and 120 s) it re-checks the pad and re-applies the lights. This covers
     the restore race and the case where sysfs inotify does not fire on a Thor (unverified).
   - Host tests cover it: another writer's layout and threshold put back, a calibration kept, a malformed one
     ignored, and the lights restored.
2. **Force feedback through the remap layer** (commit aeb1ddd). `padff.c` maps the virtual pad's effect ids to the real
   pad's. `pad.c` copies the real pad's EV_FF bits and effect count onto the uinput pad. It answers
   `UI_FF_UPLOAD`/`UI_FF_ERASE` with uinput's begin/end handshake and forwards EV_FF plays, gain and autocentre.
   `tests/padff-test.c` covers it on a PC; this machine has no `/dev/uinput`, so the uinput glue itself is untested.
   - **Finding:** AYN's built-in pad has no force feedback. `moorechip-joystick.c` at common-modules lineage-24.0
     `1a6f0aa` registers no EV_FF, so the Thor's rumble is the system vibrator, and the remap layer never affected it.
     The earlier "rumble is lost" note was wrong and has been corrected.
   - For a pad that does have force feedback, the real pad is opened read-write. That needs `input_device` write
     access from agent 10's policy.
3. **gameprof `_GNU_SOURCE`.** Already fixed on the lead branch: agent 9 guards each `#define _GNU_SOURCE` with
   `#ifndef`. All three files build with gcc and clang, `-Werror`, with and without `-D_GNU_SOURCE`. No change needed.

Host suite: 207 checks plus padmap-test and padff-test, with gcc, clang, and gcc under ASan/UBSan (no reports).
