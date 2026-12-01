# Code review and replacement systems: index and task list

This folder is the output of a parallel review of BananaOS (the Thor port), done on 2026-11-30. **Start at `docs/HANDOVER.md`** (2026-12-01): what is in the branch, what to do first, and what was left. It is written for a
**local agent with an AYN Thor in hand** that implements the fixes. Nothing in the reviewed code was changed by the
reviews; the replacement systems (banana-wl and the others in "Replacement systems" below) are new code.

## How to use this

1. Work down the **task list** below in order. Each row names a finding ID.
2. For each ID, open the **review report** for the problem, evidence and verification steps, then the **verify file**
   for the verdict. **Where the verify file gives a corrected fix, use it instead of the report's fix.** About a third
   of the original fixes were corrected; several would have broken something as first written.
3. Add the regression test from `12-tests.md` with each fix. **Run the test suites on the PC, not on the handheld,
   and not as root**: the headless menu and the recorder test write the real `/run/banana` (on a Thor that is the live
   one). `12-tests.md` gives an `unshare -m` wrapper; until it lands, keep the suites off the device.
4. "Image" says which Thor image a finding affects: **BR** = the Buildroot image (`buildroot/configs/banana_thor_defconfig`),
   **RX** = the ROCKNIX-based image (`rocknix/`, `tools/rocknix-*.sh`). "HW" = needs the Thor to confirm.

## Files

| Report | Area | Verified in |
|---|---|---|
| `01-ui-core.md` | banana-ui display, input, game handoff (CORE) | `verify-01.md` |
| `02-ui-settings.md` | settings, theme, parsers (SET) | `verify-02-07.md` |
| `03-ui-library-network.md` | library, files, network, banana-fetch (LIB) | `verify-03-05.md` |
| `04-game-readers-android.md` | NDS/GBA readers, Android launcher (GAME) | `verify-04.md` (+ `artifacts/game-01/`) |
| `05-system-scripts.md` | system scripts, update, sleep, fan (SYS) | `verify-03-05.md` |
| `06-buildroot-thor.md` | Buildroot tree, Thor board, kernel (BR) | `verify-06.md` |
| `07-rocknix-store-tools.md` | ROCKNIX packaging, Store, tools, CI (EXT) | `verify-02-07.md` |
| `08-thor-performance.md` | power, clocks, wakeups on the Thor (PERF) | `verify-08.md` |
| `10-settings-deep-and-fuzz.md` | settings.cpp page by page, fuzzing (SETX) | `verify-10.md` |
| `11-python-bluetooth-steam.md` | Python helpers, Bluetooth, Steam (AUX) | `verify-11.md` |
| `13-network-surface.md` | every listening service on both images (NET) | (see the file) |
| `12-tests.md` | a regression test for every finding, and the state of the suites | |
| `09-compositor.md`, `18-banana-wl-review.md` | banana-wl, the compositor that replaces sway | |
| `14-rocknix-compositor.md` | plan: banana-wl in place of sway on the ROCKNIX image | |
| `15`..`17`, `19` | other replacement systems (see below) | |

## Task list (in priority order)

Severities are the **verified** ones. Duplicates are merged: implement only the ID listed.

### P0: safety, data loss, the device stuck or crashing

| # | ID | Sev | Image | HW | What |
|---|---|---|---|---|---|
| 0a | NET-01 (with SYS-02) | critical | BR | no | USB-debug root SSH (no password, on by default) is reachable from the Wi-Fi with one route to 10.55.0.1 (reproduced). Use `verify-13.md`'s corrected gate (`TCPREMOTEADDR`, the whole 10.55.0.0/24, enable `udhcpd`), and land it in the same commit as the host-key fix |
| 0b | NET-02 | critical | RX | no | File sharing starts ROCKNIX's Samba with guest-as-root write to `/storage/.config/autostart`: root at next boot |
| 0c | NET-03, NET-04 | high | RX | no | SSH on = root over Wi-Fi with the default password `rocknix`; RetroArch's command port (UDP 55355) open on all interfaces during every RetroArch game (`LOAD_CORE` loads any file as root): bind it to 127.0.0.1 |
| 0d | NET-06 (NET-05 is medium, covered by it) | high | BR | no | The same default share login on every handheld, and share write access is root access (updater URLs in `.check`, `.beta` as a curl config): per-handheld password kept in `accounts.conf`, corrected in `verify-13.md` |
| 1 | SYS-01 | high | BR | yes | No rollback when an updated system doesn't boot. Superseded by **banana-slot** (`16-banana-slot.md`) if that lands; otherwise use verify-03-05's corrected fix |
| 2 | SETX-01 | high | both | no | Taps on the PC games page fall through to the hidden Settings list: change volume, theme, Wi-Fi, can power off |
| 3 | LIB-01 | high | both | no | Any device on the Wi-Fi aborts banana-bshare with a negative Content-Length |
| 4 | PERF-01 | high | BR, RX | yes | Screensaver redraws both panels at 30 fps with the A510s at top clock (corrected fix: no `bl_power` from the menu) |
| 5 | SET-01 | high | both | no | A theme WAV with a ~4 GiB chunk length hangs banana-ui at start |
| 6 | SET-02 | high | both | no | A theme expression grows strings without limit every frame |
| 7 | SET-03 | medium | both | no | theme.cpp's JSON reader recurses without limit (SIGSEGV) |
| 8 | GAME-01 | medium | both | no | A corrupt .nds allocates 4 GiB and aborts banana-ui (reproducer in `artifacts/game-01/`) |
| 9 | LIB-03 | medium | both | no | Unpacking deletes the archive before the game is on the card (power cut loses both) |
| 10 | SETX-06 + SET-06 + LIB-07 | medium/low | both | partly | Settings writers lose data on exFAT: implement the **one shared write helper** designed in `verify-10.md` |
| 11 | CORE-03 | medium | RX | no | Reopened screens larger than the first: blit reads past the canvas (SIGSEGV reproduced) |
| 12 | LIB-05 | medium | both | no | banana-sync deletes a game's card copy whenever one run skips it |
| 13 | EXT-02 | medium | RX | no | A Store package's app.json can replace or delete any directory as root (corrected 0004 patch) |
| 14 | AUX-03 + SYS-09 | medium | both | yes | Steam token and beta password reachable over SMB (merged veto line in `verify-11.md`; ROCKNIX's own Samba needs a separate decision) |
| 15 | SYS-02 | medium | BR | no | Passwordless USB root on by default: release builds only, not during bring-up |

### P1: Thor battery, performance and hardware correctness

| # | ID | Sev | Image | HW | What |
|---|---|---|---|---|---|
| 16 | CORE-01 | high | RX | yes | Idle menu under sway wakes 21 times a second, queries sway's tree every 3 s (to 1 wake/s; or moot under banana-wl, see `14`) |
| 17 | PERF-02 | high (gated) | BR | yes | On the charger the Thor never suspends: only after sleep and charging-in-sleep are proven (THOR-PORT M3) |
| 18 | PERF-04 (not CORE-08) | medium | BR, RX | yes | Clock boost raises policy0 (the A510s): per-policy list from hw.conf |
| 19 | PERF-05 | medium | BR, RX | yes | "performance" pins every cluster and the GPU for light systems: `steady` for 3-D systems, PSX unchanged |
| 20 | PERF-03 | medium | BR, RX | yes | Menu sound keeps the DSP and amplifiers up 20 s after each click |
| 21 | PERF-08 | medium | BR, RX | yes | banana-ui wakes on every stick move during a game |
| 22 | PERF-10 | medium | BR | yes | Sleep hook kills PipeWire: measure, then recover with AUDIO_REINIT |
| 23 | CORE-02 | medium | both | no | One-frame theme video spins a core at 100% |
| 24 | CORE-05 | medium | both | yes | Multitouch slots ignored on the bottom touchscreen |
| 25 | SYS-05 | medium | BR | yes | Late ath12k leaves Wi-Fi off all boot. Superseded by **banana-netd** if it lands |
| 26 | SYS-07 | medium | BR | yes | Fan stays at 0 when no thermal zone matches. Superseded by **banana-thermald** if it lands |
| 27 | SYS-03 | medium | BR | yes | Quitting a PC game leaves pc.ext4 mounted and wineserver running |
| 28 | AUX-01 | medium | RX | no | Every Bluetooth pairing reports "Couldn't pair" on ROCKNIX (also ship bt-pair-bredr there) |
| 29 | AUX-02 | medium | BR | yes | Headphones never reconnect after sleep or boot on PipeWire boards |
| 30 | AUX-04 | medium | both | no | **Done on this branch** (with AUX-05, through E5): Steam install stuck at "downloading 0%" on a failed fetch |
| 31 | SETX-02, SETX-05 | medium | see verify-10 | partly | DS widescreen setting saved where no Thor route reads it; wrong DS emulator list on the Thor's own image |
| 32 | SETX-04 | medium | both | no | Reopening Choose games / Server during a request freezes the menu up to 60 s |
| 33 | SET-08 | medium | RX | yes | Non-ASCII SSIDs fail under NetworkManager (the ROCKNIX image's Wi-Fi) |
| 34 | GAME-02, GAME-03 | medium | Android | no | Android display blit by stale size; re-picking a game opens the emulator without the ROM |
| 35 | LIB-04 | medium | BR | yes | NAS password key salted with a serial OpenABL may not provide |
| 36 | BR-02 | medium | BR | no | 68 packages and the kernel have no hashes (corrected script) |
| 37 | SET-04 | medium | both | no | json.cpp duplicate-key check is O(n^2) |
| 38 | EXT-03 | medium | RX | no | **Owner's decision**, not the local agent's: Store trust model (pin release hashes in the catalog, or sign it) |

### P2: CI, build hygiene and the rest

| # | ID | What |
|---|---|---|
| 39 | EXT-01, EXT-04, EXT-05, BR-05, SETX-03 | CI: shell-parse step uses dash on a bash script; Store and Theme Studio tests never run (corrected step: JS tests only, fix `schema.test.py` first); the Thor image job clones into the repo's own `rocknix/`; add the kernel-patch check step; `make fuzz` misses `-I src`. The `thor-saver` test parsing bug is already fixed on this branch |
| 40 | BR-01 (SYS-04 is its duplicate) | Drop the unused `dtbs/qcom` copy and the stale `version` line (OpenABL loads each entry's own devicetree) |
| 41 | BR-03, BR-04, BR-06, BR-07, BR-08 | firmware order, legal-info, reproducibility, aptX comment, kernel debug info |
| 42 | EXT-06..EXT-09 | ROCKNIX packaging: steam-thorbtn.py not shipped, Theme Studio CSRF, PKG_SHA256, rocknix-register silent skip |
| 43 | all remaining low findings | in each report, in its summary table |
| 43b | CI | done on this branch: a `concurrency` group per ref and event in `ci.yml` (a push cancels the branch's older push runs; a dispatched image build is kept) |
| 44 | `.gitignore` | done on this branch (`/ui/banana-sync` and the new daemons' host builds are ignored) |

## Replacement systems

New code written in this session to replace generic or shell-script subsystems on the Thor. Each keeps the old path
as a fallback, was independently reviewed (the open findings fixed in a follow-up), and has a Thor test checklist in
its doc. **None has run on a Thor yet**: those checklists are the local agent's next job after the P0 fixes.

| System | Replaces | Status | Docs |
|---|---|---|---|
| **banana-wl** (`system/banana-wl`) | sway under `run-wayland` (Buildroot image) | in the Thor defconfig (sway is the fallback when it can't start: exit 125); reviewed, WL-01..09 fixed; zero syscalls idle; frame pacing (wp_fifo_v1, commit-timing) built in | `09-compositor.md`, `18-banana-wl-review.md` |
| banana-wl on ROCKNIX | sway for the whole ROCKNIX session | session mode, control socket, sway-IPC bridge, ROCKNIX package and chooser written and host-tested; **off by default** (`banana.compositor` setting, falls back to sway after 3 failures) | `14-rocknix-compositor.md`, `09-compositor.md` "Phase 2" |
| **banana-thermald** (`system/banana-thermald`) | fan, stick-LED and clock-profile shell loops | in the Thor defconfig; supervised (a dead worker sets the fan to the safe speed and is restarted); one fan writer, one profile table | `15-banana-thermald.md`, `22-banana-thermald-review.md` |
| **banana-slot** (`usr/libexec/banana/slot`) | A/B update without trial boot or rollback (SYS-01, SYS-04/BR-01, SYS-10, SYS-11) | used by `update` on both boards; early/late boot halves, power-cut-safe trial file, fsck.fat (Thor defconfig); 97 host checks. A kernel that dies before rcS still needs the U-Boot counter (RG DS) / OpenABL support (Thor) | `16-banana-slot.md`, `23-banana-slot-review.md` |
| **banana-netd** (`system/banana-netd`) | the polling `wifi` script (SYS-05) | in the Thor defconfig only (RG DS after hardware testing); bounded client calls (suspend never waits on it), recovers from wpa_supplicant restarts and lost netlink | `17-banana-netd.md`, `24-banana-netd-review.md` |
| GPU stack | stock Mesa 26.2.6 build | Mesa 26.2.8 (Turnip autotuner fixes), shader-cache cap, overlay layer, Thor drirc, PC-game Turnip defaults; kernel msm reviewed (no change without the device) | `19-gpu-stack.md` |
| **PC game memory mode** (`pc-memory`) | games sized for a desktop GPU on 8 GB of unified memory | VRAM cap, game-length zram/swappiness, service pausing, PSI guard with per-game records; every setting undone on every exit path; menu notice on out-of-memory | `20-pc-memory.md`, `25-pc-memory-review.md` |
| **Banana UX System ("Peel")** | the menu's look and interaction model | **in ui/src**: E1 (SETX-01), E2, E3 (touch targets, CORE-05), E3b, E4, E14 (Peel is the Thor's default), E15 (dock), E18+E18b (hero frame time; p95 target not yet met), E19+E19b (notices and their Settings rows), E9 (confirm dialog, toast, masked Wi-Fi password), E20 (whole-sentence translations); round 4 (2026-12-01): E5, E6, E7, E8, E10, E11, E13, the engine half of E16; E12 and E18's last step are analysed only. State per item: `docs/HANDOVER.md` section 6; browsable design system: https://claude.ai/artifact/KZGVQo8Q5SLp1TuFSnyJpc | `docs/ux/UX-MAP.md`, `docs/design/BANANA-UX-SYSTEM.md`, `docs/design/ENGINE-CHANGES.md` |
| Ready-to-apply fix patches | writing each verified non-UI fix by hand | 26 tested patches (NET, SYS, AUX, EXT, BR); apply with `git am` in order | `patches/INDEX.md` |
| Docs | stale docs | every claim about the new systems checked and fixed; Home button described correctly | `26-docs.md` |
| Theme Studio | stale wasm engine, no Thor preview | rebuilt engine, Thor preview, schema fixed, security fixes | `27-theme-studio-web.md` |
| Integration | — | a full cross-agent build and test run | `28-integration.md` |
