# n64stress calibration

Status: **unvalidated** (all scenes). Built and checked on the PC only (correctness: boots, every scene renders,
loops, checksums stable); no device run and no game comparison yet. No reference game has been measured; the
evidence below is documented game behaviour and hardware limits (level 3 in the stress-test-roms skill), plus the
emulator's own timing (level 1, partly).

| Scene | Evidence used to design it | Game check (scene vs game, device, commit, date) |
|---|---|---|
| racer | (3) Mario Kart 64 / Diddy Kong Racing: 8 karts on a textured, vertex-coloured, Z-buffered track with items and trackside sprites; MK64 runs its 1-2 player races at 30 fps, Ocarina of Time-class 3D games at 20 fps (NTSC). Texture size 32x32 RGBA16 (2 KiB, half of TMEM) with a TMEM reload per material is the usual N64 pattern (4 KiB TMEM). The triangle count (~730 a frame at 20 fps) is set by the emulated CPU budget, not by a game measurement: the CPU does the RSP's T&L here (see README "CPU budget"). | - |
| sprites | (3) N64 2D games and menus draw sprites as RDP texture rectangles (copy mode for unscaled tiles, 1-cycle for scaled/tinted sprites) with a TMEM load per sprite texture; layered backgrounds and text are many small rectangles. Counts (2 x 336 tiles, 128 sprites, ~250 particles, ~300 glyphs) are chosen to fill a 60 fps frame's RDP command budget, not measured from a game. | - |
| fillrate | (3) Majora's Mask / Ocarina of Time run at 20 fps with fog on most geometry and use frame-buffer effects (MM's motion blur and pause screen reuse the previous frame; emulator docs for GLideN64 list these games as needing frame-buffer emulation). 2-cycle mode (fog in the blender) halves the RDP fill rate, which is why such scenes are fill-bound. | - |
| audio+cpu | (3) N64 audio: 32 kHz output is the common rate in libultra games, 16+ voices with ADPCM samples DMA'd from the cart every audio frame; here the mixing runs on the CPU (on real games the RSP audio microcode does it). (3) GoldenEye / Perfect Dark run code through TLB-mapped segments; most large games load code overlays by PI DMA. | - |

## Emulator timing facts found while building it (mupen64plus-next 12edd2c, x86_64, angrylion)

- COUNT per vblank: **811,092** (dynarec and interpreters). CountPerOp 2 -> ~405,000 instructions per vblank.
- **new_dynarec loses COUNT when an interrupt is raised from inside a store** (mupen64plus raises the DP interrupt
  synchronously on every DPC_END write): with the DP interrupt unmasked, the racer's terrain measured 413,222 COUNT
  on the dynarec vs 5,472,544 on the cached interpreter for identical work (13x); with it masked both measured
  5,471,032. A microbenchmark (100,000 x 10 integer instructions) gives exactly 2,000,182 COUNT on both. The ROM
  therefore keeps the DP interrupt masked; its CPU% is exact on all three CPU cores. Worth knowing for games too:
  any game whose CPU writes DPC_END (or other interrupt-raising registers) gets optimistic timing on the dynarec.
- Checksums are identical on the dynarec and the cached / pure interpreters (they only depend on computed state).

## To validate (next steps)

1. Run on the handheld through the launcher (`stress-run.sh`), default core options; record per scene: fps,
   emulator thread CPU %, governor clock, and the ROM's own report (`report.py` on the `.srm`).
2. Compare against the owner's N64 games if there are any (Mario Kart 64 race start / Majora's Mask Clock Town /
   a menu-heavy game): same core settings, same metrics, +-15 % and the same bottleneck (CPU-side dynarec vs RDP).
3. If GLideN64 is the device default and a scene does not render, record it and test with parallel-RDP.

## PC verification (2026-11-19, correctness only)

mupen64plus-next 12edd2c built for x86_64 (`make platform=unix HAVE_THR_AL=1 LLE=1`, user-local nasm), angrylion
RDP, `pc/lrrun-n64` host, ROM md5 5c01c26dd11719f351e6aeb837c01447 (L5, 30 s phases), 14450 frames = 2 full loops:

| Run | checksums racer / sprites / fillrate / audio+cpu | per-frame video+audio hash stream (`-H 600`) |
|---|---|---|
| dynarec #1 | e3174fa1 / 69e25b0d / 18288322 / ae7021a2 | reference |
| dynarec #2 | same | identical (24 checkpoints) |
| cached interpreter | same | identical |
| dynarec, 1 loop only (7300 frames) | same (loop 0 = loop 1) | - |

CPU% / lag / spike figures are identical on all three runs (table in README). Frame-buffer hashes (angrylion):
def82510 / affa03c8 / 83992fe4 / fc6dc154. Every scene was looked at (frames 300-8100: racer, sprites incl. a bomb
burst, fillrate incl. the pause-screen copy, audio+cpu, and the loop back to racer).
Not run: parallel-RDP and GLideN64 (the PC host has no Vulkan/GL), the device.
