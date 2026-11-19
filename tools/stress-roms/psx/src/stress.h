/* psxstress - shared scene interface, overlays, streaming decompressor, self-report layout. GPL-3.0. */
#ifndef STRESS_H
#define STRESS_H
#include "r3d.h"
#include "tex.h"
#include "spu.h"
#include "data.h"

#ifndef LEVEL
#define LEVEL 5
#endif
#ifndef PHASE_FRAMES
#define PHASE_FRAMES 1500
#endif
#define NSCENES 4
#define L(lo, hi) ((lo) + ((hi) - (lo)) * (LEVEL - 1) / 9)   /* scale a count from L1 to L10 */

struct scene {
	const char *name;
	int vpf;                /* vblanks per logic frame: 1 = 60 fps, 2 = 30 fps (most 3D games) */
	void (*load)(void);
	void (*frame)(u32 f);   /* one logic tick + building the frame's prims */
	u32 (*hash)(void);      /* scene state hash (positions, counters) */
};
extern const struct scene scene_racer, scene_sprites, scene_field, scene_audio;

/* ---- overlays: two modules linked at the same address, copied in alternately (overlay loads from disc) */
#define OVL_BASE 0x801C0000u
struct agent { s32 x, y, vx, vy; s32 tx, ty; u16 kind, timer; };
struct ovl_api {
	u32 magic;
	void (*update)(struct agent *a, int n, u32 frame, s32 w, s32 h);
	int (*tunable)(void);
	u32 *tunable_insn;
};
extern struct ovl_api *ovl;
void ovl_load(int which);
void ovl_patch(int value);
void flush_icache(void);

/* ---- streamed "disc" data: incremental LZSS decode into RAM */
void lz_reset(void);
void lz_run(u32 bytes);        /* decode about this many output bytes */
u32 lz_hash(void);
extern u8 lz_out[];

/* ---- self-report, fixed RAM addresses (see README) */
#define RESULTS_ADDR 0x801FFC00u
#define PROBE_ADDR 0x801FFFE0u
struct phase_result {
	u32 frames, checksum, load_sum, load_max;   /* logic frames; CPU load in permille of the frame time (vpf vblanks) */
	u32 lag, prims_sum, prims_max, spike;       /* spike: the scene-load frame's load (permille) */
};
struct results {
	char magic[8];           /* "PSXSTRS1" */
	u32 version, level, phase_frames, nscenes;
	u32 loop, phase, frame, total_frames;
	u32 faces_in, faces_drawn;            /* last frame: faces through the GTE / drawn */
	u32 reserved[4];
	struct phase_result done[NSCENES];   /* last completed run of each phase */
	struct phase_result cur;             /* the running phase */
};
struct probe { char magic[8]; u32 frame; u16 scene, phase; u32 checksum; u8 pad[12]; };

#endif
