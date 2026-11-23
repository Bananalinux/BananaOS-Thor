# BananaOS' Artemis for the AYN Thor

Artemis is [wjbeckett/artemis](https://github.com/wjbeckett/artemis) (GPL-3.0), a Qt 6 fork of Moonlight with
Apollo's extras. BananaOS' fork of it is made for the Thor running ROCKNIX: the Snapdragon 8 Gen 2's hardware
decoder, the two screens, the pad and the Thor button. It replaces the ported Artemis the sideload shipped before.

## Why patches, not a copy of the source

The upstream tree is about 360 MB with its submodules. So this folder holds the upstream commit
(`upstream.conf`), the changes as a patch series (`patches/`) and the scripts that build it. `build.sh fetch` clones
upstream at that commit and `git am`s the patches. The result is the branch `bananaos/thor`, where the work is
done. `build.sh patches` writes the series out again, and `build.sh check` fails when the branch and the series
differ. Moving to a newer upstream means rebasing that branch and running `patches` again. The series:

| Patch | What |
|---|---|
| 0001 | Handheld (Android-style) UI for small screens: big tiles, the pad and touch, an on-screen keyboard |
| 0002 | Builds against OpenSSL 4 (Arch Linux ARM's) |
| 0003 | The Thor: decoding, the bottom screen, the Home button, measuring (below) |
| 0004 | Snapdragon low latency: the Iris decoder held at its top clock (`thor/irisboost`, see FEATURES.md) |
| 0005 | Full screen asked for again once the renderer has made the window anew |
| 0006 | The bottom screen's menu: switch app, PC commands, frame rate, pacing, the shortcuts row |

`FEATURES.md` lists what desktop and Android Artemis offer, and what of it this fork has.

Licence: GPL-3.0-or-later, as upstream. The bundle carries `share/LICENSE` and `share/SOURCE`, which records the
upstream commit and the patches it was built from. The scripts in this folder are MIT, as the rest of the repo.

## Building

```sh
rocknix/artemis/build.sh all      # fetch (once), check, build, bundle
tools/rocknix-sideload.sh build   # does the same as part of the sideload's build
```

The build needs:

- an Arch Linux ARM sysroot with qt6, sdl2, sdl2_ttf, ffmpeg, opus, openssl and libplacebo
  (`ALARM_SYSROOT`, default `~/Projects/thor-rocknix/alarm-sysroot`);
- the PC's `qmake6`, `clang` and `lld`.

The compile flags are `-march=armv8.2-a+crypto+dotprod+fp16+rcpc -mtune=cortex-x3`. They avoid SVE: ROCKNIX's kernel
doesn't enable it, so the ported build's `-mcpu=cortex-a510` could emit SVE2 code that dies with SIGILL.

`bundle.py` copies the program, all of Qt 6.12, and every library ROCKNIX lacks (`device-libs.txt` is the Thor's
`/usr/lib`; `build.sh device-libs <host>` refreshes it). It leaves out glibc, Mesa, libdrm, Wayland, FFmpeg and
SDL2: the Thor's own are used. The bundle is about 108 MB and installs as `/storage/artemis`, with `artemis.sh` to
start it. `bin/decode-bench` comes along for measuring.

## What 0003 changes

- **Decoding**: ROCKNIX's FFmpeg reaches the Iris decoder (`/dev/video0`, `qcom-iris`) through `h264_v4l2m2m` and
  `hevc_v4l2m2m`. Artemis already picks those; 0003 makes them faster.
  - While the hardware decoder works, the decoder thread polls every 250 µs (`ARTEMIS_HW_POLL_US`). Upstream sleeps
    2 ms, which added about 1 ms to every frame.
  - The decoder thread, and a software decoder's slice threads, run on the five fast cores (3-7). The cores are
    found from cpufreq; `ARTEMIS_FAST_CPUS` overrides the choice.
  - A software decode asks the host for one slice per fast core.
- **The bottom screen**: a window of its own, *Artemis Bottom*, drawn with SDL's software renderer so it stays
  clear of the stream's GL. It has four pages: Stats, Touchpad, Keyboard and Menu.
  - **Home button**: the Thor's AYN key (`KEY_F24`) or the pad's Guide button opens the Menu instead of reaching the
    PC.
  - **Menu**: back to the game, send Home to the PC, bitrate presets (10-120 Mbps; the stream restarts with the new
    value, exit 75), stats on the top screen, a rumble test, disconnect, and quit the game on the PC.
  - **While the menu is open**, the pad drives it and the PC sees every button let go.
  - `ARTEMIS_PANEL=0` turns the bottom screen off.
- **For BananaOS' menu**:
  - `ARTEMIS_HOME_OWN_FILE`: while a stream runs, this file holds Artemis' pid, so the menu leaves the Home button to
    Artemis (`ui/src/home_own.h`).
  - `ARTEMIS_WINDOW_TITLE`: the stream window's title, which sway's rules use to put it full screen on the top
    screen.
- **Measuring**:
  - The times between presents are compared with the stream's frame interval. They are logged every 10 s and for
    the whole stream ("Thor pacing"), and shown on the Stats page.
  - `ARTEMIS_LOCAL_STREAM=<file.264|.265>` plays an Annex-B file through the same decoder, renderer, pacer and panels
    with no host. `ARTEMIS_LOCAL_FPS`, `ARTEMIS_LOCAL_SIZE` and `ARTEMIS_LOCAL_SECONDS` set the rate, the size and how
    long it runs.

## Measured on the Thor (2026-11-23)

Measured with `bench/decode-bench.c`. The clips were 10 s of 3D game footage (`bench/make-clips.sh` now makes
synthetic ones, testsrc2 with noise, for later runs), encoded the way the host does it: NVENC
P1, ultra-low-latency tuning, CBR, no B-frames, an infinite GOP. 1080p60 was at 30 Mbps and 720p60 at 15 Mbps. Each
frame was handed in at stream rate, one in flight. The table is the latency from a frame going in to it coming out,
in ms:

| Clip | Iris V4L2, 250 µs polls | Iris V4L2, 2 ms polls (upstream) | FFmpeg software, 4 slices on cores 3-7 |
|---|---|---|---|
| H.264 720p | 3.6 (p99 6.6) | 4.6 | 5.5 (p99 10.1) |
| H.264 1080p | 6.1 (p99 8.9) | 6.3-6.4 | 8.9 (p99 14.9) |
| HEVC 720p | 3.9 (p99 6.2) | 4.9 | 9.3 (p99 15.8) |
| HEVC 1080p | 6.0-6.6 (p99 9.5) | 6.6-7.1 | 12.4 (p99 19.0) |

The 1080p rows hold at both 60 and 120 frames a second. Reading an NV12 frame out of the decoder costs 0.3 ms
(V4L2's buffers are cached), so the copy that feeds the renderer is cheap. The renderer chosen is libplacebo on
Vulkan (Turnip). Software HEVC at 1080p can't sustain 120 fps.

## Not verified yet

- A stream from a real PC. It needs the owner's pairing: a PIN typed on the PC.
- The bottom screen and the menu on the panels.
- Rumble, audio and Wi-Fi latency.

The first on-panel runs, in local-stream mode, launched over ssh beside the running menu, found two things:

- The stream window stayed under the menu's full-screen window. run-artemis's sway rules now ask for it to be full
  screen on the top screen.
- A window that is never shown blocks Vulkan's present at exit.

## Local-stream measurements (2026-11-23, patches 0004-0006)

The local stream (`ARTEMIS_LOCAL_STREAM`) plays a synthetic 1080p60 H.264 clip at 30 Mbps through Artemis' own
decoder, renderer (libplacebo on Vulkan) and pacer, with the bottom screen open. It was started over ssh beside the
running menu, which kept taking full screen back now and then. Those gaps (0.1-0.5 s, in the V-sync modes) are why
some windows show fewer than 600 presents; the menu releases its windows for a real launch. Numbers are each run's
second 10-s window, from Moonlight's own statistics and the Thor pacing log:

| Run | Decoding time | Frame queue | Rendering | Presents (of 600) | Interval stdev | Late |
|---|---|---|---|---|---|---|
| Balanced, Snapdragon low latency off | 7.5 ms | 0.38 ms | 2.65 ms | 554 | 12.8 ms | 2 |
| Balanced, low latency on | 4.0 ms | 0.07 ms | 1.37 ms | 525 | 23.4 ms | 2 |
| Lowest latency (no V-sync), on | 5.2 ms* | 0.06 ms | 1.35 ms | 600 | 1.0 ms | 0 |
| Smoothest (V-sync + pacing), on | 5.1 ms* | 1.74 ms | 4.47 ms | 513 | 16.4 ms | 5 |
| HEVC, balanced, on / off | 5.8 / 9.9 ms* | 0.4 / 0.3 ms | | | | |
| 120 fps stream, balanced, on | 4.9 ms* | 6.1 ms | 9.7 ms | 897 (of 1200) | 8.8 ms | 24 |

\* whole-session averages; the 10-s window values aren't in the log for these runs.

Snapdragon low latency halves the decoding time through the whole program, as in the decode benchmark. *Lowest
latency* pacing presents every frame as it is decoded (0 late, 1.0 ms stdev). At a 120 fps stream on the 120 Hz
panel, V-sync misses refreshes (24-33 late per 10 s), so *Lowest latency* is the mode to use with 120 fps.

## Real streams (2026-11-23, Vibepollo on the owner's PC, Wi-Fi 5 GHz 80 MHz, -45 dBm)

Every run was launched through the menu as a user would (`bench/thor-stream-test.sh`, `bench/run-real.sh`). The app
was Desktop, with ffplay's synthetic testsrc2 full screen on Vibepollo's virtual display so the picture keeps moving.
Unless a row says otherwise: 1080p, HEVC, 30 Mbps, 60 fps, 60 s, Wi-Fi power saving off.

**Total** = host processing + network + decode + frame queue + render, from Moonlight's own statistics. **Late** =
present intervals over 1.5 frame intervals per run. **Power** is the battery's draw for the whole handheld.

| Setup | Total | Decode | Render | Pacing stdev | Late | Jitter drops | CPU °C (max) | Power |
|---|---|---|---|---|---|---|---|---|
| **Before**: low latency off, frame pacing on (old default) | 12.1 ms | 6.50 | 1.32 | 3.51 ms | 11 | 0.31% | 44 (49) | 2.67 W |
| Low latency off, lowest latency | 13.8 ms | 6.25 | 1.23 | 2.69 | 9 | 0.17% | 44 | 2.51 W |
| Low latency on, frame pacing on | 9.2 ms | 3.32 | 1.51 | 4.82 | 16 | 0.67% | 43 | 2.47 W |
| **After**: low latency on, balanced (new default) | 8.7 ms | 3.15 | 1.25 | 2.73 | 11 | 0.17% | 44 (55) | 2.64 W |
| Low latency on, lowest latency | 8.8 ms | 3.23 | 1.21 | 2.56 | 9 | 0.17% | 44 | 2.73 W |
| H.264 instead of HEVC | 10.2 ms | 3.77 | 1.23 | 1.71 | 6 | 0.11% | 45 | 2.29 W |
| 720p | 8.3 ms | 2.37 | 1.00 | 2.46 | 8 | 0.14% | 45 | 2.14 W |
| 10 Mbps | 9.4 ms | 2.95 | 1.23 | 2.16 | 4 | 0.19% | 47 | 2.66 W |
| 50 Mbps | 12.6 ms | 4.90 | 1.21 | 2.53 | 6 | 0.27% | 48 | 2.85 W |
| 80 Mbps | 12.6 ms | 6.65 | 1.31 | 2.22 | 6 | 0.19% | 48 | 2.82 W |
| 120 Mbps | 23.4 ms | 8.36 | 1.24 | 2.60 | 7 | 0.15% | 48 | 2.84 W |
| Wi-Fi power saving on / off | 10.2 / 10.1 ms | 3.71 / 3.47 | 1.23 / 1.21 | 2.09 / 2.06 | 9 / 5 | 0.17 / 0.20% | 47 | 2.77 / 2.67 W |
| **12 min**, balanced, low latency on | 8.8 ms | 3.20 | 1.31 | 2.88 (95% on time) | 89 of 43096 | 0.14% | 46 (54) | 2.68 W |

Network latency was 3-5 ms in every run except 120 Mbps, which needed 12 ms. Host processing was 1.1-1.7 ms for HEVC
and 2.1 ms for H.264. Network loss was 0.00% in every run.

What follows from the table:
- **Snapdragon low latency** takes 3.3 ms off decode with no extra power.
- **Frame pacing** ("smoothest") only added late frames, so the new default is balanced.
- **Bitrate**: above 30-50 Mbps the decoder's time grows with it; 30 Mbps is the sweet spot.
- **Wi-Fi power saving** made no measurable difference with the access point this close. It stays off while
  streaming, which costs nothing.

## 120 Hz (2026-11-23)

**Real streams** (fps=120, a fresh Desktop session each). The host delivered about 96 fps, not 120: Vibepollo or the
virtual display caps it. So "late" here counts against 8.33 ms frames the host never sent.

| Setup | In fps | Total | Decode | Render | Pacing stdev | Display errors |
|---|---|---|---|---|---|---|
| 1080p120 HEVC, lowest latency (Immediate) | 96.4 | 8.3 ms | 2.75 | 1.19 | 1.94 | 0 |
| 1080p120 HEVC, balanced (Mailbox) | 96.2 | 8.1 ms | 2.46 | 1.19 | 2.19 | 0 |
| 1080p120 HEVC, smoothest | 96.3 | 8.1 ms | 2.51 | 1.23 | 2.05 | 0 |
| 1080p120 H.264, lowest latency (Immediate) | 96.3 | 9.2 ms | 2.73 | 1.12 | 2.72 | **0 → 1: the top panel wedged** |

The runs stopped there. 720p120 and the remaining H.264 runs weren't done.

**Local streams** (Test stream at 120 fps on the 120 Hz panel, no PC):

| Setup | On time (±2 ms of 8.33) | Late / 60 s | Queue | Render | Power |
|---|---|---|---|---|---|
| Balanced, FIFO (before) | 99.4% | 16 | 2.45 ms | 7.53 ms | 2.85 W |
| Balanced, Mailbox (after) | 98.1% | 11 | 0.07 ms | 1.13 ms | 2.82 W |
| Lowest latency, Immediate | 98.2% | 15 | 0.08 ms | 1.09 ms | 2.79 W |
| Smoothest (before) | crashed after 19 presents | - | - | - | - |
| Smoothest (after) | 99.1% | 24 | 2.42 ms | 7.50 ms | 2.76 W |

The smoothest crash was a Wayland explicit-sync protocol error caused by Pacer's frame callbacks; that run then hung.
V-sync at 120 Hz doesn't miss refreshes once the menu isn't fighting the window. What it costs is FIFO's wait (about
6 ms), and Mailbox removes that wait.
