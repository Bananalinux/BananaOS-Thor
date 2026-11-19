/* pspstress - scene 3: post effects (God of War: Ghost of Sparta / Ridge Racer 2 / Wipeout Pulse /
 * Burnout Legends pattern). A lit 3D scene, then: stencil shadows (stencil = framebuffer alpha on the PSP),
 * a heat-haze copy (VRAM->VRAM block transfer of a framebuffer region, drawn back in distorted strips), and
 * bloom: the framebuffer is used as a texture into a 240x136 5650 render target, bright-passed with
 * reverse-subtract blending, blurred through a second target in 2 x 4 taps, and added back - 4 render
 * target switches and 3 framebuffer-as-texture reads per frame, the path PPSSPP has to handle on the GPU.
 * Every 0.5 s a 64x64 framebuffer region is read back to RAM (VRAM->RAM transfer) for a lens-flare
 * occlusion test, and every 5 s a fire burst + white flash. GPL-3.0, own code. */
#include "engine.h"

/* engine load per frame (calibrated on PPSSPP's emulated clock, see CALIBRATION.md) */
#define E_LZ_KB SCALE(48)
#define E_OBJ SCALE(3072)
#define E_SKEL SCALE(12)
#define E_RAYS SCALE(1280)

#define MAXCH 16
#define NCH SCALE(8)
#define MAXPART 1024
#define NACT SCALE(48)

static Char ch[MAXCH];
static Particle parts[MAXPART];
static Actor act[128];
static u8 script[256];
static mat4 view, proj;
static u32 flare_buf[64 * 64] __attribute__((aligned(64)));
static int flare, flash;

void scene3_load(void) {
	res_gen_textures(2);
	res_gen_terrain(4.5f, 3);
	g_rng = 0xC0FFEE03u;
	chars_init(ch, NCH, 40.0f);
	memset(parts, 0, sizeof(parts));
	for (int i = 0; i < NACT; i++) {
		memset(&act[i], 0, sizeof(Actor));
		act[i].x = rndi(60000) - 30000; act[i].vx = rndi(64) - 32; act[i].vy = rndi(64) - 32; act[i].hp = 500;
	}
	for (int i = 0; i < 256; i++) script[i] = (u8)rndi(16);
	ovl_load(0); ovl_load(1);
	engine_init(0xE3E3E3E3u);
	flare = 0; flash = 0;
}

static void tex_sprite(int x, int y, int w, int h, int u, int v, int tw, int th, u32 c) {
	SprV *s = frame_alloc(2 * sizeof(SprV));
	spr(s, x, y, w, h, u, v, tw, th, c);
	gfx_draw(P_SPRITES, VT_SPR, 2, s, 0);
}

static void col_sprite(int x, int y, int w, int h, u32 c) {
	ColV *v = frame_alloc(2 * sizeof(ColV));
	v[0].c = c; v[0].x = (s16)x; v[0].y = (s16)y; v[0].z = 0;
	v[1].c = c; v[1].x = (s16)(x + w); v[1].y = (s16)(y + h); v[1].z = 0;
	gfx_draw(P_SPRITES, VT_COL, 2, v, 0);
}

void scene3_frame(int f) {
	int slot = (f / 300) & 1;
	if (f % 300 == 0 && f) ovl_load(slot);
	g_state = fold(g_state, ovl_ai_in(slot)(act, NACT, script, 256, 16, (u32)f & 7));
	g_state = fold(g_state, chars_update(ch, NCH, f));
	/* fire: a steady emitter + a burst every 5 s */
	burst(parts, MAXPART, 6, 0.0f, terrain_h(0.0f, 0.0f) + 0.5f, 0.0f, 1);
	if (f % 300 == 200) { burst(parts, MAXPART, SCALE(200), 0.0f, 3.0f, 0.0f, 0); flash = 12; sfx(3); }
	g_state = fold(g_state, ovl_part_in(slot)(parts, MAXPART, 2, -4 * 256));
	/* the lens-flare readback of the previous request (rendering-dependent: not in the state checksum) */
	if (f % 30 == 16) {
		u32 s = 0;
		for (int i = 0; i < 64 * 64; i += 7) s += (flare_buf[i] & 0xFF) + ((flare_buf[i] >> 8) & 0xFF);
		flare = (int)(s / 9000);
	}

	float ang = (float)f * 0.005f + 1.0f;
	float ex = fcos(ang) * 28.0f, ez = fsin(ang) * 28.0f, ey = 12.0f + 2.0f * fsin((float)f * 0.013f);
	mat_lookat(&view, ex, ey, ez, 0.0f, 2.0f, 0.0f);
	mat_perspective(&proj, 1.047f, 480.0f / 272.0f, 1.0f, 140.0f);
	{   /* engine work (engine.c), sized per scene */
		mat4 vp; mat_mul(&vp, &proj, &view);
		g_state = fold(g_state, engine_lz(E_LZ_KB));
		g_state = fold(g_state, engine_cull_sort(&vp, E_OBJ, ex, ez));
		g_state = fold(g_state, engine_anim(E_SKEL, f));
		g_state = fold(g_state, engine_rays(E_RAYS, f));
	}
	u32 fb = g_fbi ? FB1_OFF : FB0_OFF;

	if (f == 0) upload_props();
	/* ---- 3D scene ---- */
	gfx_clear(0xFF302018u, 1 | 2 | 4);
	sky_gradient(0xFF402010u, 0xFF7090C0u);
	gfx_mode3d();
	gfx_proj(&proj);
	gfx_view(&view);
	setup_light(0x303030, -0.3f, 0.7f, 0.5f, 0x305070, 40.0f, 100.0f);
	draw_terrain(ex, ez, -ex, -ez, 6);
	for (int i = 0; i < 12; i++) {
		mat4 w;
		float px = fcos((float)i * 0.52f) * 14.0f, pz = fsin((float)i * 0.52f) * 14.0f;
		mat_trs(&w, px, terrain_h(px, pz) + 2.0f, pz, (float)i * 0.3f, 1.0f);
		w.m[5] = 4.0f;                      /* pillars */
		draw_box(&w, VTEX_OFF + (u32)(i & 3) * 4096u, 0);
	}
	for (int i = 0; i < NCH; i++) draw_char(&ch[i]);

	/* ---- stencil shadows: mark (stencil=1, no colour writes), then darken where marked ---- */
	ge(C_LIGHTING, 0); ge(C_TEXENABLE, 0); ge(C_FOGENABLE, 0);
	ge(C_STENCILENABLE, 1);
	ge(C_STENCILTEST, 1 | (1 << 8) | (0xFF << 16));          /* always, ref 1 */
	ge(C_STENCILOP, 0 | (0 << 8) | (2 << 16));                /* zpass: replace */
	ge(C_MASKRGB, 0xFFFFFF);
	ge(C_ZWRITEDISABLE, 1);
	ge(C_CULLENABLE, 0);
	for (int i = 0; i < NCH; i++) {
		mat4 w; mat_identity(&w);
		w.m[0] = 1.4f; w.m[5] = 0.6f; w.m[10] = 1.4f;
		w.m[12] = ch[i].x + 0.8f; w.m[13] = ch[i].y; w.m[14] = ch[i].z + 0.5f;
		gfx_world(&w);
		gfx_draw(P_TRIS, VT_MESH, 36, box_v, 0);
	}
	ge(C_MASKRGB, 0);
	ge(C_ZTESTENABLE, 0);
	ge(C_STENCILTEST, 2 | (1 << 8) | (0xFF << 16));          /* equal 1 */
	ge(C_STENCILOP, 0);
	gfx_blend(1, BF_SRCA, BF_ISRCA, BO_ADD, 0, 0);
	col_sprite(0, 0, 480, 272, 0x80000000u);
	ge(C_STENCILENABLE, 0);
	ge(C_ZTESTENABLE, 1); ge(C_ZWRITEDISABLE, 0); ge(C_TEXENABLE, 1); ge(C_LIGHTING, 1);
	gfx_blend(0, 0, 0, 0, 0, 0);
	draw_particles3d(parts, MAXPART, &view, 0xFFFFFF);

	/* ---- heat haze: copy 128x64 above the fire (VRAM->VRAM), draw it back in 16 shifted strips ---- */
	gfx_transfer(VRAM_BASE + fb, 512, 176, 100, VRAM_BASE + HAZE_OFF, 128, 0, 0, 128, 64, 1);
	gfx_mode2d();
	gfx_blend(0, 0, 0, 0, 0, 0);
	ge(C_ATESTENABLE, 0);
	gfx_tex(VRAM_BASE + HAZE_OFF, TF_8888, 7, 6, 128, 1);
	{
		SprV *v = frame_alloc(16 * 2 * sizeof(SprV));
		for (int s = 0; s < 16; s++) {
			int dx = (int)(2.5f * fsin((float)(f + s * 5) * 0.3f));
			spr(&v[s * 2], 176 + dx, 100 + s * 4, 128, 4, 0, s * 4, 128, 4, 0xFFFFFFFFu);
		}
		gfx_draw(P_SPRITES, VT_SPR, 32, v, 0);
	}

	/* ---- bloom ---- */
	gfx_target(RTA_OFF, 256, 0, 240, 136);                     /* downsample fb -> A (5650) */
	gfx_tex(VRAM_BASE + fb, TF_8888, 9, 9, 512, 1);
	tex_sprite(0, 0, 240, 136, 0, 0, 480, 272, 0xFFFFFFFFu);
	ge(C_TEXENABLE, 0);                                         /* bright pass: A -= 0x60 */
	gfx_blend(1, BF_FIX, BF_FIX, BO_RSUB, 0xFFFFFF, 0xFFFFFF);
	col_sprite(0, 0, 240, 136, 0xFF606060u);
	ge(C_TEXENABLE, 1);
	gfx_target(RTB_OFF, 256, 0, 240, 136);                     /* horizontal blur A -> B */
	gfx_clear(0xFF000000u, 1);
	gfx_blend(1, BF_FIX, BF_FIX, BO_ADD, 0x404040, 0xFFFFFF);
	gfx_tex(VRAM_BASE + RTA_OFF, TF_5650, 8, 8, 256, 1);
	for (int t = -3; t <= 3; t += 2) tex_sprite(t, 0, 240, 136, 0, 0, 240, 136, 0xFFFFFFFFu);
	gfx_target(RTA_OFF, 256, 0, 240, 136);                     /* vertical blur B -> A */
	gfx_clear(0xFF000000u, 1);
	gfx_blend(1, BF_FIX, BF_FIX, BO_ADD, 0x404040, 0xFFFFFF);
	gfx_tex(VRAM_BASE + RTB_OFF, TF_5650, 8, 8, 256, 1);
	for (int t = -3; t <= 3; t += 2) tex_sprite(0, t, 240, 136, 0, 0, 240, 136, 0xFFFFFFFFu);
	gfx_target(fb, 512, 3, 480, 272);                          /* add A back, upscaled */
	gfx_blend(1, BF_FIX, BF_FIX, BO_ADD, 0xA0A0A0, 0xFFFFFF);
	gfx_tex(VRAM_BASE + RTA_OFF, TF_5650, 8, 8, 256, 1);
	tex_sprite(0, 0, 480, 272, 0, 0, 240, 136, 0xFFFFFFFFu);
	/* lens flare sized by the last readback + white flash on bursts */
	gfx_tex((u32)tex_part, TF_8888, 5, 5, 32, 1);
	gfx_blend(1, BF_SRCA, BF_FIX, BO_ADD, 0, 0xFFFFFF);
	for (int i = 0; i < 4; i++) {
		int s = 20 + flare + i * 12, cx = 360 - i * 50, cy = 50 + i * 30;
		tex_sprite(cx - s / 2, cy - s / 2, s, s, 0, 0, 32, 32, 0x80FFD0A0u);
	}
	if (flash) {
		flash--;
		ge(C_TEXENABLE, 0);
		col_sprite(0, 0, 480, 272, ((u32)(flash * 16) << 24) | 0xFFFFFFu);
		ge(C_TEXENABLE, 1);
	}
	gfx_mode2d();
	/* lens-flare occlusion readback request (VRAM -> RAM, read by the CPU one frame later) */
	if (f % 30 == 15) gfx_transfer(VRAM_BASE + fb, 512, 330, 30, (u32)flare_buf, 64, 0, 0, 64, 64, 1);
	hud_box(4, 250, 120, 18, 0x80000000u);
	hud_text(8, 255, "BLOOM HAZE STENCIL", 0xFFFFFFFFu);
}
