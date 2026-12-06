# Vendor services on the Thor: what init starts, and what may be stopped

Which vendor init services run on the AYN Thor under LineageOS 24.0, what each does, and whether it is idle weight
on a handheld with no modem, camera or NFC. This complements `strip.md`, which covers the system packages.

**Sources** (shallow lineage-24.0 clones, read 2026-12-06):

* `TheMuppets/proprietary_vendor_ayn_qcs8550-common`: every `.rc` and `.sh` in `proprietary/` (56 files).
* `TheMuppets/proprietary_vendor_ayn_odin2thor`: it contains no `.rc` or `.sh` at all.
* `LineageOS/android_device_ayn_qcs8550-common`: `init/init.qcom.rc`, `init/init.target.rc`, `init/init.qcom.sh`,
  `configs/ssg/sec_channel.rc`, `proprietary-files.txt`, `vintf/manifest_kalama.xml`.
* `LineageOS/android_system_core` (`init/`) and `LineageOS/android_system_sepolicy`, for what a /product script may do.

A service "starts by default" if it has a `class` that init starts (`core`, `main`, `hal`, `early_hal`,
`late_start`) and is not `disabled`, or if it is `disabled` but an `on` trigger that fires on every boot starts it.
Each was checked against the blob list. Several services in the device tree's `init.qcom.rc` name binaries that are
not shipped, so init logs an error and nothing runs.

**Nothing here was observed on a Thor.** What is resident has to be confirmed with `adb shell ps -A` after boot.

## Started on every boot, binary present

| Service | Binary | Class / how started | What it does | On the Thor |
|---|---|---|---|---|
| `cnss-daemon` | /vendor/bin/cnss-daemon | late_start | WLAN platform daemon for the cnss kernel driver (Qualcomm Wi-Fi) | **KEEP**: Wi-Fi |
| `vendor.bluetooth-1-1-qti` | android.hardware.bluetooth@1.1-service-qti | hal | Bluetooth HAL | **KEEP**: controllers, audio |
| `vendor.adsprpcd`, `vendor.cdsprpcd` | adsprpcd, cdsprpcd | main | FastRPC daemons for the audio/sensor DSP (ADSP) and the compute DSP (CDSP) | **KEEP**: audio, sensors, DSP offload |
| `vendor.dspservice` | dspservice | hal | vendor.qti.hardware.dsp HAL (DSP module loading) | **KEEP** |
| `vendor.pd_mapper` | pd-mapper | core | protection-domain mapper the DSP subsystems need to find their services | **KEEP**: audio and sensors fail without it |
| `vendor.per_mgr` (+ `vendor.per_proxy`, started when per_mgr runs) | pm-service, pm-proxy | core | peripheral manager: power votes for the remote processors (ADSP, CDSP, WLAN) | **KEEP** |
| `vendor.tftp_server` | tftp_server | core | serves files from /vendor/rfs and /data/vendor to the remote processors | **KEEP**: it is not only for the modem; the ADSP and WPSS read through it too. Too risky to stop untested |
| `vendor.sensors`, `vendor.sensors.qti`, `vendor-sensor-sh` (oneshot) | sscrpcd, sensors.qti, init.qcom.sensors.sh | early_hal / core / late_start | Qualcomm sensor stack (SSC) | **KEEP**: gyro and accelerometer for games and rotation |
| `sensorscal-hal-1-0` | vendor.qti.hardware.sensorscalibrate@1.0-service | hal | sensor calibration HAL | **KEEP**: declared in the VINTF manifest, so a client asking for it would wait on it |
| `vendor.qseecomd`, `qseecom-service` | qseecomd, qseecom@1.0-service | core / hal (started `on init`) | TrustZone (QSEE) listener and HAL | **KEEP**: keymint, gatekeeper, Widevine |
| `vendor.keymint-qti` | keymint-service-qti | early_hal, `on init` | KeyMint | **KEEP**: lock screen, app keys |
| `spu_service`, `spuservice`, `vendor.spdaemon`, `vendor.sec_nvm` | spu@1.1, spu@2.0, spdaemon, sec_nvm | hal / core, started on boot for sku kalama | Secure Processing Unit: SPU KeyMint/gatekeeper backend | **KEEP**: gatekeeper may be the SPU one (`vendor.gatekeeper.is_security_level_spu`) |
| `vendor.drm-widevine-hal` | android.hardware.drm-service.widevine | hal | Widevine DRM | **KEEP**: streaming apps |
| `vendor-qti-media-c2-hal-1-0`, `vendor-qti-media-c2audio-hal-1-0` | media.c2, media.c2audio | hal | hardware video and audio codecs | **KEEP**: game streaming, video, screen recording |
| `vendor.qconfig`, `vendor.vppservice` | qconfigservice, vppservice | hal, oneshot | media configuration at boot, then exit | **KEEP**: not resident |
| `perf-hal-2-3` | vendor.qti.hardware.perf-hal-service | hal | QTI perf HAL (boost hints, perf locks) | **KEEP**: the performance profiles use it (agent 6) |
| `vendor.limits-hal` | vendor.qti.hardware.limits@1.2-service | hal | thermal limits | **KEEP** |
| `vendor.capabilityconfigstore` | capabilityconfigstore@1.0-service | hal | key/value store of SoC capabilities other HALs query | **KEEP** |
| `qspmhal` | vendor.qti.qspmhal@1.0-service | hal | QTI system power-management HAL | **KEEP**: role not documented, power related |
| `time_daemon` | time_daemon | main | keeps the RTC offset (the QTI RTC is read-only, so Android's clock is stored as an offset) | **KEEP**: without it the clock resets on every boot |
| `wifidisplayhalservice` | wifidisplayhalservice | main | Wi-Fi Display (Miracast) HAL | **KEEP**: screen casting is a stock capability |
| `vendor.diag-router` | diag-router | hal, `disabled`, started `on early-boot` | QTI diagnostics router: QXDM/QPST logging over USB or to file | **STOP (opt-in)**: nothing in normal use needs it. Not in the VINTF manifest, so no client waits on it; clients that log to diag lose only their log channel |
| `vendor.ssgtzd` | ssgtzd | late_start, `disabled`, started `on early-boot` | secure-services gateway TrustZone daemon (`sec_channel.rc` sets `modem_enable=0`) | **KEEP, ASK**: purpose not documented, TrustZone related |
| `vendor.qwesd` | qwesd | late_start, `disabled`, started `on boot` | QTI feature-licensing daemon | **KEEP, ASK**: may gate licensed features (codecs); test on a Thor before stopping |
| `irsc_util`, `vendor.mdm_launcher` | irsc_util, init.mdm.sh | core, oneshot | IPC router security setup; external-modem launcher (exits: no MDM) | not resident |
| `qcom-sh`, `qcom-c_main-sh`, `qcom-post-boot`, `kernel-boot`, `kernel-post-boot`, `qti-media`, `gki.modprobe`, `vendor.modprobe` | device and vendor scripts | oneshot | boot setup (kernel tuning, modules, zram: `init.kernel.post_boot*.sh`) | not resident. `init.qcom.sh` also starts `vendor.msm_irqbalance` (**KEEP**: interrupt balancing affects frame pacing) |

### Source-built vendor HALs (also started on every boot)

`vendor.audio-hal` (android.hardware.audio.service, from source) and the source-built HALs that
`qcs8550-common/common.mk` adds: health, power, thermal, USB and USB gadget, vibrator, Wi-Fi, display
composer/allocator/demura, LiveDisplay, Lineage health, memtrack, boot control, `vndservicemanager`. All are
**KEEP**: they are the Thor's hardware.

## Present but not started by default

`vendor.qmipriod` (only with `persist.vendor.data.qmipriod_load=1`; a modem QMI logger), `vendor-factory-hal-1-0`
(factory test HAL, `disabled`; the `mmid` binary ships, but no `.rc` starts it), `qdcmss` (display colour socket,
only with `vendor.display.qdcm_socket_service=1`), `display-color-hal-1-0`, the gatekeeper and strongbox
variants (enabled by property), `wfdservice`/`wfdservice64` (started when casting), `vendor.ss_ramdump`,
`vendor.ssr_setup`, `qlogd`, `fan_control_turn_on`/`_off` (oneshots in init.target.rc), irqbalance
variants for other SoCs, the rild instances, `vendor.mdm_helper`, `vendor.hbtp`, `iop`, `vm_bms`, the `dhcpcd_*` and
`iprenew_*` services. They cost nothing at idle.

`thermal-engine` is **commented out** in `init_thermal-engine-v2.rc`; LineageOS uses
`android.hardware.thermal-service.qti` instead.

## Listed in init.qcom.rc but not shipped

These have a `service` block that init would start, but no binary in `proprietary-files.txt` or the device tree:
`chre`, `esepmdaemon` (eSE power manager: no eSE), `loc_launcher` and `mlid` (GNSS: no GPS), `nqnfcinfo` (NFC),
`qseeproxydaemon`, `qvop-daemon` (voice print), `ssgqmigd` (modem QMI gateway), `ptt_socket_app` (Wi-Fi factory test),
`wfdhdcphalservice`, `wfdvndservice`. init logs "cannot find" once per boot, and nothing runs. Removing the
blocks would only tidy logs, and that is the device tree's business, not BananaOS's.

## The opt-in mechanism: `BANANA_STRIP_VENDOR=true`

`android/product/strip/vendor/init.banana.strip-vendor.rc`, installed to `/product/etc/init` by
`android/product/gaming/strip.mk` only when `BANANA_STRIP_VENDOR=true`. **It is off by default.** It stops
`vendor.diag-router` on `property:sys.boot_completed=1`.

Why a /product script may stop a vendor service (system/core `init/`, lineage-24.0):

* init reads `/product/etc/init` after `/vendor` and `/odm` (`README.md`: Directories = [/system/etc/init,
  /system_ext/etc/init, /vendor/etc/init, /odm/etc/init, /product/etc/init]).
* Only `/vendor` and `/odm` scripts run in the `vendor_init` subcontext (`subcontext.cpp`). A /product script runs
  in init itself, so a `sys.boot_completed` trigger is accepted (`action_parser.cpp`, `IsActionableProperty`
  restricts only subcontext scripts).
* `stop` never runs in a subcontext (`builtins.cpp`: `{"stop", {1, 1, {false, do_stop}}}`) and finds a service by
  name whatever partition defined it. `Service::Stop()` sets `SVC_DISABLED`, so the service does not restart.
* SELinux: `allow init domain:process { getpgid sigkill signal };` (system/sepolicy `private/init.te`). No policy
  is added.

What was deliberately left out, and why:

* `tftp_server`, `per_mgr`, `pd_mapper`, `cnss-daemon`: the remote processors that do exist (ADSP, CDSP, WPSS) depend
  on them.
* `sensorscal-hal-1-0`: declared in the VINTF manifest. If a client asks for a declared HIDL service that is not
  running, the client waits for it.
* `qwesd`, `ssgtzd`, `qspmhal`: purpose not public. Candidates to test on a Thor only: stop each with `adb shell
  stop <name>`, use the device for a day (Wi-Fi, BT audio, a game, casting, sleep and wake, a reboot), and only
  then add it to the `.rc`.
* `time_daemon`: the clock depends on it.

Expected gain: small. `diag-router` is a few MB at most. The large items on this device are system-side (see
`strip.md`). The inventory itself is the main result: **the vendor side of the Thor carries almost no modem baggage
that actually runs.** The modem services are either not shipped or `disabled`.

To verify on a Thor: `adb shell ps -A -o rss,name | sort -n` before and after building with
`BANANA_STRIP_VENDOR=true`. `adb shell getprop init.svc.vendor.diag-router` should read `stopped`.
