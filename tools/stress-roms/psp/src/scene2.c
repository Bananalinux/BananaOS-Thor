/* pspstress - scene 2: 2D sprite battle (Patapon / Disgaea / Metal Slug XX pattern). Through-mode GE sprites:
 * a parallax far layer (CLUT8, VRAM), 6 tile rows + 4 ground rows from a CLUT4 tileset with a palette switch
 * per row, 160 units (shadow + body + head + weapon = 4 sprites) Y-sorted every frame and drawn with a CLUT
 * switch at each team change, 120 shots, overlay-driven particles, damage numbers; an animation frame is
 * block-transferred RAM->VRAM every frame and a "special attack" (+400 particles, flash, zoom) every 5 s.
 * ~1.5k sprites/frame. GPL-3.0, own code. */
#include "engine.h"

/* engine load per frame (calibrated on PPSSPP's emulated clock, see CALIBRATION.md) */
#define E_LZ_KB SCALE(64)
#define E_OBJ SCALE(4096)
#define E_SKEL SCALE(0)
#define E_RAYS SCALE(0)

#define MAXU 320
#define NU SCALE(160)
#define NSHOT SCALE(120)
#define MAXPART 1024
#define NACT SCALE(96)
#define UNITS_VRAM (VTEX_OFF)                /* 256x256 CLUT8 sheet, 64 KB */
#define BGFAR_VRAM (VTEX_OFF + 0x10000u)     /* 256x128 CLUT8, 32 KB */
#define TILES_VRAM (VTEX_OFF + 0x18000u)     /* 256x256 CLUT4, 32 KB */

typedef struct { s32 x, y, vx, hp, team, anim, target, cool; } Unit;
typedef struct { s32 x, y, vx, vy, life, team; } Shot;
typedef struct { s32 x, y, val, life; } Dmg;
static Unit un[MAXU];
static u16 order[MAXU];
static Shot shots[256];
static Particle parts[MAXPART];
static Dmg dmg[64];
static Actor act[256];
static u8 script[256];
static int special, camx;

void scene2_load(void) {
	res_gen_textures(1);
	g_rng = 0xB0B0B0B0u;
	for (int i = 0; i < NU; i++) {
		Unit *u = &un[i];
		u->team = i & 1;
		u->x = u->team ? 900 + rndi(700) : rndi(700);
		u->y = 150 + rndi(100);
		u->vx = u->team ? -1 : 1;
		u->hp = 60 + rndi(40); u->anim = rndi(64); u->target = -1; u->cool = rndi(60);
		order[i] = (u16)i;
	}
	memset(shots, 0, sizeof(shots));
	memset(parts, 0, sizeof(parts));
	memset(dmg, 0, sizeof(dmg));
	for (int i = 0; i < NACT; i++) {
		memset(&act[i], 0, sizeof(Actor));
		act[i].x = rndi(60000) - 30000; act[i].vx = rndi(64) - 32; act[i].vy = rndi(64) - 32; act[i].hp = 500;
	}
	for (int i = 0; i < 256; i++) script[i] = (u8)rndi(16);
	ovl_load(0); ovl_load(1);
	engine_init(0xE2E2E2E2u);
	g_rng = 0xB0B0B0B1u;
	special = 0; camx = 0;
}

static void spawn_dmg(int x, int y, int v) {
	for (int i = 0; i < 64; i++)
		if (dmg[i].life <= 0) { dmg[i].x = x; dmg[i].y = y; dmg[i].val = v; dmg[i].life = 40; return; }
}

static u32 update(int f) {
	u32 h = 0;
	/* target search (nearest enemy, O(n^2)), march, fire */
	for (int i = 0; i < NU; i++) {
		Unit *u = &un[i];
		int best = 1 << 30, bi = -1;
		for (int j = 0; j < NU; j++) {
			if (un[j].team == u->team) continue;
			int dx = un[j].x - u->x, dy = un[j].y - u->y;
			int d = (dx < 0 ? -dx : dx) + ((dy < 0 ? -dy : dy) << 1);
			if (d < best) { best = d; bi = j; }
		}
		u->target = bi;
		if (best > 140) u->x += u->vx;
		u->anim++;
		if (--u->cool <= 0 && bi >= 0 && best < 260) {
			u->cool = 40 + (i & 15);
			for (int s = 0; s < NSHOT; s++)
				if (shots[s].life <= 0) {
					shots[s].x = u->x << 4; shots[s].y = (u->y - 16) << 4;
					shots[s].vx = (un[bi].x - u->x) * 16 / 24; shots[s].vy = -24 + (un[bi].y - u->y);
					shots[s].life = 24; shots[s].team = u->team;
					break;
				}
		}
	}
	/* shots: gravity arc, hit test against units in a 64-px x-bucket */
	for (int s = 0; s < NSHOT; s++) {
		Shot *sh = &shots[s];
		if (sh->life <= 0) continue;
		sh->x += sh->vx; sh->y += sh->vy; sh->vy += 2; sh->life--;
		int sx = sh->x >> 4, sy = sh->y >> 4;
		for (int j = 0; j < NU; j++) {
			Unit *u = &un[j];
			if (u->team == sh->team) continue;
			int dx = u->x - sx; if (dx > 12 || dx < -12) continue;
			int dy = u->y - 12 - sy; if (dy > 16 || dy < -16) continue;
			int d = 3 + (s & 7);
			u->hp -= d; sh->life = 0;
			spawn_dmg(u->x, u->y - 36, d);
			if (u->hp <= 0) {                 /* respawn at the own side */
				u->hp = 80; u->x = u->team ? 1500 + rndi(100) : rndi(100);
				burst(parts, MAXPART, 12, (float)u->x, (float)(272 - u->y), 0.0f, 1);
			}
			break;
		}
	}
	/* insertion sort by y: nearly sorted every frame, as sprite games keep their draw order */
	for (int i = 1; i < NU; i++) {
		u16 k = order[i]; int y = un[k].y, j = i - 1;
		while (j >= 0 && un[order[j]].y > y) { order[j + 1] = order[j]; j--; }
		order[j + 1] = k;
	}
	for (int i = 0; i < NU; i++) h = fold(h, (u32)un[i].x ^ ((u32)un[i].hp << 16) ^ ((u32)order[i] << 24));
	for (int i = 0; i < 64; i++) if (dmg[i].life > 0) { dmg[i].life--; dmg[i].y--; }
	return h;
}

void scene2_frame(int f) {
	int slot = (f / 300) & 1;
	if (f % 300 == 0 && f) ovl_load(slot);
	g_state = fold(g_state, ovl_ai_in(slot)(act, NACT, script, 256, 24, (u32)f & 7));
	g_state = fold(g_state, update(f));
	if (f % 300 == 150) {
		burst(parts, MAXPART, SCALE(400), 400.0f + (float)rndi(800), 150.0f, 0.0f, 0);
		special = 60; sfx(3); sfx(5);
	}
	g_state = fold(g_state, ovl_part_in(slot)(parts, MAXPART, -8, 0));
	camx = 560 + (int)(500.0f * fsin((float)f * 0.004f));
	if (special) special--;
	{   /* engine work: streamed sprite data + visibility/sort of the battlefield objects (ortho camera) */
		mat4 vp; mat_ortho(&vp, (float)camx * 0.1f - 60.0f, (float)camx * 0.1f + 60.0f, -40.0f, 40.0f, -100.0f, 100.0f);
		g_state = fold(g_state, engine_lz(E_LZ_KB));
		g_state = fold(g_state, engine_cull_sort(&vp, E_OBJ, (float)camx * 0.1f, 0.0f));
	}
	int zoom = special > 0 ? 5 : 4;            /* 4/4 normal, 5/4 during the special attack */

	/* ---- uploads ---- */
	if (f == 0) {
		gfx_transfer((u32)tex_units, 128, 0, 0, VRAM_BASE + UNITS_VRAM, 128, 0, 0, 128, 256, 0);
		gfx_transfer((u32)tex_bgfar, 128, 0, 0, VRAM_BASE + BGFAR_VRAM, 128, 0, 0, 128, 128, 0);
		gfx_transfer((u32)tex_tiles, 64, 0, 0, VRAM_BASE + TILES_VRAM, 64, 0, 0, 64, 256, 0);
	}
	/* animation frame streamed into the sheet (64x64 CLUT8 at 192,192) every frame */
	gfx_transfer((u32)tex_anim[(f >> 2) & 7], 32, 0, 0, VRAM_BASE + UNITS_VRAM, 128, 96, 192, 32, 64, 0);

	gfx_clear(0xFF402010u, 1 | 2 | 4);
	sky_gradient(0xFF905020u, 0xFFD0B090u);
	gfx_mode2d();
	/* far layer */
	{
		SprV *v = frame_alloc(3 * 2 * sizeof(SprV));
		int ox = -((camx / 4) & 255);
		for (int i = 0; i < 3; i++) spr(&v[i * 2], ox + i * 256, 40, 256, 128, 0, 0, 256, 128, 0xFFFFFFFFu);
		gfx_clut(clut_bgfar, 256);
		gfx_tex(VRAM_BASE + BGFAR_VRAM, TF_T8, 8, 7, 256, 1);
		gfx_draw(P_SPRITES, VT_SPR, 6, v, 0);
	}
	/* tile rows: one palette per row (CLUT start offset), mid layer scrolls at 1/2 */
	gfx_clut(clut_tiles, 256);
	gfx_tex(VRAM_BASE + TILES_VRAM, TF_T4, 8, 8, 256, 0);
	for (int row = 0; row < 10; row++) {
		int ground = row >= 6;
		int sc = ground ? camx : camx / 2;
		int y = ground ? 208 + (row - 6) * 16 : 112 + row * 16;
		SprV *v = frame_alloc(32 * 2 * sizeof(SprV));
		int ox = -(sc & 15), t0 = sc >> 4;
		for (int i = 0; i < 31; i++) {
			int t = (t0 + i + row * 7) & 255;
			spr(&v[i * 2], ox + i * 16, y, 16, 16, (t & 15) * 16, ((t >> 4) & 15) * 16, 16, 16, 0xFFFFFFFFu);
		}
		ge(C_CLUTFORMAT, 3u | (0xFFu << 8) | ((u32)(ground ? 7 : row) << 16));
		gfx_draw(P_SPRITES, VT_SPR, 62, v, 0);
	}
	ge(C_CLUTFORMAT, 3u | (0xFFu << 8));
	/* unit shadows: one batch */
	{
		SprV *v = frame_alloc((u32)NU * 2 * sizeof(SprV));
		for (int i = 0; i < NU; i++) {
			Unit *u = &un[order[i]];
			spr(&v[i * 2], (u->x - camx) * zoom / 4 - 14, u->y - 4, 28, 8, 0, 0, 32, 32, 0x80000000u);
		}
		gfx_tex((u32)tex_part, TF_8888, 5, 5, 32, 1);
		gfx_draw(P_SPRITES, VT_SPR, NU * 2, v, 0);
	}
	/* units, Y-sorted; a CLUT reload each time the team changes between neighbours */
	gfx_tex(VRAM_BASE + UNITS_VRAM, TF_T8, 8, 8, 256, 0);
	{
		SprV *v = frame_alloc((u32)NU * 3 * 2 * sizeof(SprV));
		int n = 0, team = -1;
		SprV *batch = v;
		for (int i = 0; i < NU; i++) {
			Unit *u = &un[order[i]];
			if (u->team != team) {
				if (n) gfx_draw(P_SPRITES, VT_SPR, n * 2, batch, 0);
				batch += n * 2; n = 0; team = u->team;
				gfx_clut(clut_units[team], 256);
			}
			int sx = (u->x - camx) * zoom / 4, fr = (u->anim >> 3) & 3;
			int bob = (u->anim >> 2) & 1;
			int w = 32 * zoom / 4;
			spr(&batch[n * 2], sx - w / 2, u->y - w - bob, w, w, fr * 32, 0, 32, 32, 0xFFFFFFFFu); n++;
			spr(&batch[n * 2], sx - 8, u->y - w - 14 - bob, 16, 16, 128 + fr * 16, 32, 16, 16, 0xFFFFFFFFu); n++;
			spr(&batch[n * 2], sx + (u->team ? -18 : 6), u->y - w, 12, 24, 192 + ((u->anim >> 2) & 3) * 16, 192, 16, 32, 0xFFFFFFFFu); n++;
		}
		if (n) gfx_draw(P_SPRITES, VT_SPR, n * 2, batch, 0);
	}
	/* shots + particles: additive */
	{
		SprV *v = frame_alloc((u32)(NSHOT + MAXPART) * 2 * sizeof(SprV));
		int n = 0;
		for (int s = 0; s < NSHOT; s++)
			if (shots[s].life > 0) spr(&v[n++ * 2], ((shots[s].x >> 4) - camx) * zoom / 4 - 4, (shots[s].y >> 4) - 4, 8, 8, 0, 0, 32, 32, shots[s].team ? 0xFF4080FFu : 0xFFFF8040u);
		for (int i = 0; i < MAXPART; i++)
			if (parts[i].life > 0) {
				int x = (parts[i].x >> 8) - camx + (parts[i].z >> 6), y = 272 - (parts[i].y >> 8);
				u32 a = (u32)(parts[i].life > 63 ? 255 : parts[i].life * 4);
				spr(&v[n++ * 2], x - 6, y - 6, 12, 12, 0, 0, 32, 32, (a << 24) | 0x30A0FFu);
			}
		gfx_tex((u32)tex_part, TF_8888, 5, 5, 32, 1);
		gfx_blend(1, BF_SRCA, BF_FIX, BO_ADD, 0, 0xFFFFFF);
		if (n) gfx_draw(P_SPRITES, VT_SPR, n * 2, v, 0);
		if (special > 50) {               /* screen flash */
			ColV *fl = frame_alloc(2 * sizeof(ColV));
			fl[0].c = 0x60FFFFFFu; fl[0].x = 0; fl[0].y = 0; fl[0].z = 0;
			fl[1].c = 0x60FFFFFFu; fl[1].x = 480; fl[1].y = 272; fl[1].z = 0;
			ge(C_TEXENABLE, 0); gfx_draw(P_SPRITES, VT_COL, 2, fl, 0); ge(C_TEXENABLE, 1);
		}
		gfx_blend(1, BF_SRCA, BF_ISRCA, BO_ADD, 0, 0);
	}
	/* damage numbers (HUD font) */
	for (int i = 0; i < 64; i++)
		if (dmg[i].life > 0) {
			char t[4]; int v = dmg[i].val;
			t[0] = (char)('0' + (v / 10) % 10); t[1] = (char)('0' + v % 10); t[2] = 0;
			hud_text((dmg[i].x - camx) * zoom / 4 - 6, dmg[i].y, v >= 10 ? t : t + 1, 0xFF40FFFFu);
		}
	/* HUD: army strength bars + unit icons */
	int hp0 = 0, hp1 = 0;
	for (int i = 0; i < NU; i++) { if (un[i].team) hp1 += un[i].hp; else hp0 += un[i].hp; }
	hud_box(300, 2, 176, 10, 0x80000000u);
	hud_box(302, 4, hp0 * 86 / (NU * 50 + 1), 6, 0xFFE06030u);
	hud_box(390, 4, hp1 * 86 / (NU * 50 + 1), 6, 0xFF3060E0u);
	for (int i = 0; i < 40; i++) hud_box(4 + i * 12, 256, 10, 12, (un[i].team ? 0xC03060E0u : 0xC0E06030u));
}
