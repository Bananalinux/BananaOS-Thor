/* n64stress scene 2 "sprites": a 2D sprite-heavy game frame at 60 fps (own code, GPL-3.0).
 * Two tile layers drawn as copy-mode texture rectangles (the far one opaque, the near one alpha-tested), ~96 scaled /
 * flipped / tinted 32x32 sprites in 1-cycle mode, particles as blended 1-cycle rectangles, translucent menu panels
 * with a lot of text, copy-mode icons, and a "bomb" burst with a full-screen flash every 6 s. Many cycle-type
 * switches per frame (fill -> copy -> copy+alpha -> 1-cycle -> blended 1-cycle -> text -> copy). */
#include "game.h"

#define NSPR LV(128)
#define NPAR LV(240)
#define NBOMB 300
#define NTYPES 12

typedef struct { s32 x, y, vx, vy; u8 type, kind, flip, scale; u32 tint; s32 timer; } Spr;
typedef struct { s32 x, y, vx, vy, life; u32 col; } Par;
static Spr spr[NSPR];
static Par par[NPAR + NBOMB];
static u32 npar_live, flash, score, hits;
static u16 bucket[NTYPES][NSPR];
static u16 nbucket[NTYPES];

static inline u32 tile_far(int cx, int cy)
{
	u32 h = (u32)(cx * 73856093) ^ (u32)(cy * 19349663);
	h = (h ^ (h >> 13)) * 0x5bd1e995u;
	if (cy < 4) return (h >> 8) % 3;                 /* sky / cloud */
	if (cy < 9) return 3 + (h >> 8) % 3;             /* mountains */
	return 6 + ((h >> 9) & 1);                       /* ground */
}
static inline int ground_y(s32 x) { int c = (x >> 4); return 176 + ((c * 37) % 5) * 8 - (((c >> 3) & 1) ? 16 : 0); }

static void sprites_load(void)
{
	for (int i = 0; i < NSPR; i++) {
		Spr *s = &spr[i];
		u32 r = rnd();
		s->type = r % NTYPES; s->kind = (r >> 4) % 3; s->flip = (r >> 6) & 1; s->scale = (r >> 7) & 1;
		s->x = (s32)((r >> 8) % 320) << 16; s->y = (s32)(40 + (r >> 3) % 120) << 16;
		s->vx = ((s32)(r % 7) - 3) << 14; s->vy = 0;
		s->tint = 0xFFFFFFFF; s->timer = (s32)(r % 90);
	}
	for (int i = 0; i < NPAR + NBOMB; i++) par[i].life = 0;
	npar_live = 0; flash = 0; score = 0; hits = 0;
}

static void spawn(s32 x, s32 y, u32 col, int n)
{
	for (int i = 0; i < NPAR + NBOMB && n > 0; i++) {
		if (par[i].life > 0) continue;
		u32 r = rnd();
		par[i].x = x; par[i].y = y;
		par[i].vx = (s32)(r & 0x3FFFF) - 0x20000; par[i].vy = -(s32)((r >> 6) & 0x3FFFF);
		par[i].life = 20 + (r & 31); par[i].col = col;
		n--;
	}
}

static void sprites_logic(u32 t)
{
	s32 px = (160 + (s32)(fsin(t * 0.02f) * 120.0f)) << 16, py = 150 << 16;
	for (int i = 0; i < NSPR; i++) {
		Spr *s = &spr[i];
		switch (s->kind) {
		case 0:   /* walker: follows the ground, turns at the edges */
			s->x += s->vx;
			s->y = (ground_y(s->x >> 16) - 32) << 16;
			if ((s->x >> 16) < -16 || (s->x >> 16) > 320) { s->vx = -s->vx; s->flip ^= 1; }
			break;
		case 1:   /* hopper */
			s->vy += 0x6000; s->x += s->vx; s->y += s->vy;
			if ((s->y >> 16) > ground_y(s->x >> 16) - 32) { s->y = (ground_y(s->x >> 16) - 32) << 16; s->vy = -(0x40000 + (s32)(rnd() & 0x1FFFF)); }
			if ((s->x >> 16) < -16 || (s->x >> 16) > 320) s->vx = -s->vx;
			break;
		default:  /* flyer: a sine path */
			s->timer++;
			s->x += s->vx;
			s->y = (60 + (s32)(fsin(s->timer * 0.05f + i) * 30.0f)) << 16;
			if ((s->x >> 16) < -32) s->x = 336 << 16; else if ((s->x >> 16) > 336) s->x = -32 << 16;
			break;
		}
		/* player collision: score + particles + a tint flash */
		s32 dx = (s->x - px) >> 16, dy = (s->y - py) >> 16;
		if (dx > -24 && dx < 24 && dy > -24 && dy < 24) {
			if (s->timer >= 0) { score += 10; hits++; spawn(s->x + (16 << 16), s->y + (16 << 16), 0xFFE04000, 8); s->timer = -20; }
		}
		if (s->timer < 0) { s->timer++; s->tint = (s->timer & 2) ? 0xFF4040FF : 0xFFFFFFFF; }
		ck((u32)s->x ^ (u32)s->y);
	}
	if (t % 360 == 200) { spawn(160 << 16, 120 << 16, 0xFFFFA000, NBOMB); flash = 10; audio_trigger_sfx(t); }
	if ((t & 7) == 0) spawn((s32)(rnd() % 320) << 16, 200 << 16, 0x60A0FF00, 12);
	npar_live = 0;
	for (int i = 0; i < NPAR + NBOMB; i++) {
		Par *p = &par[i];
		if (p->life <= 0) continue;
		p->vy += 0x3000; p->x += p->vx; p->y += p->vy; p->life--;
		npar_live++;
	}
	ck(score); ck(npar_live);
}

static void draw_layer(int scroll, int alpha, int row0)
{
	/* bucket the visible cells by tile type, one TMEM load per type */
	static u8 cellx[8][400], celly[8][400];
	static u16 ncell[8];
	for (int k = 0; k < 8; k++) ncell[k] = 0;
	int sx = scroll >> 4, fx = scroll & 15;
	for (int cy = row0; cy < 15; cy++)
		for (int cx = 0; cx < 21; cx++) {
			u32 ty = tile_far(cx + sx + (alpha ? 1000 : 0), cy);
			if (alpha && ty < 3) continue;           /* holes in the near layer */
			cellx[ty][ncell[ty]] = cx; celly[ty][ncell[ty]] = cy; ncell[ty]++;
		}
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_COPY | (alpha ? OM_ALPHA_COMPARE : 0));
	for (int k = 0; k < 8; k++) {
		if (!ncell[k]) continue;
		rdp_sync_tile();
		rdp_load_tex16(tex(TEX_TILE0 + (k + (alpha ? 8 : 0)) * 512), 16, 16);
		for (int i = 0; i < ncell[k]; i++) {
			int x = cellx[k][i] * 16 - fx, y = celly[k][i] * 16 + (alpha ? 8 : 0);
			rdp_tex_rect(0, x, y, x + 16, y + 16, 0, 0, 4 << 10, 1 << 10, 1);
			g_work++;
		}
	}
}

static void sprites_tick(u32 t)
{
	sprites_logic(t);
	frame_begin(rgba16(40, 60, 120), 0);
	/* far layer: opaque copy mode (covers the screen), near layer: copy mode + alpha compare */
	draw_layer(t, 0, 0);
	draw_layer(t * 3, 1, 8);
	/* sprites: bucket by type */
	for (int k = 0; k < NTYPES; k++) nbucket[k] = 0;
	for (int i = 0; i < NSPR; i++) bucket[spr[i].type][nbucket[spr[i].type]++] = i;
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_1 | OM_BILERP01 | OM_RGB_DITHER_OFF | OM_A_DITHER_OFF | OM_ALPHA_COMPARE);
	CC cs = { CC_TEX0, CC_ZERO_B, CC_PRIM, CC_ZERO_D, AC_ZERO, AC_ZERO, AC_ZERO, AC_TEX0 };
	rdp_set_combine(rdp_cc(cs, cs));
	rdp_set_blend(0x00000080);
	for (int k = 0; k < NTYPES; k++) {
		if (!nbucket[k]) continue;
		rdp_sync_tile();
		rdp_load_tex16(tex(TEX_SPR0 + k * 2048), 32, 32);
		for (int j = 0; j < nbucket[k]; j++) {
			Spr *s = &spr[bucket[k][j]];
			int sz = s->scale ? 48 : 32, x = s->x >> 16, y = (s->y >> 16) - (sz - 32);
			int ds = (32 << 10) / sz;
			rdp_set_prim(s->tint);
			if (s->flip) rdp_tex_rect(0, x, y, x + sz, y + sz, 31 * 32 + 31, 0, -ds, ds, 0);
			else rdp_tex_rect(0, x, y, x + sz, y + sz, 0, 0, ds, ds, 0);
			g_work++;
		}
	}
	/* particles: blended 1-cycle rectangles, a prim colour each */
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_1 | OM_RGB_DITHER_OFF | OM_A_DITHER_OFF | OM_FORCE_BLEND | OM_IMAGE_READ | OM_BL(0, 0, 1, 0) | OM_BL2(0, 0, 1, 0));
	CC cp = { CC_ZERO_A, CC_ZERO_B, CC_ZERO_C, CC_PRIM, AC_ZERO, AC_ZERO, AC_ZERO, AC_PRIM };
	rdp_set_combine(rdp_cc(cp, cp));
	for (int i = 0; i < NPAR + NBOMB; i++) {
		Par *p = &par[i];
		if (p->life <= 0) continue;
		int x = p->x >> 16, y = p->y >> 16, sz = 2 + (p->life >> 4);
		rdp_set_prim(p->col | (u32)(p->life * 6 > 255 ? 255 : p->life * 6));
		rdp_fill_rect_cyc(x, y, x + sz, y + sz);
		g_work++;
	}
	/* menu panels (translucent) + text */
	rdp_set_prim(0x10183090);
	rdp_fill_rect_cyc(8, 16, 152, 116);
	rdp_set_prim(0x30101090);
	rdp_fill_rect_cyc(200, 150, 312, 230);
	if (flash) { rdp_set_prim(0xFFFFFF00 | (flash * 20)); rdp_fill_rect_cyc(0, 0, FB_W, FB_H); flash--; }
	mode_text();
	static const char *items[] = { "POTION", "ETHER", "BOMB", "KEY", "FEATHER", "SHELL", "STAR", "MUSHROOM", "COIN", "GEM", "SCROLL", "LAMP" };
	for (int i = 0; i < 12; i++) {
		char b[32], *p = b;
		*p++ = i == (int)((t >> 4) % 12) ? '>' : ' ';
		for (const char *q = items[i]; *q; q++) *p++ = *q;
		while (p - b < 12) *p++ = ' ';
		*p++ = 'X'; p = fmt_num(p, (t / 8 + i * 7) % 100, 2);
		*p++ = ' '; p = fmt_num(p, (score + i * 13) % 1000, 3);
		*p = 0;
		text(12, 20 + i * 8, b, i & 1 ? 0xFFFFFFFF : 0xC0E0FFFF);
	}
	text(204, 154, "SCORE", 0xFFFF80FF); text_num(240, 154, score, 6, 0xFFFFFFFF);
	text(204, 164, "HITS", 0xFFFF80FF); text_num(240, 164, hits, 4, 0xFFFFFFFF);
	text(204, 174, "PARTS", 0xFFFF80FF); text_num(240, 174, npar_live, 4, 0xFFFFFFFF);
	text(204, 184, "SPRITES", 0xFFFF80FF); text_num(252, 184, NSPR, 3, 0xFFFFFFFF);
	/* copy-mode icons along the bottom panel */
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_COPY | OM_ALPHA_COMPARE);
	for (int k = 0; k < 6; k++) {
		rdp_sync_tile();
		rdp_load_tex16(tex(TEX_TILE0 + (8 + k) * 512), 16, 16);
		rdp_tex_rect(0, 206 + k * 17, 204, 222 + k * 17, 220, 0, 0, 4 << 10, 1 << 10, 1);
	}
}

const Scene scene_sprites = { "SPRITES", 1, 6, 0, sprites_load, sprites_tick };
