/* psxstress scene 2 - "sprites": 2D action in the Castlevania: SotN / Metal Slug mould, 60 fps.
   Two tile layers drawn as sprites (32x32 far, 16x16 near, scrolling), ~400 sprites (enemies with palette
   variants and hit flashes, player shots, enemy shots, particles as rotated quads, pickups, bats run by the
   overlay AI), additive and 50 % semi-transparency, a big burst every 3 s, and per-frame VRAM uploads by DMA:
   the player's animation frame, an animated water tile and palette cycling. GPL-3.0. */
#include "stress.h"

#define NEN L(36, 90)
#define NSHOT L(150, 400)
#define NESHOT L(32, 96)
#define NPART L(150, 420)
#define NPICK 32
#define NBAT L(48, 128)
#define MAPW 64
#define MAPH 15
#define TP_A TPAGE(640, 0, 0, 0)
#define TP_ADD TPAGE(640, 0, 1, 0)
#define TP_B TPAGE(704, 0, 0, 0)

struct ent { s32 x, y, vx, vy; s16 hp, state, timer, kind; };
struct shot { s32 x, y, vx, vy; s16 life, kind; };
struct ptl { s32 x, y, vx, vy; s16 life, ang, spin, kind; };

static u8 map[MAPH][MAPW];
static struct ent pl, en[90];
static struct shot sh[400], es[96];
static struct ptl pt[420];
static struct ent pk[NPICK];
static struct agent bats[128];
static int npt;
static s32 cam_x;
static u32 score, st_hash;
static u8 sheet[8][64 * 32] __attribute__((aligned(4)));     /* player animation: 8 frames 64x64 4bpp */
static u8 water[32 * 16] __attribute__((aligned(4)));        /* 32x32 4bpp animated tile */
static u16 pal_water[16] __attribute__((aligned(4))), pal_fire[16] __attribute__((aligned(4)));
static u16 pal_var[16][16] __attribute__((aligned(4)));
static u8 grid_n[16], grid_i[16][32];                         /* enemies binned by 32-pixel screen column */

static const struct tilespec sprite_tiles[16] = {
	{ T_BRICK, 0, C555(30, 25, 40), C555(110, 90, 120) },
	{ T_WINDOWS, 4, C555(20, 20, 40), C555(240, 200, 90) },
	{ T_NOISE, 0, C555(30, 40, 50), C555(90, 110, 120) },
	{ T_WATER, 0, C555(10, 30, 90), C555(120, 200, 255) },
	{ T_CHAR, 0, C555(60, 20, 20), C555(250, 200, 160) },
	{ T_CHAR, 2, C555(60, 20, 20), C555(250, 200, 160) },
	{ T_CHAR, 4, C555(60, 20, 20), C555(250, 200, 160) },
	{ T_CHAR, 6, C555(60, 20, 20), C555(250, 200, 160) },
	{ T_BRICK, 0, C555(60, 50, 40), C555(200, 180, 150) },
	{ T_NOISE, 0, C555(50, 40, 30), C555(140, 110, 80) },
	{ T_CHECKER, 0, C555(40, 40, 60), C555(170, 170, 200) },
	{ T_STRIPE, 0, C555(80, 80, 80), C555(230, 230, 230) },
	{ T_RADIAL, 0, C555(140, 30, 0), C555(255, 250, 180) },
	{ T_RADIAL, 0, C555(10, 30, 160), C555(200, 240, 255) },
	{ T_SMOKE, 0, C555(30, 30, 30), C555(160, 160, 160) },
	{ T_PAINT, 0, C555(20, 120, 40), C555(200, 255, 160) },
};

static void put4(u8 *b, int x, int y, u32 v)
{
	u8 *p = &b[y * 32 + (x >> 1)];
	if (x & 1) *p = (*p & 0x0F) | (v << 4); else *p = (*p & 0xF0) | v;
}

static void make_sheet(void)
{
	for (int fr = 0; fr < 8; fr++) {
		u8 *b = sheet[fr];
		memset(b, 0, sizeof sheet[0]);
		s32 sw = (isin(fr * 512) * 9) >> 12, arm = (icos(fr * 512) * 6) >> 12;
		for (int y = 0; y < 64; y++)
			for (int x = 0; x < 64; x++) {
				int dx = x - 32, dy = y - 32, v = 0;
				if (dx * dx + (dy + 22) * (dy + 22) < 49) v = 13;                         /* head */
				else if (dx > -7 && dx < 7 && dy > -15 && dy < 6) v = 6 + ((y >> 2) & 3); /* body + cape */
				else if (dy >= -12 && dy < 6 && dx >= -15 + arm - 4 && dx < -15 + arm + 4 && dx < -6) v = 9;
				else if (dy >= -14 && dy < -8 && dx > 6 && dx < 24) v = 15;              /* sword arm */
				else if (dy >= 6 && dy < 30 && ((dx > -7 + sw && dx < -1 + sw) || (dx > 1 - sw && dx < 7 - sw))) v = 4;
				if (v) put4(b, x, y, v);
			}
	}
}

static int solid(s32 px, s32 py)
{
	int cx = (px >> 4) & (MAPW - 1), cy = py >> 4;
	if (cy < 0) return 0;
	if (cy >= MAPH) return 1;
	return map[cy][cx] != 0;
}

static void sprites_load(void)
{
	tex_build(sprite_tiles, 640, 640, 480);
	make_sheet();
	for (int y = 0; y < MAPH; y++)
		for (int x = 0; x < MAPW; x++) {
			int t = 0;
			if (y >= 13) t = 1 + (x & 3);                                   /* floor */
			else if (y == 9 && (x % 12) < 6) t = 9 + (x & 1);                /* platforms */
			else if (y == 5 && (x % 16) > 8) t = 9;
			else if ((x % 20) == 3 && y > 5) t = 5 + (y & 3);                /* pillars */
			else if (y == 12 && (x % 9) == 0) t = 13;                        /* spikes */
			else if (y < 3 || ((x % 8) < 2 && y < 8)) t = 1 + ((x + y) & 3);  /* ceiling + arches */
			map[y][x] = t;
		}
	for (int k = 0; k < 16; k++)                                            /* enemy palette variants */
		for (int i = 0; i < 16; i++) {
			u16 c = tex_clut_row(4)[i];
			u32 r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
			u32 rr = k & 1 ? g : r, gg = k & 2 ? b : g, bb = k & 4 ? r : b;
			if (k & 8) { rr = (rr + 31) / 2; gg = (gg + 31) / 2; bb = (bb + 31) / 2; }
			pal_var[k][i] = i ? (0x8000 | rr | gg << 5 | bb << 10) : 0;
		}
	for (int i = 1; i < 16; i++) pal_var[15][i] = 0xFFFF;                   /* hit flash: white */
	load_image(656, 480, 16, 16, pal_var);
	memcpy(pal_water, tex_clut_row(3), 32);
	memcpy(pal_fire, tex_clut_row(12), 32);
	pl.x = 80 << 8; pl.y = 150 << 8; pl.vx = pl.vy = 0; pl.timer = 0;
	for (int i = 0; i < NEN; i++) {
		en[i].x = (120 + i * 37) << 8; en[i].y = (rnd() % 100) << 8;
		en[i].vx = (rnd() & 1) ? 160 : -160; en[i].vy = 0; en[i].hp = 3; en[i].state = 0;
		en[i].timer = rnd() & 63; en[i].kind = i & 15;
	}
	for (int i = 0; i < NSHOT; i++) sh[i].life = 0;
	for (int i = 0; i < NESHOT; i++) es[i].life = 0;
	for (int i = 0; i < NPICK; i++) { pk[i].x = (rnd() % 600) << 8; pk[i].y = (40 + rnd() % 150) << 8; pk[i].timer = rnd() & 63; }
	for (int i = 0; i < NBAT; i++) {
		bats[i].x = (rnd() % 320) << 8; bats[i].y = (rnd() % 120) << 8;
		bats[i].vx = bats[i].vy = bats[i].tx = bats[i].ty = 0; bats[i].kind = i; bats[i].timer = 0;
	}
	npt = 0; cam_x = 0; score = 0;
}

static void spawn_p(s32 x, s32 y, int kind)
{
	if (npt >= NPART) return;
	struct ptl *p = &pt[npt++];
	p->x = x; p->y = y;
	p->vx = (s32)(rnd() % 801) - 400; p->vy = -(s32)(rnd() % 600) - 100;
	p->life = 30 + (rnd() & 31); p->ang = rnd() & 4095; p->spin = (s32)(rnd() % 201) - 100; p->kind = kind;
}

static void update(u32 f)
{
	cam_x += 1;
	/* player: run, jump on a timer, gravity + map collision, fire at the nearest enemy */
	s32 target_x = (cam_x + 90) << 8;
	pl.vx = (target_x - pl.x) >> 4;
	if (solid(pl.x >> 8, (pl.y >> 8) + 1) && (f % 70) == 0) pl.vy = -1100;
	pl.vy += 60;
	pl.y += pl.vy;
	pl.x += pl.vx;
	while (solid(pl.x >> 8, pl.y >> 8) && pl.y > 0) { pl.y -= 256; pl.vy = 0; }
	if ((f & 1) == 0) {
		s32 best = 0x7FFFFFFF, bx = pl.x + (100 << 8), by = pl.y;
		for (int i = 0; i < NEN; i++) {
			s32 d = (en[i].x - pl.x) >> 8;
			if (d > 0 && d < best) { best = d; bx = en[i].x; by = en[i].y; }
		}
		for (int k = 0; k < 4; k++)
			for (int i = 0; i < NSHOT; i++)
				if (!sh[i].life) {
					s32 dx = (bx - pl.x) >> 8, dy = ((by - pl.y) >> 8) + (k - 2) * 10;
					s32 len = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) + 1;
					sh[i].x = pl.x + (12 << 8); sh[i].y = pl.y - (8 << 8);
					sh[i].vx = dx * 1400 / len; sh[i].vy = dy * 1400 / len;
					sh[i].life = 70; sh[i].kind = k & 1;
					break;
				}
	}
	/* enemies: line of sight to the player through the tile map (DDA-style walk), then a
	   patrol / hop / shoot state machine */
	for (int i = 0; i < NEN; i++) {
		struct ent *e = &en[i];
		s32 x0 = e->x >> 8, y0 = (e->y >> 8) - 24, dx = (pl.x >> 8) - x0, dy = ((pl.y >> 8) - 24) - y0;
		int steps = ((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy)) >> 3, seen = 1;
		if (steps > 40) steps = 40;
		for (int k = 1; k < steps; k++)
			if (solid(x0 + dx * k / steps, y0 + dy * k / steps)) { seen = 0; break; }
		if (seen && e->state == 0 && e->timer > 60) e->timer = 90;
	}
	for (int c = 0; c < 16; c++) grid_n[c] = 0;
	for (int i = 0; i < NEN; i++) {
		struct ent *e = &en[i];
		e->timer++;
		switch (e->state) {
		case 0:                                                     /* patrol */
			if (solid((e->x >> 8) + (e->vx > 0 ? 10 : -10), (e->y >> 8) - 4)) e->vx = -e->vx;
			if (e->timer > 90) { e->state = 1; e->timer = 0; e->vy = -900; }
			break;
		case 1:                                                     /* hop */
			if (e->vy == 0 && e->timer > 10) { e->state = 2; e->timer = 0; }
			break;
		default:                                                    /* shoot */
			if (e->timer == 20)
				for (int k = 0; k < NESHOT; k++)
					if (!es[k].life) {
						es[k].x = e->x; es[k].y = e->y - (16 << 8);
						es[k].vx = pl.x > e->x ? 500 : -500; es[k].vy = (pl.y - e->y) >> 7;
						es[k].life = 120; es[k].kind = 0;
						break;
					}
			if (e->timer > 40) { e->state = 0; e->timer = 0; }
			break;
		}
		e->vy += 50;
		e->x += e->vx; e->y += e->vy;
		if (solid(e->x >> 8, e->y >> 8)) { e->y = ((e->y >> 12) << 12) - 256; e->vy = 0; }
		if (e->y > (230 << 8)) { e->y = 230 << 8; e->vy = 0; }
		s32 sx = (e->x >> 8) - cam_x;
		if (sx < -32) { e->x = (cam_x + 340 + (rnd() & 63)) << 8; e->y = 20 << 8; e->hp = 3; }
		if (sx >= 0 && sx < 512) {
			int c = sx >> 5;
			if (grid_n[c] < 32) grid_i[c][grid_n[c]++] = i;
		}
	}
	/* player shots vs enemies through the column grid */
	for (int i = 0; i < NSHOT; i++) {
		struct shot *s = &sh[i];
		if (!s->life) continue;
		s->life--;
		s->x += s->vx; s->y += s->vy;
		s32 sx = (s->x >> 8) - cam_x, sy = s->y >> 8;
		if (sx < 0 || sx >= 512 || sy < 0 || sy > 240 || solid(s->x >> 8, sy)) { s->life = 0; continue; }
		int c = sx >> 5;
		for (int k = 0; k < grid_n[c]; k++) {
			struct ent *e = &en[grid_i[c][k]];
			s32 dx = (e->x - s->x) >> 8, dy = ((e->y - s->y) >> 8) - 20;
			if (dx > -14 && dx < 14 && dy > -22 && dy < 22) {
				s->life = 0;
				e->hp--;
				e->kind |= 0x100;                                   /* flash next frame */
				for (int q = 0; q < 4; q++) spawn_p(s->x, s->y, 0);
				if (e->hp <= 0) {
					score += 100;
					for (int q = 0; q < 12; q++) spawn_p(e->x, e->y - (20 << 8), 1);
					e->x = (cam_x + 340 + (rnd() & 127)) << 8; e->y = 10 << 8; e->hp = 3;
				}
				break;
			}
		}
	}
	for (int i = 0; i < NESHOT; i++) {
		struct shot *s = &es[i];
		if (!s->life) continue;
		s->life--; s->x += s->vx; s->y += s->vy;
		s32 dx = (s->x - pl.x) >> 8, dy = ((s->y - pl.y) >> 8) + 20;
		if (dx > -10 && dx < 10 && dy > -20 && dy < 20) { s->life = 0; score = score > 10 ? score - 10 : 0; }
	}
	for (int q = 0; q < 3; q++) spawn_p((cam_x + 40 + q * 120) << 8, 200 << 8, 0);   /* torches: embers */
	if (f % 180 == 90)                                              /* burst: a big explosion */
		for (int q = 0; q < L(80, 240); q++) spawn_p((cam_x + 200) << 8, 120 << 8, q & 1);
	int o = 0;
	for (int i = 0; i < npt; i++) {
		struct ptl *p = &pt[i];
		if (--p->life <= 0) continue;
		p->vy += 30; p->x += p->vx; p->y += p->vy; p->ang += p->spin;
		pt[o++] = *p;
	}
	npt = o;
	for (int i = 0; i < NPICK; i++) {
		pk[i].timer++;
		if (((pk[i].x >> 8) - cam_x) < -16) pk[i].x = (cam_x + 330 + (rnd() & 255)) << 8;
	}
	ovl->update(bats, NBAT, f, 320, 120);
}

static void draw(u32 f)
{
	u32 *p;
	s32 ox = cam_x;
	/* far layer: 16x16 sprites (a castle wall, windows, water), half-speed scroll */
	s32 fx = (ox >> 1) & 15, fc = ox >> 5;
	for (int ty = 0; ty < 15; ty++)
		for (int tx = 0; tx < 21; tx++) {
			if (!(p = prim(1000, 3))) return;
			int cx = fc + tx, t = ((cx >> 1) * 7 + (ty >> 1) * 3) & 3;
			if (ty >= 12) t = 3;
			u32 tu = (t & 3) * 64 + ((cx & 3) << 4), tv = (ty & 3) << 4;
			p[1] = 0x7C808080u; p[2] = XY(tx * 16 - fx, ty * 16);
			p[3] = ((u32)CLUT(640, 480 + t) << 16) | (tv << 8) | tu;
		}
	add_tpage(1000, TP_A);
	/* fog band, 50 % semi-transparent quads */
	for (int k = 0; k < 10; k++) {
		if (!(p = prim(950, 9))) return;
		s32 x = k * 40 - ((f >> 1) % 40), y = 150 + ((isin(f * 20 + k * 400) * 6) >> 12);
		u32 tu = 128, tv = 192, clut = CLUT(640, 480 + 14);
		p[1] = 0x2E606060u; p[2] = XY(x, y); p[3] = (clut << 16) | (tv << 8) | tu;
		p[4] = XY(x + 64, y); p[5] = ((u32)TPAGE(640, 0, 0, 0) << 16) | (tv << 8) | (tu + 63);
		p[6] = XY(x, y + 40); p[7] = ((tv + 63) << 8) | tu;
		p[8] = XY(x + 64, y + 40); p[9] = ((tv + 63) << 8) | (tu + 63);
	}
	/* near layer: 16x16 sprites from the tile map */
	s32 nx = ox & 15, c0 = ox >> 4;
	for (int ty = 0; ty < MAPH; ty++)
		for (int tx = 0; tx < 21; tx++) {
			int t = map[ty][(c0 + tx) & (MAPW - 1)];
			if (!t) continue;
			if (!(p = prim(900, 3))) return;
			int big = 8 + (t >> 2);
			if (big > 11) big = 11;
			u32 tu = (big & 3) * 64 + ((t & 3) << 4), tv = 128 + ((t >> 2) & 3) * 16;
			p[1] = 0x7C808080u; p[2] = XY(tx * 16 - nx, ty * 16 + 15);
			p[3] = ((u32)CLUT(640, 480 + big) << 16) | (tv << 8) | tu;
		}
	add_tpage(900, TP_A);
	/* enemies (32x48, per-enemy palette, flash), sorted into buckets by y */
	for (int i = 0; i < NEN; i++) {
		struct ent *e = &en[i];
		s32 x = (e->x >> 8) - ox - 16, y = (e->y >> 8) - 48;
		if (x < -32 || x > 320 || y < -48 || y > 240) continue;
		int z = 500 - (y >> 1);
		if (!(p = prim(z, 4))) return;
		int pose = 4 + ((f >> 3) + i) % 4;
		u32 tu = (pose & 3) * 64 + 16, tv = 64 + 8;
		int pal = (e->kind & 0x100) ? 15 : (e->kind & 15);
		e->kind &= ~0x100;
		p[1] = 0x64808080u; p[2] = XY(x, y);
		p[3] = ((u32)CLUT(656, 480 + pal) << 16) | (tv << 8) | tu; p[4] = XY(32, 48);
	}
	add_tpage(501, TP_A);
	/* pickups 16x16 bobbing, bats (overlay AI) 16x16 */
	for (int i = 0; i < NPICK; i++) {
		s32 x = (pk[i].x >> 8) - ox, y = (pk[i].y >> 8) + ((isin(pk[i].timer * 64) * 4) >> 12);
		if (x < -16 || x > 320) continue;
		if (!(p = prim(260, 3))) return;
		p[1] = 0x7C808080u; p[2] = XY(x, y); p[3] = ((u32)CLUT(640, 495) << 16) | (192 << 8) | (192 + ((f >> 2) & 3) * 16);
	}
	for (int i = 0; i < NBAT; i++) {
		if (!(p = prim(255, 3))) return;
		p[1] = 0x7C505070u; p[2] = XY(bats[i].x >> 8, bats[i].y >> 8);
		p[3] = ((u32)CLUT(640, 486) << 16) | (64 << 8) | (128 + 24 + ((f >> 2) & 1) * 8);
	}
	add_tpage(261, TP_A);
	/* player: textured quad from the animation slot (page B), mirrored by UVs */
	{
		s32 x = (pl.x >> 8) - ox - 32, y = (pl.y >> 8) - 60;
		if ((p = prim(200, 9))) {
			u32 clut = CLUT(640, 484);
			p[1] = 0x2C808080u; p[2] = XY(x, y); p[3] = (clut << 16) | (0 << 8) | 63;
			p[4] = XY(x + 64, y); p[5] = ((u32)TP_B << 16) | (0 << 8) | 0;
			p[6] = XY(x, y + 64); p[7] = (63 << 8) | 63;
			p[8] = XY(x + 64, y + 64); p[9] = (63 << 8) | 0;
		}
	}
	/* additive: shots (8x8 sprites), enemy shots, particles (rotated quads) */
	for (int i = 0; i < NSHOT; i++) {
		if (!sh[i].life) continue;
		if (!(p = prim(150, 3))) return;
		p[1] = 0x76808080u;                                          /* SPRT 8x8, semi */
		p[2] = XY((sh[i].x >> 8) - ox - 4, (sh[i].y >> 8) - 4);
		p[3] = ((u32)CLUT(640, 480 + 12 + sh[i].kind) << 16) | ((128 + 28) << 8) | (sh[i].kind ? 64 + 28 : 28);
	}
	for (int i = 0; i < NESHOT; i++) {
		if (!es[i].life) continue;
		if (!(p = prim(150, 3))) return;
		p[1] = 0x76A04040u;
		p[2] = XY((es[i].x >> 8) - ox - 4, (es[i].y >> 8) - 4);
		p[3] = ((u32)CLUT(640, 492) << 16) | ((128 + 28) << 8) | 28;
	}
	add_tpage(150, TP_ADD);
	for (int i = 0; i < npt; i++) {
		struct ptl *q = &pt[i];
		if (!(p = prim(140, 9))) return;
		s32 x = (q->x >> 8) - ox, y = q->y >> 8, r = q->kind ? 10 : 6;
		s32 c = (icos(q->ang) * r) >> 12, s = (isin(q->ang) * r) >> 12;
		u32 tile = q->kind ? 12 : 14, tu = (tile & 3) * 64, tv = (tile >> 2) * 64, lum = q->life * 4 > 128 ? 128 : q->life * 4;
		p[1] = 0x2E000000u | RGB(lum, lum, lum);
		p[2] = XY(x - c + s, y - s - c); p[3] = ((u32)CLUT(640, 480 + tile) << 16) | (tv << 8) | tu;
		p[4] = XY(x + c + s, y + s - c); p[5] = ((u32)TP_ADD << 16) | (tv << 8) | (tu + 63);
		p[6] = XY(x - c - s, y - s + c); p[7] = ((tv + 63) << 8) | tu;
		p[8] = XY(x + c - s, y + s + c); p[9] = ((tv + 63) << 8) | (tu + 63);
	}
	/* score bar */
	if ((p = prim(1, 3))) {
		p[1] = 0x62202060u; p[2] = XY(8, 222); p[3] = XY(8 + (score / 100) % 300, 6);   /* TILE, semi */
	}
	text(240, 8, "SCORE", RGB(128, 128, 128));
	text_num(276, 8, score % 100000, 5, RGB(128, 128, 128));
}

static void uploads(u32 f)
{
	/* the player's frame, every frame (SotN-style animation upload) */
	queue_image(704, 0, 16, 64, sheet[(f >> 2) & 7]);
	/* animated water tile (CPU-generated) every 4 frames */
	if ((f & 3) == 0) {
		for (int y = 0; y < 32; y++)
			for (int x = 0; x < 32; x += 2) {
				u32 a = 6 + ((isin(x * 128 + f * 40 + y * 64) * 5) >> 12), b = 6 + ((isin((x + 1) * 128 + f * 40 + y * 64) * 5) >> 12);
				water[y * 16 + x / 2] = a | b << 4;
			}
		queue_image(640 + 48, 0, 8, 32, water);          /* tile 3 = page (192,0) */
	}
	/* palette cycling: water + fire, every frame */
	u16 t = pal_water[1];
	for (int i = 1; i < 15; i++) pal_water[i] = pal_water[i + 1];
	pal_water[15] = t;
	queue_image(640, 483, 16, 1, pal_water);
	t = pal_fire[15];
	for (int i = 15; i > 1; i--) pal_fire[i] = pal_fire[i - 1];
	pal_fire[1] = t;
	queue_image(640, 492, 16, 1, pal_fire);
}

static void sprites_frame(u32 f)
{
	lz_run(L(1024, 4096));                                            /* next area's data streaming in */
	update(f);
	draw(f);
	uploads(f);
	u32 h = hmix(f, pl.x ^ pl.y << 8);
	for (int i = 0; i < NEN; i++) h = hmix(h, en[i].x ^ (en[i].y << 10) ^ en[i].hp);
	for (int i = 0; i < NBAT; i++) h = hmix(h, bats[i].x ^ bats[i].y);
	st_hash = hmix(hmix(h, npt), score);
}

static u32 sprites_hash(void) { return st_hash; }

const struct scene scene_sprites = { "sprites", 1, sprites_load, sprites_frame, sprites_hash };
