/* psxstress - procedural textures (scene load spikes: CPU generation + VRAM DMA). Own art, GPL-3.0. */
#include "tex.h"
#include "gfx.h"

u8 tex_page[256 * 256 / 2] __attribute__((aligned(4)));
static u16 tex_clut[16][16] __attribute__((aligned(4)));

static inline void set4(int x, int y, u32 v)
{
	u8 *b = &tex_page[(y * 256 + x) >> 1];
	if (x & 1) *b = (*b & 0x0F) | (v << 4);
	else *b = (*b & 0xF0) | v;
}

static u16 lerp555(u16 a, u16 b, int t, int n)
{
	int r = (a & 31) + (((b & 31) - (a & 31)) * t) / n;
	int g = ((a >> 5) & 31) + ((((b >> 5) & 31) - ((a >> 5) & 31)) * t) / n;
	int bl = ((a >> 10) & 31) + ((((b >> 10) & 31) - ((a >> 10) & 31)) * t) / n;
	return 0x8000 | r | (g << 5) | (bl << 10);
}

static int transparent_kind(int k) { return k == T_TREE || k == T_MOUNT || k == T_RADIAL || k == T_CHAR || k == T_SMOKE; }

static void gen_tile(int tile, const struct tilespec *s)
{
	int ox = (tile & 3) * 64, oy = (tile >> 2) * 64;
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 64; x++) {
			u32 n = rnd();
			int v = 1 + (n & 3);
			int dx = x - 32, dy = y - 32, d2 = dx * dx + dy * dy;
			switch (s->kind) {
			case T_NOISE: v = 2 + (n & 7) + ((n >> 8) % 3 == 0 ? 4 : 0); break;
			case T_LINE: v = 2 + (n & 3) + ((x >= 29 && x < 35 && (y & 31) < 20) ? 10 : 0); break;
			case T_STRIPE: v = ((x + y) & 16) ? 14 : 3; v += n & 1; break;
			case T_PAINT: v = 4 + (y >> 3) + ((x == 0 || y == 0) ? -3 : 0) + ((n & 15) == 0); break;
			case T_WINDOWS: v = ((x & 15) > 3 && (y & 15) > 4) ? (((x >> 4) + (y >> 4) * 3 + s->param) % 5 == 0 ? 15 : 11) : 3 + (n & 1); break;
			case T_TIRE: v = d2 < 100 ? 12 : d2 < 400 ? 2 + (n & 1) : d2 < 900 ? 5 + ((x ^ y) & 2) : 1; break;
			case T_TREE: v = (y > 50 && dx > -4 && dx < 4) ? 3 : (y < 52 && (dx < 0 ? -dx : dx) * 2 < y + 2 - (y & 7)) ? 6 + (n & 7) : 0; break;
			case T_MOUNT: { int h = 20 + ((isin(x * 160 + s->param * 512) * 14) >> 12) + ((isin(x * 400) * 5) >> 12);
				v = y < h ? 0 : y < h + 6 ? 14 : 4 + ((y - h) >> 3) + (n & 1); break; }
			case T_RADIAL: v = d2 >= 961 ? 0 : 15 - d2 / 66; if (v < 1) v = 1; if (d2 >= 961) v = 0; break;
			case T_BRICK: v = ((y & 7) == 0 || ((x + ((y >> 3) & 1) * 8) & 15) == 0) ? 2 : 6 + (n & 3); break;
			case T_CHECKER: v = (((x >> 3) ^ (y >> 3)) & 1) ? 12 + (n & 1) : 4 + (n & 1); break;
			case T_WATER: v = 6 + ((isin(x * 128 + y * 64) * 4) >> 12) + ((isin(y * 300) * 2) >> 12); break;
			case T_CHAR: { /* a small humanoid on a transparent background, pose by param */
				int body = dx > -9 && dx < 9 && dy > -14 && dy < 10;
				int head = dx * dx + (dy + 22) * (dy + 22) < 64;
				int sw = ((isin(s->param * 512) * 8) >> 12);
				int legs = dy >= 10 && dy < 30 && ((dx > -8 + sw && dx < -2 + sw) || (dx > 2 - sw && dx < 8 - sw));
				int arms = dy > -12 && dy < 6 && (dx == -11 || dx == -10 || dx == 10 || dx == 11);
				v = head ? 13 : body ? 6 + (y >> 4) + (n & 1) : legs ? 4 : arms ? 9 : 0; break; }
			case T_SMOKE: v = d2 < 900 ? 1 + ((900 - d2) >> 6) + (n & 1) : 0; if (v > 15) v = 15; break;
			}
			if (v < 0) v = 0;
			if (v > 15) v = 15;
			if (!v && !transparent_kind(s->kind)) v = 1;
			set4(ox + x, oy + y, v);
		}
	for (int i = 0; i < 16; i++) tex_clut[tile][i] = lerp555(s->c0, s->c1, i, 15);
	if (transparent_kind(s->kind)) tex_clut[tile][0] = 0;
}

void tex_build(const struct tilespec spec[16], int page_x, int clut_x, int clut_y)
{
	for (int t = 0; t < 16; t++) gen_tile(t, &spec[t]);
	load_image(page_x, 0, 64, 256, tex_page);
	load_image(clut_x, clut_y, 16, 16, tex_clut);
}

/* palettes can be changed per frame (palette cycling/flashes): returns the CLUT row of a tile */
u16 *tex_clut_row(int tile) { return tex_clut[tile]; }
