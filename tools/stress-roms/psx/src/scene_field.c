/* psxstress scene 3 - "field": an RPG field screen in the Final Fantasy VII / VIII mould, 30 fps.
   A pre-rendered-style 16bpp background (generated at load = a load spike, then copied VRAM->VRAM into the draw
   buffer every frame), walk-behind foreground tiles sorted with the characters, 3D characters made of 10-bone
   hierarchies (a matrix + lights per bone, RTPT/NCLIP/AVSZ4/NCDS), shadows (subtractive), a typed text box (~180
   glyph sprites + a semi-transparent window), light flicker, dust, and a fade out/in every 5 s. GPL-3.0. */
#include "stress.h"

#define NCH L(4, 8)
#define NBONE 10
#define BG_X 320
#define BG_Y 256
#define TP_F TPAGE(640, 0, 0, 0)

static u16 bg[240][320] __attribute__((aligned(4)));
static struct mesh bone_mesh[NBONE];
static SVEC bone_v[NBONE][60], bone_n[NBONE][30];
static struct face bone_f[NBONE][30];
static struct agent walkers[8];
static s32 ch_yaw[8];
static MATRIX rcam, lworld;
static u32 st_hash;

/* bones: joint position in the character (or parent) space, box centre offset + half size, parent, colour slot */
struct bone { s16 jx, jy, jz, cx, cy, cz, hx, hy, hz; s8 parent, sub, col, swing; };
static const struct bone bones[NBONE] = {
	{ 0, -1000, 0, 0, 0, 0, 180, 250, 100, -1, 2, 0, 0 },          /* torso */
	{ 0, -1400, 0, 0, 0, 0, 110, 120, 110, -1, 2, 1, 0 },          /* head */
	{ -250, -1200, 0, 0, 150, 0, 55, 150, 55, -1, 2, 0, 1 },       /* upper arm L */
	{ 0, 300, 0, 0, 140, 0, 45, 140, 45, 2, 2, 1, 2 },             /* lower arm L */
	{ 250, -1200, 0, 0, 150, 0, 55, 150, 55, -1, 2, 0, -1 },       /* upper arm R */
	{ 0, 300, 0, 0, 140, 0, 45, 140, 45, 4, 2, 1, -2 },            /* lower arm R */
	{ -110, -750, 0, 0, 190, 0, 75, 190, 75, -1, 2, 2, -1 },       /* thigh L */
	{ 0, 380, 0, 0, 180, 0, 65, 180, 65, 6, 2, 2, -3 },            /* shin L */
	{ 110, -750, 0, 0, 190, 0, 75, 190, 75, -1, 2, 2, 1 },         /* thigh R */
	{ 0, 380, 0, 0, 180, 0, 65, 180, 65, 8, 2, 2, 3 },             /* shin R */
};
static const u32 palette[8][3] = {
	{ 0x3050B0, 0x80A0E0, 0x303040 }, { 0x2080C0, 0x80B0F0, 0x504020 }, { 0xA03030, 0x90B0E0, 0x202020 },
	{ 0x408040, 0x90A8E8, 0x403030 }, { 0x606060, 0x88A0D8, 0x302050 }, { 0x9060A0, 0x80A0E0, 0x404040 },
	{ 0x30A0A0, 0x80B8F0, 0x203040 }, { 0xB08030, 0x90B0E0, 0x302020 },
};
static const char *const script[8] = {
	"THE OLD LIGHTHOUSE KEEPER SAID THE ROAD NORTH", "IS CLOSED UNTIL THE STORM PASSES THE HILLS.",
	"YOU FOUND A SMALL KEY, A POTION AND A MAP", "OF THE EASTERN CAVES. BRING IT TO THE INN.",
	"DO NOT TRUST THE MERCHANT AT THE BRIDGE...", "HE SOLD MY BROTHER A SWORD MADE OF TIN!",
	"THE FERRY LEAVES AT DAWN. BE ON THE PIER", "OR WAIT ANOTHER WEEK FOR THE NEXT ONE.",
};

static const struct tilespec field_tiles[16] = {
	{ T_BRICK, 0, C555(70, 50, 40), C555(200, 160, 120) }, { T_WINDOWS, 5, C555(40, 30, 30), C555(250, 220, 150) },
	{ T_NOISE, 0, C555(60, 50, 40), C555(150, 120, 90) },  { T_STRIPE, 0, C555(90, 60, 30), C555(200, 150, 90) },
	{ T_CHECKER, 0, C555(60, 40, 30), C555(170, 130, 90) }, { T_PAINT, 0, C555(40, 70, 40), C555(140, 200, 120) },
	{ T_RADIAL, 0, C555(120, 70, 10), C555(255, 230, 150) }, { T_SMOKE, 0, C555(40, 40, 50), C555(200, 200, 220) },
	{ T_BRICK, 0, C555(50, 50, 60), C555(160, 160, 180) }, { T_NOISE, 0, C555(30, 60, 30), C555(90, 160, 70) },
	{ T_TREE, 0, C555(20, 60, 20), C555(120, 200, 80) },   { T_WATER, 0, C555(10, 30, 90), C555(120, 200, 255) },
	{ T_STRIPE, 0, C555(100, 100, 110), C555(220, 220, 230) }, { T_PAINT, 0, C555(100, 30, 30), C555(240, 150, 120) },
	{ T_WINDOWS, 6, C555(30, 30, 50), C555(200, 220, 255) }, { T_NOISE, 0, C555(80, 70, 60), C555(180, 170, 150) },
};

/* the "pre-rendered" room: perspective floor, back wall with windows, side walls, light pools */
static void make_bg(void)
{
	for (int y = 0; y < 240; y++)
		for (int x = 0; x < 320; x++) {
			u32 n = rnd();
			s32 r, g, b;
			if (y < 96) {                                           /* back wall */
				int brick = ((y & 7) == 0) || (((x + ((y >> 3) & 1) * 8) & 15) == 0);
				r = 110 - y / 3; g = 85 - y / 4; b = 70 - y / 5;
				if (brick) { r -= 30; g -= 25; b -= 20; }
				if (y > 20 && y < 70 && ((x % 80) > 25 && (x % 80) < 55)) { r = 200 - y; g = 190 - y; b = 140; }
			} else {                                                /* floor in perspective */
				s32 depth = 4096 * 40 / (y - 90);
				s32 u = ((x - 160) * depth) >> 12, v = depth >> 4;
				int tile = ((u >> 5) ^ (v >> 3)) & 1;
				r = tile ? 150 : 100; g = tile ? 120 : 80; b = tile ? 90 : 60;
				s32 lx = x - 160, ly = (y - 170) * 2, d2 = lx * lx + ly * ly;
				if (d2 < 9000) { r += (9000 - d2) / 200; g += (9000 - d2) / 220; b += (9000 - d2) / 300; }
				r = r * (y - 40) / 200; g = g * (y - 40) / 200; b = b * (y - 40) / 200;
			}
			if (x < 30 + (240 - y) / 8 || x > 290 - (240 - y) / 8) { r = r * 2 / 3; g = g * 2 / 3; b = b * 2 / 3; }
			r += (n & 7) - 3; g += ((n >> 3) & 7) - 3; b += ((n >> 6) & 7) - 3;
			if (r < 0) r = 0; if (g < 0) g = 0; if (b < 0) b = 0;
			if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
			bg[y][x] = 0x8000 | (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10);
		}
}

static void field_load(void)
{
	tex_build(field_tiles, 640, 640, 480);
	make_bg();
	load_image(BG_X, BG_Y, 320, 240, bg);
	for (int i = 0; i < NBONE; i++) {
		struct mesh_build b;
		const struct bone *bn = &bones[i];
		mb_begin(&b, &bone_mesh[i], bone_v[i], bone_n[i], bone_f[i], 60, 30);
		mb_box(&b, bn->cx, bn->cy, bn->cz, bn->hx, bn->hy, bn->hz, bn->sub, 0xFF, 0x808080);
		mb_end(&b);
	}
	for (int i = 0; i < 8; i++) {
		walkers[i].x = (200 + (rnd() % 2800)) << 8; walkers[i].y = (rnd() % 1800) << 8;
		walkers[i].vx = walkers[i].vy = walkers[i].tx = walkers[i].ty = 0; walkers[i].kind = i; walkers[i].timer = 0;
		ch_yaw[i] = 0;
	}
	gte_scene_setup(280, 1365, 1024, RGB(20, 20, 30), RGB(50, 45, 40));
	MATRIX rx;
	mat_rotx(&rx, 330);
	rcam = rx;
	memset(&lworld, 0, sizeof lworld);
	lworld.m[0][0] = 1500; lworld.m[0][1] = -3400; lworld.m[0][2] = -1600;
	lworld.m[1][0] = -3000; lworld.m[1][1] = -1000; lworld.m[1][2] = 2400;
	lworld.m[2][1] = 3800;
}

static s32 iatan2(s32 y, s32 x)                  /* 4096 units per turn */
{
	s32 ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, a;
	if (!ax && !ay) return 0;
	a = ax >= ay ? (ay * 512) / ax : 1024 - (ax * 512) / ay;
	if (x < 0) a = 2048 - a;
	if (y < 0) a = -a;
	return a & 4095;
}

#define CAM_X 0
#define CAM_Y (-2600)
#define CAM_Z (-5600)

static void draw_char(int c, u32 f)
{
	s32 wx = (walkers[c].x >> 8) - 1600, wz = (walkers[c].y >> 8) - 1900;
	s32 speed = (walkers[c].vx < 0 ? -walkers[c].vx : walkers[c].vx) + (walkers[c].vy < 0 ? -walkers[c].vy : walkers[c].vy);
	s32 want = iatan2(walkers[c].vx, walkers[c].vy);
	s32 d = ((want - ch_yaw[c] + 2048) & 4095) - 2048;
	ch_yaw[c] = (ch_yaw[c] + d / 4) & 4095;
	MATRIX rc, rb[NBONE], rw[NBONE], v;
	s32 jw[NBONE][3];
	mat_roty(&rc, ch_yaw[c]);
	s32 phase = f * (60 + speed / 8) + c * 700, amp = speed > 40 ? 500 : 120;
	for (int i = 0; i < NBONE; i++) {
		const struct bone *bn = &bones[i];
		if (bn->swing) {
			s32 ang = (isin(phase + (bn->swing < 0 ? 2048 : 0)) * amp) >> 12;
			if (bn->parent >= 0) ang = (ang >> 1) + (i >= 6 ? 260 : -260);       /* knees / elbows bend */
			mat_rotx(&rb[i], ang);
		} else mat_roty(&rb[i], i == 1 ? (isin(f * 30 + c * 1000) * 300) >> 12 : 0);
		s32 j[3];
		if (bn->parent < 0) {
			mat_mul(&rc, &rb[i], &rw[i]);
			mat_apply(&rc, bn->jx, bn->jy, bn->jz, j);
			jw[i][0] = wx + j[0]; jw[i][1] = j[1]; jw[i][2] = wz + j[2];
		} else {
			int p = bn->parent;
			mat_mul(&rw[p], &rb[i], &rw[i]);
			mat_apply(&rw[p], bn->jx, bn->jy, bn->jz, j);
			jw[i][0] = jw[p][0] + j[0]; jw[i][1] = jw[p][1] + j[1]; jw[i][2] = jw[p][2] + j[2];
		}
		mat_mul(&rcam, &rw[i], &v);
		mat_apply(&rcam, jw[i][0] - CAM_X, jw[i][1] - CAM_Y, jw[i][2] - CAM_Z, v.t);
		gte_set_rot(&v);
		gte_set_trans(&v);
		gte_set_lights(&lworld, &rw[i]);
		struct mesh *m = &bone_mesh[i];
		u32 col = palette[c & 7][bones[i].col];
		for (int k = 0; k < m->nf; k++) m->f[k].color = col;
		xform_verts(m->v, m->nv);
		draw_faces(m, 3, 0);
	}
	/* shadow: four ground points through RTPS, a subtractive quad */
	MATRIX r0 = rcam;
	r0.t[0] = r0.t[1] = r0.t[2] = 0;
	gte_set_rot(&r0);
	gte_set_trans(&r0);
	u32 sxy[4], sz = 0;
	for (int k = 0; k < 4; k++) {
		SVEC g;
		g.x = wx + (k & 1 ? 260 : -260) - CAM_X; g.y = -CAM_Y; g.z = wz + (k & 2 ? -200 : 200) - CAM_Z;
		sz = project1(&g, &sxy[k]);
	}
	int z = (sz >> 3) + 2;
	if (z > OT_LEN - 4) z = OT_LEN - 4;
	u32 *p = prim(z, 5);
	if (p) { p[1] = 0x2A505050u; p[2] = sxy[0]; p[3] = sxy[1]; p[4] = sxy[2]; p[5] = sxy[3]; }
	add_tpage(z, TPAGE(640, 0, 2, 0));
	st_hash = hmix(st_hash, wx ^ (wz << 12) ^ ch_yaw[c] << 20);
}

static void field_frame(u32 f)
{
	u32 *p;
	lz_run(L(1024, 6144));                                     /* the next room's data streaming in */
	st_hash = hmix(0x46494C44, f);
	ovl->update(walkers, NCH, f, 3200, 1900);
	r3d_tpage = TP_F; r3d_clut_y = 480; r3d_semi = 0;

	/* background: VRAM -> VRAM copy of the pre-rendered room into the draw buffer (farthest OT entry) */
	if ((p = prim(OT_LEN - 1, 4))) {
		p[1] = 0x80000000u; p[2] = XY(BG_X, BG_Y); p[3] = XY(0, g_cur * 256); p[4] = XY(320, 240);
	}
	/* walk-behind foreground: two pillars and a counter in front, sorted by their floor depth */
	static const s16 objs[3][5] = { { 40, 40, 2, 11, 140 }, { 248, 40, 2, 11, 140 }, { 112, 168, 6, 3, 200 } };
	for (int o = 0; o < 3; o++) {
		int z = objs[o][4];
		for (int ty = 0; ty < objs[o][3]; ty++)
			for (int tx = 0; tx < objs[o][2]; tx++) {
				if (!(p = prim(z, 3))) break;
				int t = o == 2 ? 13 : (ty == 0 ? 12 : 8);
				u32 tu = (t & 3) * 64 + ((tx & 3) << 4), tv = (t >> 2) * 64 + ((ty & 3) << 4);
				p[1] = 0x7C808080u; p[2] = XY(objs[o][0] + tx * 16, objs[o][1] + ty * 16);
				p[3] = ((u32)CLUT(640, 480 + t) << 16) | (tv << 8) | tu;
			}
		add_tpage(z, TP_F);
	}
	/* characters */
	for (int c = 0; c < NCH; c++) draw_char(c, f);
	/* light flicker (additive quads at the windows) and dust motes */
	for (int k = 0; k < 4; k++) {
		if (!(p = prim(OT_LEN - 2, 9))) break;
		u32 lum = 40 + ((isin(f * 200 + k * 900) + 4096) >> 7) % 40;
		s32 x = 25 + k * 80, y = 20;
		u32 tu = 128, tv = 64, clut = CLUT(640, 486);
		p[1] = 0x2E000000u | RGB(lum, lum, lum * 3 / 4);
		p[2] = XY(x - 10, y); p[3] = (clut << 16) | (tv << 8) | tu;
		p[4] = XY(x + 40, y); p[5] = ((u32)TPAGE(640, 0, 1, 0) << 16) | (tv << 8) | (tu + 63);
		p[6] = XY(x - 30, y + 160); p[7] = ((tv + 63) << 8) | tu;
		p[8] = XY(x + 60, y + 160); p[9] = ((tv + 63) << 8) | (tu + 63);
	}
	for (int k = 0; k < 40; k++) {
		if (!(p = prim(4, 3))) break;
		s32 x = (k * 71 + ((isin(f * 9 + k * 300) * 20) >> 12)) % 320, y = (k * 37 + f / 2) % 200;
		p[1] = 0x76303030u; p[2] = XY(x, y); p[3] = ((u32)CLUT(640, 486) << 16) | ((64 + 28) << 8) | (128 + 28);
	}
	add_tpage(4, TPAGE(640, 0, 1, 0));
	/* text box: a semi-transparent gradient window + border, typed text (2 characters a frame) */
	u32 page = (f / 100) % 4, typed = (f % 100) * 3;
	if ((p = prim(3, 8))) {
		p[1] = 0x3A000000u | RGB(20, 30, 120); p[2] = XY(10, 172);
		p[3] = RGB(20, 30, 120); p[4] = XY(310, 172);
		p[5] = RGB(5, 5, 50); p[6] = XY(10, 232);
		p[7] = RGB(5, 5, 50); p[8] = XY(310, 232);
	}
	add_tpage(3, TPAGE(640, 0, 0, 0));
	static const s16 border[4][4] = { { 10, 172, 300, 2 }, { 10, 230, 300, 2 }, { 10, 172, 2, 60 }, { 308, 172, 2, 60 } };
	for (int k = 0; k < 4; k++)
		if ((p = prim(2, 3))) { p[1] = 0x60C0C0C0u; p[2] = XY(border[k][0], border[k][1]); p[3] = XY(border[k][2], border[k][3]); }
	for (int line = 0; line < 2; line++) {
		const char *s = script[page * 2 + line];
		char buf[48];
		u32 n = 0;
		for (; s[n] && n < 47; n++) buf[n] = (n + line * 46 < typed) ? s[n] : ' ';
		buf[n] = 0;
		text(20, 182 + line * 14, buf, RGB(128, 128, 128));
		st_hash = hmix(st_hash, n ^ typed);
	}
	/* fade out/in every 5 s: a full-screen subtractive tile */
	u32 ph = f % 150;
	if (ph >= 130) {
		u32 a = ph < 140 ? (ph - 130) * 25 : (150 - ph) * 25;
		if ((p = prim(1, 3))) { p[1] = 0x62000000u | RGB(a, a, a); p[2] = XY(0, 0); p[3] = XY(320, 240); }
		add_tpage(1, TPAGE(640, 0, 2, 0));
	}
	st_hash = hmix(st_hash, r3d_faces_drawn);
}

static u32 field_hash(void) { return st_hash; }

const struct scene scene_field = { "field", 2, field_load, field_frame, field_hash };
