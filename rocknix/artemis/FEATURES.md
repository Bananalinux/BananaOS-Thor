# Artemis features on the Thor

What "Artemis" offers, gathered on 2026-11-23 from two places:

- **Desktop Artemis** ([wjbeckett/artemis](https://github.com/wjbeckett/artemis), the fork this one starts from):
  its README and roadmap.
- **Android Artemis** ([ClassicOldSong/moonlight-android](https://github.com/ClassicOldSong/moonlight-android), the
  `moonlight-noir` branch): its README, settings (`preferences.xml` and `strings.xml`), release notes up to
  v20.3.0-experimental.9, and the low-latency pull requests #361 and #443.

Each item has a status:

- **in the fork**: the program had it before this round, inherited from Moonlight Qt and desktop Artemis, or added by
  patch 0001 or 0003.
- **added**: this round's patches (0004 and later), or BananaOS' run-artemis / artemis-tool.
- **not here**: not possible, or of no use, on the Thor's hardware or ROCKNIX. The reason is given.

## Latency

| Feature | Where | Status |
|---|---|---|
| Ultra low latency (Snapdragon 8 Gen 2 / 8 Gen 3 / 8 Elite) | Android | **added**: *Snapdragon low latency*, on by default, toggled from the bottom screen's menu (`thoririsboost` in Artemis' settings; `ARTEMIS_IRIS_BOOST=0` turns it off). Android does this with Qualcomm's vendor flags and `KEY_OPERATING_RATE`, which run the decoder's clock high. The Linux Iris driver exposes no such control (no low-latency, display-delay or operating-rate control, and no `S_PARM`; `v4l2-ctrls` checked this on the Thor). It sets its clock as if every stream ran at 30 fps, from the largest queued bitstream buffer, so a game stream decodes at 240 MHz of a possible 533. The fork keeps a second, idle decoder session open that once queued a 2.2 MB buffer. The driver adds up all sessions' votes, so the clock sits at 533 MHz while the stream decodes. Effect: 1080p H.264 7.2 → 3.9 ms, HEVC 7.8 → 4.0 ms, 720p 4.3 → 2.5 ms (see Measurements below). |
| Hardware decoding | both | **in the fork**: the Iris decoder through FFmpeg's `h264_v4l2m2m` / `hevc_v4l2m2m`, chosen automatically. |
| Polling the hardware decoder often | (Android: per-profile dequeue timeouts, #443) | **in the fork**: polled every 250 µs (`ARTEMIS_HW_POLL_US`) instead of every 2 ms. |
| Decoder threads on the big cores | none upstream | **in the fork**: cores 3-7, and one slice per big core for software decoding. |
| Frame pacing modes: lowest latency / balanced / balanced with FPS limit / smoothest | Android | **added**: *Pacing* in the bottom screen's menu, and per tile (`pacing = latency / balanced / smoothest`). These map to Moonlight Qt's V-sync and frame-pacing switches. Lowest latency turns V-sync off; sway allows tearing on DSI-2. The stream restarts with the new mode. An FPS limit is the stream's own frame rate (next row). |
| Unlock 90 / 120 fps | Android | **added**: *Frame rate* in the menu (60 / 90 / 120; the top screen runs at 120 Hz) and per tile (`fps =`). |
| LFR (drop queued frames) | Android (#361 / #443) | **in the fork**: Moonlight Qt's pacer drops frames when its queue stays over its target. |
| Tight V-sync | Android | **in the fork**, in effect: "Balanced" shows a frame at the next refresh, 8.3 ms apart at 120 Hz. |
| Prevent packet loss | Android | **in the fork**: moonlight-common-c asks for a 2.9 MB video socket buffer, and ROCKNIX's `rmem_max` (4 MB) allows it. |
| Wi-Fi power saving off while streaming | none upstream | **in the fork** (run-artemis): `iw ... power_save off` for the stream, put back after. |
| Performance overlay (+ lite, bottom placement) | both | **in the fork** + **added**: the top-screen overlay is toggled from the menu. The *Stats* page on the bottom screen is the "lite" overlay that never covers the game. It shows the decoder, frame pacing and Moonlight's numbers. |
| Performance logging | Android | **added**: after each stream, `artemis-tool summary` appends a line to `/storage/artemis/logs/perf.csv` (time, stream, codec, decoder, decode / network ms, loss, pacing) and puts the numbers in a notice. `summary = no` in settings.conf turns the notice off. |
| Post-stream toast | Android | **added**: that notice. |
| Gamepad debugging page (Android) / a test with no PC | Android | **added**, as the Artemis tab's *Test stream* tile: a synthetic 1080p60 clip (in the bundle) played through the decoder, both screens and the menu for 20 s, with its numbers in a notice. It shows whether decoding, the screens, the pad and rumble work, without a PC. |

## Host and Apollo

| Feature | Where | Status |
|---|---|---|
| Virtual display, resolution scale factor | both | **in the fork** (desktop Artemis, in the Settings of the handheld UI). |
| Server commands | both | **in the fork** (the QML quick menu) + **added**: *PC commands...* in the bottom screen's menu lists Apollo's commands and runs the one picked. |
| Clipboard sync | both | **in the fork** (desktop Artemis' ClipboardManager). There is little to copy on the Thor, so it is not on the bottom screen. |
| Permissions view, OTP pairing, UUID launch, Apollo's app order | both | **in the fork**. |
| App list from the stream ("view apps" shortcut) | Android | **added**: *Switch to another app...* in the menu lists the PC's apps. The app that is running is quit, and run-artemis streams the one picked (exit 75 + `$BANANA_RUN/artemis-next`). |
| Wake-on-LAN | both | **in the fork** (the PC list's Wake) + **added**: run-artemis wakes a PC that doesn't answer before streaming from it. The MAC comes from Artemis' settings or settings.conf `mac = ` (Vibepollo reports 00:00:00:00:00:00). |
| Launch by link / `.art` files | Android | **added**, in effect: the Artemis tab's tiles (`.artemis` files) are this. |
| Profiles / per-app settings | Android 20.0 | **added**: a tile can carry `bitrate`, `fps`, `resolution`, `codec` and `pacing` for its app. |
| Steam games straight from the menu | none upstream | **in the fork** (run-artemis `steam`, through Vibepollo's API). Waits for the owner's Steam account. |
| Metered-network bitrate | Android | **not here**: ROCKNIX has no metered-network state. The bitrate presets do the job. |
| Input-only mode | desktop roadmap | **not here**: not finished upstream either. |

## Input

| Feature | Where | Status |
|---|---|---|
| Guide / Home handling ("Back as Guide", game back menu) | Android | **in the fork**: the Thor button or the pad's Home opens the bottom screen's menu. *Home button to the PC* sends Guide. |
| Mouse modes: touchpad, natural trackpad, multitouch, absolute | Android | **in the fork**: the bottom screen's *Touchpad* page (move, tap, two-finger tap, two-finger scroll, held buttons), and the top screen's touch as absolute touch or trackpad (Moonlight's setting). |
| Soft keyboard, sticky modifiers, special keys | Android | **in the fork** + **added**: the *Keyboard* page, plus a shortcuts row: Alt+Tab, Alt+F4, Win, Win+D, Task Manager (Ctrl+Shift+Esc), PrtSc. |
| Gyro / motion sensors | Android | **in the fork**: InputPlumber's DualSense has motion sensors, and Moonlight Qt sends them to Sunshine/Apollo. Not checked with a host. |
| Gamepad touchpad as mouse | Android | **in the fork**: Moonlight Qt passes the DualSense touchpad through. |
| Rumble, rumble off, device rumble fallback | Android | **in the fork**: rumble through the DualSense (*Rumble test* in the menu). No fallback is needed because the pad is part of the device. |
| Mouse emulation on the pad, flip face buttons, multi-controller | both | **in the fork** (Moonlight Qt settings). |
| Battery report for the pad | Android | **in the fork** (SDL's battery events). The Thor's own battery isn't sent as the pad's. |
| On-screen gamepad, custom on-screen buttons, joystick skins | Android | **not here**: the Thor has a physical pad. The bottom screen holds the keyboard and touchpad instead. |
| Joy-Con fix, USB driver for Xbox pads, Samsung DeX, non-QWERTY | Android | **not here**: Android-only device workarounds. |

## Video and screens

| Feature | Where | Status |
|---|---|---|
| H.264 / HEVC | both | **in the fork**, decoded in hardware. |
| AV1 | both | **not here** in hardware: the Iris decoder can do AV1, but ROCKNIX's FFmpeg has no `av1_v4l2m2m`. Software dav1d would work, but slower than hardware HEVC. A later bundle with its own FFmpeg could add it. |
| HDR, 10-bit | both | **not here**: ROCKNIX's sway and the Thor's panels are SDR. |
| YUV 4:4:4 | desktop | **not here**: Iris decodes 4:2:0 only, and software 4:4:4 at 1080p is too slow on these cores. |
| Video scale mode (fit / fill / stretch), pan and zoom | Android | **not here**: the top screen is 16:9 like the stream, so it is always filled. |
| External monitor mode, portrait, rotation, PiP, foldable layouts | Android | **not here**: phone and tablet layouts; the Thor's screens are fixed. |
| Second screen used for something | none upstream | **in the fork**: the bottom screen's Stats / Touchpad / Keyboard / Menu. |
| SBS 3D (MiDaS) | Android experimental | **not here**: no 3D display. |
| Fractional refresh rate | desktop | **in the fork**. |

## Audio

| Feature | Where | Status |
|---|---|---|
| Stereo / 5.1 / 7.1, audio on the host | both | **in the fork**. Stereo is the right choice for the Thor's speakers and headphones; audio goes through PipeWire via SDL. |
| Android audio effects | Android | **not here**: Android only. |

## Measurements

Measured on the Thor (SM8550, ROCKNIX 20261113, kernel 7.2), 2026-11-23. The clips are synthetic, from
`bench/make-clips.sh`: 10 s of testsrc2 with noise, NVENC P1 at ultra-low latency, CBR, no B-frames; 1080p60 at
30 Mbps, 720p60 at 15 Mbps.

**Decode time per frame** (decode-bench: frame in → frame out, 60 fps, hardware polled every 250 µs):

| Clip | Before (240 MHz) | Snapdragon low latency (533 MHz) |
|---|---|---|
| H.264 1080p | 7.2 ms | 3.9 ms (p99 7.0) |
| HEVC 1080p | 7.8 ms | 4.0 ms (p99 7.5) |
| H.264 720p | 4.3 ms | 2.5 ms (p99 5.9) |

Earlier measurements used a game trailer as test content. That footage was lighter to decode than the synthetic
noise: 6.1 ms for 1080p H.264 at 240 MHz.

The full local-stream measurements, through Artemis' own decoder, renderer and pacer per pacing mode, are in
`README.md`.
