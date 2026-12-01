---
name: thor-bringup
description: Bring BananaOS up on a real AYN Thor (SM8550) and turn what the handheld reports into code: OpenABL boot, first shell, hw-probe, fixing etc/banana/hw/thor.conf, panels, touch, pad, sound, Wi-Fi (banana-netd), sleep, the fan and lights (banana-thermald), the compositor (banana-wl), update rollback (banana-slot), the GPU and PC game memory. Use when someone has a Thor in hand, pastes a hw-probe report, dmesg, banana-ui.log or a daemon's status from one, or works on docs/THOR-PORT.md's milestones M0 to M5.
---

# AYN Thor bring-up

**The primary route is ROCKNIX** (`docs/THOR-ROCKNIX.md`): ROCKNIX's SM8550 image with banana-ui as the frontend, two
windows under sway (`ui/src/kms_sdl.cpp`), packaged by `rocknix/` and installed into a ROCKNIX checkout by
`tools/rocknix-banana.sh`.
- On a running ROCKNIX Thor, check `journalctl -u bananasway` and `/storage/.config/banana-data/banana/logs/banana-ui.log`, which
  has the display lines saying which output got which screen.
- Test without a Thor with `ui/tests/sway-test.sh` (headless sway, the Thor's two output sizes) and
  `rocknix/tests/run.sh`.
- Everything below is about the hardware. It applies under both routes, and in full to the Buildroot board
  (`make thor`), the fallback.

The plan and status are in `docs/THOR-PORT.md` (milestones M0 to M5). The board files are in `buildroot/board/thor`,
the profile is `system/rootfs/etc/banana/hw/thor.conf`. Values marked `(check)` there are guesses from ROCKNIX's
device tree; replace them with what the handheld reports, and delete the `(check)`.

## Facts already established (ROCKNIX 6cf94dba)

- Device tree `qcom/qcs8550-ayn-thor.dts` (+ `qcs8550-ayn-common.dtsi`); kernel 7.2 + 71 ROCKNIX patches.
- Top: 1080x1920 AMOLED, ICNA3520, `mdss_dsi1`, 120/60 Hz, DSC, `rotation = <90>`. Bottom: 1080x1240 AMOLED,
  CH13726A, `mdss_dsi0`, 60 Hz, `rotation = <90>`. One msm DRM card, two DSI connectors.
- Touch: FT5426 top on i2c4 (swapped-x-y, inverted-x), FT5452 bottom on `i2c_hub_3`; edt-ft5x06.
- Pad: RSInput MCU on uart15, "AYN Odin2 Gamepad" 2020:3001, sticks ABS_X/Y/RX/RY, triggers ABS_Z/RZ, BTN_MODE,
  BTN_BACK; AYN key KEY_F24 (gpio-keys); lid SW_LID (gpio17).
- Sound: WCD9385 + 2x AW88166 via the ADSP (card "AYN-Thor"); routing in ROCKNIX's UCM patch
  `projects/ROCKNIX/packages/audio/alsa-ucm-conf/patches/SM8550/0005_Add-AYN-Thor.patch`.
- WCN7850: ath12k on PCIe, BT QCA on uart14. Fan pwm-fan. Stick LEDs HTR3212 x2. Haptics on pm8550b.
- Boot: OpenABL v1.2 (flashed to `abl_a`/`abl_b`), EFI-stub kernel, reads BLS entries first, then extlinux, from the card's
  first FAT partition; an entry's own device tree wins over its device-model menu (`/dtbs`) (OpenABL's README,
  `docs/review/verify-06.md` BR-01; still to be seen on a Thor).
- ROCKNIX: suspend is "fake suspend" only on SM8550.
- The Thor uses the standard pieces ROCKNIX does, unlike the RG DS's minimal set:
  - **udev (eudev).** `HW_DEVMGR=udev`: rcS starts udevd, which loads every module and its firmware.
  - **PipeWire + WirePlumber.** `HW_SOUND=pipewire`, run by `usr/libexec/banana/sound-server`. They bring the card up
    from ROCKNIX's UCM profile and handle the jack and Bluetooth headphones.
  - **bananad's server mode.** bananad points ALSA's `default` at PipeWire, and the volume keys go through `wpctl`.

  Debug with:
  - `sound-server status`, `wpctl status`
  - `/data/banana/logs/sound-server.log`
  - `udevadm monitor`
  - `/run/banana/boot-times`

  If the DSP drops routes when a stream opens, the fallback is Banana Pocket's PipeWire patch 0002 (re-apply the UCM
  verb before `snd_pcm_open`).

## BananaOS's own daemons on the Buildroot image (`make thor`)

The Thor's Buildroot image replaces several generic or shell pieces with programs of its own. None has run on a Thor;
each design doc ends with a Thor checklist, and each keeps the older path as a fallback. What runs, and how to look:

| Piece | Started by | Check on the Thor | Fallback | Doc |
|---|---|---|---|---|
| banana-thermald (fan, stick lights, clock profiles) | rcS, right after syslogd (`HW_HANDHELD=yes`) | `banana-thermald ctl status`: `fan_failsafe=0`, `fan_zones`, `fan_hot_zone`, `fan_pwm`, `supervisor`, `restarts`; `cat /sys/class/hwmon/*/name` has `pwmfan` | `HW_THERMALD=no` in hw.conf: `handheld`'s loops and `banana-perf`'s own writes | `docs/review/15-banana-thermald.md`, `22-...-review.md` |
| banana-netd (Wi-Fi) | the `wifi` script's first `up` | `banana-netd ctl state`, `/run/banana/wifi-state`, `wifi status`; "wlan0 appeared" and "connected" lines in `/run/banana/messages` | `BANANA_NETD=0`: the `wifi` script alone | `17-banana-netd.md`, `24-...-review.md` |
| banana-wl (compositor under `run-wayland`) | each windowed program (`run-ppsspp`, `run-browser`, `run-pc`...) | `/data/banana/logs/run-wayland.log`: each output's name, size and turn, each touchscreen's mapping, which output each window went to | sway, if the image has it (`BR2_PACKAGE_SWAY_LITE=y`) | `09-compositor.md`, `18-banana-wl-review.md` |
| banana-slot (update trial and rollback) | rcS (`slot boot`, `slot boot-late`), rcK (`slot shutdown`), `update` | `/usr/libexec/banana/slot status` (`trial boots: yes`), `panic=10` in `/proc/cmdline`, `banana/logs/updates.log` | none needed: `slot set`/`rollback` by hand | `16-banana-slot.md` (section 5: which entry and DTB OpenABL reads), `23-...-review.md` |
| GPU (Mesa 26.2.8, Turnip, drirc) | - | `dmesg \| grep -iE 'adreno\|gmu\|zap'`, an emulator's `last.log`, the overlay layer (`VK_INSTANCE_LAYERS=VK_LAYER_MESA_overlay`) | - | `19-gpu-stack.md` (G1-G7) |
| pc-memory (PC game memory mode) | `run-pc`, around each game | `pc-memory report`, `/data/banana/logs/pc-memory.log`, `cat /proc/pressure/memory` during a game | a board without `HW_PC_*` keys gets only the record | `20-pc-memory.md`, `25-...-review.md` |

syslogd writes `/run/banana/messages` (a file, not a ring buffer: there is no `logread`). The quickest way in is USB
debugging (`ssh root@10.55.0.1` over the USB cable, `docs/THOR-OS.md`), which needs no Wi-Fi.

The Home button (`HW_HOME_KEY`) in a game: a **tap** brings the quick menu up on the bottom screen, **held 2 s** it
freezes the game and shows the menu (`ui/src/main.cpp`, `HomeTap`). `banana-ui.log` has a `home:` line for each.

## The sibling port: Banana Pocket

github.com/jesussaves-dev/Banana-Pocket is BananaOS on the Retroid Pocket Classic (SM4450), and it has the same stack:
ROCKNIX kernel, OpenABL with extlinux, AudioReach, two AW88166, RSInput, edt-ft5x06, battmgr. Before solving a
Qualcomm problem from scratch, look there: `docs/RPC-PORT.md` (sleep, sound, the compositor), `docs/BOOT-SOUND.md`
(why the first sound was ~20 s), `buildroot/board/retroid-pocket-classic/` (kernel patches, rcS's audio order),
`system/rootfs/usr/libexec/banana/sound-server` (PipeWire). What's been taken from it so far, and what was left out
and why: `docs/THOR-PORT.md` "From Banana Pocket" and `buildroot/board/thor/linux-patches-banana/README.md`.

## The loop

1. Get a shell: USB debugging on the Buildroot image (`ssh root@10.55.0.1`, the serial console, `/dev/ttyACM0` on the computer, or adb),
   or SSH (Settings > Network > File sharing > SSH; public key in `banana/ssh/authorized_keys` on the card) over Wi-Fi
   or a USB Ethernet adapter (rcS runs DHCP on `eth*`).
   Logs: `/data/banana/logs/` (`banana-ui.log`, `boot.txt`, `dmesg.txt`).
2. `/usr/libexec/banana/hw-probe` writes `/data/banana/logs/hw-probe.txt`: connectors and modes, input devices with
   their sysfs paths and capabilities, ALSA cards and controls, power supplies, backlights, LEDs, thermal zones,
   remoteprocs, network drivers, firmware requests, errors, deferred probes. Read it all before changing code.
3. Map the report to the profile:
   - `HW_TOP`: the connector whose mode is 1080x1920 (`/sys/class/drm/card*-DSI-*/modes`).
   - `HW_TOUCH`: a substring of the bottom touchscreen's sysfs path that the top one's lacks (the probe prints `phys`
     and event paths; banana-ui matches against the device's sysfs path).
   - `HW_PANEL_ROTATE`: leave empty when `modetest -c` shows `panel orientation` = `Right Side Up` on both (banana-ui
     turns them 90); set `90,90` / `270,270` only if the picture comes out sideways or upside down.
   - `HW_BACKLIGHT_TOP/BOTTOM`: `/sys/class/backlight/*` names for each panel.
   - `HW_MODULES`, `HW_WIFI_MODULE`: what `lsmod` needs for Wi-Fi; whether Wi-Fi survives sleep.
   - `HW_FAN_HWMON`, `HW_FAN_ZONES`, `HW_STICK_LEDS`, `HW_GPU_DEVFREQ`: the fan's hwmon name, the thermal zones'
     types, the rings' LED names and the GPU's devfreq device, as `banana-thermald ctl status` and `/sys` show them.
   - `HW_WL_ROTATE`, `HW_WL_TOUCH_TOP/BOTTOM`: what `run-wayland.log` says banana-wl found.
4. Quick experiments need no rebuild: environment variables override the profile for one run,
   e.g. `killall banana-ui; BANANA_PANEL_ROTATE=270,270 BANANA_TOP=DSI-1 /usr/bin/banana-ui-session`.
   `BANANA_CANVAS=1600x1200` tries another canvas.
5. Turn findings into commits: profile values, then code for what the profile can't express. Add the probe report to
   `docs/thor/` so later work has the real `/sys`.

## Known sharp edges

- The root is read-only squashfs; experiments that need a writable file go in `/data` or `/run`.
- banana-ui's display copy is CPU nearest-neighbour through `PanelFit`; if `BANANA_FRAME_STATS=1` shows the copy
  dominating, move to DPU plane scaling/rotation (atomic SRC/CRTC rects; ROCKNIX's patch 0066 enables inline rotation).
- Emulators and the SDL2 panels patch draw on the panels themselves: they need their own rotation handling (M4).
- Never flash anything to the Thor's UFS partitions other than `abl_a/abl_b`, and only with the ABL backed up.
