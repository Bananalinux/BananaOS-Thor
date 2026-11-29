# 3dsstress - a realistic Nintendo 3DS stress program for Azahar / AzaharPlus

Own code (GPL-3.0 like BananaOS), built with devkitARM + libctru + citro3d (open-source homebrew libraries, zlib
licence). No Nintendo SDK, firmware, BIOS or game assets. Deterministic (fixed seeds, reseeded at every phase start),
needs no input, loops forever (attract mode / soak). START quits.

## Build
    python3 build.py

Needs devkitPro in `DEVKITPRO` (default `~/.local/opt/devkitpro`: devkitARM, libctru, citro3d, picasso, 3dsxtool).
devkitPro's package server refuses automated downloads; the 2026-11-29 install took `/opt/devkitpro` out of the public
`devkitpro/devkitarm` Docker image's layers (digests checked), no Docker needed.

| File | What |
|---|---|
| `out/3dsstress.3dsx` + `.phases.tsv` | realistic load (level 5), 25 s phases, loops forever |
| `out/3dsstress-L1.3dsx`, `out/3dsstress-L10.3dsx` | load levels: counts x1/5 and x2 (`SCALE()` in `src/main.c`) |
| `out/pcverify/3dsstress-pcverify.3dsx` | PC checks: 12 s phases, 2 loops, then exits |
| `romfs/chunkNN.lz` | the streamed assets (LZ77, made by build.py) |

`make TARGET=x BUILD=build-x STRESS_DEFS="-DTRACE ..."` builds a step trace (`sdmc:/3dsstress-trace.log`, flushed as it
goes: where an emulator stops). `-DFONTDBG` draws the HUD font's atlas.

## Scenes (vblank-locked, both screens drawn every frame)

| # | Scene | fps | What it does / stresses | Models |
|---|---|---|---|---|
| 1 | KART-RACE | 60 | Track ribbon (384x8 quads) + terrain (fog), 8 karts x (body + 4 wheels) = 40 draws with per-draw uniforms, 160 additive billboards rebuilt every frame; engine: 3 x 4096 sphere culls, 24 skeletons. Bottom: map + ranking text | Mario Kart 7, Ridge Racer 3D |
| 2 | RPG-OVERWORLD | 30 | 96x96 terrain + 40 trees + 32 NPCs with **per-fragment lighting** (Phong LUT sun + spot light), fog, a blended scrolling water plane; NPC wander + collision; engine 3 x 8192 culls, 48 skeletons. Bottom: party menu | Pokémon X/Y, Ocarina of Time 3D |
| 3 | BATTLE-FX | 30 | Scene **rendered to a texture**, bright pass at half size, 4-tap blur at quarter size, composited with additive bloom (3 render-target switches, framebuffer-as-texture reads); 2 monsters (48x48 spheres) animated by the vertex shader; 400 additive particles; a **new 128x128 effect texture made and uploaded every 15 frames**. Bottom: move buttons | Pokémon X/Y battles, Monster Hunter 4 Ultimate |
| 4 | STREAM-CPU | 30 | A* (4 searches/frame on 64x64), LZ77 decode of 48 KB/frame, a **romfs file read every 120 frames** + 24 linear-memory allocations churned, a GX texture copy (DMA) every frame; 2D tile maps on both screens + 200 sprites | Fire Emblem Awakening map turns, Xenoblade 3D streaming |

Audio: 8 ndsp channels (music voices synthesised on the CPU, effect bursts). Needs the DSP firmware
(`sdmc:/3ds/dspfirm.cdc`, dumped from your own console; never shipped); without it the log says audio is off.

Self-reporting: the phase, level, frame and measured fps small on the top screen; a line per phase in
`sdmc:/3dsstress.log`: frames, missed vblanks, guest CPU ms per frame (after the vblank wait), GPU ms
(`C3D_GetDrawingTime`), and the simulation's checksum (FNV-1a over what the logic produced: the same every loop).

## Status (2026-11-29)

- **PC, Azahar 2127.0.1 (AppImage, Xvfb, OpenGL):** both loops ran, the four checksums the same in each loop, close
  to full speed (1-8 missed vblanks a phase).
- **AYN Thor, ROCKNIX's Azahar build 219d743 (2026-10-08):** stalls after 4-20 frames, every run, Vulkan and OpenGL:
  the trace stops in `C3D_FrameBegin` (the wait for the GPU and the vblank); Azahar's EmuThread sits in a futex.
  That build is 159 commits behind 2127.0.1 and lacks "core: gsp: Fix several GSP accuracy issues (#2678)" and
  "video_core: Limit GPU work to guest frames instead of VBlanks (#2755)". Next: run on a newer Azahar on the Thor
  (a ROCKNIX update or BananaOS' AzaharPlus port, branch thor/azaharplus).
- Scenes are **unvalidated** (CALIBRATION.md): no reference game measured yet.
