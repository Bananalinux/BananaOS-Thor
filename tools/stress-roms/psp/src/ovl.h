/* pspstress - overlay manager + types shared with the overlay code. GPL-3.0, own code. */
#ifndef OVL_H
#define OVL_H
#include "psp.h"

typedef struct { s32 x, y, vx, vy, hp, state, timer, target; u32 pc, pad[3]; } Actor;
typedef struct { s32 x, y, z, vx, vy, vz, life, kind; } Particle;

u32 ovl_ai(Actor *a, int n, const u8 *code, int codelen, int steps, u32 variant);
u32 ovl_particles(Particle *p, int n, s32 gravity, s32 floor_y);

typedef u32 (*ai_fn)(Actor *, int, const u8 *, int, int, u32);
typedef u32 (*part_fn)(Particle *, int, s32, s32);

/* ovl_mgr.c */
void ovl_load(int slot);                 /* copy the overlay image into a RAM slot + cache maintenance */
void ovl_patch(int slot, u32 imm);       /* rewrite the marked immediate in a loaded copy (SMC) */
ai_fn ovl_ai_in(int slot);
part_fn ovl_part_in(int slot);
u32 ovl_size(void);
extern u32 g_ovl_loads, g_ovl_patches;

#endif
