/* psxstress - GPU: init, double buffer, OT DMA, uploads, HUD font. Own code, GPL-3.0. */
#include "gfx.h"
#include "data.h"

static u32 ot_buf[2][OT_LEN];
static u32 prim_buf[2][PRIM_WORDS];
u32 *g_ot, *g_pp, *g_pend;
u32 g_prims;
int g_cur;
static u32 t_vb;            /* hblank count (timer 1) at the last vblank */

struct upload { s16 x, y, w, h; const void *src; };
static struct upload upq[32];
static int upn;

static void gp0_wait(void) { while (!(GPUSTAT & (1u << 26))); }
static void gp1(u32 v) { GP1 = v; }

void draw_sync(void)
{
	while (DMA_CHCR(2) & (1u << 24));
	gp0_wait();
}

static void set_draw_area(int buf)
{
	int y0 = buf * 256;
	gp0_wait();
	GP0 = 0xE1000000u | (1u << 9) | (1u << 10);           /* dither on, drawing to the display area allowed */
	GP0 = 0xE3000000u | (y0 << 10);
	GP0 = 0xE4000000u | (SCR_W - 1) | ((y0 + SCR_H - 1) << 10);
	GP0 = 0xE5000000u | ((u32)y0 << 11);
	GP0 = 0xE2000000u;                                   /* no texture window */
	GP0 = 0xE6000000u;                                   /* no mask */
}

void gpu_init(void)
{
	DPCR |= 0x08080800u;      /* DMA 2 (GPU), 4 (SPU), 6 (OTC) on */
	DICR = 0;
	I_MASK = 0;
	gp1(0x00000000u);         /* reset */
	gp1(0x08000001u);         /* 320x240, NTSC, 15 bit, no interlace */
	gp1(0x06C60260u);         /* horizontal display range 0x260..0xC60 */
	gp1(0x07040010u);         /* vertical range 16..256 */
	gp1(0x05000000u);         /* display start (0,0) */
	gp1(0x04000002u);         /* DMA direction CPU->GP0 */
	T_MODE(1) = 0x0100;       /* timer 1 counts hblanks, free running */
	vram_fill(0, 0, 1024, 511, 0);
	draw_sync();
	gp1(0x03000000u);         /* display on */
	g_cur = 0;
	set_draw_area(0);
	I_STAT = ~1u;
	while (!(I_STAT & 1));
	I_STAT = ~1u;
	t_vb = T_COUNT(1) & 0xFFFF;
}

void gpu_frame_begin(void)
{
	u32 *ot = ot_buf[g_cur];
	DMA_MADR(6) = (u32)&ot[OT_LEN - 1];
	DMA_BCR(6) = OT_LEN;
	DMA_CHCR(6) = 0x11000002u;
	while (DMA_CHCR(6) & (1u << 24));
	g_ot = ot;
	g_pp = prim_buf[g_cur];
	g_pend = prim_buf[g_cur] + PRIM_WORDS;
	g_prims = 0;
}

static void dma_image(int x, int y, int w, int h, const void *src)
{
	u32 words = ((u32)w * h + 1) / 2;
	const u32 *s = src;
	gp0_wait();
	GP0 = 0x01000000u;                       /* clear the texture cache */
	GP0 = 0xA0000000u;
	GP0 = XY(x, y);
	GP0 = XY(w, h);
	u32 blocks = words / 16;
	if (blocks) {
		GP1 = 0x04000002u;
		DMA_MADR(2) = (u32)s;
		DMA_BCR(2) = (blocks << 16) | 16;
		DMA_CHCR(2) = 0x01000201u;
		while (DMA_CHCR(2) & (1u << 24));
		s += blocks * 16;
		words -= blocks * 16;
	}
	if (words) {                              /* the tail (and small uploads like a CLUT): one short block */
		GP1 = 0x04000002u;
		DMA_MADR(2) = (u32)s;
		DMA_BCR(2) = (1u << 16) | words;
		DMA_CHCR(2) = 0x01000201u;
		while (DMA_CHCR(2) & (1u << 24));
	}
}

void load_image(int x, int y, int w, int h, const void *src)
{
	draw_sync();
	dma_image(x, y, w, h, src);
	draw_sync();
}

void queue_image(int x, int y, int w, int h, const void *src)
{
	if (upn < 32) {
		struct upload *u = &upq[upn++];
		u->x = x; u->y = y; u->w = w; u->h = h; u->src = src;
	}
}

void vram_fill(int x, int y, int w, int h, u32 rgb)
{
	draw_sync();
	GP0 = 0x02000000u | rgb;
	GP0 = XY(x, y);
	GP0 = XY(w, h);
}

void add_tpage(int z, u32 tpage)
{
	u32 *p = prim(z, 1);
	if (p) p[1] = 0xE1000000u | (1u << 9) | (1u << 10) | tpage;
}

void add_fill(int z, int x, int y, int w, int h, u32 rgb)
{
	u32 *p = prim(z, 3);
	if (!p) return;
	p[1] = 0x02000000u | rgb;
	p[2] = XY(x, y + g_cur * 256);           /* fill ignores the drawing offset */
	p[3] = XY(w, h);
}

/* ---- HUD font: 64 glyphs (ASCII 32..95) 8x8, expanded from the 1bpp table into a 4bpp page */
static u32 font_tex[128 * 32 / 8];
void font_init(void)
{
	for (int c = 0; c < 64; c++) {
		int gx = (c & 15) * 8, gy = (c >> 4) * 8;
		for (int y = 0; y < 8; y++) {
			u32 bits = font_1bpp[c * 8 + y];
			u32 shadow = y ? font_1bpp[c * 8 + y - 1] >> 1 : 0;
			u32 w = 0;
			for (int x = 0; x < 8; x++) {
				u32 v = (bits & (0x80 >> x)) ? 1 : (shadow & (0x80 >> x)) ? 2 : 0;
				w |= v << (x * 4);
			}
			font_tex[((gy + y) * 128 + gx) / 8] = w;
		}
	}
	static u16 clut[16];
	clut[0] = 0; clut[1] = 0x7FFF; clut[2] = 0x8000;   /* 0x8000 = opaque black (stp bit) */
	for (int i = 3; i < 16; i++) clut[i] = 0x7FFF;
	load_image(FONT_X, FONT_Y, 32, 32, font_tex);
	load_image(FONT_CLUT_X, FONT_CLUT_Y, 16, 1, clut);
}

static int hud_used;
void text(int x, int y, const char *s, u32 rgb)
{
	for (; *s; s++, x += 6) {
		int c = *s;
		if (c >= 'a' && c <= 'z') c -= 32;
		c -= 32;
		if (c <= 0 || c >= 64) continue;
		u32 *p = prim(0, 3);
		if (!p) return;
		p[1] = 0x74000000u | rgb;             /* SPRT 8x8, texture-blended */
		p[2] = XY(x, y);
		p[3] = ((u32)CLUT(FONT_CLUT_X, FONT_CLUT_Y) << 16) | (((c >> 4) * 8) << 8) | ((c & 15) * 8);
		hud_used = 1;
	}
}

void text_num(int x, int y, u32 v, int digits, u32 rgb)
{
	char b[12];
	b[digits] = 0;
	for (int i = digits - 1; i >= 0; i--) { b[i] = '0' + v % 10; v /= 10; }
	text(x, y, b, rgb);
}

void hud_end(void)
{
	if (hud_used) add_tpage(0, TPAGE(FONT_X, FONT_Y, 0, 0));   /* linked last = drawn first in bucket 0 */
	hud_used = 0;
}

/* ---- the swap: wait for the GPU, wait for vblank (lag = it already passed), show the finished buffer,
   run the queued uploads, start the OT DMA for the frame just built. */
void frame_swap(struct frame_stats *st, int vpf)
{
	u32 target = 263 * vpf;
	u32 now = T_COUNT(1) & 0xFFFF;
	st->lines = (now - t_vb) & 0xFFFF;
	draw_sync();
	/* vblanks come every 263 lines (timer 1 counts hblanks), so the target vblank is at t_vb + 263 * vpf.
	   Late (it already went by): count the missed vblanks, keep the cadence, no wait. Else wait for it; an
	   earlier pending flag is the in-between vblank of a 30 fps frame. */
	now = T_COUNT(1) & 0xFFFF;
	u32 el = (now - t_vb) & 0xFFFF;
	st->lag = 0;
	if (el + 20 >= target) {
		u32 k = (el + 20) / 263;
		st->lag = k > (u32)vpf ? k - vpf : el > target + 2;
		t_vb = (t_vb + k * 263) & 0xFFFF;
		I_STAT = ~1u;
	} else {
		for (;;) {
			if (I_STAT & 1) {
				now = T_COUNT(1) & 0xFFFF;
				I_STAT = ~1u;
				el = (now - t_vb) & 0xFFFF;
				if (el + 20 >= target) break;
			}
		}
		t_vb = now;
	}

	gp1(0x05000000u | ((u32)(g_cur ^ 1) * 256 << 10));     /* show the buffer drawn last frame */
	for (int i = 0; i < upn; i++) dma_image(upq[i].x, upq[i].y, upq[i].w, upq[i].h, upq[i].src);
	upn = 0;
	set_draw_area(g_cur);
	GP1 = 0x04000002u;
	DMA_MADR(2) = (u32)&ot_buf[g_cur][OT_LEN - 1];
	DMA_BCR(2) = 0;
	DMA_CHCR(2) = 0x01000401u;
	g_cur ^= 1;
}
