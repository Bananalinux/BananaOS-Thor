/* pspstress - scene 1: 3D action arena (Monster Hunter Freedom Unite / God of War: Chains of Olympus /
 * GTA: Liberty City Stories pattern). Lit, fogged, Z-buffered terrain in 9 indexed chunks (~2.5-4.6k tris
 * drawn), 12 hardware-skinned characters (4 bones, 8-bit weights, 224 tris each, bone matrices composed on
 * the VFPU), 24 props with block-transferred VRAM textures, a CPU-animated texture + palette cycling every
 * frame, a streamed prop texture every 3 s, blob shadows, additive particle bursts every 4 s, HUD.
 * GPL-3.0, own code. */
#include "engine.h"

/* engine load per frame (calibrated on PPSSPP's emulated clock, see CALIBRATION.md) */
#define E_LZ_KB SCALE(48)
#define E_OBJ SCALE(3072)
#define E_SKEL SCALE(16)
#define E_RAYS SCALE(1536)

#define MAXCH 24
#define NCH SCALE(12)
#define NACT SCALE(64)
#define MAXPART 1024
#define NPROP 24

static Char ch[MAXCH];
static Actor act[128];
static u8 script[256];
static Particle parts[MAXPART];
static float prop_x[NPROP], prop_z[NPROP], prop_s[NPROP];
static mat4 view, proj;
static int shake;

void chars_init(Char *c, int n, float spread) {
	for (int i = 0; i < n; i++) {
		c[i].x = (rndf() - 0.5f) * spread; c[i].z = (rndf() - 0.5f) * spread;
		c[i].head = rndf() * 6.28f; c[i].anim = rndf() * 6.28f; c[i].speed = 0.08f + rndf() * 0.05f;
		c[i].team = i & 1; c[i].state = 0; c[i].target = -1; c[i].hp = 100;
	}
}

/* chase / fight AI with O(n^2) target search and separation, terrain following, bone animation */
u32 chars_update(Char *c, int n, int f) {
	u32 h = 0;
	for (int i = 0; i < n; i++) {
		Char *a = &c[i];
		float best = 1e9f; int bi = -1;
		for (int j = 0; j < n; j++) {
			if (c[j].team == a->team) continue;
			float dx = c[j].x - a->x, dz = c[j].z - a->z, d = dx * dx + dz * dz;
			if (d < best) { best = d; bi = j; }
		}
		a->target = bi;
		float mx = 0.0f, mz = 0.0f;
		if (bi >= 0) {
			float dx = c[bi].x - a->x, dz = c[bi].z - a->z;
			float d = fsqrt(best) + 0.001f;
			if (d > 2.5f) { mx = dx / d; mz = dz / d; a->state = 1; }
			else {
				a->state = 2;
				if (((f + i * 7) & 31) == 0) { c[bi].hp -= 7; if (i == 0) sfx(4 + (f & 3)); }
			}
		}
		for (int j = 0; j < n; j++) {        /* separation */
			if (j == i) continue;
			float dx = a->x - c[j].x, dz = a->z - c[j].z, d = dx * dx + dz * dz;
			if (d < 4.0f && d > 0.0001f) { mx += dx * 0.3f / d; mz += dz * 0.3f / d; }
		}
		a->x += mx * a->speed; a->z += mz * a->speed;
		if (a->x > 40.0f) a->x = 40.0f; if (a->x < -40.0f) a->x = -40.0f;
		if (a->z > 40.0f) a->z = 40.0f; if (a->z < -40.0f) a->z = -40.0f;
		if (mx != 0.0f || mz != 0.0f) a->head = -fsin(mz) * 1.5f + (mx < 0.0f ? 3.1416f : 0.0f);
		a->y = terrain_h(a->x, a->z);
		a->anim += a->state == 2 ? 0.25f : 0.15f;
		if (a->hp <= 0) { a->hp = 100; a->x = -a->x * 0.5f; a->z = -a->z * 0.5f; }
		char_update_bones(a);
		h = fold(h, (u32)(s32)(a->x * 256.0f));
		h = fold(h, (u32)(s32)(a->z * 256.0f) ^ ((u32)a->hp << 20));
	}
	return h;
}

void upload_props(void) {   /* 4 x 64x64 CLUT8 RAM -> VRAM by GE block transfer (16-bit units) */
	for (int k = 0; k < 4; k++)
		gfx_transfer((u32)tex_prop[k], 32, 0, 0, VRAM_BASE + VTEX_OFF + (u32)k * 4096u, 32, 0, 0, 32, 64, 0);
}

void sky_gradient(u32 top, u32 bottom) {
	ColV *v = frame_alloc(4 * sizeof(ColV));
	v[0].c = top; v[0].x = 0; v[0].y = 0; v[0].z = 0;
	v[1].c = top; v[1].x = 480; v[1].y = 0; v[1].z = 0;
	v[2].c = bottom; v[2].x = 0; v[2].y = 272; v[2].z = 0;
	v[3].c = bottom; v[3].x = 480; v[3].y = 272; v[3].z = 0;
	ge(C_ZTESTENABLE, 0); ge(C_TEXENABLE, 0); ge(C_LIGHTING, 0); ge(C_FOGENABLE, 0);
	gfx_blend(0, 0, 0, 0, 0, 0);
	ge(C_ZWRITEDISABLE, 1);
	gfx_draw(P_STRIP, VT_COL, 4, v, 0);
}

void blob_shadows(const Char *c, int n) {
	PartV *v = frame_alloc((u32)n * 2 * sizeof(PartV));
	for (int i = 0; i < n; i++) {
		u32 col = 0x90000000u;
		v[i * 2].u = 0; v[i * 2].v = 0; v[i * 2].c = col;
		v[i * 2].x = c[i].x - 1.2f; v[i * 2].y = c[i].y + 0.08f; v[i * 2].z = c[i].z - 1.2f;
		v[i * 2 + 1].u = 32767; v[i * 2 + 1].v = 32767; v[i * 2 + 1].c = col;
		v[i * 2 + 1].x = c[i].x + 1.2f; v[i * 2 + 1].y = c[i].y + 0.08f; v[i * 2 + 1].z = c[i].z + 1.2f;
	}
	ge(C_LIGHTING, 0);
	ge(C_ZWRITEDISABLE, 1);
	gfx_blend(1, BF_SRCA, BF_ISRCA, BO_ADD, 0, 0);
	gfx_tex((u32)tex_part, TF_8888, 5, 5, 32, 1);
	mat4 id; mat_identity(&id); gfx_world(&id);
	gfx_draw(P_SPRITES, VT_PART, n * 2, v, 0);
	gfx_blend(0, 0, 0, 0, 0, 0);
	ge(C_ZWRITEDISABLE, 0);
	ge(C_LIGHTING, 1);
}

void burst(Particle *p, int cap, int n, float x, float y, float z, int kind) {
	int k = 0;
	for (int i = 0; i < cap && k < n; i++) {
		if (p[i].life > 0) continue;
		p[i].x = (s32)(x * 256.0f); p[i].y = (s32)(y * 256.0f); p[i].z = (s32)(z * 256.0f);
		p[i].vx = rndi(160) - 80; p[i].vy = 40 + rndi(120); p[i].vz = rndi(160) - 80;
		p[i].life = 40 + rndi(50); p[i].kind = kind;
		k++;
	}
}

void scene1_load(void) {
	res_gen_textures(0);
	res_gen_terrain(3.0f, 1);
	g_rng = 0xA11CE001u;
	chars_init(ch, NCH, 60.0f);
	for (int i = 0; i < NACT; i++) {
		memset(&act[i], 0, sizeof(Actor));
		act[i].x = rndi(60000) - 30000; act[i].y = rndi(60000) - 30000;
		act[i].vx = rndi(64) - 32; act[i].vy = rndi(64) - 32; act[i].hp = 500; act[i].pc = (u32)rndi(256);
	}
	for (int i = 0; i < 256; i++) script[i] = (u8)rndi(16);
	memset(parts, 0, sizeof(parts));
	for (int i = 0; i < NPROP; i++) {
		prop_x[i] = (rndf() - 0.5f) * 80.0f; prop_z[i] = (rndf() - 0.5f) * 80.0f; prop_s[i] = 0.6f + rndf() * 1.2f;
	}
	ovl_load(0); ovl_load(1);
	engine_init(0xE1E1E1E1u);
	g_rng = 0xA11CE002u;
	shake = 0;
}

void scene1_frame(int f) {
	/* ---- game logic ---- */
	int slot = (f / 300) & 1;
	if (f % 300 == 0 && f) ovl_load(slot);                       /* area change: reload the AI overlay */
	g_state = fold(g_state, ovl_ai_in(slot)(act, NACT, script, 256, 24, (u32)f & 7));
	g_state = fold(g_state, chars_update(ch, NCH, f));
	if (f % 240 == 120) {                                        /* explosion burst */
		int t = rndi(NCH);
		burst(parts, MAXPART, SCALE(300), ch[t].x, ch[t].y + 1.0f, ch[t].z, 0);
		shake = 20; sfx(3);
	}
	g_state = fold(g_state, ovl_part_in(slot)(parts, MAXPART, -5, -2 * 256));
	if (f & 1) lava_update(f);
	{   /* palette cycling */
		u32 t = clut_lava[255];
		for (int i = 255; i > 0; i--) clut_lava[i] = clut_lava[i - 1];
		clut_lava[0] = t;
	}
	if (f % 180 == 90) gen_tex_t8(tex_prop[(f / 180) & 3], 64, 64, 2, 900u + (u32)f);   /* streamed texture */

	float ang = (float)f * 0.004f;
	float ex = fcos(ang) * 36.0f, ez = fsin(ang) * 36.0f, ey = 17.0f + 3.0f * fsin((float)f * 0.01f);
	if (shake) { ex += (float)((shake & 3) - 1) * 0.3f; ey += (float)((shake & 1) * 2 - 1) * 0.3f; shake--; }
	mat_lookat(&view, ex, ey, ez, 0.0f, 0.0f, 0.0f);
	mat_perspective(&proj, 1.047f, 480.0f / 272.0f, 1.0f, 160.0f);
	{   /* engine work (engine.c), sized per scene */
		mat4 vp; mat_mul(&vp, &proj, &view);
		g_state = fold(g_state, engine_lz(E_LZ_KB));
		g_state = fold(g_state, engine_cull_sort(&vp, E_OBJ, ex, ez));
		g_state = fold(g_state, engine_anim(E_SKEL, f));
		g_state = fold(g_state, engine_rays(E_RAYS, f));
	}

	/* ---- display list ---- */
	if (f == 0) upload_props();
	else if (f % 180 == 91) {
		int k = (f / 180) & 3;
		gfx_transfer((u32)tex_prop[k], 32, 0, 0, VRAM_BASE + VTEX_OFF + (u32)k * 4096u, 32, 0, 0, 32, 64, 0);
	}
	gfx_clear(0xFFE0B080u, 1 | 2 | 4);
	sky_gradient(0xFFF0C060u, 0xFFE0D0B0u);
	gfx_mode3d();
	gfx_proj(&proj);
	gfx_view(&view);
	setup_light(0x404040, 0.4f, 0.8f, 0.3f, 0xD0C0A0, 50.0f, 110.0f);
	draw_terrain(ex, ez, -ex, -ez, 9);
	{   /* lava pool: animated texture + cycled CLUT */
		mat4 w; mat_identity(&w);
		w.m[0] = 7.0f; w.m[5] = 0.15f; w.m[10] = 7.0f; w.m[12] = 12.0f; w.m[13] = terrain_h(12.0f, -8.0f); w.m[14] = -8.0f;
		gfx_clut(clut_lava, 256);
		gfx_tex((u32)tex_lava, TF_T8, 6, 6, 64, 1);
		gfx_world(&w);
		gfx_draw(P_TRIS, VT_MESH, 36, box_v, 0);
	}
	for (int i = 0; i < NPROP; i++) {
		mat4 w;
		mat_trs(&w, prop_x[i], terrain_h(prop_x[i], prop_z[i]) + prop_s[i], prop_z[i], (float)i, prop_s[i]);
		draw_box(&w, VTEX_OFF + (u32)(i & 3) * 4096u, 0);
	}
	for (int i = 0; i < NCH; i++) draw_char(&ch[i]);
	blob_shadows(ch, NCH);
	draw_particles3d(parts, MAXPART, &view, 0xFFFFFF);

	/* ---- HUD: health bars + minimap ---- */
	for (int i = 0; i < NCH && i < 24; i++) {
		int y = 14 + i * 5;
		hud_box(400, y, 60, 3, 0x80000000u);
		hud_box(400, y, (ch[i].hp > 0 ? ch[i].hp : 0) * 60 / 100, 3, ch[i].team ? 0xFF3030E0u : 0xFFE03030u);
	}
	hud_box(4, 200, 68, 68, 0x80000000u);
	for (int i = 0; i < NCH && i < 24; i++)
		hud_box(36 + (int)(ch[i].x * 0.8f), 232 + (int)(ch[i].z * 0.8f), 2, 2, ch[i].team ? 0xFF4040FFu : 0xFFFF4040u);
}
