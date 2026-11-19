/* pspstress - engine work shared by the scenes (engine.c). GPL-3.0, own code. */
#ifndef ENGINE_H
#define ENGINE_H
#include "stress.h"

void engine_init(u32 seed);                                  /* builds + LZ-packs the asset chunks (load spike) */
u32 engine_lz(int kb);                                       /* decode kb KB of packed assets */
u32 engine_cull_sort(const mat4 *vp, int n, float camx, float camz);
u32 engine_anim(int nskel, int frame);                       /* nskel x 32-bone skeletons */
u32 engine_rays(int n, int frame);                           /* n grounding rays vs terrain triangles */

#endif
