/* pspstress - GE display list helpers, matrices, per-frame vertex arena. GPL-3.0, own code. */
#include "ge.h"

u32 *g_list;
static u32 lists[2][128 * 1024] __attribute__((aligned(64)));   /* 2 x 512 KB display lists */
static u8 arena[2][1536 * 1024] __attribute__((aligned(64)));   /* 2 x 1.5 MB vertex arena */
static u32 arena_pos;
static int cur_fb;
static u32 *list_start;

void *frame_alloc(u32 bytes) {
	u32 p = (arena_pos + 15u) & ~15u;
	if (p + bytes > sizeof(arena[0])) p = 0;    /* never hit at the shipped levels; wrap instead of overflow */
	arena_pos = p + bytes;
	return &arena[cur_fb][p];
}

void mat_identity(mat4 *m) {
	for (int i = 0; i < 16; i++) m->m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}

void mat_mul(mat4 *o, const mat4 *a, const mat4 *b) {
	mat4 r;
	for (int c = 0; c < 4; c++)
		for (int rr = 0; rr < 4; rr++) {
			float s = 0.0f;
			for (int k = 0; k < 4; k++) s += a->m[k * 4 + rr] * b->m[c * 4 + k];
			r.m[c * 4 + rr] = s;
		}
	*o = r;
}

void mat_perspective(mat4 *m, float fovy, float aspect, float n, float f) {
	float ct = fcos(fovy * 0.5f) / fsin(fovy * 0.5f);
	for (int i = 0; i < 16; i++) m->m[i] = 0.0f;
	m->m[0] = ct / aspect;
	m->m[5] = ct;
	m->m[10] = (f + n) / (n - f);
	m->m[11] = -1.0f;
	m->m[14] = 2.0f * f * n / (n - f);
}

void mat_ortho(mat4 *m, float l, float r, float b, float t, float n, float f) {
	for (int i = 0; i < 16; i++) m->m[i] = 0.0f;
	m->m[0] = 2.0f / (r - l);
	m->m[5] = 2.0f / (t - b);
	m->m[10] = -2.0f / (f - n);
	m->m[12] = -(r + l) / (r - l);
	m->m[13] = -(t + b) / (t - b);
	m->m[14] = -(f + n) / (f - n);
	m->m[15] = 1.0f;
}

void mat_lookat(mat4 *m, float ex, float ey, float ez, float cx, float cy, float cz) {
	float fx = cx - ex, fy = cy - ey, fz = cz - ez;
	float l = 1.0f / fsqrt(fx * fx + fy * fy + fz * fz);
	fx *= l; fy *= l; fz *= l;
	/* s = f x up(0,1,0) */
	float sx = -fz, sy = 0.0f, sz = fx;
	l = 1.0f / fsqrt(sx * sx + sz * sz + 1e-6f);
	sx *= l; sz *= l;
	/* u = s x f */
	float ux = sy * fz - sz * fy, uy = sz * fx - sx * fz, uz = sx * fy - sy * fx;
	m->m[0] = sx; m->m[4] = sy; m->m[8] = sz;
	m->m[1] = ux; m->m[5] = uy; m->m[9] = uz;
	m->m[2] = -fx; m->m[6] = -fy; m->m[10] = -fz;
	m->m[3] = 0.0f; m->m[7] = 0.0f; m->m[11] = 0.0f;
	m->m[12] = -(sx * ex + sy * ey + sz * ez);
	m->m[13] = -(ux * ex + uy * ey + uz * ez);
	m->m[14] = (fx * ex + fy * ey + fz * ez);
	m->m[15] = 1.0f;
}

void mat_trs(mat4 *m, float x, float y, float z, float ry, float s) {
	float c = fcos(ry) * s, sn = fsin(ry) * s;
	for (int i = 0; i < 16; i++) m->m[i] = 0.0f;
	m->m[0] = c; m->m[2] = -sn;
	m->m[5] = s;
	m->m[8] = sn; m->m[10] = c;
	m->m[12] = x; m->m[13] = y; m->m[14] = z; m->m[15] = 1.0f;
}

static void send12(u32 numcmd, u32 datacmd, u32 start, const mat4 *m) {
	ge(numcmd, start);
	for (int c = 0; c < 4; c++)
		for (int r = 0; r < 3; r++) gef(datacmd, m->m[c * 4 + r]);
}
void gfx_world(const mat4 *m) { send12(C_WORLDNUM, C_WORLDDATA, 0, m); }
void gfx_view(const mat4 *m) { send12(C_VIEWNUM, C_VIEWDATA, 0, m); }
void gfx_bone(int i, const mat4 *m) { send12(C_BONENUM, C_BONEDATA, (u32)i * 12, m); }
void gfx_proj(const mat4 *m) {
	ge(C_PROJNUM, 0);
	for (int i = 0; i < 16; i++) gef(C_PROJDATA, m->m[i]);
}

static int tgt_w = 480, tgt_h = 272;

void gfx_target(u32 off, int stride, int fmt, int w, int h) {
	ge(C_FBPTR, off & 0xFFFFFF);
	ge(C_FBWIDTH, (u32)stride);
	ge(C_FBPIXFMT, (u32)fmt);
	ge(C_REGION1, 0);
	ge(C_REGION2, (u32)(w - 1) | ((u32)(h - 1) << 10));
	ge(C_SCISSOR1, 0);
	ge(C_SCISSOR2, (u32)(w - 1) | ((u32)(h - 1) << 10));
	ge(C_OFFSETX, (u32)(2048 - w / 2) << 4);
	ge(C_OFFSETY, (u32)(2048 - h / 2) << 4);
	gef(C_VPXS, (float)(w / 2));
	gef(C_VPYS, -(float)(h / 2));
	gef(C_VPXC, 2048.0f);
	gef(C_VPYC, 2048.0f);
	tgt_w = w; tgt_h = h;
}

void gfx_frame_begin(int fbi) {
	cur_fb = fbi;
	arena_pos = 0;
	g_list = list_start = lists[fbi];
	ge(C_BASE, 0);
	ge(C_OFFSETADDR, 0);
	gfx_target(fbi ? FB1_OFF : FB0_OFF, 512, 3, 480, 272);
	ge(C_ZBPTR, ZB_OFF);
	ge(C_ZBWIDTH, 512);
	gef(C_VPZS, -32768.0f);
	gef(C_VPZC, 32767.0f);
	ge(C_MINZ, 0);
	ge(C_MAXZ, 65535);
	ge(C_ZTEST, 7);                       /* GEQUAL, depth range 65535..0 like pspgu samples */
	ge(C_SHADEMODE, 1);
	gef(C_TEXSCALEU, 1.0f); gef(C_TEXSCALEV, 1.0f);
	gef(C_TEXOFFU, 0.0f); gef(C_TEXOFFV, 0.0f);
	ge(C_TEXMAPMODE, 0);
	ge(C_TEXFUNC, 0 | 0x100);             /* modulate, RGBA */
	ge(C_TEXWRAP, 0);
	ge(C_DITHER, 0);
	ge(C_MASKRGB, 0); ge(C_MASKALPHA, 0);
	ge(C_MATUPDATE, 0);
	ge(C_STENCILENABLE, 0);
	ge(C_CTESTENABLE, 0);
	ge(C_LOGICOPENABLE, 0);
}

void gfx_clear(u32 color, int flags) {
	ColV *v = frame_alloc(2 * sizeof(ColV));
	v[0].c = color; v[0].x = 0; v[0].y = 0; v[0].z = 0;
	v[1].c = color; v[1].x = (s16)tgt_w; v[1].y = (s16)tgt_h; v[1].z = 0;
	ge(C_CLEARMODE, 1u | ((u32)flags << 8));
	gfx_draw(P_SPRITES, VT_COL, 2, v, 0);
	ge(C_CLEARMODE, 0);
}

void gfx_tex(u32 addr, int fmt, int lw, int lh, int bufw, int linear) {
	ge(C_TEXMODE, 0);
	ge(C_TEXFORMAT, (u32)fmt);
	ge(C_TEXADDR0, addr & 0xFFFFFF);
	ge(C_TEXBUFW0, ((addr >> 8) & 0x0F0000) | (u32)bufw);
	ge(C_TEXSIZE0, (u32)lw | ((u32)lh << 8));
	ge(C_TEXFILTER, linear ? 0x101 : 0);
	ge(C_TEXFLUSH, 0);
}

void gfx_clut(const void *clut, int entries) {
	u32 a = (u32)clut;
	ge(C_CLUTFORMAT, 3u | (0xFFu << 8));
	ge(C_CLUTADDR, a & 0xFFFFFF);
	ge(C_CLUTADDRUP, (a >> 8) & 0x0F0000);
	ge(C_LOADCLUT, (u32)entries / 8);
}

void gfx_draw(int prim, u32 vtype, int count, const void *verts, const void *idx) {
	u32 va = (u32)verts;
	ge(C_VTYPE, vtype);
	ge(C_BASE, (va >> 8) & 0x0F0000);
	ge(C_VADDR, va & 0xFFFFFF);
	if (idx) ge(C_IADDR, (u32)idx & 0xFFFFFF);
	ge(C_PRIM, ((u32)prim << 16) | (u32)count);
}

void gfx_blend(int on, int src, int dst, int op, u32 fixa, u32 fixb) {
	ge(C_BLENDENABLE, (u32)on);
	if (!on) return;
	ge(C_BLENDMODE, (u32)src | ((u32)dst << 4) | ((u32)op << 8));
	ge(C_BLENDFIXA, fixa);
	ge(C_BLENDFIXB, fixb);
}

void gfx_transfer(u32 src, int sbw, int sx, int sy, u32 dst, int dbw, int dx, int dy, int w, int h, int bpp32) {
	ge(C_TRXSRC, src & 0xFFFFFF);
	ge(C_TRXSRCW, ((src & 0xFF000000u) >> 8) | (u32)sbw);
	ge(C_TRXSRCPOS, (u32)sx | ((u32)sy << 10));
	ge(C_TRXDST, dst & 0xFFFFFF);
	ge(C_TRXDSTW, ((dst & 0xFF000000u) >> 8) | (u32)dbw);
	ge(C_TRXDSTPOS, (u32)dx | ((u32)dy << 10));
	ge(C_TRXSIZE, (u32)(w - 1) | ((u32)(h - 1) << 10));
	ge(C_TRXSTART, (u32)bpp32);
	ge(C_TEXSYNC, 0);
	ge(C_TEXFLUSH, 0);
}

void gfx_mode2d(void) {
	ge(C_ZTESTENABLE, 0);
	ge(C_ZWRITEDISABLE, 1);
	ge(C_LIGHTING, 0);
	ge(C_FOGENABLE, 0);
	ge(C_CULLENABLE, 0);
	ge(C_TEXENABLE, 1);
	ge(C_ATESTENABLE, 1);
	ge(C_ALPHATEST, 6 | (0 << 8) | (0xFF << 16));   /* alpha > 0 */
	gfx_blend(1, BF_SRCA, BF_ISRCA, BO_ADD, 0, 0);
}

void gfx_mode3d(void) {
	ge(C_ZTESTENABLE, 1);
	ge(C_ZWRITEDISABLE, 0);
	ge(C_CULLENABLE, 1);
	ge(C_CULL, 0);
	ge(C_TEXENABLE, 1);
	ge(C_ATESTENABLE, 0);
	gfx_blend(0, 0, 0, 0, 0, 0);
}

u32 *gfx_finish(void) {
	ge(C_FINISH, 0);
	ge(C_END, 0);
	return list_start;
}
