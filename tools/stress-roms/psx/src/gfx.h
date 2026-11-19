/* psxstress - GPU side: double buffer, ordering tables, primitives, VRAM uploads, HUD font. GPL-3.0. */
#ifndef GFX_H
#define GFX_H
#include "psx.h"

#define SCR_W 320
#define SCR_H 240
#define OT_LEN 1024
#define PRIM_WORDS (48 * 1024)          /* per buffer: 192 KB */

/* VRAM layout (1024x512 halfwords):
   framebuffers (0,0) and (0,256) 320x240; font 4bpp at (320,0) 32x32; CLUTs at y 480..511;
   scene texture pages at x 640 / 704 / 768 / 832 (4bpp 256x256 each), scene 16bpp images at (320..639, 256..495). */
#define FONT_X 320
#define FONT_Y 0
#define FONT_CLUT_X 320
#define FONT_CLUT_Y 511

#define TPAGE(x, y, semi, depth) ((((x) >> 6) & 15) | (((y) >> 8) << 4) | ((semi) << 5) | ((depth) << 7))
#define CLUT(x, y) ((((x) >> 4) & 63) | ((y) << 6))
#define XY(x, y) ((((u32)(y) & 0xFFFF) << 16) | ((u32)(x) & 0xFFFF))
#define RGB(r, g, b) ((u32)(r) | ((u32)(g) << 8) | ((u32)(b) << 16))
#define SEMI 0x02000000u
#define RAWTEX 0x01000000u

extern u32 *g_ot;           /* the ordering table being built */
extern u32 *g_pp, *g_pend;  /* prim buffer cursor / limit */
extern u32 g_prims;         /* primitives linked this frame */
extern int g_cur;           /* buffer being built */

static inline u32 *prim(int z, u32 words)
{
	u32 *p = g_pp;
	if (p + words + 1 > g_pend) return 0;
	g_pp = p + words + 1;
	p[0] = (g_ot[z] & 0xFFFFFF) | (words << 24);
	g_ot[z] = (u32)p & 0xFFFFFF;
	g_prims++;
	return p;
}

void gpu_init(void);
void gpu_frame_begin(void);       /* OT clear by DMA6, prim cursor reset */
void draw_sync(void);
void load_image(int x, int y, int w, int h, const void *src);   /* immediate (waits for the GPU) */
void queue_image(int x, int y, int w, int h, const void *src);  /* uploaded after the next vblank, like games' LoadImage in the swap */
void vram_fill(int x, int y, int w, int h, u32 rgb);
void font_init(void);
void text(int x, int y, const char *s, u32 rgb);   /* small HUD text at OT 0 (call hud_end after the last one) */
void text_num(int x, int y, u32 v, int digits, u32 rgb);
void hud_end(void);
void add_tpage(int z, u32 tpage);
void add_fill(int z, int x, int y, int w, int h, u32 rgb);

/* timing / frame swap */
struct frame_stats { u32 lines; u32 lag; };
void frame_swap(struct frame_stats *st, int vpf);   /* vpf: vblanks per frame (1 = 60 fps, 2 = 30 fps) */

#endif
