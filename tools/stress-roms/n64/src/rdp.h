/* n64stress - RDP command builder + CPU triangle setup (own code, GPL-3.0). Command layouts from the public RDP
 * documentation (n64brew "Reality Display Processor/Commands"). */
#ifndef RDP_H
#define RDP_H
#include "n64.h"

/* image formats / sizes */
enum { FMT_RGBA = 0, FMT_YUV, FMT_CI, FMT_IA, FMT_I };
enum { SIZ_4 = 0, SIZ_8, SIZ_16, SIZ_32 };

/* other modes (high word bits are relative to bit 32) */
#define OM_CYC_1     (0ull << 52)
#define OM_CYC_2     (1ull << 52)
#define OM_CYC_COPY  (2ull << 52)
#define OM_CYC_FILL  (3ull << 52)
#define OM_PERSP     (1ull << 51)
#define OM_BILERP    (1ull << 45)    /* sample_type 2x2 */
#define OM_BILERP01  ((1ull << 43) | (1ull << 42))
#define OM_RGB_DITHER_OFF (3ull << 38)
#define OM_A_DITHER_OFF (3ull << 36)
#define OM_BL(m1a, m1b, m2a, m2b) (((u64)(m1a) << 30) | ((u64)(m1b) << 26) | ((u64)(m2a) << 22) | ((u64)(m2b) << 18))
#define OM_BL2(m1a, m1b, m2a, m2b) (((u64)(m1a) << 28) | ((u64)(m1b) << 24) | ((u64)(m2a) << 20) | ((u64)(m2b) << 16))
#define OM_FORCE_BLEND (1ull << 14)
#define OM_CVG_DST_CLAMP 0
#define OM_CVG_DST_FULL (3ull << 8)
#define OM_IMAGE_READ (1ull << 6)
#define OM_Z_UPDATE  (1ull << 5)
#define OM_Z_COMPARE (1ull << 4)
#define OM_AA        (1ull << 3)
#define OM_ALPHA_COMPARE (1ull << 0)

/* combiner inputs */
enum { CC_COMBINED = 0, CC_TEX0 = 1, CC_TEX1 = 2, CC_PRIM = 3, CC_SHADE = 4, CC_ENV = 5, CC_ONE = 6, CC_NOISE = 7,
       CC_ZERO_A = 15, CC_ZERO_B = 15, CC_ZERO_C = 31, CC_ZERO_D = 7, CC_SHADE_ALPHA = 11, CC_TEX0_ALPHA = 8,
       CC_PRIM_ALPHA = 10, CC_ENV_ALPHA = 12 };
enum { AC_COMBINED = 0, AC_TEX0 = 1, AC_TEX1 = 2, AC_PRIM = 3, AC_SHADE = 4, AC_ENV = 5, AC_ONE = 6, AC_ZERO = 7 };

/* one combiner cycle: color (a-b)*c+d, alpha (a-b)*c+d */
typedef struct { u8 a, b, c, d, aa, ab, ac, ad; } CC;
u64 rdp_cc(CC c0, CC c1);

extern u64 *dl_ptr;
extern u32 dl_cmds, dl_kicks, dl_tris, dl_dropped;
void rdp_begin(u32 buf_phys);
void rdp_flush(void);      /* write back + extend DPC_END (like a microcode's FIFO push) */
void rdp_finish(void);     /* sync full + final flush */
void rdp_wait_idle(void);

static inline void rdp_put(u64 w) { *dl_ptr++ = w; dl_cmds++; }
static inline void rdp_sync_pipe(void) { rdp_put(0x27ull << 56); }
static inline void rdp_sync_tile(void) { rdp_put(0x28ull << 56); }
static inline void rdp_sync_load(void) { rdp_put(0x26ull << 56); }
static inline void rdp_set_other(u64 m) { rdp_put((0x2Full << 56) | m); }
static inline void rdp_set_combine(u64 c) { rdp_put((0x3Cull << 56) | c); }
static inline void rdp_set_color_image(u32 fmt, u32 siz, u32 w, u32 addr) {
	rdp_put((0x3Full << 56) | ((u64)fmt << 53) | ((u64)siz << 51) | ((u64)(w - 1) << 32) | (PHYS(addr) & 0x3FFFFFF)); }
static inline void rdp_set_z_image(u32 addr) { rdp_put((0x3Eull << 56) | (PHYS(addr) & 0x3FFFFFF)); }
static inline void rdp_set_tex_image(u32 fmt, u32 siz, u32 w, u32 addr) {
	rdp_put((0x3Dull << 56) | ((u64)fmt << 53) | ((u64)siz << 51) | ((u64)(w - 1) << 32) | (PHYS(addr) & 0x3FFFFFF)); }
static inline void rdp_set_scissor(u32 x0, u32 y0, u32 x1, u32 y1) {
	rdp_put((0x2Dull << 56) | ((u64)(x0 * 4) << 44) | ((u64)(y0 * 4) << 32) | ((u64)(x1 * 4) << 12) | (y1 * 4)); }
static inline void rdp_set_fill(u32 c) { rdp_put((0x37ull << 56) | c); }
static inline void rdp_set_fog(u32 c) { rdp_put((0x38ull << 56) | c); }
static inline void rdp_set_blend(u32 c) { rdp_put((0x39ull << 56) | c); }
static inline void rdp_set_prim(u32 c) { rdp_put((0x3Aull << 56) | c); }
static inline void rdp_set_env(u32 c) { rdp_put((0x3Bull << 56) | c); }
/* fill / copy mode: inclusive x1,y1 handled here (pass exclusive) */
static inline void rdp_fill_rect(int x0, int y0, int x1, int y1) {
	if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > FB_W) x1 = FB_W; if (y1 > FB_H) y1 = FB_H;
	if (x1 <= x0 || y1 <= y0) return;
	rdp_put((0x36ull << 56) | ((u64)((x1 - 1) * 4) << 44) | ((u64)((y1 - 1) * 4) << 32) | ((u64)(x0 * 4) << 12) | (y0 * 4)); }
/* 1/2-cycle rectangle (exclusive) */
static inline void rdp_fill_rect_cyc(int x0, int y0, int x1, int y1) {
	if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > FB_W) x1 = FB_W; if (y1 > FB_H) y1 = FB_H;
	if (x1 <= x0 || y1 <= y0) return;
	rdp_put((0x36ull << 56) | ((u64)(x1 * 4) << 44) | ((u64)(y1 * 4) << 32) | ((u64)(x0 * 4) << 12) | (y0 * 4)); }
void rdp_set_tile(u32 tile, u32 fmt, u32 siz, u32 line, u32 tmem, u32 pal, u32 cmt, u32 maskt, u32 cms, u32 masks);
void rdp_load_tile(u32 tile, u32 s0, u32 t0, u32 s1, u32 t1);       /* texel coords, inclusive */
void rdp_load_block(u32 tile, u32 texels, u32 dxt);
void rdp_tile_size(u32 tile, u32 s0, u32 t0, u32 s1, u32 t1);
/* load a 16-bit texture of w x h with load block into tmem 0 + set up render tile 0 (wrap, masks from w,h) */
void rdp_load_tex16(u32 addr, u32 w, u32 h);
/* texture rectangle; x,y in pixels (10.2 handled), s,t in texels (s10.5 * 32), dsdx/dtdy 5.10 */
void rdp_tex_rect(u32 tile, int x0, int y0, int x1, int y1, int s, int t, int dsdx, int dtdy, int copy);

/* triangle setup (what an RSP microcode would do): screen-space vertices */
typedef struct { float x, y, z, q, s, t, r, g, b, a; } SV;  /* z 0..1, q = 1/w (perspective), s,t texels */
enum { TRI_Z = 1, TRI_TEX = 2, TRI_SHADE = 4 };
void rdp_tri(const SV *a, const SV *b, const SV *c, u32 flags, u32 tile);
#endif
