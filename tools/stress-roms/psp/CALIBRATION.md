# pspstress calibration

Status (2026-11-19): **unvalidated** - every scene. Built and checked on the PC only (PPSSPPHeadless from the Thor
build tree's PPSSPP source, software GPU, x86_64 JIT + IR interpreter). Not yet run on the handheld, not yet
compared with any game or homebrew fingerprint. The scenes are designed from hardware documentation and general
knowledge of how the named genres use the PSP (evidence class 3 in the stress-test-roms skill, without per-game
figures yet); no per-game polygon/sprite counts have been sourced, so none are quoted.

## How "80-100 % of the hardware" was set
- PPSSPP's emulated clock is the yardstick: `sceKernelGetSystemTimeLow` around the frame's work gives the game
  thread's share of the 16.68 ms frame in **guest** time (host-independent). PPSSPP charges ~1 cycle per
  instruction; a real Allegrex at 333 MHz runs well below 1 instruction/cycle (cache misses, stalls), so a game
  that uses 100 % of the real CPU shows roughly 50-70 % here. The realistic level targets 55-65 % game-thread CPU
  in the 3D and CPU scenes (~3-3.6M guest instructions/frame) and ~80 % frame time including the GE wait, with
  lag only on spikes. The 2D scene is GPU-shaped (sprites, CLUT switches, transfers) at ~32 % CPU.
- GE work is set by documented limits, not by PPSSPP's GE timing (which is a rough estimate): 480x272, 2 MB VRAM
  (2 x 8888 framebuffers + 16-bit Z + two 5650 render targets + 552 KB of uploaded textures fit, as in games),
  8 hardware bones per draw (4 used), CLUT4/CLUT8 textures, 8 `sceAudio` channels.
- L1 / L10 bracket the realistic level (x0.2 / x2 counts). L10 misses every vblank in scenes 1, 3, 4 (~30 fps).

| Scene | Design evidence | Reference games (final check) | Game check (scene vs game, device, commit, date) |
|---|---|---|---|
| 3D-ACTION | (3) PSP GE: hardware T&L with up to 8 bone matrices/vertex, morph, fog, CLUT textures (PSP GE docs as implemented in PPSSPP `GPU/ge_constants.h`); open-world / action games stream textures and skin characters on the GE | Monster Hunter Freedom Unite, God of War: Chains of Olympus, GTA: LCS | - |
| SPRITES-2D | (3) through-mode sprite primitives, CLUT palettes with start offset, block transfers RAM->VRAM (GE docs); 2D games keep sprite sheets in VRAM and stream animation frames | Patapon, Disgaea, Metal Slug XX | - |
| POSTFX | (3) render-to-texture + framebuffer-as-texture + VRAM->RAM readbacks are the paths PPSSPP has dedicated framebuffer-management code and compat flags for (`GPU/Common/FramebufferManagerCommon.cpp`, `assets/compat.ini`); bloom/blur is the common use in late PSP titles | God of War: Ghost of Sparta, Ridge Racer 2, Wipeout Pulse, Burnout Legends | - |
| AUDIO-CPU | (3) `sceAudio` has 8 channels (PPSSPP `Core/HLE/sceAudio.cpp`); games mix in a high-priority thread with blocking output; overlays + icache invalidation are how PSP games load code (PPSSPP invalidates JIT blocks on `sceKernelIcacheInvalidateRange`) | GTA: VCS, Crisis Core, Jeanne d'Arc | - |

## Fingerprint from the program itself (PPSSPP afbc66a headless, x86_64 JIT, software GPU, realistic)
| Scene | game-thread CPU avg / max (permille) | frame incl. GE avg / max | lag (excl. load) | overlay loads / SMC patches per phase | audio buffers per phase |
|---|---|---|---|---|---|
| 3D-ACTION | 651 / 747 | 799 / 902 | 4 (0) | 6 / 0 | ~8640 (8 ch) |
| SPRITES-2D | 320 / 436 | 331 / 449 | 3 (0) | 6 / 0 | ~8632 |
| POSTFX | 537 / 608 | 654 / 726 | 4 (0) | 6 / 0 | ~8648 |
| AUDIO-CPU | 654 / 1285 | 802 / 1418 | 13 (8) | 165 / 50 | ~8696 |

## To validate (next steps)
1. Device run through the menu (stress-run.sh, banana-device-test rules): PPSSPP fps/speed per phase, per-thread
   CPU, GPU load, clocks, temperature; `pspstress.report.tsv` copied back (checksums must match the README's
   state_crc; fb_crc will be the device backend's own value - record it as the device baseline).
2. Workload fingerprints from PPSSPP itself (draw calls, vertices, texture uploads/hashes, framebuffer
   copies/readbacks, JIT block compiles/invalidations per frame) for pspstress and for freely licensed PSP
   homebrew games/demos, then the owner's games where available.
3. Per scene: same bottleneck and +-15 % -> validated; otherwise adjust the scene and re-measure.
