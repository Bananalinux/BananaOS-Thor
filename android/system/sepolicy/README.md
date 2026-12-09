# SELinux policy for HypnOS's LineageOS components

Picked up by `android/product/BoardConfigHypnos.mk`: `public/` and `private/` are system_ext policy, `vendor/` is
vendor policy. Every change here must pass `tools/gaming-lineage/validate/run.sh`. The validator compiles this
policy together with the policy a `lineage_hypnos_thor` build compiles: AOSP, LineageOS, Qualcomm sm8550, AYN and
qcs8550-common, all at lineage-24.0. It builds one policy.conf, for userdebug and for user, with checkpolicy 3.7
from LineageOS's external/selinux. Every neverallow is checked.

## The rules that shape the design

hypnos-hwd is a **core domain**: it runs from `/system_ext` and is `typeattribute hypnos_hwd coredomain`. AOSP's
neverallows, read in system/sepolicy lineage-24.0, forbid a core domain these things:

| Forbidden | Neverallow |
|---|---|
| `dac_override`. `dac_override_allowed` is an m4 list of platform domains, not an attribute | private/domain.te:2082 |
| files labelled `sysfs_leds`, the AOSP label of `/sys/class/leds` and of some backlights | private/coredomain.te:40 |
| unlabelled `sysfs` files | private/coredomain.te:145 |
| `sysfs_batteryinfo` (use the health HAL or BatteryManager) | private/domain.te:1639 |

A core domain **may** use vendor sysfs types, if the policy that grants them follows the Treble split. Vendor
policy labels the node and puts its type in an attribute that system_ext public policy declares. System_ext
private policy then grants the attribute. hardware/ayn does this for AynParts with `vendor_sysfs_ayn_leds_type`
and `vendor_sysfs_joystick_type` (sepolicy/qti/public/attributes, private/aynparts_app.te).

## hypnos-hwd's nodes

| What | Node | How it is allowed |
|---|---|---|
| CPU profiles (governor, min/max freq) | `/sys/devices/system/cpu/...` | `sysfs_devices_system_cpu`, granted directly in private |
| GPU profiles (kgsl governor, clocks, busy) | `/sys/class/kgsl/kgsl-3d0/*` | `vendor_sysfs_kgsl` (sepolicy_vndr) is in `hypnos_hwd_sysfs_rw` (vendor/hypnos_hwd.te) |
| Fan curve | thermal trips, `/sys/class/thermal/*` | `sysfs_thermal`, granted directly |
| Fan speed (hwmon `pwm1`) | the pwm-fan's hwmon | new `hypnos_sysfs_fan` (vendor), genfscon in vendor/genfs_contexts, in `hypnos_hwd_sysfs_r`. **The path is unverified** |
| Pad: layout, deadzones, triggers, calibration | `/sys/class/moorechip-joystick/joystick/*` | hardware/ayn's `vendor_sysfs_joystick_type`, granted directly |
| Stick LEDs, and syncing them to the screen | the HTR3212 `leds` | hardware/ayn's `vendor_sysfs_ayn_leds_type`, granted directly |
| Battery level, bypass charging | `/sys/class/power_supply/battery`, `/sys/class/qcom-battery/*` | `vendor_sysfs_battery_supply` (sepolicy_vndr, kalama) is in `hypnos_hwd_sysfs_rw` |
| Home button, touch off, the remap layer's grab | `/dev/input/event*` | `input_device`, granted directly with `ioctl` (EVIOCGRAB; no allowxperm narrows it: private/hypnos_hwd.te). Touch off grabs the touchscreen's evdev instead of a driver sysfs node |
| Button remap: the virtual pad and mouse | `/dev/uinput` | `uhid_device`, granted directly |
| Panel off per screen, dock mode (external display), brightness | none | **The framework, not hypnos-hwd.** Use DisplayManager and device states (`TOP_SCREEN_ONLY` / `BOTTOM_SCREEN_ONLY` / `DUAL_SCREEN`), from ThorMenu or Cocoon. The backlights are `sysfs_leds` and forbidden to core domains |

To add a node:

1. On a Thor, run `adb shell ls -lZ <node>`. If its type is a vendor type, add
   `typeattribute <type> hypnos_hwd_sysfs_r|rw;` to `vendor/hypnos_hwd.te`. If it is `sysfs`, it is unlabelled:
   add a `type hypnos_sysfs_<x>, fs_type, sysfs_type, hypnos_hwd_sysfs_rw;` line and a `genfscon` line for its
   device path in `vendor/genfs_contexts`.
2. Run the validator.

Never grant `sysfs`, `sysfs_leds` or `sysfs_batteryinfo` files: the build fails on the neverallow.

**The alternative not taken: a vendor-side daemon.** Moving hypnos-hwd to `/vendor` (no coredomain) would lift the
sysfs neverallows. Apps would then need a stable AIDL vendor service to reach it, because core domains and vendor
domains may not share a Unix socket. The attribute route keeps the existing socket protocol (PROTOCOL.md) and
needs no new HAL.

## hypnos-hwd.rc

- **No `capabilities DAC_OVERRIDE`** (see above). Run as `user root`, `group system input uhid`, with an empty
  `capabilities` line: init then drops every capability, the bounding set included, so the daemon has none even
  where SELinux is permissive.
- Root-owned thermal trips are writable by their owner.
- Give any system-owned node it must write group write in an `on boot` block, for example
  `chmod 0664 <node>` / `chown system system <node>`. The validator checks that each `service` has a labelled
  binary with an `init_daemon_domain`.

## Apps that talk to hypnos-hwd

The socket is `hypnos_hwd_socket`. These domains may connect to it (private/hypnos_hwd.te):

- `platform_app`, `priv_app`, `system_app`: a privileged or platform-signed app such as ThorMenu, the launcher, or Cocoon if it is privileged
- `shell`: `hypnos-hwc`

An app with **its own domain**, for example `thormenu_app`, needs four pieces:

- a `seapp_contexts` line in private/
- `app_domain()`
- the `service_manager` finds it uses, as in hardware/ayn's aynparts_app.te
- `unix_socket_connect(thormenu_app, hypnos_hwd, hypnos_hwd)`

Without its own domain, a platform-signed app runs as `platform_app`, which already connects. That is the simpler
choice unless the app needs sysfs itself. It should not need sysfs: hypnos-hwd does that work.
