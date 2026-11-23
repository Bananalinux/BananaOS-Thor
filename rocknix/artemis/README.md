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
