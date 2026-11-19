/* psxstress scene 1 - "racer": a 3D road race in the Ridge Racer / Crash / Spyro mould.
   GTE all the way: RTPT over a streamed road grid + roadside buildings + cars, NCLIP culling, AVSZ3/4 into a
   1024-entry OT, NCDS-lit cars/buildings, DPCS depth fog on the road; billboard trees, a particle explosion burst
   every 5 s, smoke, sky + mountains, AI cars with lane changes and collisions. GPL-3.0. */
#include "stress.h"

#define SEGS 1024
#define SEG_LEN 256
#define ROWS L(46, 90)
#define COLS 16
#define NCARS (1 + L(7, 15))
#define BURST L(120, 360)
#define NSMOKE 48
#define MAXP 480
#define TPAGE_R TPAGE(640, 0, 0, 0)

static s32 seg_x[SEGS], seg_y[SEGS], seg_z[SEGS];
static s16 seg_h[SEGS];
static const s16 lat_tab[COLS + 1] = { -5200, -4200, -3300, -2500, -1800, -1200, -780, -390, 0, 390, 780, 1200, 1800,
				       2500, 3300, 4200, 5200 };
static const s16 yoff_tab[COLS + 1] = { -900, -700, -480, -300, -160, -60, 0, 0, 0, 0, 0, -60, -160, -300, -480, -700, -900 };

static SVEC rowv[(90 + 2) * (COLS + 1) + 3];
static u32 rowcol[94];

struct car { s32 t, lat, tlat, spd, tspd; u16 cool, pad; };
static struct car cars[16];
struct part { s32 x, y, z, vx, vy, vz; u16 life, kind; };
static struct part parts[MAXP];
static int nparts;
static struct agent birds[24];

static struct mesh car_mesh, bld_mesh[2];
static SVEC car_v[240], car_n[90], bld_v[2][60], bld_n[2][30];
static struct face car_f[90], bld_f[2][30];

static s32 cam_t, cam_x, cam_y, cam_z, cam_yaw;
static MATRIX rcam, lworld;
static u32 st_hash;

static const struct tilespec racer_tiles[16] = {
	{ T_NOISE, 0, C555(60, 60, 64), C555(120, 120, 128) },   /* 0 asphalt */
	{ T_LINE, 0, C555(60, 60, 64), C555(250, 250, 240) },    /* 1 asphalt + lane line */
	{ T_STRIPE, 0, C555(200, 30, 30), C555(250, 250, 250) }, /* 2 curb */
	{ T_NOISE, 0, C555(40, 110, 30), C555(110, 190, 70) },   /* 3 grass */
	{ T_NOISE, 0, C555(110, 80, 40), C555(190, 150, 90) },   /* 4 dirt */
	{ T_PAINT, 0, C555(120, 10, 10), C555(255, 120, 90) },   /* 5 car paint */
	{ T_PAINT, 0, C555(10, 40, 140), C555(120, 180, 255) },  /* 6 car paint 2 */
	{ T_WINDOWS, 1, C555(20, 30, 50), C555(140, 200, 255) }, /* 7 car windows */
	{ T_TIRE, 0, C555(10, 10, 10), C555(140, 140, 140) },    /* 8 tyre */
	{ T_WINDOWS, 2, C555(80, 70, 60), C555(255, 230, 140) }, /* 9 building */
	{ T_WINDOWS, 3, C555(50, 60, 80), C555(200, 220, 255) }, /* 10 building 2 */
	{ T_TREE, 0, C555(20, 60, 20), C555(120, 200, 80) },     /* 11 tree */
	{ T_MOUNT, 0, C555(60, 70, 110), C555(230, 230, 250) },  /* 12 mountains */
	{ T_RADIAL, 0, C555(120, 30, 0), C555(255, 240, 160) },  /* 13 fire */
	{ T_SMOKE, 0, C555(40, 40, 40), C555(180, 180, 180) },   /* 14 smoke */
	{ T_CHECKER, 0, C555(20, 20, 20), C555(240, 240, 240) }, /* 15 start/finish */
};

static void build_track(void)
{
	s32 x = 0, z = 0, h = 0;
	for (int i = 0; i < SEGS; i++) {
		seg_x[i] = x; seg_z[i] = z; seg_h[i] = h;
		seg_y[i] = ((isin(i * 31) * 300) >> 12) + ((isin(i * 11 + 700) * 220) >> 12);
		h += ((isin(i * 23) * 18) >> 12) + ((isin(i * 7 + 300) * 22) >> 12);
		x += (isin(h) * SEG_LEN) >> 12;
		z += (icos(h) * SEG_LEN) >> 12;
	}
}

static void racer_load(void)
{
	tex_build(racer_tiles, 640, 640, 480);
	r3d_tpage = TPAGE_R; r3d_clut_y = 480; r3d_semi = 0;
	build_track();
	struct mesh_build b;
	mb_begin(&b, &car_mesh, car_v, car_n, car_f, 240, 90);
	mb_box(&b, 0, -120, 0, 180, 60, 380, 2, 5, 0x808080);
	mb_box(&b, 0, -215, -40, 125, 40, 150, 2, 7, 0x808080);
	for (int w = 0; w < 4; w++) mb_box(&b, w & 1 ? 190 : -190, -50, w & 2 ? 250 : -250, 30, 50, 50, 1, 8, 0x808080);
	mb_box(&b, 0, -200, -360, 170, 10, 30, 1, 0xFF, 0x2020C0);
	mb_end(&b);
	for (int k = 0; k < 2; k++) {
		mb_begin(&b, &bld_mesh[k], bld_v[k], bld_n[k], bld_f[k], 60, 30);
		mb_box(&b, 0, -700 - k * 300, 0, 520, 700 + k * 300, 520, 2, 9 + k, 0x808080);
		mb_end(&b);
	}
	for (int i = 0; i < NCARS; i++) {
		cars[i].t = 640 + i * 400;
		cars[i].lat = cars[i].tlat = (i & 3) * 390 - 585;
		cars[i].spd = cars[i].tspd = 70 + (rnd() & 31);
		cars[i].cool = 0;
	}
	for (int i = 0; i < 24; i++) {
		birds[i].x = (rnd() % 320) << 8; birds[i].y = (rnd() % 70) << 8;
		birds[i].vx = birds[i].vy = 0; birds[i].tx = birds[i].ty = 0; birds[i].kind = i; birds[i].timer = 0;
	}
	nparts = 0;
	cam_t = 0;
	gte_scene_setup(256, 1365, 1024, RGB(150, 170, 200), RGB(40, 40, 50));
	memset(&lworld, 0, sizeof lworld);
	lworld.m[0][0] = -1800; lworld.m[0][1] = -3000; lworld.m[0][2] = 2000;   /* sun */
	lworld.m[1][0] = 2600; lworld.m[1][1] = -1000; lworld.m[1][2] = -2900;   /* sky fill */
	lworld.m[2][1] = 4000;                                                  /* ground bounce */
}

static void seg_pos(s32 t, s32 lat, s32 *x, s32 *y, s32 *z, s32 *h)
{
	int i = t >> 8, fr = t & 255;
	if (i > SEGS - 2) { i = SEGS - 2; fr = 255; }
	s32 hh = seg_h[i] + (((seg_h[i + 1] - seg_h[i]) * fr) >> 8);
	*x = seg_x[i] + (((seg_x[i + 1] - seg_x[i]) * fr) >> 8) + ((icos(hh) * lat) >> 12);
	*z = seg_z[i] + (((seg_z[i + 1] - seg_z[i]) * fr) >> 8) - ((isin(hh) * lat) >> 12);
	*y = seg_y[i] + (((seg_y[i + 1] - seg_y[i]) * fr) >> 8);
	*h = hh;
}

static void update_cars(u32 f)
{
	cars[0].tlat = (isin(f * 9) * 500) >> 12;
	for (int i = 0; i < NCARS; i++) {
		struct car *c = &cars[i];
		int blocked = 0;
		for (int j = 0; j < NCARS; j++) {
			if (j == i) continue;
			s32 dt = cars[j].t - c->t, dl = cars[j].lat - c->lat;
			if (dt > 0 && dt < 3 * 256 && dl > -330 && dl < 330) { blocked = 1; break; }
		}
		if (i && blocked && !c->cool) {
			c->tlat = c->lat < 0 ? c->lat + 390 : c->lat - 390;
			if (c->tlat > 585) c->tlat = 585;
			if (c->tlat < -585) c->tlat = -585;
			c->cool = 60;
		}
		if (c->cool) c->cool--;
		int s = c->t >> 8;
		s32 bend = s < SEGS - 1 ? seg_h[s + 1] - seg_h[s] : 0;
		if (bend < 0) bend = -bend;
		c->tspd = (i ? 74 + (i * 5) % 23 : 84) - bend;
		c->spd += (c->tspd - c->spd) >> 3;
		if (blocked) c->spd -= 2;
		s32 dl = c->tlat - c->lat;
		c->lat += dl > 14 ? 14 : dl < -14 ? -14 : dl;
		c->t += c->spd;
	}
	for (int i = 0; i < NCARS; i++)
		for (int j = i + 1; j < NCARS; j++) {
			s32 dt = cars[i].t - cars[j].t, dl = cars[i].lat - cars[j].lat;
			if (dt > -150 && dt < 150 && dl > -300 && dl < 300) {
				cars[i].lat += dl >= 0 ? 20 : -20;
				cars[j].lat -= dl >= 0 ? 20 : -20;
				cars[dt < 0 ? i : j].spd -= 6;
			}
		}
	for (int i = 1; i < NCARS; i++) {                         /* fell behind the camera: rejoin ahead */
		if (cars[i].t < cam_t - 256) cars[i].t = cam_t + (ROWS - 4) * 256 - i * 64;
		if (cars[i].t > (SEGS - 4) << 8) cars[i].t = (SEGS - 4) << 8;
	}
}

static void spawn(s32 x, s32 y, s32 z, int kind)
{
	if (nparts >= MAXP) return;
	struct part *p = &parts[nparts++];
	p->x = x; p->y = y; p->z = z;
	if (kind) { p->vx = (s32)(rnd() % 161) - 80; p->vy = -(s32)(rnd() % 120) - 20; p->vz = (s32)(rnd() % 161) - 80; p->life = 60 + (rnd() & 31); }
	else { p->vx = (s32)(rnd() % 9) - 4; p->vy = -6; p->vz = (s32)(rnd() % 9) - 4; p->life = 40; }
	p->kind = kind;
}

static void draw_obj(const struct mesh *m, s32 x, s32 y, s32 z, s32 yaw, s32 fog)
{
	MATRIX rm, v;
	mat_roty(&rm, yaw);
	mat_mul(&rcam, &rm, &v);
	mat_apply(&rcam, x - cam_x, y - cam_y, z - cam_z, v.t);
	if (v.t[2] < 200 || v.t[2] > 20000) return;
	gte_set_rot(&v);
	gte_set_trans(&v);
	gte_set_lights(&lworld, &rm);
	xform_verts(m->v, m->nv);
	draw_faces(m, 5, fog);
}

static void racer_frame(u32 f)
{
	lz_run(L(1024, 4096));                                    /* track data streamed in as you drive */
	update_cars(f);
	ovl->update(birds, 24, f, 320, 70);
	cam_t = cars[0].t - 1100;
	s32 cy;
	seg_pos(cam_t, cars[0].lat / 2, &cam_x, &cy, &cam_z, &cam_yaw);
	cam_y = cy - 560;
	MATRIX rx, ry;
	mat_rotx(&rx, 100);
	mat_roty(&ry, -cam_yaw);
	mat_mul(&rx, &ry, &rcam);
	rcam.t[0] = rcam.t[1] = rcam.t[2] = 0;
	gte_set_rot(&rcam);
	gte_set_trans(&rcam);
	u32 h = st_hash = hmix(0, f);

	/* sky + mountains */
	u32 *p = prim(OT_LEN - 1, 8);
	if (p) {
		p[1] = 0x38000000u | RGB(30, 50, 120); p[2] = XY(0, 0);
		p[3] = RGB(30, 50, 120); p[4] = XY(320, 0);
		p[5] = RGB(170, 190, 230); p[6] = XY(0, 120);
		p[7] = RGB(170, 190, 230); p[8] = XY(320, 120);
	}
	for (int k = 0; k < 10; k++) {
		s32 a = ((k * 410 - cam_yaw + 2048) & 4095) - 2048;
		s32 sx = 160 + a * 320 / 1300;
		if (sx < -100 || sx > 420) continue;
		if (!(p = prim(OT_LEN - 2, 9))) break;
		u32 tu = 128, tv = 192, clut = CLUT(640, 480 + 12);
		p[1] = 0x2C808080u; p[2] = XY(sx - 64, 50); p[3] = (clut << 16) | (tv << 8) | tu;
		p[4] = XY(sx + 64, 50); p[5] = ((u32)TPAGE_R << 16) | (tv << 8) | (tu + 63);
		p[6] = XY(sx - 64, 120); p[7] = ((tv + 63) << 8) | tu;
		p[8] = XY(sx + 64, 120); p[9] = ((tv + 63) << 8) | (tu + 63);
	}
	for (int i = 0; i < 24; i++) {                            /* birds (overlay AI) */
		if (!(p = prim(OT_LEN - 3, 4))) break;
		s32 x = birds[i].x >> 8, y = (birds[i].y >> 8) + 10, w = (f + i * 5) & 8 ? 4 : 2;
		p[1] = 0x20202020u; p[2] = XY(x - 5, y - w); p[3] = XY(x + 5, y - w); p[4] = XY(x, y);
		h = hmix(h, birds[i].x ^ birds[i].y);
	}

	/* the road grid: rows streamed from the track, transformed with RTPT */
	int i0 = cam_t >> 8, nrow = ROWS + 1;
	if (i0 + nrow > SEGS - 1) nrow = SEGS - 1 - i0;
	SVEC *v = rowv;
	for (int r = 0; r < nrow; r++) {
		int s = i0 + r;
		s32 rx_ = icos(seg_h[s]), rz_ = -isin(seg_h[s]);
		s32 bx = seg_x[s] - cam_x, by = seg_y[s] - cam_y, bz = seg_z[s] - cam_z;
		for (int k = 0; k <= COLS; k++, v++) {
			s32 lat = lat_tab[k];
			v->x = bx + ((rx_ * lat) >> 12);
			v->y = by + yoff_tab[k] + (k < 5 || k > 11 ? (s32)((s * 7 + k * 13) & 127) - 64 : 0);
			v->z = bz + ((rz_ * lat) >> 12);
		}
		/* row colour: DPCS fades the neutral colour toward the fog colour with distance */
		s32 ir0 = r * 4096 / (ROWS + 4);
		u32 c;
		GTE_MTC2(8, ir0);
		GTE_MTC2(6, 0x3C808080u);
		GTE_DPCS();
		GTE_MFC2(22, c);
		rowcol[r] = c;
	}
	int nv = nrow * (COLS + 1);
	while (nv % 3) { v->x = v->y = v->z = 0; v++; nv++; }
	xform_verts(rowv, nv);
	for (int r = 0; r + 1 < nrow; r++) {
		int nb = r * (COLS + 1), fb = nb + COLS + 1, s = i0 + r;
		for (int k = 0; k < COLS; k++) {
			r3d_faces_in++;
			u32 za = vc_sz[fb + k], zb = vc_sz[fb + k + 1], zc = vc_sz[nb + k], zd = vc_sz[nb + k + 1];
			if (za < 160 || zb < 160 || zc < 160 || zd < 160) continue;     /* near rows: hidden under the car */
			u32 sa = vc_sxy[fb + k], sb = vc_sxy[fb + k + 1], sc = vc_sxy[nb + k], sd = vc_sxy[nb + k + 1];
			s32 xa = (s16)sa, xb = (s16)sb, xc = (s16)sc, xd = (s16)sd;
			if ((xa < 0 && xb < 0 && xc < 0 && xd < 0) || (xa > 320 && xb > 320 && xc > 320 && xd > 320)) continue;
			/* clamped (SX/SY saturate at +-1024) or too big for the GPU (1023x511 per polygon): drop, like games do */
			if (xa < -400 || xb > 720 || xc < -400 || xd > 720 || xb < -400 || xd < -400 || xa > 720 || xc > 720) continue;
			if ((s16)(sc >> 16) > 480 || (s16)(sd >> 16) > 480 || (s16)(sa >> 16) < -240 || (s16)(sb >> 16) < -240) continue;
			s32 nc;
			GTE_MTC2(12, sa); GTE_MTC2(13, sb); GTE_MTC2(14, sc);
			GTE_NCLIP();
			GTE_MFC2(24, nc);
			if (nc <= 0) continue;
			u32 otz;
			GTE_MTC2(16, za); GTE_MTC2(17, zb); GTE_MTC2(18, zc); GTE_MTC2(19, zd);
			GTE_AVSZ4();
			GTE_MFC2(7, otz);
			otz = (otz >> 5) + 8;
			if (otz > OT_LEN - 8) otz = OT_LEN - 8;
			int tile = (k == 7 || k == 8) ? 1 : (k == 6 || k == 9) ? 0 : (k == 5 || k == 10) ? 2 : ((s + k) % 5 == 0) ? 4 : 3;
			if ((s & 255) == 8 && k >= 6 && k <= 9) tile = 15;
			if (!(p = prim(otz, 12))) break;
			u32 tu = (tile & 3) * 64, tv = (tile >> 2) * 64, clut = CLUT(640, 480 + tile);
			p[1] = rowcol[r + 1]; p[2] = sa; p[3] = (clut << 16) | (tv << 8) | tu;
			p[4] = rowcol[r + 1]; p[5] = sb; p[6] = ((u32)TPAGE_R << 16) | (tv << 8) | (tu + 63);
			p[7] = rowcol[r]; p[8] = sc; p[9] = ((tv + 63) << 8) | tu;
			p[10] = rowcol[r]; p[11] = sd; p[12] = ((tv + 63) << 8) | (tu + 63);
			r3d_faces_drawn++;
			h = hmix(h, sa ^ sd);
		}
	}

	/* billboard trees every other row, both sides (RTPS + scaled textured quad) */
	for (int r = 1; r < nrow; r++) {
		int s = i0 + r;
		if (s & 1) continue;
		for (int side = -1; side <= 1; side += 2) {
			s32 lat = side * (1900 + ((s * 97) % 1100));
			SVEC tp;
			tp.x = seg_x[s] + ((icos(seg_h[s]) * lat) >> 12) - cam_x;
			tp.y = seg_y[s] - 120 - cam_y;
			tp.z = seg_z[s] - ((isin(seg_h[s]) * lat) >> 12) - cam_z;
			u32 sxy, sz = project1(&tp, &sxy);
			if (sz < 200) continue;
			s32 hh = 1500 * 256 / sz, ww = hh / 2;
			if (hh > 400) continue;
			s32 x = (s16)sxy, y = (s16)(sxy >> 16);
			if (x + ww < 0 || x - ww > 320) continue;
			if (!(p = prim((sz >> 5) + 6 < OT_LEN - 8 ? (sz >> 5) + 6 : OT_LEN - 8, 9))) break;
			u32 tu = 192, tv = 128, clut = CLUT(640, 480 + 11);
			p[1] = 0x2C000000u | (rowcol[r < ROWS ? r : ROWS - 1] & 0xFFFFFF);
			p[2] = XY(x - ww, y - hh); p[3] = (clut << 16) | (tv << 8) | tu;
			p[4] = XY(x + ww, y - hh); p[5] = ((u32)TPAGE_R << 16) | (tv << 8) | (tu + 63);
			p[6] = XY(x - ww, y); p[7] = ((tv + 63) << 8) | tu;
			p[8] = XY(x + ww, y); p[9] = ((tv + 63) << 8) | (tu + 63);
			r3d_faces_drawn++;
		}
	}

	/* particles: smoke behind the player, an explosion burst every 5 s ahead on the road */
	{
		s32 px, py, pz, ph;
		seg_pos(cars[0].t - 200, cars[0].lat, &px, &py, &pz, &ph);
		if ((f & 1) && nparts < MAXP) spawn(px, py - 60, pz, 0);
		if (f % 150 == 75) {                                  /* every 5 s (30 fps) */
			seg_pos(cam_t + 12 * 256, 0, &px, &py, &pz, &ph);
			for (int k = 0; k < BURST; k++) spawn(px, py - 100, pz, 1);
		}
		int o = 0;
		for (int k = 0; k < nparts; k++) {
			struct part *q = &parts[k];
			if (!q->life) continue;
			q->life--;
			q->x += q->vx; q->y += q->vy; q->z += q->vz;
			if (q->kind) { q->vy += 4; if (q->y > py) { q->y = py; q->vy = -q->vy / 2; } }
			parts[o++] = *q;
			s32 dx = q->x - cam_x, dy = q->y - cam_y, dz = q->z - cam_z;
			if (dx < -30000 || dx > 30000 || dz < -30000 || dz > 30000) continue;
			SVEC tp; tp.x = dx; tp.y = dy; tp.z = dz;
			u32 sxy, sz = project1(&tp, &sxy);
			if (sz < 100) continue;
			s32 sw = (q->kind ? 90 : 160) * 256 / sz;
			if (sw > 120) sw = 120;
			if (sw < 1) sw = 1;
			s32 x = (s16)sxy, y = (s16)(sxy >> 16);
			if (x < -sw || x > 320 + sw || y < -sw || y > 240 + sw) continue;
			if (!(p = prim((sz >> 5) + 4 < OT_LEN - 8 ? (sz >> 5) + 4 : OT_LEN - 8, 9))) break;
			int tile = q->kind ? 13 : 14;
			u32 tu = (tile & 3) * 64, tv = (tile >> 2) * 64, clut = CLUT(640, 480 + tile);
			u32 lum = q->life * 3 > 128 ? 128 : q->life * 3;
			p[1] = 0x2E000000u | RGB(lum, lum, lum);
			p[2] = XY(x - sw, y - sw); p[3] = (clut << 16) | (tv << 8) | tu;
			p[4] = XY(x + sw, y - sw); p[5] = ((u32)TPAGE(640, 0, q->kind ? 1 : 0, 0) << 16) | (tv << 8) | (tu + 63);
			p[6] = XY(x - sw, y + sw); p[7] = ((tv + 63) << 8) | tu;
			p[8] = XY(x + sw, y + sw); p[9] = ((tv + 63) << 8) | (tu + 63);
		}
		nparts = o;
		h = hmix(h, nparts);
	}

	/* roadside buildings every 4th segment, and the cars (per-object matrices + lights) */
	for (int r = 2; r < nrow; r++) {
		int s = i0 + r;
		if (s % 4) continue;
		for (int side = -1; side <= 1; side += 2) {
			s32 lat = side * (3700 + ((s * 53) % 900)), x, y, z, hh;
			seg_pos(s << 8, lat, &x, &y, &z, &hh);
			draw_obj(&bld_mesh[(s / 5 + side) & 1], x, y - 600, z, hh + s * 40, r * 4096 / (ROWS + 4));
		}
	}
	for (int i = 0; i < NCARS; i++) {
		s32 x, y, z, hh;
		if (cars[i].t < cam_t + 200 || cars[i].t > cam_t + ROWS * 256) continue;
		seg_pos(cars[i].t, cars[i].lat, &x, &y, &z, &hh);
		draw_obj(&car_mesh, x, y, z, hh, ((cars[i].t - cam_t) >> 8) * 4096 / (ROWS + 4));
		h = hmix(h, cars[i].t ^ (cars[i].lat << 16));
	}

	/* HUD bars */
	if ((p = prim(1, 8))) {
		u32 w = cars[0].spd;
		p[1] = 0x38000000u | RGB(30, 200, 30); p[2] = XY(220, 220);
		p[3] = RGB(220, 40, 20); p[4] = XY(220 + w, 220);
		p[5] = RGB(30, 200, 30); p[6] = XY(220, 228);
		p[7] = RGB(220, 40, 20); p[8] = XY(220 + w, 228);
	}
	st_hash = hmix(h, r3d_faces_drawn | r3d_faces_in << 16);
}

static u32 racer_hash(void) { return st_hash; }

const struct scene scene_racer = { "racer", 2, racer_load, racer_frame, racer_hash };
