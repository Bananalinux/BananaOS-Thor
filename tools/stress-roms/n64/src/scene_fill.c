/* n64stress scene 3 "fillrate": a fogged, flooded hall at 30 fps with frame-buffer effects (own code, GPL-3.0).
 * 2-cycle mode with shade-alpha fog on all opaque geometry, a translucent animated water plane, big blended light
 * shafts, then motion blur that reads the PREVIOUS frame buffer back as a texture (40 TMEM strip loads + a blended
 * full-screen pass), and every 8 s a pause-screen style shrunken copy of the previous frame. Reading a frame buffer
 * the RDP wrote is the path that is slow (or needs special options) in emulators. */
#include "game.h"

#define NSEG LV(48)
#define NROW 8
#define WGRID 20
#define NPIL LV(24)
#define RAD 120.0f
#define TWO_PI 6.2831853f

static float wave[(WGRID + 1) * (WGRID + 1)];
static u32 cur_tex;

static void fill_load(void) { cur_tex = 0; for (int i = 0; i < (WGRID + 1) * (WGRID + 1); i++) wave[i] = 0; }

static void use_tex(u32 id, u32 off)
{
	if (cur_tex == id) return;
	cur_tex = id;
	rdp_sync_tile();
	rdp_load_tex16(tex(off), 32, 32);
}

static void mode_fog_opaque(void)
{
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_2 | OM_PERSP | OM_BILERP | OM_BILERP01 | OM_RGB_DITHER_OFF | OM_A_DITHER_OFF | OM_Z_COMPARE | OM_Z_UPDATE |
	              OM_BL(3, 2, 0, 0) | OM_BL2(0, 0, 1, 0));
	CC c0 = { CC_TEX0, CC_ZERO_B, CC_SHADE, CC_ZERO_D, AC_ZERO, AC_ZERO, AC_ZERO, AC_SHADE };
	CC c1 = { CC_ZERO_A, CC_ZERO_B, CC_ZERO_C, CC_COMBINED, AC_ZERO, AC_ZERO, AC_ZERO, AC_COMBINED };
	rdp_set_combine(rdp_cc(c0, c1));
	rdp_set_fog(0x183040FF);
}

static void fill_tick(u32 t)
{
	float ang = t * 0.012f;
	float cx = fcos(ang) * 55.0f, cz = fsin(ang) * 55.0f, yaw = -ang + 0.35f;
	M34 view;
	m34_view(&view, cx, 22.0f + 4.0f * fsin(t * 0.03f), cz, yaw, -0.12f);
	g3d_submitted = g3d_culled = 0;
	cur_tex = 0;
	frame_begin(rgba16(24, 48, 64), 1);
	g3d_fog_near = 30.0f; g3d_fog_far = 210.0f;
	mode_fog_opaque();
	/* hall wall: inside of a cylinder */
	use_tex(1, TEX_BRICK);
	for (int s = 0; s < NSEG; s++) {
		float a0 = s * (TWO_PI / NSEG), a1 = a0 + TWO_PI / NSEG;
		float x0 = fcos(a0) * RAD, z0 = fsin(a0) * RAD, x1 = fcos(a1) * RAD, z1 = fsin(a1) * RAD;
		if (!g3d_visible(&view, (x0 + x1) * 0.5f, 30, (z0 + z1) * 0.5f, 42.0f)) continue;
		CV v[2][NROW + 1];
		for (int r = 0; r <= NROW; r++) {
			float y = -6.0f + r * 9.0f;
			g3d_xform(&view, x0, y, z0, &v[0][r]); g3d_xform(&view, x1, y, z1, &v[1][r]);
			for (int k = 0; k < 2; k++) { CV *o = &v[k][r]; o->r = o->g = o->b = 120 + r * 25; o->s = k * 32.0f; o->t = (NROW - r) * 32.0f; }
		}
		for (int r = 0; r < NROW; r++) {
			g3d_tri(&v[0][r], &v[1][r], &v[1][r + 1], TRI_TEX | TRI_SHADE | TRI_Z, 0);
			g3d_tri(&v[0][r], &v[1][r + 1], &v[0][r + 1], TRI_TEX | TRI_SHADE | TRI_Z, 0);
		}
	}
	/* pillars */
	use_tex(2, TEX_ROCK);
	for (int p = 0; p < NPIL; p++) {
		float a = p * (TWO_PI / NPIL), px = fcos(a) * 85.0f, pz = fsin(a) * 85.0f;
		if (!g3d_visible(&view, px, 30, pz, 36.0f)) continue;
		CV c[8];
		for (int i = 0; i < 8; i++) {
			g3d_xform(&view, px + ((i & 1) ? 5 : -5), (i & 2) ? 64 : -6, pz + ((i & 4) ? 5 : -5), &c[i]);
			c[i].r = c[i].g = c[i].b = (i & 2) ? 230 : 110; c[i].s = (i & 1) ? 32 : 0; c[i].t = (i & 2) ? 0 : 192;
		}
		static const u8 f[4][4] = { {0, 1, 3, 2}, {1, 5, 7, 3}, {5, 4, 6, 7}, {4, 0, 2, 6} };
		for (int k = 0; k < 4; k++) {
			CV a0 = c[f[k][0]], a1 = c[f[k][1]], a2 = c[f[k][2]], a3 = c[f[k][3]];
			a0.s = 0; a3.s = 0; a1.s = 32; a2.s = 32;
			g3d_tri(&a0, &a1, &a2, TRI_TEX | TRI_SHADE | TRI_Z, 0);
			g3d_tri(&a0, &a2, &a3, TRI_TEX | TRI_SHADE | TRI_Z, 0);
		}
	}
	/* ceiling: a fogged ring of quads (inner + outer radius), textured with the brick */
	use_tex(1, TEX_BRICK);
	for (int sgi = 0; sgi < NSEG; sgi++) {
		float a0 = sgi * (TWO_PI / NSEG), a1 = a0 + TWO_PI / NSEG;
		CV q[4];
		float rr[2] = { 40.0f, RAD };
		for (int k = 0; k < 4; k++) {
			float aa = (k == 1 || k == 2) ? a1 : a0, rad = rr[k >> 1];
			g3d_xform(&view, fcos(aa) * rad, 66.0f + (k >> 1 ? 0 : 10), fsin(aa) * rad, &q[k]);
			q[k].r = q[k].g = q[k].b = 90; q[k].s = (k == 1 || k == 2) ? 32 : 0; q[k].t = (k >> 1) * 96.0f;
		}
		g3d_tri(&q[0], &q[1], &q[2], TRI_TEX | TRI_SHADE | TRI_Z, 0);
		g3d_tri(&q[0], &q[2], &q[3], TRI_TEX | TRI_SHADE | TRI_Z, 0);
	}
	/* water: translucent, animated vertices + scrolling texture, Z test without Z write */
	for (int j = 0; j <= WGRID; j++)
		for (int i = 0; i <= WGRID; i++)
			wave[j * (WGRID + 1) + i] = 1.2f * fsin(i * 0.9f + t * 0.11f) + 0.8f * fsin(j * 1.3f - t * 0.07f);
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_2 | OM_PERSP | OM_BILERP | OM_BILERP01 | OM_RGB_DITHER_OFF | OM_A_DITHER_OFF | OM_Z_COMPARE |
	              OM_FORCE_BLEND | OM_IMAGE_READ | OM_BL(3, 2, 0, 0) | OM_BL2(0, 0, 1, 0));
	CC w0 = { CC_TEX0, CC_ZERO_B, CC_SHADE, CC_ZERO_D, AC_ZERO, AC_ZERO, AC_ZERO, AC_PRIM };
	CC w1 = { CC_ZERO_A, CC_ZERO_B, CC_ZERO_C, CC_COMBINED, AC_ZERO, AC_ZERO, AC_ZERO, AC_COMBINED };
	rdp_set_combine(rdp_cc(w0, w1));
	rdp_set_prim(0xFFFFFFA0);
	use_tex(3, TEX_WATER);
	float ws = 2.0f * RAD / WGRID, so = (float)(t % 64) * 0.5f;
	CV wv[(WGRID + 1) * 2];
	for (int j = 0; j < WGRID; j++) {
		for (int r = 0; r < 2; r++)
			for (int i = 0; i <= WGRID; i++) {
				CV *o = &wv[r * (WGRID + 1) + i];
				g3d_xform(&view, -RAD + i * ws, wave[(j + r) * (WGRID + 1) + i], -RAD + (j + r) * ws, o);
				o->r = 140; o->g = 200; o->b = 255; o->s = i * 32.0f + so; o->t = (j + r) * 32.0f;
			}
		for (int i = 0; i < WGRID; i++) {
			g3d_tri(&wv[i], &wv[i + 1], &wv[WGRID + 2 + i], TRI_TEX | TRI_SHADE | TRI_Z, 0);
			g3d_tri(&wv[i], &wv[WGRID + 2 + i], &wv[WGRID + 1 + i], TRI_TEX | TRI_SHADE | TRI_Z, 0);
		}
	}
	g3d_fog_far = 0;
	/* light shafts: big blended screen-space quads, 2-cycle */
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_2 | OM_RGB_DITHER_OFF | OM_A_DITHER_OFF | OM_FORCE_BLEND | OM_IMAGE_READ | OM_BL(0, 0, 0, 0) | OM_BL2(0, 0, 1, 0));
	CC l0 = { CC_ZERO_A, CC_ZERO_B, CC_ZERO_C, CC_SHADE, AC_ZERO, AC_ZERO, AC_ZERO, AC_SHADE };
	CC l1 = { CC_ZERO_A, CC_ZERO_B, CC_ZERO_C, CC_COMBINED, AC_ZERO, AC_ZERO, AC_ZERO, AC_COMBINED };
	rdp_set_combine(rdp_cc(l0, l1));
	for (int i = 0; i < LV(10); i++) {
		float x = -20.0f + i * 34.0f + 30.0f * fsin(t * 0.02f + i);
		SV a = { x, -10, 0, 1, 0, 0, 255, 250, 200, 110 }, b = { x + 60, -10, 0, 1, 0, 0, 255, 250, 200, 110 };
		SV c = { x + 140, 250, 0, 1, 0, 0, 120, 160, 255, 0 }, d = { x + 40, 250, 0, 1, 0, 0, 120, 160, 255, 0 };
		rdp_tri(&a, &b, &c, TRI_SHADE, 0);
		rdp_tri(&a, &c, &d, TRI_SHADE, 0);
		g_work++;
	}
	/* caustics: a blended, scrolling full-screen texture layer (2-cycle, one more full-screen read-modify-write) */
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_2 | OM_BILERP | OM_BILERP01 | OM_RGB_DITHER_OFF | OM_A_DITHER_OFF | OM_FORCE_BLEND | OM_IMAGE_READ |
	              OM_BL(0, 0, 0, 0) | OM_BL2(0, 0, 1, 0));
	CC k0 = { CC_TEX0, CC_ZERO_B, CC_PRIM, CC_ZERO_D, AC_ZERO, AC_ZERO, AC_ZERO, AC_PRIM };
	CC k1 = { CC_ZERO_A, CC_ZERO_B, CC_ZERO_C, CC_COMBINED, AC_ZERO, AC_ZERO, AC_ZERO, AC_COMBINED };
	rdp_set_combine(rdp_cc(k0, k1));
	rdp_set_prim(0xC0E0FF40);
	cur_tex = 0;
	use_tex(3, TEX_WATER);
	rdp_tex_rect(0, 0, 0, FB_W, FB_H, (s32)(t * 16) & 0x3FF, (s32)(t * 9) & 0x3FF, 1 << 9, 1 << 9, 0);
	/* motion blur: the previous frame as a texture, 40 strips of 320x6 (3.75 KiB each, TMEM is 4 KiB) */
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_1 | OM_BILERP01 | OM_RGB_DITHER_OFF | OM_A_DITHER_OFF | OM_FORCE_BLEND | OM_IMAGE_READ | OM_BL(0, 0, 1, 0) | OM_BL2(0, 0, 1, 0));
	CC bc = { CC_ZERO_A, CC_ZERO_B, CC_ZERO_C, CC_TEX0, AC_ZERO, AC_ZERO, AC_ZERO, AC_PRIM };
	rdp_set_combine(rdp_cc(bc, bc));
	rdp_set_prim(0xFFFFFF70);
	rdp_set_tex_image(FMT_RGBA, SIZ_16, FB_W, g_fb_prev);
	for (int y = 0; y < FB_H; y += 6) {
		rdp_sync_tile();
		rdp_set_tile(7, FMT_RGBA, SIZ_16, 80, 0, 0, 0, 0, 0, 0);
		rdp_sync_load();
		rdp_load_tile(7, 0, y, FB_W - 1, y + 5);
		rdp_sync_pipe();
		rdp_set_tile(0, FMT_RGBA, SIZ_16, 80, 0, 0, 2, 0, 2, 0);
		rdp_tile_size(0, 0, y, FB_W - 1, y + 5);
		rdp_tex_rect(0, 0, y, FB_W, y + 6, 0, y * 32, 1 << 10, 1 << 10, 0);
		g_work++;
	}
	/* pause-screen effect, 2 s out of every 8: darken + a half-size copy of the previous frame */
	if ((t % 240) >= 180) {
		CC dc = { CC_ZERO_A, CC_ZERO_B, CC_ZERO_C, CC_PRIM, AC_ZERO, AC_ZERO, AC_ZERO, AC_PRIM };
		rdp_set_combine(rdp_cc(dc, dc));
		rdp_set_prim(0x000000A0);
		rdp_fill_rect_cyc(0, 0, FB_W, FB_H);
		CC pc = { CC_ZERO_A, CC_ZERO_B, CC_ZERO_C, CC_TEX0, AC_ZERO, AC_ZERO, AC_ZERO, AC_ONE };
		rdp_set_combine(rdp_cc(pc, pc));
		for (int y = 0; y < FB_H; y += 6) {
			rdp_sync_tile();
			rdp_set_tile(7, FMT_RGBA, SIZ_16, 80, 0, 0, 0, 0, 0, 0);
			rdp_sync_load();
			rdp_load_tile(7, 0, y, FB_W - 1, y + 5);
			rdp_sync_pipe();
			rdp_set_tile(0, FMT_RGBA, SIZ_16, 80, 0, 0, 2, 0, 2, 0);
			rdp_tile_size(0, 0, y, FB_W - 1, y + 5);
			rdp_tex_rect(0, 80, 60 + y / 2, 240, 60 + y / 2 + 3, 0, y * 32, 2 << 10, 2 << 10, 0);
			g_work++;
		}
	}
	mode_text();
	text(8, 222, "FOG 2CYC  BLUR  TRIS", 0xC0E0FFFF);
	text_num(130, 222, dl_tris, 4, 0x80FF80FF);
	g_work += g3d_submitted;
	ck(g3d_submitted); ck(g3d_culled); ck((u32)(s32)(cx * 1000.0f));
}

const Scene scene_fill = { "FILLRATE", 3, 4, 0, fill_load, fill_tick };
