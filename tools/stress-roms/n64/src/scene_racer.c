/* n64stress scene 1 "racer": a 3D kart race at 30 fps (own code, GPL-3.0).
 * Heightfield track streamed around the camera in 5x5-cell chunks (frustum-culled, grouped by material with a TMEM
 * load per material switch), 8 karts (96 flat-lit triangles each), trackside trees (alpha-tested), item boxes, walls,
 * explosion bursts, HUD + minimap. All transforms, lighting, clipping and triangle setup run on the CPU. */
#include "game.h"

#define WCELLS 150
#define WCELL 8.0f
#define WORG (-600.0f)
#define CH 5
#define GRID (LV(4) < 2 ? 2 : (LV(4) > 10 ? 10 : LV(4)))  /* chunks per side: 4 at L5 = 20x20 cells */
#define NKARTS 8
#define NTREES LV(64)
#define NBOXES 12
#define NWALL 40
#define NPART 48
#define TWO_PI 6.2831853f

static s16 hmap[(WCELLS + 1) * (WCELLS + 1)];     /* height * 16 */
static u8 shmap[(WCELLS + 1) * (WCELLS + 1)];
static u8 matmap[WCELLS * WCELLS];

typedef struct { float th, lat, spd, base; u32 lap, col; } Kart;
static Kart kart[NKARTS];
typedef struct { float x, y, z, vx, vy, vz; s32 life; u32 col; } P3;
static P3 part[NPART];
static float cam_yaw;
static u32 cur_tex;

static float fatan2(float y, float x)
{
	float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
	float mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
	if (mx == 0) return 0;
	float a = mn / mx, s = a * a;
	float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
	if (ay > ax) r = 1.57079637f - r;
	if (x < 0) r = 3.14159274f - r;
	if (y < 0) r = -r;
	return r;
}
static inline float track_r(float th) { return 400.0f + 50.0f * fsin(3.0f * th); }
/* the track's centre line, sampled at load time (games keep paths as precomputed tables) */
#define TRK 1024
typedef struct { float r, c, s, yaw; } TrkPt;
static TrkPt trk[TRK];
typedef struct { float x, y, z; } WallPt;
static WallPt wall[2][TRK / 4];
static inline const TrkPt *trk_at(float th)
{
	int i = (int)(th * (TRK / TWO_PI) + 0.5f);
	return &trk[i & (TRK - 1)];
}
static void track_pos(float th, float lat, float *x, float *z)
{
	const TrkPt *p = trk_at(th);
	float r = p->r + lat;
	*x = r * p->c; *z = r * p->s;
}
static float track_yaw(float th) { return trk_at(th)->yaw; }
static float track_yaw_exact(float th)
{
	float r = track_r(th), rp = 150.0f * fcos(3.0f * th), c = fcos(th), s = fsin(th);
	return fatan2(rp * c - r * s, rp * s + r * c);
}
static float height_at(float x, float z)
{
	float fx = (x - WORG) / WCELL, fz = (z - WORG) / WCELL;
	int ix = (int)fx, iz = (int)fz;
	if (ix < 0) ix = 0; if (iz < 0) iz = 0; if (ix > WCELLS - 1) ix = WCELLS - 1; if (iz > WCELLS - 1) iz = WCELLS - 1;
	float ux = fx - ix, uz = fz - iz;
	const s16 *h = &hmap[iz * (WCELLS + 1) + ix];
	float a = h[0] + (h[1] - h[0]) * ux, b = h[WCELLS + 1] + (h[WCELLS + 2] - h[WCELLS + 1]) * ux;
	return (a + (b - a) * uz) * (1.0f / 16.0f);
}

static void racer_load(void)
{
	/* "decompress" the level: heights, shading and materials for 150x150 cells (a load spike, like a real level) */
	for (int j = 0; j <= WCELLS; j++)
		for (int i = 0; i <= WCELLS; i++) {
			float x = WORG + i * WCELL, z = WORG + j * WCELL;
			float d = fsqrt(x * x + z * z) - track_r(fatan2(z, x));
			if (d < 0) d = -d;
			float k = (d - 12.0f) * (1.0f / 60.0f); if (k < 0.08f) k = 0.08f; if (k > 1) k = 1;
			float h = (9.0f * fsin(x * 0.013f) + 7.0f * fsin(z * 0.017f + 1.0f) + 4.0f * fsin((x + z) * 0.031f)) * k + 2.0f * fsin(x * 0.005f);
			hmap[j * (WCELLS + 1) + i] = (s16)(h * 16.0f);
		}
	for (int j = 0; j <= WCELLS; j++)
		for (int i = 0; i <= WCELLS; i++) {
			int i0 = i > 0 ? i - 1 : i, i1 = i < WCELLS ? i + 1 : i, j0 = j > 0 ? j - 1 : j, j1 = j < WCELLS ? j + 1 : j;
			float dx = (hmap[j * (WCELLS + 1) + i1] - hmap[j * (WCELLS + 1) + i0]) * (1.0f / 16.0f);
			float dz = (hmap[j1 * (WCELLS + 1) + i] - hmap[j0 * (WCELLS + 1) + i]) * (1.0f / 16.0f);
			float l = 0.75f - (dx * 0.6f - dz * 0.4f) * 0.06f;
			if (l < 0.3f) l = 0.3f; if (l > 1) l = 1;
			shmap[j * (WCELLS + 1) + i] = (u8)(l * 255.0f);
		}
	for (int j = 0; j < WCELLS; j++)
		for (int i = 0; i < WCELLS; i++) {
			float x = WORG + (i + 0.5f) * WCELL, z = WORG + (j + 0.5f) * WCELL;
			float d = fsqrt(x * x + z * z) - track_r(fatan2(z, x));
			if (d < 0) d = -d;
			matmap[j * WCELLS + i] = d < 13.0f ? 1 : (d < 19.0f ? 2 : 0);
		}
	for (int i = 0; i < TRK; i++) {
		float th = i * (TWO_PI / TRK);
		trk[i].r = track_r(th); trk[i].c = fcos(th); trk[i].s = fsin(th); trk[i].yaw = track_yaw_exact(th);
	}
	for (int sd = 0; sd < 2; sd++)
		for (int i = 0; i < TRK / 4; i++) {
			const TrkPt *p = &trk[i * 4];
			float r = p->r + (sd ? 21.0f : -21.0f);
			wall[sd][i].x = r * p->c; wall[sd][i].z = r * p->s;
			wall[sd][i].y = height_at(wall[sd][i].x, wall[sd][i].z);
		}
	for (int k = 0; k < NKARTS; k++) {
		kart[k].th = 0.05f + k * 0.035f;
		kart[k].lat = (float)((k & 1) ? 4 : -4);
		kart[k].base = 0.0042f + (rnd() % 100) * 0.000004f;
		kart[k].spd = 0;
		kart[k].lap = 0;
		kart[k].col = k;
	}
	for (int i = 0; i < NPART; i++) part[i].life = 0;
	cam_yaw = track_yaw_exact(0);
	ck(hmap[1234]); ck(matmap[5000]);
}

static void use_tex(u32 id, u32 off)
{
	if (cur_tex == id) return;
	cur_tex = id;
	rdp_sync_tile();
	rdp_load_tex16(tex(off), 32, 32);
}

static void mode_tex_shade(int alpha_test)
{
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_1 | OM_PERSP | OM_BILERP | OM_BILERP01 | OM_RGB_DITHER_OFF | OM_A_DITHER_OFF |
	              OM_Z_COMPARE | OM_Z_UPDATE | (alpha_test ? OM_ALPHA_COMPARE : 0));
	CC c = { CC_TEX0, CC_ZERO_B, CC_SHADE, CC_ZERO_D, AC_ZERO, AC_ZERO, AC_ZERO, alpha_test ? AC_TEX0 : AC_SHADE };
	rdp_set_combine(rdp_cc(c, c));
	rdp_set_blend(0x00000080);
}
static void mode_shade(void)
{
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_1 | OM_RGB_DITHER_OFF | OM_A_DITHER_OFF | OM_Z_COMPARE | OM_Z_UPDATE);
	CC c = { CC_ZERO_A, CC_ZERO_B, CC_ZERO_C, CC_SHADE, AC_ZERO, AC_ZERO, AC_ZERO, AC_SHADE };
	rdp_set_combine(rdp_cc(c, c));
}

static void draw_terrain(const M34 *view, float fx, float fz)
{
	static const u32 mtex[3] = { TEX_GRASS, TEX_ROAD, TEX_SAND };
	int n = GRID * CH;
	int gx0 = (int)((fx - WORG) / WCELL) - n / 2, gz0 = (int)((fz - WORG) / WCELL) - n / 2;
	if (gx0 < 0) gx0 = 0; if (gz0 < 0) gz0 = 0;
	if (gx0 > WCELLS - n) gx0 = WCELLS - n; if (gz0 > WCELLS - n) gz0 = WCELLS - n;
	mode_tex_shade(0);
	CV v[(CH + 1) * (CH + 1)];
	for (int cz = 0; cz < GRID; cz++)
		for (int cx = 0; cx < GRID; cx++) {
			int bx = gx0 + cx * CH, bz = gz0 + cz * CH;
			float mx = WORG + (bx + CH * 0.5f) * WCELL, mz = WORG + (bz + CH * 0.5f) * WCELL;
			float my = hmap[(bz + CH / 2) * (WCELLS + 1) + bx + CH / 2] * (1.0f / 16.0f);
			if (!g3d_visible(view, mx, my, mz, CH * WCELL * 0.75f + 12.0f)) continue;
			for (int j = 0; j <= CH; j++)
				for (int i = 0; i <= CH; i++) {
					int wi = (bz + j) * (WCELLS + 1) + bx + i;
					CV *o = &v[j * (CH + 1) + i];
					g3d_xform(view, WORG + (bx + i) * WCELL, hmap[wi] * (1.0f / 16.0f), WORG + (bz + j) * WCELL, o);
					float sh = shmap[wi];
					o->r = sh; o->g = sh; o->b = sh; o->a = 255;
					o->s = i * 32.0f; o->t = j * 32.0f;
				}
			u32 used = 0;
			for (int j = 0; j < CH; j++) for (int i = 0; i < CH; i++) used |= 1u << matmap[(bz + j) * WCELLS + bx + i];
			for (u32 m = 0; m < 3; m++) {
				if (!(used & (1u << m))) continue;
				use_tex(m + 1, mtex[m]);
				for (int j = 0; j < CH; j++)
					for (int i = 0; i < CH; i++) {
						if (matmap[(bz + j) * WCELLS + bx + i] != m) continue;
						CV *a = &v[j * (CH + 1) + i];
						g3d_tri(a, a + 1, a + CH + 2, TRI_TEX | TRI_SHADE | TRI_Z, 0);
						g3d_tri(a, a + CH + 2, a + CH + 1, TRI_TEX | TRI_SHADE | TRI_Z, 0);
					}
			}
		}
}

static void draw_walls(const M34 *view, float cth)
{
	use_tex(4, TEX_ROCK);
	int i0 = (int)(cth * (TRK / 4 / TWO_PI)) - NWALL / 3;
	for (int i = 0; i < NWALL; i++) {
		int a = (i0 + i) & (TRK / 4 - 1), b = (a + 1) & (TRK / 4 - 1);
		for (int sd = 0; sd < 2; sd++) {
			const WallPt *p0 = &wall[sd][a], *p1 = &wall[sd][b];
			if (!g3d_visible(view, (p0->x + p1->x) * 0.5f, p0->y + 2, (p0->z + p1->z) * 0.5f, 12.0f)) continue;
			CV q[4];
			g3d_xform(view, p0->x, p0->y - 1, p0->z, &q[0]); g3d_xform(view, p1->x, p1->y - 1, p1->z, &q[1]);
			g3d_xform(view, p1->x, p1->y + 4, p1->z, &q[2]); g3d_xform(view, p0->x, p0->y + 4, p0->z, &q[3]);
			for (int k = 0; k < 4; k++) { q[k].r = q[k].g = q[k].b = (k < 2) ? 150 : 235; q[k].a = 255; q[k].s = (k == 1 || k == 2) ? 64 : 0; q[k].t = (k < 2) ? 20 : 0; }
			g3d_tri(&q[0], &q[1], &q[2], TRI_TEX | TRI_SHADE | TRI_Z, 0);
			g3d_tri(&q[0], &q[2], &q[3], TRI_TEX | TRI_SHADE | TRI_Z, 0);
		}
	}
}

/* box mesh helper: 12 triangles, flat lit by the face normal rotated with the model yaw */
static const u8 face_idx[6][4] = { {0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6} };
static const s8 face_n[6][3] = { {-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1} };
static void draw_box(const M34 *m, float sy, float cyw, float cx, float cy, float cz, float hx, float hy, float hz, u32 rgb, u32 flags)
{
	CV c[8];
	for (int i = 0; i < 8; i++)
		g3d_xform(m, cx + ((i & 1) ? hx : -hx), cy + ((i & 2) ? hy : -hy), cz + ((i & 4) ? hz : -hz), &c[i]);
	for (int f = 0; f < 6; f++) {
		float nx = face_n[f][0] * cyw + face_n[f][2] * sy, ny = face_n[f][1], nz = -face_n[f][0] * sy + face_n[f][2] * cyw;
		float l = 0.45f + 0.55f * (nx * 0.45f + ny * 0.8f - nz * 0.35f);
		if (l < 0.3f) l = 0.3f; if (l > 1.1f) l = 1.1f;
		float r = ((rgb >> 16) & 255) * l, g = ((rgb >> 8) & 255) * l, b = (rgb & 255) * l;
		if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
		CV *q[4];
		for (int k = 0; k < 4; k++) {
			q[k] = &c[face_idx[f][k]];
			q[k]->r = r; q[k]->g = g; q[k]->b = b; q[k]->a = 255;
			q[k]->s = (k == 1 || k == 2) ? 32 : 0; q[k]->t = (k >= 2) ? 32 : 0;
		}
		g3d_tri(q[0], q[1], q[2], flags, 0);
		g3d_tri(q[0], q[2], q[3], flags, 0);
	}
}

static const u32 kart_rgb[NKARTS] = { 0xE03020, 0x2050E0, 0x20C040, 0xE0C020, 0xC040C0, 0x30C0C0, 0xF08020, 0xF0F0F0 };

static void draw_karts(const M34 *view)
{
	mode_shade();
	g3d_cull_back = 1;
	for (int k = 0; k < NKARTS; k++) {
		float x, z;
		track_pos(kart[k].th, kart[k].lat, &x, &z);
		float y = height_at(x, z) + 1.0f, yaw = track_yaw(kart[k].th);
		if (!g3d_visible(view, x, y + 1, z, 4.0f)) continue;
		M34 m;
		m34_model(&m, view, x, y, z, yaw, 1.0f);
		u32 col = kart_rgb[k];
		float sy = fsin(yaw), cy = fcos(yaw);
		draw_box(&m, sy, cy, 0, 0.6f, 0, 1.2f, 0.45f, 1.8f, col, TRI_SHADE | TRI_Z);            /* body */
		draw_box(&m, sy, cy, 0, 1.9f, -0.3f, 0.45f, 0.45f, 0.45f, 0xF0C090, TRI_SHADE | TRI_Z); /* head */
		for (int w = 0; w < 2; w++)     /* front and rear axle with their wheels */
			draw_box(&m, sy, cy, 0, 0.35f, w ? 1.2f : -1.2f, 1.6f, 0.35f, 0.35f, 0x202020, TRI_SHADE | TRI_Z);
	}
	g3d_cull_back = 0;
}

static void draw_trees(const M34 *view)
{
	mode_tex_shade(1);
	cur_tex = 0;
	use_tex(5, TEX_TREE);
	for (int i = 0; i < NTREES; i++) {
		float th = i * (TWO_PI / NTREES), lat = (i & 1) ? 28.0f + (i % 5) * 6 : -27.0f - (i % 7) * 5;
		float x, z;
		track_pos(th, lat, &x, &z);
		float y = height_at(x, z);
		if (!g3d_visible(view, x, y + 7, z, 9.0f)) continue;
		for (int pl = 0; pl < 2; pl++) {
			float dx = pl ? 0 : 5.0f, dz = pl ? 5.0f : 0;
			CV q[4];
			g3d_xform(view, x - dx, y - 0.5f, z - dz, &q[0]); g3d_xform(view, x + dx, y - 0.5f, z + dz, &q[1]);
			g3d_xform(view, x + dx, y + 13, z + dz, &q[2]); g3d_xform(view, x - dx, y + 13, z - dz, &q[3]);
			for (int k = 0; k < 4; k++) { q[k].r = q[k].g = q[k].b = pl ? 200 : 255; q[k].a = 255; q[k].s = (k == 1 || k == 2) ? 31.9f : 0; q[k].t = (k < 2) ? 31.9f : 0; }
			g3d_tri(&q[0], &q[1], &q[2], TRI_TEX | TRI_SHADE | TRI_Z, 0);
			g3d_tri(&q[0], &q[2], &q[3], TRI_TEX | TRI_SHADE | TRI_Z, 0);
		}
	}
}

static void draw_boxes(const M34 *view, u32 t)
{
	mode_tex_shade(0);
	use_tex(6, TEX_BOX);
	g3d_cull_back = 1;
	for (int i = 0; i < NBOXES; i++) {
		float th = 0.3f + i * (TWO_PI / NBOXES), x, z;
		track_pos(th, ((i % 3) - 1) * 6.0f, &x, &z);
		float y = height_at(x, z) + 2.5f + 0.5f * fsin(t * 0.1f + i);
		if (!g3d_visible(view, x, y, z, 2.5f)) continue;
		M34 m;
		float yaw = t * 0.07f + i;
		m34_model(&m, view, x, y, z, yaw, 1.0f);
		draw_box(&m, fsin(yaw), fcos(yaw), 0, 0, 0, 1.4f, 1.4f, 1.4f, 0xFFFFFF, TRI_TEX | TRI_SHADE | TRI_Z);
	}
	g3d_cull_back = 0;
}

static void draw_particles(const M34 *view)
{
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_1 | OM_BILERP01 | OM_RGB_DITHER_OFF | OM_A_DITHER_OFF | OM_FORCE_BLEND | OM_IMAGE_READ |
	              OM_BL(0, 0, 1, 0) | OM_BL2(0, 0, 1, 0));
	CC c = { CC_TEX0, CC_ZERO_B, CC_PRIM, CC_ZERO_D, AC_TEX0, AC_ZERO, AC_PRIM, AC_ZERO };
	rdp_set_combine(rdp_cc(c, c));
	rdp_set_tex_image(FMT_RGBA, SIZ_16, 8, tex(TEX_PART));
	rdp_set_tile(7, FMT_RGBA, SIZ_16, 0, 0, 0, 0, 0, 0, 0);
	rdp_sync_load();
	rdp_load_block(7, 64, 2048 / 2);
	rdp_sync_pipe();
	rdp_set_tile(0, FMT_RGBA, SIZ_16, 2, 0, 0, 2, 0, 2, 0);
	rdp_tile_size(0, 0, 0, 7, 7);
	cur_tex = 0;
	const float *a = view->m;
	for (int i = 0; i < NPART; i++) {
		P3 *p = &part[i];
		if (p->life <= 0) continue;
		float vz = a[8] * p->x + a[9] * p->y + a[10] * p->z + a[11];
		if (vz < 3.0f) continue;
		float vx = a[0] * p->x + a[1] * p->y + a[2] * p->z + a[3], vy = a[4] * p->x + a[5] * p->y + a[6] * p->z + a[7];
		float q = g3d_fpx / vz;
		int sx = (int)(160.0f + vx * q), sy = (int)(120.0f - vy * q), sz = (int)(q * (1.2f + (48 - p->life) * 0.05f)) + 1;
		if (sz > 64) sz = 64;
		rdp_set_prim(p->col | (u32)(p->life * 5 > 255 ? 255 : p->life * 5));
		rdp_tex_rect(0, sx - sz, sy - sz, sx + sz, sy + sz, 0, 0, (8 << 10) / (2 * sz), (8 << 10) / (2 * sz), 0);
		g_work++;
	}
}

static void racer_logic(u32 t)
{
	for (int k = 0; k < NKARTS; k++) {
		Kart *c = &kart[k];
		float target = c->base * (1.0f + 0.12f * fsin(t * 0.013f + k * 1.7f));
		c->spd += (target - c->spd) * 0.05f;
		c->th += c->spd;
		float tl = 7.0f * fsin(c->th * 2.0f + k);
		c->lat += (tl - c->lat) * 0.06f;
		if (c->th >= TWO_PI * (c->lap + 1)) c->lap++;
	}
	for (int i = 0; i < NKARTS; i++)
		for (int j = i + 1; j < NKARTS; j++) {
			float d = kart[i].th - kart[j].th, l = kart[i].lat - kart[j].lat;
			if (d < 0.012f && d > -0.012f && l < 3.5f && l > -3.5f) {
				float push = l >= 0 ? 0.6f : -0.6f;
				kart[i].lat += push; kart[j].lat -= push;
				kart[i].spd *= 0.97f; kart[j].spd *= 0.97f;
				g_work += 1000;
			}
		}
	if (t % 75 == 40) {
		int k = 1 + (t / 75) % (NKARTS - 1);
		float x, z;
		track_pos(kart[k].th, kart[k].lat, &x, &z);
		float y = height_at(x, z) + 1.5f;
		for (int i = 0; i < NPART; i++) {
			P3 *p = &part[i];
			u32 r = rnd();
			p->x = x; p->y = y; p->z = z;
			p->vx = ((s32)(r & 255) - 128) * 0.004f; p->vz = ((s32)((r >> 8) & 255) - 128) * 0.004f;
			p->vy = 0.25f + ((r >> 16) & 127) * 0.003f;
			p->life = 30 + (r & 15);
			p->col = (i & 1) ? 0xFFC04000 : 0xFF602000;
		}
		audio_trigger_sfx(k);
	}
	for (int i = 0; i < NPART; i++) {
		P3 *p = &part[i];
		if (p->life <= 0) continue;
		p->x += p->vx; p->y += p->vy; p->z += p->vz; p->vy -= 0.02f; p->life--;
	}
	for (int k = 0; k < NKARTS; k++) { ck((u32)(s32)(kart[k].th * 100000.0f)); ck((u32)(s32)(kart[k].lat * 1000.0f)); }
}

static void racer_tick(u32 t)
{
	PROF_BEGIN(8);
	racer_logic(t);
	PROF_END(8);
	/* camera behind kart 0 */
	float cth = kart[0].th - 0.04f, cx, cz;
	track_pos(cth, kart[0].lat * 0.6f, &cx, &cz);
	float cy = height_at(cx, cz) + 7.5f;
	float ty = track_yaw(cth + 0.01f), dy = ty - cam_yaw;
	while (dy > 3.14159f) dy -= TWO_PI; while (dy < -3.14159f) dy += TWO_PI;
	cam_yaw += dy * 0.3f;
	M34 view;
	m34_view(&view, cx, cy, cz, cam_yaw, -0.16f);
	g3d_submitted = g3d_culled = 0;
	cur_tex = 0;
	frame_begin(0, 1);
	/* sky: gradient bands in fill mode */
	for (int b = 0; b < 8; b++) {
		u32 c = rgba16(60 + b * 14, 110 + b * 12, 230 - b * 4);
		rdp_set_fill(c << 16 | c);
		rdp_fill_rect(0, b * 15, FB_W, b * 15 + 15);
	}
	u32 c = rgba16(150, 200, 160);
	rdp_set_fill(c << 16 | c);
	rdp_fill_rect(0, 120, FB_W, FB_H);
	PROF_BEGIN(4);
	draw_terrain(&view, cx + fsin(cam_yaw) * 72.0f, cz + fcos(cam_yaw) * 72.0f);
	PROF_END(4);
	PROF_BEGIN(5);
	draw_walls(&view, cth);
	PROF_END(5);
	PROF_BEGIN(6);
	draw_karts(&view);
	PROF_END(6);
	PROF_BEGIN(7);
	draw_boxes(&view, t);
	draw_trees(&view);
	draw_particles(&view);
	PROF_END(7);
	/* HUD: lap, position, time, minimap */
	u32 pos = 1;
	for (int k = 1; k < NKARTS; k++) if (kart[k].th > kart[0].th) pos++;
	mode_text();
	text(232, 20, "LAP", 0xFFFFFFFF); text_num(256, 20, kart[0].lap + 1, 1, 0xFFFF40FF); text(264, 20, "/3", 0xFFFFFFFF);
	text(232, 30, "POS", 0xFFFFFFFF); text_num(256, 30, pos, 1, 0xFF8040FF);
	text(232, 40, "TIME", 0xFFFFFFFF); text_num(262, 40, t * 2 / 60, 3, 0xFFFFFFFF);
	text_num(282, 40, (t * 200 / 60) % 100, 2, 0xC0C0C0FF);
	text(8, 222, "TRIS", 0xFFFFFFFF); text_num(34, 222, dl_tris, 4, 0x80FF80FF);
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_FILL);
	for (int k = NKARTS - 1; k >= 0; k--) {
		float x, z;
		track_pos(kart[k].th, 0, &x, &z);
		int mx = 280 + (int)(x * 0.06f), my = 200 - (int)(z * 0.06f);
		u32 kc = rgba16((kart_rgb[k] >> 16) & 255, (kart_rgb[k] >> 8) & 255, kart_rgb[k] & 255);
		rdp_set_fill(kc << 16 | kc);
		rdp_fill_rect(mx - 1, my - 1, mx + 2, my + 2);
	}
	g_work += g3d_submitted;
	ck(g3d_submitted); ck(g3d_culled);
}

const Scene scene_racer = { "RACER", 3, 4, 0, racer_load, racer_tick };
