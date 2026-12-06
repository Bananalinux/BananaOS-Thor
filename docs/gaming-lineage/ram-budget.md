# Idle RAM model: stock Thor firmware vs BananaOS gaming LineageOS

This model predicts which processes stay resident at idle and how much memory each typically takes, for:

- AYN's stock Android 13 firmware;
- this build, in both editions: `lite` (no Google, the default and the measurement edition) and `full`
  (MindTheGapps).

From it come the RAM targets for agent 7's release criteria.

**Everything here is an estimate. Nothing was measured on a Thor.** The process lists come from sources (cited
per row). The PSS figures are engineering ranges for comparable Android 13 to 16 devices with 1080p-class
displays, consistent with agent 2's table in `docs/gaming-lineage/strip.md` where the two overlap. I could not
fetch published `dumpsys meminfo` dumps from this environment, so no figure below cites a measurement. The first
`dumpsys meminfo` from a real Thor replaces every number here; the method at the end says how.

## How to read the numbers

- **PSS** (proportional set size) is what `dumpsys meminfo` lists per process. Shared pages (zygote's preloaded
  classes, framework code) are split among the processes that map them.
- **Used RAM** in `dumpsys meminfo` = used PSS + kernel (slab, page tables, dmabuf/ION buffers not mapped by any
  process, zram). This is the number the release criteria compare.
- **Not counted in either:**
  - firmware carve-outs. Modem, ADSP, CDSP, GPU, display and TZ reserved memory are taken before Linux starts, so
    the Thor's `MemTotal` is about 0.8 to 1.3 GB below the nominal 8/12/16 GB. The amount is the same for both
    firmwares, as both use AYN's vendor blobs and device trees.
  - page cache and cached apps. "Idle" means: 5 minutes after boot, on the home screen, after
    `am kill-all` has dropped cached background apps, so both firmwares are compared without app caches.

## Process list at idle

Legend: **P** persistent (`android:persistent`, or a native daemon in init class core/main/hal), **B** bound or
started at boot and kept above cached, **H** the HOME app. The columns are estimated PSS in MB.

### Common to both firmwares (same role, same order of size)

| Process | Kind | Stock | Ours | Basis |
|---|---|---|---|---|
| system_server | P | 200-300 | 180-280 | AOSP; fewer services bound in ours (no SecureElement, no GMS binders) |
| surfaceflinger | P | 40-80 | 40-80 | two panels, 120 Hz top (odin2thor overlay, vendor.prop) |
| com.android.systemui | P | 130-220 | 120-200 | both panels have system decorations (odin2thor display_settings.xml); ours without blur (perf.md) |
| zygote64 (+ webview_zygote when used) | P | 30-60 | 30-60 | core_64_bit_only on both (lineage_odin2thor.mk; stock is a 64-bit-only SM8550 build) |
| com.android.phone (TeleService) | P | 30-60 | 25-50 | persistent in AOSP; removed only with BANANA_STRIP_AGGRESSIVE (strip.md) |
| com.android.bluetooth | P when BT on | 25-50 | 25-50 | `def_bluetooth_on` true (frameworks_base SettingsProvider defaults) |
| NetworkStack, MediaProvider, ExtServices, PermissionController (bound) | B | 60-120 | 60-120 | Mainline modules, the same on both |
| IME (keyboard) | B | Gboard 60-120 | LatinIME 30-60 | stock ships GMS apps; MindTheGapps does not add Gboard |
| Native system daemons: init, ueventd, logd, lmkd, servicemanager, hwservicemanager, vndservicemanager, vold, netd, keystore2, gpuservice, audioserver, mediaserver, media.extractor, media.metrics, statsd, storaged, wificond, gatekeeperd, credstore, adbd, cameraserver | P | 130-200 | 120-190 | AOSP init rc; cameraserver goes in aggressive (strip.md) |
| Vendor HALs and QTI daemons: audio, composer, allocator, mapper, health, power-qti, perf-hal, thermal-qti, thermal-engine-v2, limits, usb, wifi, wpa_supplicant, cnss-daemon, sensors multihal and sscrpcd, adsprpcd, cdsprpcd, dsp, qseecomd, qseecom HAL, keymint, strongbox, gatekeeper (+SPU), spdaemon, qwesd, ssgtzd, diag, qdcmss, display color, capabilityconfigstore, c2 and c2audio, vppservice, qspmhal, qmipriod, tftp_server, time_daemon, pd-mapper, pm-service/pm-proxy, factory HAL, widevine, wfd HALs, vibrator, memtrack, livedisplay (ours) | P | 200-300 | 150-250 | ours: the ~43 vendor init .rc files in qcs8550-common `proprietary-files.txt` plus LineageOS-built HALs in `common.mk`. Stock's full vendor image is a superset (it was not extracted whole); its extra daemons are unknown, hence the higher range |

### Only on stock

| Process | Kind | Stock PSS | Basis |
|---|---|---|---|
| Google Play services: `com.google.android.gms.persistent`, `com.google.android.gms`, GSF (`com.google.process.gservices`), `.gms.unstable`/`.ui` while syncing | P/B | 250-450 | the stock Thor ships Google Play (brief); 300-600 for the whole Google stack in strip.md |
| Play Store and other Google apps woken at boot (Velvet/Google app, Wellbeing, Gmail/YouTube sync receivers) | B, then cached | 100-250 | they start on BOOT_COMPLETED and live until lmkd or `kill-all` reclaims them; only partly removed by `kill-all` (bound ones stay) |
| AYN's launcher (stock HOME, one instance per panel) | H | 100-200 | the stock HOME. Package name not verified here |
| AYN's resident services: quick menu / game assistant overlay, controller and fan service, AYN Settings receivers | P/B | 40-100 | the stock quick menu works in-game, so a service is resident. Names not verified here |
| QTI QSSI system apps (typical Qualcomm Android 13: devicestatistics, workload classifier, location/izat, color service, poweroffalarm, CNE/telephony helpers) | P/B | 50-120 | present on typical QSSI 13 builds; not verified on a Thor |
| `com.android.se` (SecureElement) | P | 8-15 | AOSP persistent; removed in ours (strip.md) |

### Only on ours

| Process | Kind | Ours PSS | Basis |
|---|---|---|---|
| Cocoon (HOME, both panels) | H | 80-200 | agent 3; unknown until measured. Pinned and speed-compiled (perf.md) |
| ThorMenu (if it keeps a service for the hot button) | B | 20-50 | agent 4 |
| LineageParts, LineageSettingsProvider, `org.lineageos.platform` services, AynParts (hardware/ayn) | B | 20-50 | LineageOS platform; AynParts is in qcs8550-common `common.mk` |
| banana-hwd | P | 1-3 | native C daemon (android/system/hwd) |
| Full edition only: GMS core, GSF, Play Store (no Google app: BananaStripGapps) | P/B | 250-450 | MindTheGapps arm64-vendor.mk (strip.md) |

## Totals (midpoints, MB)

| | Stock (Android 13) | Ours, lite | Ours, full |
|---|---|---|---|
| Common rows | ~1,210 (Gboard included) | ~1,060 (LatinIME included) | ~1,060 |
| Edition/firmware-specific rows | ~840 (GMS 350, Google apps 175, AYN launcher 150, AYN services 70, QTI apps 85, SE 12) | ~250 (Cocoon 140, ThorMenu 35, Lineage/AYN parts 35, hwd 2) | ~600 (lite + GMS 350) |
| **Used PSS** | **~2,050** | **~1,310** | **~1,660** |
| Kernel (slab, page tables, unmapped dmabuf, zram metadata) | ~450 | ~400 | ~420 |
| **Used RAM (dumpsys meminfo)** | **~2.5 GB** | **~1.7 GB** | **~2.1 GB** |

The ranges add up to roughly ±25 % on each total. The *difference* between stock and ours is more reliable than
either absolute number: the common rows largely cancel. Predicted saving at idle is ~0.8 GB for lite and ~0.4 GB
for full. Most of it comes from Google's stack (lite only), AYN's launcher and services vs Cocoon and ThorMenu,
and QSSI's system apps.

## Proposed targets for the release criteria (agent 7)

Measured on the same Thor, same RAM variant, after the method below. Each number is the median of 3 boots.

| Criterion | Target | Hard limit (fails the release) |
|---|---|---|
| Idle Used RAM, lite vs stock | at least 600 MB lower | at least 350 MB lower |
| Idle Used RAM, full vs stock | at least 300 MB lower | not higher than stock |
| Idle Used RAM, lite, absolute (12 GB Thor) | ≤ 2.0 GB | ≤ 2.4 GB |
| System overhead in play = Used RAM minus the game's PSS (same game, same scene, 10 min in), lite vs stock | at least 450 MB lower | not higher than stock |
| Cocoon PSS, both panels, at idle | ≤ 150 MB | ≤ 250 MB |
| SystemUI PSS at idle | ≤ 180 MB | ≤ 250 MB |
| system_server PSS at idle | ≤ 260 MB | ≤ 320 MB |
| lmkd kills of the foreground game during the 10-minute play test (any variant) | 0 | 0 |

The absolute targets assume the 12 GB variant. On 16 GB, Android keeps more of everything (bigger caches, later
kills), so compare against stock on the same variant rather than against the absolute line.

## Method (how agent 7 replaces these estimates)

1. Flash, boot, leave the device on the home screen for 5 minutes, screen on, Wi-Fi on, Bluetooth on (stock
   default).
2. Run `adb shell am kill-all`, wait 30 s, then `adb shell dumpsys meminfo > idle.txt`. Keep "Total PSS by
   process", "Total PSS by OOM adjustment" and the "Used RAM", "Lost RAM" and "ZRAM" lines.
3. Get the per-process list with `adb shell dumpsys meminfo -c` (compact, machine-readable). Fill in one row per
   process in this file's tables, stock and ours.
4. Repeat 3 times per firmware; use the median.
5. In play: same game and scene, 10 minutes in, run `dumpsys meminfo -c` again and subtract the game's PSS.
