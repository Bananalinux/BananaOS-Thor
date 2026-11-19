/* psxstress - GTE helpers (RTPT vertex cache, NCLIP culling, AVSZ3/4 sorting, NCDS lighting). GPL-3.0. */
#include "r3d.h"

u32 vc_sxy[MAXV], vc_sz[MAXV];
u32 r3d_tpage, r3d_clut_y;
u32 r3d_faces_drawn, r3d_faces_in;
u32 r3d_semi;

void mat_ident(MATRIX *m)
{
	memset(m, 0, sizeof *m);
	m->m[0][0] = m->m[1][1] = m->m[2][2] = 4096;
}

void mat_mul(const MATRIX *a, const MATRIX *b, MATRIX *o)
{
	MATRIX t;
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			t.m[i][j] = (a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j]) >> 12;
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) o->m[i][j] = t.m[i][j];
}

void mat_roty(MATRIX *m, s32 a)
{
	s32 s = isin(a), c = icos(a);
	mat_ident(m);
	m->m[0][0] = c; m->m[0][2] = s; m->m[2][0] = -s; m->m[2][2] = c;
}
void mat_rotx(MATRIX *m, s32 a)
{
	s32 s = isin(a), c = icos(a);
	mat_ident(m);
	m->m[1][1] = c; m->m[1][2] = -s; m->m[2][1] = s; m->m[2][2] = c;
}
void mat_rotz(MATRIX *m, s32 a)
{
	s32 s = isin(a), c = icos(a);
	mat_ident(m);
	m->m[0][0] = c; m->m[0][1] = -s; m->m[1][0] = s; m->m[1][1] = c;
}

void mat_apply(const MATRIX *m, s32 x, s32 y, s32 z, s32 *o)
{
	for (int i = 0; i < 3; i++) o[i] = (m->m[i][0] * x + m->m[i][1] * y + m->m[i][2] * z) >> 12;
}

void gte_scene_setup(s32 h, s32 zsf3, s32 zsf4, u32 far_rgb, u32 back_rgb)
{
	GTE_CTC2(24, (SCR_W / 2) << 16);
	GTE_CTC2(25, (SCR_H / 2) << 16);
	GTE_CTC2(26, h);
	GTE_CTC2(27, -100);       /* DQA/DQB: depth cue (IR0) also set per object */
	GTE_CTC2(28, 0x1400000);
	GTE_CTC2(29, zsf3);
	GTE_CTC2(30, zsf4);
	GTE_CTC2(21, (far_rgb & 255) << 4);
	GTE_CTC2(22, ((far_rgb >> 8) & 255) << 4);
	GTE_CTC2(23, ((far_rgb >> 16) & 255) << 4);
	GTE_CTC2(13, (back_rgb & 255) << 4);
	GTE_CTC2(14, ((back_rgb >> 8) & 255) << 4);
	GTE_CTC2(15, ((back_rgb >> 16) & 255) << 4);
	MATRIX lc;   /* light colours: light 0 warm white, light 1 blue fill, light 2 dim */
	memset(&lc, 0, sizeof lc);
	lc.m[0][0] = 3800; lc.m[1][0] = 3600; lc.m[2][0] = 3200;
	lc.m[0][1] = 600; lc.m[1][1] = 900; lc.m[2][1] = 1700;
	lc.m[0][2] = 500; lc.m[1][2] = 400; lc.m[2][2] = 300;
	gte_set_lcolor(&lc);
}

/* lights in world space (rows = directions, Q12) -> model space: L * R_model */
void gte_set_lights(const MATRIX *lw, const MATRIX *model_rot)
{
	MATRIX l;
	mat_mul(lw, model_rot, &l);
	gte_set_light(&l);
}

/* ---- mesh builder */
void mb_begin(struct mesh_build *b, struct mesh *m, SVEC *vbuf, SVEC *nbuf, struct face *fbuf, int maxv, int maxf)
{
	b->m = m; b->maxv = maxv; b->maxf = maxf;
	m->nv = m->nf = 0; m->v = vbuf; m->n = nbuf; m->f = fbuf;
}

static void addv(struct mesh *m, s32 x, s32 y, s32 z)
{
	SVEC *v = &m->v[m->nv++];
	v->x = x; v->y = y; v->z = z; v->pad = 0;
}

/* one box face subdivided sub x sub: centre c, outward normal n (axis), right u, down v (half sizes) */
static void face_grid(struct mesh_build *b, const s32 *c, const s32 *n, const s32 *u, const s32 *v, int sub, u8 tile, u32 color)
{
	struct mesh *m = b->m;
	if (m->nv + (sub + 1) * (sub + 1) > b->maxv || m->nf + sub * sub > b->maxf) return;
	int base = m->nv;
	for (int j = 0; j <= sub; j++)
		for (int i = 0; i <= sub; i++) {
			s32 fu = (2 * i - sub) * 4096 / sub, fv = (2 * j - sub) * 4096 / sub;
			addv(m, c[0] + ((u[0] * fu + v[0] * fv) >> 12), c[1] + ((u[1] * fu + v[1] * fv) >> 12),
			     c[2] + ((u[2] * fu + v[2] * fv) >> 12));
		}
	for (int j = 0; j < sub; j++)
		for (int i = 0; i < sub; i++) {
			struct face *f = &m->f[m->nf];
			SVEC *nn = &m->n[m->nf++];
			f->a = base + j * (sub + 1) + i; f->b = f->a + 1;
			f->c = f->a + sub + 1; f->d = f->c + 1;
			f->tile = tile; f->shade = 0;
			f->color = color;
			nn->x = n[0] * 4096; nn->y = n[1] * 4096; nn->z = n[2] * 4096; nn->pad = 0;
		}
}

void mb_box(struct mesh_build *b, int cx, int cy, int cz, int hx, int hy, int hz, int sub, u8 tile, u32 color)
{
	s32 c[3], n[3], u[3], v[3];
	/* +x */ c[0] = cx + hx; c[1] = cy; c[2] = cz; n[0] = 1; n[1] = 0; n[2] = 0;
	u[0] = 0; u[1] = 0; u[2] = hz; v[0] = 0; v[1] = hy; v[2] = 0; face_grid(b, c, n, u, v, sub, tile, color);
	/* -x */ c[0] = cx - hx; n[0] = -1; u[2] = -hz; face_grid(b, c, n, u, v, sub, tile, color);
	/* +z */ c[0] = cx; c[2] = cz + hz; n[0] = 0; n[2] = 1; u[0] = -hx; u[2] = 0; face_grid(b, c, n, u, v, sub, tile, color);
	/* -z */ c[2] = cz - hz; n[2] = -1; u[0] = hx; face_grid(b, c, n, u, v, sub, tile, color);
	/* -y (top) */ c[1] = cy - hy; c[2] = cz; n[1] = -1; n[2] = 0; u[0] = -hx; u[1] = 0; v[0] = 0; v[1] = 0; v[2] = hz;
	face_grid(b, c, n, u, v, sub, tile, color);
	/* +y (bottom) */ c[1] = cy + hy; n[1] = 1; u[0] = hx; face_grid(b, c, n, u, v, sub, tile, color);
}

void mb_end(struct mesh_build *b)
{
	struct mesh *m = b->m;
	while (m->nv % 3) addv(m, 0, 0, 0);
}

/* ---- per frame */
void xform_verts(const SVEC *v, int nv)
{
	u32 *s = vc_sxy, *z = vc_sz;
	for (int i = 0; i < nv; i += 3, v += 3, s += 3, z += 3) {
		gte_ldv3(&v[0], &v[1], &v[2]);
		GTE_RTPT();
		GTE_SWC2(12, &s[0]); GTE_SWC2(13, &s[1]); GTE_SWC2(14, &s[2]);
		GTE_SWC2(17, &z[0]); GTE_SWC2(18, &z[1]); GTE_SWC2(19, &z[2]);
	}
}

static inline int offscreen(u32 xy)
{
	s32 x = (s16)(xy & 0xFFFF), y = (s16)(xy >> 16);
	return x < -600 || x > 920 || y < -400 || y > 640;
}

void draw_faces(const struct mesh *m, int ot_shift, s32 fog_ir0)
{
	const struct face *f = m->f;
	const SVEC *n = m->n;
	u32 tpage = r3d_tpage | (r3d_semi ? (1u << 5) : 0);
	GTE_MTC2(8, fog_ir0);
	for (int i = 0; i < m->nf; i++, f++, n++) {
		r3d_faces_in++;
		u32 za = vc_sz[f->a], zb = vc_sz[f->b], zc = vc_sz[f->c], zd = vc_sz[f->d];
		if (za < NEAR_Z || zb < NEAR_Z || zc < NEAR_Z || zd < NEAR_Z) continue;
		u32 sa = vc_sxy[f->a], sb = vc_sxy[f->b], sc = vc_sxy[f->c], sd = vc_sxy[f->d];
		if (offscreen(sa) || offscreen(sb) || offscreen(sc) || offscreen(sd)) continue;
		s32 nc;
		GTE_MTC2(12, sa); GTE_MTC2(13, sb); GTE_MTC2(14, sc);
		GTE_NCLIP();
		GTE_MFC2(24, nc);
		if (nc <= 0) continue;
		u32 otz;
		GTE_MTC2(16, za); GTE_MTC2(17, zb); GTE_MTC2(18, zc); GTE_MTC2(19, zd);
		GTE_AVSZ4();
		GTE_MFC2(7, otz);
		otz >>= ot_shift;
		if (otz < 2) otz = 2;
		if (otz > OT_LEN - 2) otz = OT_LEN - 2;
		/* lighting: the command byte rides in RGBC's code byte and comes out in RGB2 */
		u32 code = f->tile == 0xFF ? 0x28 : 0x2C;
		if (r3d_semi) code |= 2;
		u32 col;
		gte_ldv0(n);
		GTE_MTC2(6, f->color | (code << 24));
		GTE_NCDS();
		GTE_MFC2(22, col);
		if (f->tile == 0xFF) {
			u32 *p = prim(otz, 5);
			if (!p) return;
			p[1] = col; p[2] = sa; p[3] = sb; p[4] = sc; p[5] = sd;
		} else {
			u32 *p = prim(otz, 9);
			if (!p) return;
			u32 tu = (f->tile & 3) * 64, tv = (f->tile >> 2) * 64;
			u32 clut = CLUT(640, r3d_clut_y + f->tile);
			p[1] = col;
			p[2] = sa; p[3] = (clut << 16) | (tv << 8) | tu;
			p[4] = sb; p[5] = (tpage << 16) | (tv << 8) | (tu + 63);
			p[6] = sc; p[7] = ((tv + 63) << 8) | tu;
			p[8] = sd; p[9] = ((tv + 63) << 8) | (tu + 63);
		}
		r3d_faces_drawn++;
	}
}
