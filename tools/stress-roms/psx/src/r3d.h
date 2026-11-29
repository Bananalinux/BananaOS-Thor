/* psxstress - 3D helpers on the GTE: matrices, meshes, a vertex cache, face emission. GPL-3.0. */
#ifndef R3D_H
#define R3D_H
#include "gfx.h"

#define NEAR_Z 48
#define MAXV 1600                 /* racer L10: 91 rows x 17 = 1547 */

struct face {
	u8 tile;          /* texture tile 0..15 (64x64 in the scene page), 0xFF = untextured */
	u8 shade;         /* 0 flat lit (NCDS), 1 gouraud by vertex fog (racer road) */
	u16 a, b, c, d;   /* quad: a=TL b=TR c=BL d=BR as seen from outside */
	u32 color;        /* base colour (RGB) */
};
struct mesh {
	u16 nv, nf;
	SVEC *v;          /* nv rounded up to 3 */
	SVEC *n;          /* face normals, Q12 */
	struct face *f;
};

extern u32 vc_sxy[MAXV], vc_sz[MAXV];
extern u32 r3d_tpage, r3d_clut_y;   /* the scene's texture page and CLUT row base (CLUT per tile at y+tile) */
extern u32 r3d_faces_drawn, r3d_faces_in;
extern u32 r3d_semi;                /* 0 or SEMI for the next draw_mesh */

void mat_ident(MATRIX *m);
void mat_mul(const MATRIX *a, const MATRIX *b, MATRIX *o);   /* rotation parts only: o = a*b */
void mat_roty(MATRIX *m, s32 a);
void mat_rotx(MATRIX *m, s32 a);
void mat_rotz(MATRIX *m, s32 a);
void mat_apply(const MATRIX *m, s32 x, s32 y, s32 z, s32 *o);  /* o = m * v (Q12) */

void gte_scene_setup(s32 h, s32 zsf3, s32 zsf4, u32 far_rgb, u32 back_rgb);
void gte_set_lights(const MATRIX *lw, const MATRIX *model_rot);

/* mesh builder (scene load time) */
struct mesh_build { struct mesh *m; int maxv, maxf; };
void mb_begin(struct mesh_build *b, struct mesh *m, SVEC *vbuf, SVEC *nbuf, struct face *fbuf, int maxv, int maxf);
void mb_box(struct mesh_build *b, int cx, int cy, int cz, int hx, int hy, int hz, int sub, u8 tile, u32 color);
void mb_end(struct mesh_build *b);

/* transform all vertices (RTPT) into the cache; the rotation + translation must be set */
void xform_verts(const SVEC *v, int nv);
/* emit the faces of a mesh after xform_verts; ot_shift turns OTZ into an OT index */
void draw_faces(const struct mesh *m, int ot_shift, s32 fog_ir0);
/* project one point (RTPS) -> returns sz, *sxy */
static inline u32 project1(const SVEC *v, u32 *sxy)
{
	u32 z;
	gte_ldv0(v);
	GTE_RTPS();
	GTE_MFC2(14, *sxy);
	GTE_MFC2(19, z);
	return z;
}

#endif
