/* n64stress - CPU-side 3D transform, lighting and clipping (the RSP's job in a real game; own code, GPL-3.0) */
#ifndef G3D_H
#define G3D_H
#include "rdp.h"

/* A transformed vertex, the way a microcode's vertex buffer holds it: screen position + attributes first (same
 * layout as SV, so it is handed to rdp_tri directly), then the clip-space position and clip codes. Every vertex is
 * transformed and projected once; triangles only index them. */
typedef struct { float x, y, z, q, s, t, r, g, b, a; float cx, cy, cw; u32 cc; } CV;
typedef struct { float m[12]; } M34;                          /* row-major 3x4 affine */

#define G3D_NEAR 2.0f
#define G3D_FAR 1200.0f
#define G3D_GUARD 3.5f
/* clip codes: 0..4 = outside a clipping plane (near, guard band), 5..10 = outside a frustum plane (reject test) */
enum { CC_NEAR = 1, CC_GXP = 2, CC_GXN = 4, CC_GYP = 8, CC_GYN = 16, CC_CLIP = 31,
       CC_XP = 32, CC_XN = 64, CC_YP = 128, CC_YN = 256, CC_FAR = 512, CC_BEHIND = 1024 };

extern float g3d_fpx;          /* focal length in pixels */
extern u32 g3d_submitted, g3d_culled, g3d_clipped;
extern int g3d_cull_back;      /* 1: drop back-facing triangles */
extern float g3d_fog_near, g3d_fog_far;  /* if fog_far > 0, vertex alpha = fog factor */

void m34_view(M34 *v, float cx, float cy, float cz, float yaw, float pitch);
void m34_model(M34 *out, const M34 *view, float x, float y, float z, float yaw, float scale);
void g3d_project(CV *o);
static inline void g3d_xform(const M34 *m, float x, float y, float z, CV *o)
{
	const float *a = m->m;
	float vx = a[0] * x + a[1] * y + a[2] * z + a[3];
	float vy = a[4] * x + a[5] * y + a[6] * z + a[7];
	float vz = a[8] * x + a[9] * y + a[10] * z + a[11];
	o->cx = vx * (g3d_fpx * (1.0f / 160.0f));
	o->cy = vy * (g3d_fpx * (1.0f / 120.0f));
	o->cw = vz;
	g3d_project(o);
}
/* bounding sphere (view space centre via m) against the frustum; 0 = outside */
int g3d_visible(const M34 *m, float x, float y, float z, float radius);
void g3d_tri(const CV *a, const CV *b, const CV *c, u32 flags, u32 tile);
float fsin(float a);
float fcos(float a);
float fsqrt(float v);
#endif
