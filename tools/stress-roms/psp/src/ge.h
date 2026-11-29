/* pspstress - GE (PSP graphics engine) display-list builder. Command numbers as in PPSSPP GPU/ge_constants.h.
 * GPL-3.0, own code. */
#ifndef GE_H
#define GE_H
#include "psp.h"

enum {
	C_NOP = 0x00, C_VADDR = 0x01, C_IADDR = 0x02, C_PRIM = 0x04, C_JUMP = 0x08, C_CALL = 0x0A, C_RET = 0x0B,
	C_END = 0x0C, C_SIGNAL = 0x0E, C_FINISH = 0x0F, C_BASE = 0x10, C_VTYPE = 0x12, C_OFFSETADDR = 0x13,
	C_REGION1 = 0x15, C_REGION2 = 0x16, C_LIGHTING = 0x17, C_LIGHT0 = 0x18, C_LIGHT1 = 0x19,
	C_DEPTHCLAMP = 0x1C, C_CULLENABLE = 0x1D, C_TEXENABLE = 0x1E, C_FOGENABLE = 0x1F, C_DITHER = 0x20,
	C_BLENDENABLE = 0x21, C_ATESTENABLE = 0x22, C_ZTESTENABLE = 0x23, C_STENCILENABLE = 0x24,
	C_AAENABLE = 0x25, C_CTESTENABLE = 0x27, C_LOGICOPENABLE = 0x28,
	C_BONENUM = 0x2A, C_BONEDATA = 0x2B, C_MORPH0 = 0x2C,
	C_WORLDNUM = 0x3A, C_WORLDDATA = 0x3B, C_VIEWNUM = 0x3C, C_VIEWDATA = 0x3D, C_PROJNUM = 0x3E,
	C_PROJDATA = 0x3F, C_TGENNUM = 0x40, C_TGENDATA = 0x41,
	C_VPXS = 0x42, C_VPYS = 0x43, C_VPZS = 0x44, C_VPXC = 0x45, C_VPYC = 0x46, C_VPZC = 0x47,
	C_TEXSCALEU = 0x48, C_TEXSCALEV = 0x49, C_TEXOFFU = 0x4A, C_TEXOFFV = 0x4B, C_OFFSETX = 0x4C,
	C_OFFSETY = 0x4D, C_SHADEMODE = 0x50, C_REVNORMAL = 0x51, C_MATUPDATE = 0x53, C_MATEMISSIVE = 0x54,
	C_MATAMBIENT = 0x55, C_MATDIFFUSE = 0x56, C_MATSPECULAR = 0x57, C_MATALPHA = 0x58, C_MATSPECCOEF = 0x5B,
	C_AMBIENTCOLOR = 0x5C, C_AMBIENTALPHA = 0x5D, C_LIGHTMODE = 0x5E, C_LTYPE0 = 0x5F, C_LTYPE1 = 0x60,
	C_LX0 = 0x63, C_LY0 = 0x64, C_LZ0 = 0x65, C_LX1 = 0x66, C_LY1 = 0x67, C_LZ1 = 0x68,
	C_LKA0 = 0x7B, C_LKB0 = 0x7C, C_LKC0 = 0x7D, C_LKA1 = 0x7E, C_LKB1 = 0x7F, C_LKC1 = 0x80,
	C_LAC0 = 0x8F, C_LDC0 = 0x90, C_LSC0 = 0x91, C_LAC1 = 0x92, C_LDC1 = 0x93, C_LSC1 = 0x94,
	C_CULL = 0x9B, C_FBPTR = 0x9C, C_FBWIDTH = 0x9D, C_ZBPTR = 0x9E, C_ZBWIDTH = 0x9F,
	C_TEXADDR0 = 0xA0, C_TEXBUFW0 = 0xA8, C_CLUTADDR = 0xB0, C_CLUTADDRUP = 0xB1,
	C_TRXSRC = 0xB2, C_TRXSRCW = 0xB3, C_TRXDST = 0xB4, C_TRXDSTW = 0xB5, C_TEXSIZE0 = 0xB8,
	C_TEXMAPMODE = 0xC0, C_TEXSHADELS = 0xC1, C_TEXMODE = 0xC2, C_TEXFORMAT = 0xC3, C_LOADCLUT = 0xC4,
	C_CLUTFORMAT = 0xC5, C_TEXFILTER = 0xC6, C_TEXWRAP = 0xC7, C_TEXLEVEL = 0xC8, C_TEXFUNC = 0xC9,
	C_TEXENVCOLOR = 0xCA, C_TEXFLUSH = 0xCB, C_TEXSYNC = 0xCC, C_FOG1 = 0xCD, C_FOG2 = 0xCE,
	C_FOGCOLOR = 0xCF, C_FBPIXFMT = 0xD2, C_CLEARMODE = 0xD3, C_SCISSOR1 = 0xD4, C_SCISSOR2 = 0xD5,
	C_MINZ = 0xD6, C_MAXZ = 0xD7, C_COLORTEST = 0xD8, C_COLORREF = 0xD9, C_COLORTESTMASK = 0xDA,
	C_ALPHATEST = 0xDB, C_STENCILTEST = 0xDC, C_STENCILOP = 0xDD, C_ZTEST = 0xDE, C_BLENDMODE = 0xDF,
	C_BLENDFIXA = 0xE0, C_BLENDFIXB = 0xE1, C_LOGICOP = 0xE6, C_ZWRITEDISABLE = 0xE7, C_MASKRGB = 0xE8,
	C_MASKALPHA = 0xE9, C_TRXSTART = 0xEA, C_TRXSRCPOS = 0xEB, C_TRXDSTPOS = 0xEC, C_TRXSIZE = 0xEE,
};

/* primitive types */
enum { P_POINTS = 0, P_LINES = 1, P_LINESTRIP = 2, P_TRIS = 3, P_STRIP = 4, P_FAN = 5, P_SPRITES = 6 };
/* vertex type bits */
#define VT_TC8 1
#define VT_TC16 2
#define VT_TCF 3
#define VT_C565 (4 << 2)
#define VT_C8888 (7 << 2)
#define VT_N8 (1 << 5)
#define VT_N16 (2 << 5)
#define VT_NF (3 << 5)
#define VT_P8 (1 << 7)
#define VT_P16 (2 << 7)
#define VT_PF (3 << 7)
#define VT_W8 (1 << 9)
#define VT_I8 (1 << 11)
#define VT_I16 (2 << 11)
#define VT_WCOUNT(n) (((n) - 1) << 14)
#define VT_THROUGH (1 << 23)
/* texture formats */
enum { TF_5650 = 0, TF_5551 = 1, TF_4444 = 2, TF_8888 = 3, TF_T4 = 4, TF_T8 = 5 };
/* blend factors */
enum { BF_SRCCOL = 0, BF_ISRCCOL = 1, BF_SRCA = 2, BF_ISRCA = 3, BF_DSTA = 4, BF_IDSTA = 5, BF_FIX = 10 };
enum { BO_ADD = 0, BO_SUB = 1, BO_RSUB = 2 };

/* VRAM map (offsets from 0x04000000) */
#define VRAM_BASE 0x04000000u
#define FB0_OFF 0x000000u        /* 512x272 8888 */
#define FB1_OFF 0x088000u
#define ZB_OFF  0x110000u        /* 512x272 16-bit */
#define RTA_OFF 0x154000u        /* 256x136 5650 render target */
#define RTB_OFF 0x165000u
#define VTEX_OFF 0x176000u       /* VRAM texture area, 0x8A000 bytes (block-transfer uploads) */
#define VTEX_SIZE 0x8A000u
#define HAZE_OFF (VTEX_OFF + 0x80000u) /* 128x64 8888 copy for the heat-haze effect (VRAM->VRAM) */

extern u32 *g_list;

static inline void ge(u32 cmd, u32 arg) { *g_list++ = (cmd << 24) | (arg & 0xFFFFFFu); }
static inline u32 f24(float f) { union { float f; u32 u; } x; x.f = f; return x.u >> 8; }
static inline void gef(u32 cmd, float f) { ge(cmd, f24(f)); }

/* gfx.c */
/* column-major, m[col*4+row]; 16-byte aligned because the VFPU (lv.q/sv.q) requires it */
typedef struct { float m[16]; } __attribute__((aligned(16))) mat4;
void mat_identity(mat4 *m);
void mat_mul(mat4 *o, const mat4 *a, const mat4 *b);
void mat_perspective(mat4 *m, float fovy, float aspect, float n, float f);
void mat_lookat(mat4 *m, float ex, float ey, float ez, float cx, float cy, float cz);
void mat_trs(mat4 *m, float x, float y, float z, float ry, float s);
void mat_ortho(mat4 *m, float l, float r, float b, float t, float n, float f);

void *frame_alloc(u32 bytes);                /* per-frame vertex arena (double buffered) */
void gfx_frame_begin(int fbi);
void gfx_target(u32 off, int stride, int fmt, int w, int h);
void gfx_clear(u32 color, int flags);
void gfx_world(const mat4 *m);
void gfx_view(const mat4 *m);
void gfx_proj(const mat4 *m);
void gfx_bone(int i, const mat4 *m);
void gfx_tex(u32 addr, int fmt, int lw, int lh, int bufw, int linear);
void gfx_clut(const void *clut, int entries);
void gfx_draw(int prim, u32 vtype, int count, const void *verts, const void *idx);
void gfx_blend(int on, int src, int dst, int op, u32 fixa, u32 fixb);
void gfx_transfer(u32 src, int sbw, int sx, int sy, u32 dst, int dbw, int dx, int dy, int w, int h, int bpp32);
void gfx_mode2d(void);
void gfx_mode3d(void);
u32 *gfx_finish(void);

/* through-mode textured sprite vertex: tc16 + color8888 + pos16 */
typedef struct { s16 u, v; u32 c; s16 x, y, z, pad; } SprV;
#define VT_SPR (VT_TC16 | VT_C8888 | VT_P16 | VT_THROUGH)
/* flat colour through-mode vertex */
typedef struct { u32 c; s16 x, y, z, pad; } ColV;
#define VT_COL (VT_C8888 | VT_P16 | VT_THROUGH)
/* 3D textured lit vertex (static meshes) */
typedef struct { float u, v, nx, ny, nz, x, y, z; } MeshV;
#define VT_MESH (VT_TCF | VT_NF | VT_PF)
/* skinned character vertex: 4 x u8 weights, s16 uv, s16 normal, s16 pos */
typedef struct { u8 w[4]; s16 u, v; s16 nx, ny, nz; s16 x, y, z; } SkinV;
#define VT_SKIN (VT_W8 | VT_WCOUNT(4) | VT_TC16 | VT_N16 | VT_P16)
/* 3D particle (sprite primitive in transform mode): s16 uv, colour, float pos */
typedef struct { s16 u, v; u32 c; float x, y, z; } PartV;
#define VT_PART (VT_TC16 | VT_C8888 | VT_PF)

static inline void spr(SprV *v, int x, int y, int w, int h, int u, int vv, int tw, int th, u32 c) {
	v[0].u = (s16)u; v[0].v = (s16)vv; v[0].c = c; v[0].x = (s16)x; v[0].y = (s16)y; v[0].z = 0;
	v[1].u = (s16)(u + tw); v[1].v = (s16)(vv + th); v[1].c = c; v[1].x = (s16)(x + w); v[1].y = (s16)(y + h); v[1].z = 0;
}

#endif
