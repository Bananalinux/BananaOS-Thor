/* n64stress - RDP command lists built by the CPU and fed to the RDP through DPC_START/DPC_END (own code, GPL-3.0).
 * The triangle setup below is the work an RSP graphics microcode does for a game: edge walkers + shade, texture and
 * depth gradients in the RDP's fixed-point formats. */
#include "rdp.h"

u64 *dl_ptr;
u32 dl_cmds, dl_kicks, dl_tris, dl_dropped;
static u64 *dl_flushed, *dl_limit;
static int dl_started;

u64 rdp_cc(CC c0, CC c1)
{
	return ((u64)(c0.a & 15) << 52) | ((u64)(c0.c & 31) << 47) | ((u64)(c0.aa & 7) << 44) | ((u64)(c0.ac & 7) << 41) |
	       ((u64)(c1.a & 15) << 37) | ((u64)(c1.c & 31) << 32) | ((u64)(c0.b & 15) << 28) | ((u64)(c1.b & 15) << 24) |
	       ((u64)(c1.aa & 7) << 21) | ((u64)(c1.ac & 7) << 18) | ((u64)(c0.d & 7) << 15) | ((u64)(c0.ab & 7) << 12) |
	       ((u64)(c0.ad & 7) << 9) | ((u64)(c1.d & 7) << 6) | ((u64)(c1.ab & 7) << 3) | (u64)(c1.ad & 7);
}

extern u32 g_wait_rdp;
void rdp_wait_idle(void)
{
	u32 c = c0_count();
	/* cmd_busy | dma_busy; bounded so an emulator that never clears a bit cannot hang the ROM */
	for (u32 i = 0; i < 4000000u && (DPC_STATUS & ((1u << 6) | (1u << 8))); i++) {}
	g_wait_rdp += c0_count() - c;
}

void rdp_begin(u32 buf_phys)
{
	dl_ptr = (u64 *)KSEG0(buf_phys);
	dl_flushed = dl_ptr;
	dl_limit = (u64 *)KSEG0(buf_phys + DL_BYTES - 4096);
	dl_started = 0;
	dl_cmds = dl_kicks = dl_tris = dl_dropped = 0;
}

void rdp_flush(void)
{
	PROF_BEGIN(1);
	if (dl_ptr == dl_flushed) return;
	dcache_wb(dl_flushed, (u32)dl_ptr - (u32)dl_flushed);
	if (!dl_started) {
		rdp_wait_idle();
		DPC_STATUS = 0x1;                     /* clear XBUS: commands come from RDRAM */
		DPC_START = PHYS(dl_flushed);
		dl_started = 1;
	}
	DPC_END = PHYS(dl_ptr);
	dl_flushed = dl_ptr;
	dl_kicks++;
	PROF_END(1);
}

static inline void maybe_flush(void) { if ((u32)dl_ptr - (u32)dl_flushed >= 16384) rdp_flush(); }

void rdp_finish(void)
{
	rdp_put(0x29ull << 56);                   /* sync full -> DP interrupt */
	rdp_flush();
}

void rdp_set_tile(u32 tile, u32 fmt, u32 siz, u32 line, u32 tmem, u32 pal, u32 cmt, u32 maskt, u32 cms, u32 masks)
{
	rdp_put((0x35ull << 56) | ((u64)fmt << 53) | ((u64)siz << 51) | ((u64)(line & 511) << 41) | ((u64)(tmem & 511) << 32) |
	        ((u64)tile << 24) | ((u64)pal << 20) | ((u64)(cmt & 3) << 18) | ((u64)(maskt & 15) << 14) |
	        ((u64)(cms & 3) << 8) | ((u64)(masks & 15) << 4));
}
void rdp_load_tile(u32 tile, u32 s0, u32 t0, u32 s1, u32 t1)
{
	rdp_put((0x34ull << 56) | ((u64)(s0 * 4) << 44) | ((u64)(t0 * 4) << 32) | ((u64)tile << 24) | ((u64)(s1 * 4) << 12) | (t1 * 4));
}
void rdp_tile_size(u32 tile, u32 s0, u32 t0, u32 s1, u32 t1)
{
	rdp_put((0x32ull << 56) | ((u64)(s0 * 4) << 44) | ((u64)(t0 * 4) << 32) | ((u64)tile << 24) | ((u64)(s1 * 4) << 12) | (t1 * 4));
}
void rdp_load_block(u32 tile, u32 texels, u32 dxt)
{
	rdp_put((0x33ull << 56) | ((u64)tile << 24) | ((u64)(texels - 1) << 12) | dxt);
}

static u32 log2u(u32 v) { u32 r = 0; while ((1u << r) < v) r++; return r; }

void rdp_load_tex16(u32 addr, u32 w, u32 h)
{
	u32 wpl = w * 2 / 8;                      /* 64-bit words per line */
	rdp_set_tex_image(FMT_RGBA, SIZ_16, w, addr);
	rdp_set_tile(7, FMT_RGBA, SIZ_16, 0, 0, 0, 0, 0, 0, 0);
	rdp_sync_load();
	rdp_load_block(7, w * h, (2048 + wpl - 1) / wpl);
	rdp_sync_pipe();
	rdp_set_tile(0, FMT_RGBA, SIZ_16, wpl, 0, 0, 0, log2u(h), 0, log2u(w));
	rdp_tile_size(0, 0, 0, w - 1, h - 1);
	maybe_flush();
}

void rdp_tex_rect(u32 tile, int x0, int y0, int x1, int y1, int s, int t, int dsdx, int dtdy, int copy)
{
	int ps = copy ? 32 : dsdx >> 5, pt = copy ? 32 : dtdy >> 5;
	if (x0 < 0) { s += -x0 * ps; x0 = 0; }
	if (y0 < 0) { t += -y0 * pt; y0 = 0; }
	if (x1 > FB_W) x1 = FB_W;
	if (y1 > FB_H) y1 = FB_H;
	if (x1 <= x0 || y1 <= y0 || dl_ptr >= dl_limit) return;
	if (copy) { x1--; y1--; dsdx = 4 << 10; }
	rdp_put((0x24ull << 56) | ((u64)(x1 * 4) << 44) | ((u64)(y1 * 4) << 32) | ((u64)tile << 24) | ((u64)(x0 * 4) << 12) | (u64)(y0 * 4));
	rdp_put(((u64)(s & 0xFFFF) << 48) | ((u64)(t & 0xFFFF) << 32) | ((u64)(dsdx & 0xFFFF) << 16) | (u64)(dtdy & 0xFFFF));
	maybe_flush();
}

/* ---------------- triangle setup ---------------- */
/* floor to a quarter pixel without branches (inputs are > -4096 inside the guard band) */
static inline float q4floor(float v) { return (float)((s32)(v * 4.0f + 16384.0f) - 16384) * 0.25f; }
static inline float qfloor(float v) { return (float)((s32)(v + 4096.0f) - 4096); }
static inline float fabs_(float v) { return __builtin_fabsf(v); }
static inline float fmax_(float a, float b) { return a > b ? a : b; }
/* float (already scaled by 65536) -> s15.16 by a plain cast. An out-of-range cast gives different results on x86
 * and ARM emulator builds (and the RDP would draw garbage), so triangles whose gradients could overflow - sub-pixel
 * slivers - are dropped before setup (counted in dl_dropped), like a microcode's degenerate-triangle reject. */
#define HI2(a, b) (((u32)(a) & 0xFFFF0000u) | ((u32)(b) >> 16))
#define LO2(a, b) (((u32)(a) << 16) | ((u32)(b) & 0xFFFFu))

typedef struct { float my, hy, hx, mx, ish, fy, k65; } TriCtx;
/* one attribute: base value at (xh, floor(y1)), d/dx, d/de (along the major edge), d/dy; all s15.16 */
#define ATTR(c1, c2, c3, B, DX, DE, DY) do { float d31_ = (c3) - (c1), d21_ = (c2) - (c1); \
	float dx_ = (d31_ * k.my - d21_ * k.hy) * k.k65, dy_ = (d21_ * k.hx - d31_ * k.mx) * k.k65; \
	float de_ = dy_ + dx_ * k.ish; \
	B = (s32)((c1) * 65536.0f + k.fy * de_); DX = (s32)dx_; DE = (s32)de_; DY = (s32)dy_; } while (0)
/* two attributes packed straight into a shade/texture coefficient block (int/frac halves, see the RDP docs);
 * w points at the pair's first word (word 0 for attributes 0+1, word 1 for 2+3) */
#define ATTR2(a1, a2, a3, b1, b2, b3, w) do { s32 ab, adx, ade, ady, bb, bdx, bde, bdy; \
	ATTR(a1, a2, a3, ab, adx, ade, ady); ATTR(b1, b2, b3, bb, bdx, bde, bdy); \
	(w)[0] = HI2(ab, bb); (w)[2] = HI2(adx, bdx); (w)[4] = LO2(ab, bb); (w)[6] = LO2(adx, bdx); \
	(w)[8] = HI2(ade, bde); (w)[10] = HI2(ady, bdy); (w)[12] = LO2(ade, bde); (w)[14] = LO2(ady, bdy); } while (0)
static inline float span3(float a, float b, float c) { return fmax_(fabs_(b - a), fabs_(c - a)); }

void rdp_tri(const SV *a, const SV *b, const SV *c, u32 flags, u32 tile)
{
	const SV *t;
	if (dl_ptr >= dl_limit) { dl_dropped++; return; }
	PROF_BEGIN(2);
	if (a->y > b->y) { t = a; a = b; b = t; }
	if (b->y > c->y) { t = b; b = c; c = t; }
	if (a->y > b->y) { t = a; a = b; b = t; }
	float y1 = q4floor(a->y), y2 = q4floor(b->y), y3 = q4floor(c->y);
	float x1 = a->x, x2 = b->x, x3 = c->x;
	TriCtx k;
	k.hx = x3 - x1; k.hy = y3 - y1; k.mx = x2 - x1; k.my = y2 - y1;
	float lx = x3 - x2, ly = y3 - y2;
	float nz = k.hx * k.my - k.hy * k.mx;
	if (nz == 0.0f || k.hy == 0.0f) return;
	u32 lft = nz < 0.0f;
	float inz = 1.0f / nz;
	k.ish = k.hx / k.hy;
	float ism = k.my != 0.0f ? k.mx / k.my : 0.0f, isl = ly != 0.0f ? lx / ly : 0.0f;
	k.fy = qfloor(y1) - y1;
	k.k65 = inz * 65536.0f;
	/* attribute inputs; perspective texture: S/W, T/W and W (W normalised so the nearest vertex is 32000, leaving
	 * headroom for the top-edge extrapolation of the base value) */
	float ts[3] = { 0, 0, 0 }, tt[3] = { 0, 0, 0 }, tw[3] = { 0, 0, 0 };
	/* |d/dx|,|d/dy| <= span * (hy + my + |hx| + |mx|) / |nz| and |d/de| <= span / hy: with the largest attribute
	 * span bounded the s15.16 gradients cannot overflow; slivers that fail this are dropped */
	float span = 255.0f;
	if (flags & TRI_TEX) {
		float qm = fmax_(fmax_(a->q, b->q), c->q);
		float iq = 32000.0f / qm;
		tw[0] = a->q * iq; tw[1] = b->q * iq; tw[2] = c->q * iq;
		float sc = 32.0f / 32000.0f;
		ts[0] = a->s * sc * tw[0]; ts[1] = b->s * sc * tw[1]; ts[2] = c->s * sc * tw[2];
		tt[0] = a->t * sc * tw[0]; tt[1] = b->t * sc * tw[1]; tt[2] = c->t * sc * tw[2];
		span = fmax_(span, fmax_(span3(tw[0], tw[1], tw[2]), fmax_(span3(ts[0], ts[1], ts[2]), span3(tt[0], tt[1], tt[2]))));
	}
	if (flags & TRI_Z) span = fmax_(span, span3(a->z, b->z, c->z) * 32000.0f);
	float kk = (k.hy + k.my + fabs_(k.hx) + fabs_(k.mx)) * fabs_(inz);
	if (k.hy < 1.0f || span * kk >= 16000.0f) { dl_dropped++; return; }
	/* edges: positions stay inside the guard band (|x| < 1000) and slopes below 6000, no clamp needed */
	u32 *w = (u32 *)dl_ptr;
	w[0] = ((0x08u | flags) << 24) | (lft << 23) | ((tile & 7) << 16) | ((u32)(s32)(y3 * 4) & 0x3FFF);
	w[1] = (((u32)(s32)(y2 * 4) & 0x3FFF) << 16) | ((u32)(s32)(y1 * 4) & 0x3FFF);
	w[2] = (u32)(s32)(x2 * 65536.0f);              w[3] = (u32)(s32)(isl * 65536.0f);
	w[4] = (u32)(s32)((x1 + k.fy * k.ish) * 65536.0f); w[5] = (u32)(s32)(k.ish * 65536.0f);
	w[6] = (u32)(s32)((x1 + k.fy * ism) * 65536.0f);   w[7] = (u32)(s32)(ism * 65536.0f);
	w += 8;
	if (flags & TRI_SHADE) {
		ATTR2(a->r, b->r, c->r, a->g, b->g, c->g, w);
		ATTR2(a->b, b->b, c->b, a->a, b->a, c->a, w + 1);
		w += 16;
	}
	if (flags & TRI_TEX) {
		ATTR2(ts[0], ts[1], ts[2], tt[0], tt[1], tt[2], w);
		ATTR2(tw[0], tw[1], tw[2], 0.0f, 0.0f, 0.0f, w + 1);
		w += 16;
	}
	if (flags & TRI_Z) {
		ATTR(a->z * 32000.0f, b->z * 32000.0f, c->z * 32000.0f, w[0], w[1], w[2], w[3]);
		w += 4;
	}
	dl_ptr = (u64 *)w;
	dl_cmds++;
	dl_tris++;
	PROF_END(2);
	maybe_flush();
}
