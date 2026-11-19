# psxstress calibration

Status (2026-11-19, first build): **unvalidated** - every scene. It has only run on the PC (PCSX-ReARMed libretro core
from the Thor build source, x86_64 lightrec + interpreter, correctness only). No device run, no game check, and no
workload fingerprint from an instrumented core yet. The scenes are designed from hardware docs and documented game
behaviour (evidence level 3 in the stress-test-roms skill); the numbers marked "commonly quoted" were written from
memory and still need a source check before they are relied on.

| Scene | Evidence used to design it | Game check (scene vs game, device, commit, date) |
|---|---|---|
| racer | (3) GTE-bound 3D at 30 fps is how the heavy PS1 3D games ran (Ridge Racer, Crash Bandicoot, Spyro: 30 fps; 60 fps was the exception, e.g. the Ridge Racer Hi-Spec demo) - commonly quoted. Sony's published peak rates (commonly quoted: ~360k flat / ~180k textured+lit polygons per second = 6000 / 3000 per 30 fps frame) are far above what games reached once CPU work, clipping and sorting are paid for; the scene sits at ~2600 faces through the GTE and 850-1470 drawn, CPU 84 % of the frame on PCSX-ReARMed. RTPT + NCLIP + AVSZ + NCDS/DPCS + OT sorting is the standard PS1 pipeline (psx-spx GTE chapter). Crash's character alone was ~512 polygons (Andy Gavin, "Making Crash Bandicoot") - the car meshes here are 78 faces each. | - |
| sprites | (3) 2D games on PS1 draw their tile layers as sprites/quads (the GPU has no tile map) and upload animation frames + palettes to VRAM every frame (psx-spx GPU chapter; SotN-style animation). Counts chosen near what a busy 60 fps 2D screen draws (~800-1000 primitives with semi-transparency) - not measured from a game yet. CPU 49 % on PCSX-ReARMed: 2D scenes are GPU/fill-bound rather than CPU-bound. | - |
| field | (3) FF7/FF8-style fields: a pre-rendered background kept in VRAM + 3D characters + a text window (community field-format docs); Resident Evil-style rooms copy a full-screen 16bpp image each frame. 5 characters x 240 faces, a bone matrix + lights per bone. | - |
| audio | (3) psx-spx SPU chapter: 24 ADPCM voices, 512 KB SPU RAM, reverb with a work area in SPU RAM, DMA4 for transfers; CD-ROM 2x = 300 KB/s (psx-spx CDROM chapter) - the decoder unpacks ~7 KB a frame, i.e. a 2x drive's rate at this data's 1.34:1 ratio. Crash Bandicoot streamed level data from CD during play (Andy Gavin's blog). | - |
| overlays | (3) Games load code overlays into a fixed RAM area and call the BIOS FlushCache afterwards; the ROM does the same flush without the BIOS. | - |

Not modelled: CD-ROM controller traffic, XA-ADPCM, MDEC (FMV) - a bare EXE has no disc. A disc-image variant
(ISO/CUE with XA + STR files) would be the next step for those paths.

## PC fingerprint (from the ROM's own report, PCSX-ReARMed c8816799 libretro x86_64, L5, 2026-11-19)
| Scene | CPU avg / max % (lightrec) | CPU avg / max % (interpreter) | lag (25 s) | prims/frame avg / max | faces through GTE / drawn (sample frame) | scene-load spike |
|---|---|---|---|---|---|---|
| racer (30 fps) | 84 / 101 | 98 / 154 | 1 | 1009 / 1470 | 2666 / 1027 | 12.7 vblanks |
| sprites (60 fps) | 49 / 76 | 65 / 88 | 0 | 840 / 1019 | - | 16.5 vblanks |
| field (30 fps) | 57 / 93 | 63 / 67 | 0 | 768 / 808 | 1200 / 579 | 33.8 vblanks (the 16bpp room) |
| audio (60 fps) | 60 / 139 | 62 / 126 | 2 | 318 / 327 | 108 / 51 | 12.7 vblanks |

CPU % is the emulator's cycle accounting (a cycle multiplier per instruction, GTE op timings), not real-hardware
timing; real hardware pays more for RAM loads (no data cache), so the true load is probably higher.

## To validate
1. Device runs on the panels (stress-run.sh) to get the emulator-side numbers per scene.
2. A workload fingerprint from PCSX-ReARMed itself (counters compiled in: guest cycles, GTE ops, GPU primitives and
   fill, DMA bytes, SPU voices active, dynarec compiles/invalidations) for psxstress and for freely licensed PS1
   homebrew (PSn00bSDK examples), then the owner's games if there are any.
3. Fill the table above per scene; adjust the scene, not the test, when a game disagrees.
