/* pspstress - scene 4: audio + CPU (GTA: Liberty/Vice City Stories streets, Jeanne d'Arc / Tactics Ogre AI
 * turns, Crisis Core field pattern). All 8 sceAudio channels run 4 voices + filter + echo in the mixer thread.
 * The game thread: A* path searches on a 64x64 grid (binary heap), 24 cars with FPU physics + O(n^2)
 * collision, 48 pedestrians walking their paths, VFPU batch transform of 2048 vertices (vtfm4) + vector
 * integrate (vmul/vadd), the overlay script VM on 128 actors; the overlay is reloaded every 10 frames into
 * alternating slots and its code patched every 30 frames (self-modifying code -> dynarec invalidation);
 * every 200 frames a streaming spike (64 KB texture regenerated + uploaded, both overlays reloaded).
 * Rendered: a city of ~150 small draws (64 buildings, 48 car boxes, 48 pedestrians) over 4 terrain chunks.
 * GPL-3.0, own code. */
#include "engine.h"

/* engine load per frame (calibrated on PPSSPP's emulated clock, see CALIBRATION.md) */
#define E_LZ_KB SCALE(40)
#define E_OBJ SCALE(4096)
#define E_SKEL SCALE(16)
#define E_RAYS SCALE(1024)

#define G 64
#define NCAR SCALE(24)
#define NPED SCALE(48)
#define NPATH SCALE(4)
#define NVX SCALE(2048)
#define NACT SCALE(128)
#define MAXCAR 48
#define MAXPED 96

static u8 grid[G * G];
typedef struct { float x, z, vx, vz, head; int wp; } Car;
typedef struct { float x, z; u16 path[64]; int plen, pi, goal; } Ped;
static Car cars[MAXCAR];
static Ped peds[MAXPED];
static float bld_h[64];
static Actor act[256];
static u8 script[256];
static float vin[4096 * 4] __attribute__((aligned(16)));
static float vout[4096 * 4] __attribute__((aligned(16)));
static float vel[8192] __attribute__((aligned(16)));
static mat4 view, proj;
static int slot;
static u32 paths_done, nodes_total;

/* ---- A* with a binary heap ---- */
static u16 heap[G * G];
static u16 gcost[G * G], came[G * G];
static u8 state[G * G];        /* 0 new, 1 open, 2 closed */
static int hn;
static u16 fval[G * G];

static void hpush(u16 n) {
	int i = hn++;
	while (i > 0) { int p = (i - 1) >> 1; if (fval[heap[p]] <= fval[n]) break; heap[i] = heap[p]; i = p; }
	heap[i] = n;
}
static u16 hpop(void) {
	u16 top = heap[0], last = heap[--hn];
	int i = 0;
	for (;;) {
		int c = i * 2 + 1; if (c >= hn) break;
		if (c + 1 < hn && fval[heap[c + 1]] < fval[heap[c]]) c++;
		if (fval[heap[c]] >= fval[last]) break;
		heap[i] = heap[c]; i = c;
	}
	heap[i] = last;
	return top;
}
static int astar(int s, int t, u16 *out, int maxlen) {
	memset(state, 0, sizeof(state));
	hn = 0;
	gcost[s] = 0; fval[s] = 0; state[s] = 1; hpush((u16)s);
	int tx = t & (G - 1), ty = t / G, exp = 0;
	while (hn && exp < 1500) {
		int n = hpop();
		if (state[n] == 2) continue;
		state[n] = 2; exp++;
		if (n == t) break;
		int x = n & (G - 1), y = n / G;
		static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
		for (int k = 0; k < 4; k++) {
			int nx = x + dx[k], ny = y + dy[k];
			if ((u32)nx >= G || (u32)ny >= G) continue;
			int m = ny * G + nx;
			if (grid[m] || state[m] == 2) continue;
			u16 g = (u16)(gcost[n] + 1);
			if (state[m] == 1 && g >= gcost[m]) continue;
			gcost[m] = g; came[m] = (u16)n; state[m] = 1;
			int h = (nx > tx ? nx - tx : tx - nx) + (ny > ty ? ny - ty : ty - ny);
			fval[m] = (u16)(g + h);
			hpush((u16)m);
		}
	}
	nodes_total += (u32)exp;
	if (state[t] != 2) return 0;
	int len = 0;
	for (int n = t; n != s && len < maxlen; n = came[n]) out[len++] = (u16)n;
	return len;      /* reversed: out[len-1] is the first step */
}

static int free_cell(void) {
	for (;;) { int c = rndi(G * G); if (!grid[c]) return c; }
}

void scene4_load(void) {
	res_gen_textures(3);
	res_gen_terrain(0.4f, 4);
	g_rng = 0xD00D0004u;
	/* city grid: 8x8 blocks of buildings separated by streets */
	memset(grid, 0, sizeof(grid));
	for (int b = 0; b < 64; b++) {
		int bx = (b & 7) * 8 + 2, by = (b >> 3) * 8 + 2;
		bld_h[b] = 2.0f + rndf() * 8.0f;
		for (int y = 0; y < 5; y++) for (int x = 0; x < 5; x++) grid[(by + y) * G + bx + x] = 1;
	}
	for (int i = 0; i < NCAR; i++) {
		cars[i].x = (float)((i & 7) * 8 - 32); cars[i].z = (float)((i >> 3) * 8 - 32);
		cars[i].vx = cars[i].vz = 0.0f; cars[i].head = 0.0f; cars[i].wp = i;
	}
	for (int i = 0; i < NPED; i++) {
		int c = free_cell();
		peds[i].x = (float)(c & (G - 1)); peds[i].z = (float)(c / G); peds[i].plen = 0; peds[i].pi = 0; peds[i].goal = c;
	}
	for (int i = 0; i < NVX * 4; i++) vin[i] = (i & 3) == 3 ? 1.0f : (rndf() - 0.5f) * 80.0f;
	for (int i = 0; i < 8192; i++) vel[i] = rndf() - 0.5f;
	for (int i = 0; i < NACT; i++) {
		memset(&act[i], 0, sizeof(Actor));
		act[i].x = rndi(60000) - 30000; act[i].vx = rndi(64) - 32; act[i].vy = rndi(64) - 32; act[i].hp = 500;
	}
	for (int i = 0; i < 256; i++) script[i] = (u8)rndi(16);
	slot = 0;
	ovl_load(0); ovl_load(1);
	engine_init(0xE4E4E4E4u);
	g_rng = 0xD00D0005u;
	paths_done = nodes_total = 0;
}

static u32 update(int f) {
	u32 h = 0;
	/* path requests, round robin */
	for (int k = 0; k < NPATH; k++) {
		Ped *p = &peds[(f * NPATH + k) % NPED];
		int s = ((int)p->z) * G + (int)p->x;
		if (grid[s]) continue;
		p->goal = free_cell();
		p->plen = astar(s, p->goal, p->path, 64);
		p->pi = p->plen - 1;
		paths_done++;
		h = fold(h, (u32)p->plen);
	}
	for (int i = 0; i < NPED; i++) {
		Ped *p = &peds[i];
		if (p->pi < 0 || p->plen == 0) continue;
		int n = p->path[p->pi];
		float tx = (float)(n & (G - 1)), tz = (float)(n / G);
		float dx = tx - p->x, dz = tz - p->z;
		if (dx * dx + dz * dz < 0.01f) { p->x = tx; p->z = tz; p->pi--; }
		else { p->x += dx > 0.0f ? 0.1f : (dx < 0.0f ? -0.1f : 0.0f); p->z += dz > 0.0f ? 0.1f : (dz < 0.0f ? -0.1f : 0.0f); }
		h = fold(h, (u32)(s32)(p->x * 64.0f) ^ ((u32)(s32)(p->z * 64.0f) << 12));
	}
	/* cars: steer to the next street corner, FPU physics, pairwise push */
	for (int i = 0; i < NCAR; i++) {
		Car *c = &cars[i];
		float tx = (float)(((c->wp & 7) * 8) - 32), tz = (float)((((c->wp >> 3) & 7) * 8) - 32);
		float dx = tx - c->x, dz = tz - c->z, d = fsqrt(dx * dx + dz * dz) + 0.001f;
		if (d < 1.0f) c->wp = (c->wp + 1 + (i & 3)) & 63;
		c->vx += dx / d * 0.02f; c->vz += dz / d * 0.02f;
		c->vx *= 0.95f; c->vz *= 0.95f;
		for (int j = i + 1; j < NCAR; j++) {
			float ex = cars[j].x - c->x, ez = cars[j].z - c->z, e = ex * ex + ez * ez;
			if (e < 4.0f && e > 0.0001f) { c->vx -= ex * 0.05f; c->vz -= ez * 0.05f; cars[j].vx += ex * 0.05f; cars[j].vz += ez * 0.05f; }
		}
		c->x += c->vx; c->z += c->vz;
		c->head = c->vx * 2.0f;
		h = fold(h, (u32)(s32)(c->x * 256.0f));
	}
	/* VFPU: batch transform + vector integrate (games' CPU-side culling / skinning / particle math) */
	mat4 vp; mat_mul(&vp, &proj, &view);
	vfpu_xform4(vp.m, vin, vout, NVX);
	int inside = 0;
	for (int i = 0; i < NVX; i++) {
		float w = vout[i * 4 + 3];
		if (w > 0.1f && fabsf_(vout[i * 4]) < w && fabsf_(vout[i * 4 + 1]) < w) inside++;
	}
	static const float k4[4] __attribute__((aligned(16))) = { 0.01f, 0.01f, 0.01f, 0.0f };
	vfpu_scale_add(vin, vel, NVX / 2, k4);
	h = fold(h, (u32)inside);
	return h;
}

void scene4_frame(int f) {
	/* overlays: reload every 10 frames into the other slot, patch the running copy every 30 frames */
	if (f % 10 == 0 && f) { slot ^= 1; ovl_load(slot); }
	if (f % 30 == 5) ovl_patch(slot, (u32)f);
	if (f % 200 == 100) {                      /* streaming spike */
		gen_tex_t8(tex_units, 256, 256, 3, 1000u + (u32)f);
		g_rng = 0xD00D0004u ^ (u32)f;
		ovl_load(0); ovl_load(1);
	}
	g_state = fold(g_state, ovl_ai_in(slot)(act, NACT, script, 256, 32, (u32)f & 7));
	float ang = (float)f * 0.003f;
	float ex = fcos(ang) * 58.0f, ez = fsin(ang) * 58.0f, ey = 38.0f;
	mat_lookat(&view, ex, ey, ez, 0.0f, 0.0f, 0.0f);
	mat_perspective(&proj, 1.047f, 480.0f / 272.0f, 1.0f, 150.0f);
	g_state = fold(g_state, update(f));
	{   /* engine work (engine.c), sized per scene */
		mat4 vp; mat_mul(&vp, &proj, &view);
		g_state = fold(g_state, engine_lz(E_LZ_KB));
		g_state = fold(g_state, engine_cull_sort(&vp, E_OBJ, ex, ez));
		g_state = fold(g_state, engine_anim(E_SKEL, f));
		g_state = fold(g_state, engine_rays(E_RAYS, f));
	}
	if ((f & 7) == 0) sfx(3 + (f >> 3) % 5);

	if (f == 0) upload_props();
	if (f % 200 == 101) gfx_transfer((u32)tex_units, 128, 0, 0, VRAM_BASE + VTEX_OFF + 0x10000u, 128, 0, 0, 128, 256, 0);
	gfx_clear(0xFFC0A080u, 1 | 2 | 4);
	sky_gradient(0xFFD08040u, 0xFFE0D0C0u);
	gfx_mode3d();
	gfx_proj(&proj);
	gfx_view(&view);
	setup_light(0x505050, 0.5f, 0.8f, -0.2f, 0xC0A080, 45.0f, 110.0f);
	draw_terrain(ex, ez, -ex, -ez, 9);
	for (int b = 0; b < 64; b++) {
		mat4 w; mat_identity(&w);
		float x = (float)((b & 7) * 8 - 32 + 2) + 2.5f, z = (float)((b >> 3) * 8 - 32 + 2) + 2.5f;
		w.m[0] = 2.5f; w.m[5] = bld_h[b]; w.m[10] = 2.5f; w.m[12] = x; w.m[13] = bld_h[b]; w.m[14] = z;
		draw_box(&w, VTEX_OFF + (u32)(b & 3) * 4096u, 0);
	}
	for (int i = 0; i < NCAR; i++) {
		mat4 w; mat_trs(&w, cars[i].x, 0.6f, cars[i].z, cars[i].head, 0.6f);
		w.m[0] *= 1.6f; w.m[2] *= 1.6f;
		draw_box(&w, VTEX_OFF + 4096u * 2u, 0);
		w.m[13] = 1.2f; w.m[5] = 0.35f;
		draw_box(&w, VTEX_OFF + 4096u * 3u, 0);
	}
	for (int i = 0; i < NPED; i++) {
		mat4 w; mat_trs(&w, peds[i].x - 32.0f, 0.5f, peds[i].z - 32.0f, 0.0f, 0.25f);
		w.m[5] = 0.5f;
		draw_box(&w, VTEX_OFF, 0);
	}
	gfx_mode2d();
	hud_box(4, 210, 66, 58, 0x80000000u);
	for (int i = 0; i < NCAR && i < 48; i++)
		hud_box(36 + (int)(cars[i].x * 0.8f), 238 + (int)(cars[i].z * 0.8f), 2, 2, 0xFF40C0FFu);
	{
		char t[40] = "PATHS ", *p = t + 6;
		u32 v = paths_done, d = 1000000;
		while (d > v && d > 1) d /= 10;
		for (; d; d /= 10) *p++ = (char)('0' + (v / d) % 10);
		*p = 0;
		hud_text(80, 258, t, 0xFFFFFFFFu);
	}
}
