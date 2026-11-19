/* pspstress - generated assets (textures, terrain, skinned character, box) and shared 3D draw helpers.
 * Everything is generated from fixed seeds at scene load: that CPU work + the uploads are the load spike.
 * GPL-3.0, own code. */
#include "stress.h"

#define A16 __attribute__((aligned(16)))
#define A64 __attribute__((aligned(64)))
u8 tex_terrain[2][128 * 128] A16;
u32 clut_terrain[2][256] A64;
u8 tex_char[64 * 64] A16;
u32 clut_team[4][256] A64;
u32 tex_part[32 * 32] A16;
u8 tex_prop[4][64 * 64] A16;
u32 clut_prop[256] A64;
u8 tex_lava[64 * 64] A16;
u32 clut_lava[256] A64;
u8 tex_tiles[256 * 128] A16;
u32 clut_tiles[256] A64;
u8 tex_units[256 * 256] A16;
u8 tex_anim[8][64 * 64] A16;
u32 clut_units[2][256] A64;
u8 tex_bgfar[256 * 128] A16;
u32 clut_bgfar[256] A64;

MeshV terr_v[(TERR_N + 1) * (TERR_N + 1)] A16;
u16 terr_i[(TERR_N / TERR_CHUNK) * (TERR_N / TERR_CHUNK)][TERR_CHUNK * TERR_CHUNK * 6] A16;
#define CH_SIDES 14
#define CH_RINGS 9
SkinV char_v[(CH_SIDES + 1) * CH_RINGS] A16;
u16 char_i[CH_SIDES * (CH_RINGS - 1) * 6] A16;
int char_nidx;
MeshV box_v[36] A16;

static float terr_amp = 3.0f;

float terrain_h(float x, float z) {
	return terr_amp * (0.6f * fsin(x * 0.15f) * fcos(z * 0.12f) + 0.4f * fsin((x + z) * 0.31f));
}

void res_gen_terrain(float amp, u32 seed) {
	terr_amp = amp;
	const int N = TERR_N + 1;
	for (int j = 0; j < N; j++)
		for (int i = 0; i < N; i++) {
			MeshV *v = &terr_v[j * N + i];
			float x = (float)(i * 2 - TERR_N), z = (float)(j * 2 - TERR_N);
			float h = terrain_h(x, z);
			float hx = terrain_h(x + 0.5f, z) - terrain_h(x - 0.5f, z);
			float hz = terrain_h(x, z + 0.5f) - terrain_h(x, z - 0.5f);
			float nl = 1.0f / fsqrt(hx * hx + hz * hz + 1.0f);
			v->x = x; v->y = h; v->z = z;
			v->nx = -hx * nl; v->ny = nl; v->nz = -hz * nl;
			v->u = (float)i * 0.25f; v->v = (float)j * 0.25f;
		}
	const int C = TERR_N / TERR_CHUNK;
	for (int cj = 0; cj < C; cj++)
		for (int ci = 0; ci < C; ci++) {
			u16 *ix = terr_i[cj * C + ci];
			for (int j = 0; j < TERR_CHUNK; j++)
				for (int i = 0; i < TERR_CHUNK; i++) {
					int a = (cj * TERR_CHUNK + j) * N + ci * TERR_CHUNK + i;
					ix[0] = (u16)a; ix[1] = (u16)(a + N); ix[2] = (u16)(a + 1);
					ix[3] = (u16)(a + 1); ix[4] = (u16)(a + N); ix[5] = (u16)(a + N + 1);
					ix += 6;
				}
		}
	(void)seed;
}

void gen_clut(u32 *c, u32 c0, u32 c1, u32 c2, int alpha0) {
	for (int i = 0; i < 256; i++) {
		u32 a = i < 128 ? c0 : c1, b = i < 128 ? c1 : c2;
		int t = (i & 127) * 2;
		u32 r = ((a & 255) * (u32)(256 - t) + (b & 255) * (u32)t) >> 8;
		u32 g = (((a >> 8) & 255) * (u32)(256 - t) + ((b >> 8) & 255) * (u32)t) >> 8;
		u32 bl = (((a >> 16) & 255) * (u32)(256 - t) + ((b >> 16) & 255) * (u32)t) >> 8;
		c[i] = 0xFF000000u | (bl << 16) | (g << 8) | r;
	}
	if (alpha0) c[0] = 0;
}

/* kinds: 0 grass/dirt noise, 1 armour stripes, 2 crate planks, 3 sprite shapes (index 0 = transparent) */
void gen_tex_t8(u8 *t, int w, int h, int kind, u32 seed) {
	g_rng = seed;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			int v;
			if (kind == 0) v = 128 + (int)(60.0f * fsin((float)x * 0.21f) * fcos((float)y * 0.17f)) + rndi(64) - 32;
			else if (kind == 1) v = ((x + y) & 8 ? 200 : 90) + rndi(40);
			else if (kind == 2) v = ((y & 15) == 0 || (x & 31) == 0) ? 30 : 150 + ((x * 7 + y) & 31) + rndi(16);
			else {
				int cx = (x & 31) - 16, cy = (y & 31) - 16;
				int r2 = cx * cx + cy * cy;
				v = r2 < 196 ? 40 + r2 + rndi(20) : 0;
			}
			if (v < 0) v = 0; if (v > 255) v = 255;
			t[y * w + x] = (u8)v;
		}
}

static void gen_t4(u8 *t, int w, int h, u32 seed) {
	g_rng = seed;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x += 2) {
			int a = ((x >> 4) + (y >> 4)) & 1 ? 1 + ((x ^ y) & 7) : 8 + rndi(8);
			int b = ((x >> 4) + (y >> 4)) & 1 ? 1 + (((x + 1) ^ y) & 7) : 8 + rndi(8);
			t[(y * w + x) >> 1] = (u8)(a | (b << 4));
		}
}

void lava_update(int f) {
	/* animated texture: rewritten by the CPU every other frame -> re-hash + re-upload in the emulator */
	for (int y = 0; y < 64; y++) {
		float sy = fsin((float)y * 0.2f + (float)f * 0.05f);
		for (int x = 0; x < 64; x++) {
			int v = 128 + (int)(60.0f * sy * fcos((float)x * 0.15f - (float)f * 0.03f)) + ((x * y + f) & 15);
			tex_lava[y * 64 + x] = (u8)v;
		}
	}
}

void res_gen_textures(int phase) {
	gen_tex_t8(tex_terrain[0], 128, 128, 0, 101u + (u32)phase);
	gen_tex_t8(tex_terrain[1], 128, 128, 2, 202u + (u32)phase);
	gen_clut(clut_terrain[0], 0x205020, 0x40A050, 0x80C0A0, 0);
	gen_clut(clut_terrain[1], 0x203050, 0x406090, 0xA0C0D0, 0);
	gen_tex_t8(tex_char, 64, 64, 1, 303u);
	gen_clut(clut_team[0], 0x101060, 0x3030E0, 0xC0C0FF, 0);
	gen_clut(clut_team[1], 0x601010, 0xE03030, 0xFFC0C0, 0);
	gen_clut(clut_team[2], 0x106010, 0x30E030, 0xC0FFC0, 0);
	gen_clut(clut_team[3], 0x505050, 0xA0A0A0, 0xFFFFFF, 0);
	for (int y = 0; y < 32; y++)
		for (int x = 0; x < 32; x++) {
			int dx = x - 16, dy = y - 16, d = 255 - (dx * dx + dy * dy) * 255 / 256;
			if (d < 0) d = 0;
			tex_part[y * 32 + x] = ((u32)d << 24) | 0xFFFFFFu;
		}
	for (int i = 0; i < 4; i++) gen_tex_t8(tex_prop[i], 64, 64, 2, 404u + (u32)i);
	gen_clut(clut_prop, 0x103050, 0x3070B0, 0x90D0F0, 0);
	gen_clut(clut_lava, 0x000060, 0x0060FF, 0x80FFFF, 0);
	lava_update(0);
	gen_t4(tex_tiles, 256, 256, 505u);
	for (int p = 0; p < 16; p++)
		for (int i = 0; i < 16; i++) {
			u32 g = (u32)(i * 12 + p * 4);
			clut_tiles[p * 16 + i] = i == 0 ? 0 : 0xFF000000u | (g << 16) | ((g + 40) << 8) | (u32)(p * 10 + 60);
		}
	gen_tex_t8(tex_units, 256, 256, 3, 606u);
	for (int i = 0; i < 8; i++) gen_tex_t8(tex_anim[i], 64, 64, 3, 707u + (u32)i);
	gen_clut(clut_units[0], 0x202080, 0x4060F0, 0xE0E0FF, 1);
	gen_clut(clut_units[1], 0x802020, 0xF06040, 0xFFE0E0, 1);
	gen_tex_t8(tex_bgfar, 256, 128, 0, 808u);
	gen_clut(clut_bgfar, 0x402030, 0x806070, 0xD0B0C0, 0);
}

/* skinned character: a bent tube with 4 bones along its height; weights blend between neighbours */
void res_gen_char(void) {
	int n = 0;
	for (int r = 0; r < CH_RINGS; r++) {
		float t = (float)r / (float)(CH_RINGS - 1);
		float rad = 0.25f + 0.12f * fsin(t * 3.14159f);
		float bpos = t * 3.0f;                    /* 0..3 across 4 bones */
		int b0 = (int)bpos; if (b0 > 2) b0 = 2;
		float fr = bpos - (float)b0;
		for (int s = 0; s <= CH_SIDES; s++) {
			float a = (float)s * (6.2831853f / CH_SIDES);
			SkinV *v = &char_v[n++];
			for (int k = 0; k < 4; k++) v->w[k] = 0;
			v->w[b0] = (u8)(128.0f * (1.0f - fr));
			v->w[b0 + 1] = (u8)(128 - v->w[b0]);
			float cx = fcos(a), sz = fsin(a);
			v->x = (s16)(cx * rad * 32767.0f);
			v->y = (s16)(t * 0.95f * 32767.0f);
			v->z = (s16)(sz * rad * 32767.0f);
			v->nx = (s16)(cx * 32767.0f); v->ny = 0; v->nz = (s16)(sz * 32767.0f);
			v->u = (s16)(s * 32767 / CH_SIDES);
			v->v = (s16)(t * 32767.0f);
		}
	}
	u16 *ix = char_i;
	for (int r = 0; r < CH_RINGS - 1; r++)
		for (int s = 0; s < CH_SIDES; s++) {
			int a = r * (CH_SIDES + 1) + s, b = a + CH_SIDES + 1;
			ix[0] = (u16)a; ix[1] = (u16)b; ix[2] = (u16)(a + 1);       /* CCW seen from outside */
			ix[3] = (u16)(a + 1); ix[4] = (u16)b; ix[5] = (u16)(b + 1);
			ix += 6;
		}
	char_nidx = (int)(ix - char_i);
	/* unit box (-1..1), 6 faces x 2 triangles, outward normals */
	static const s8 f[6][3] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
	n = 0;
	for (int i = 0; i < 6; i++) {
		float nx = f[i][0], ny = f[i][1], nz = f[i][2];
		/* two tangents */
		float ux = ny != 0.0f ? 1.0f : (nz != 0.0f ? 1.0f : 0.0f), uy = 0.0f, uz = nx != 0.0f ? 1.0f : 0.0f;
		float vx = ny * uz - nz * uy, vy = nz * ux - nx * uz, vz = nx * uy - ny * ux;
		static const float q[6][2] = { {-1,-1}, {1,-1}, {1,1}, {-1,-1}, {1,1}, {-1,1} };
		for (int k = 0; k < 6; k++) {
			MeshV *v = &box_v[n++];
			v->x = nx + ux * q[k][0] + vx * q[k][1];
			v->y = ny + uy * q[k][0] + vy * q[k][1];
			v->z = nz + uz * q[k][0] + vz * q[k][1];
			v->nx = nx; v->ny = ny; v->nz = nz;
			v->u = (q[k][0] + 1.0f) * 0.5f; v->v = (q[k][1] + 1.0f) * 0.5f;
		}
	}
}

/* bone chain: B0 = sway, Bi = B(i-1) * T(p) * R(a_i) * T(-p); multiplied on the VFPU (vmmul) */
void char_update_bones(Char *c) {
	mat4 local, tmp;
	float ph = c->anim;
	for (int b = 0; b < 4; b++) {
		float a = 0.35f * fsin(ph + (float)b * 0.9f) * (c->state == 2 ? 1.8f : 1.0f);
		float ca = fcos(a), sa = fsin(a);
		float p = (float)b * 0.95f / 3.0f;
		mat_identity(&local);
		/* rotation about Z around pivot height p */
		local.m[0] = ca; local.m[1] = sa; local.m[4] = -sa; local.m[5] = ca;
		local.m[12] = p * sa; local.m[13] = p - p * ca;
		if (b == 0) c->bone[0] = local;
		else { vfpu_matmul4(tmp.m, c->bone[b - 1].m, local.m); c->bone[b] = tmp; }
	}
	mat_trs(&c->world, c->x, c->y, c->z, c->head, 3.0f);
}

void setup_light(u32 ambient, float lx, float ly, float lz, u32 fogcol, float fnear, float ffar) {
	ge(C_LIGHTING, 1);
	ge(C_LIGHT0, 1);
	ge(C_LIGHT1, 0);
	ge(C_LTYPE0, 0);                  /* directional, ambient+diffuse */
	gef(C_LX0, lx); gef(C_LY0, ly); gef(C_LZ0, lz);
	ge(C_LAC0, 0x000000); ge(C_LDC0, 0xF0F0F0); ge(C_LSC0, 0);
	ge(C_AMBIENTCOLOR, ambient); ge(C_AMBIENTALPHA, 0xFF);
	ge(C_MATAMBIENT, 0xFFFFFF); ge(C_MATDIFFUSE, 0xFFFFFF); ge(C_MATALPHA, 0xFF);
	ge(C_MATEMISSIVE, 0); ge(C_MATSPECULAR, 0);
	ge(C_LIGHTMODE, 0);
	ge(C_FOGENABLE, 1);
	gef(C_FOG1, ffar);
	gef(C_FOG2, 1.0f / (ffar - fnear));
	ge(C_FOGCOLOR, fogcol);
}

/* draws the chunks in front of the camera; returns triangles submitted */
int draw_terrain(float cx, float cz, float fx, float fz, int maxchunks) {
	const int C = TERR_N / TERR_CHUNK;
	mat4 id;
	mat_identity(&id);
	gfx_world(&id);
	int tris = 0, drawn = 0;
	for (int j = 0; j < C; j++)
		for (int i = 0; i < C; i++) {
			float mx = (float)((i * TERR_CHUNK + TERR_CHUNK / 2) * 2 - TERR_N);
			float mz = (float)((j * TERR_CHUNK + TERR_CHUNK / 2) * 2 - TERR_N);
			float dx = mx - cx, dz = mz - cz;
			if (dx * fx + dz * fz < -TERR_CHUNK * 1.5f) continue;   /* behind the camera */
			if (drawn >= maxchunks) continue;
			int t = (i + j) & 1;
			gfx_clut(clut_terrain[t], 256);
			gfx_tex((u32)tex_terrain[t], TF_T8, 7, 7, 128, 1);
			gfx_draw(P_TRIS, VT_MESH | VT_I16, TERR_CHUNK * TERR_CHUNK * 6, terr_v, terr_i[j * C + i]);
			tris += TERR_CHUNK * TERR_CHUNK * 2;
			drawn++;
		}
	return tris;
}

void draw_char(const Char *c) {
	gfx_clut(clut_team[c->team & 3], 256);
	gfx_tex((u32)tex_char, TF_T8, 6, 6, 64, 1);
	for (int b = 0; b < 4; b++) gfx_bone(b, &c->bone[b]);
	gfx_world(&c->world);
	gfx_draw(P_TRIS, VT_SKIN | VT_I16, char_nidx, char_v, char_i);
}

void draw_box(const mat4 *w, u32 tex_vram_off, int clutsel) {
	(void)clutsel;
	gfx_clut(clut_prop, 256);
	gfx_tex(VRAM_BASE + tex_vram_off, TF_T8, 6, 6, 64, 1);
	gfx_world(w);
	gfx_draw(P_TRIS, VT_MESH, 36, box_v, 0);
}

/* fixed-point (1/256) particles as camera-facing 3D sprites, additive */
void draw_particles3d(const Particle *p, int n, const mat4 *view, u32 blendfix) {
	float rx = view->m[0], ry = view->m[4], rz = view->m[8];     /* camera right */
	float ux = view->m[1], uy = view->m[5], uz = view->m[9];     /* camera up */
	PartV *v = frame_alloc((u32)n * 2 * sizeof(PartV));
	int k = 0;
	for (int i = 0; i < n; i++) {
		if (p[i].life <= 0) continue;
		float x = (float)p[i].x * (1.0f / 256.0f), y = (float)p[i].y * (1.0f / 256.0f), z = (float)p[i].z * (1.0f / 256.0f);
		float s = 0.3f + (float)(p[i].life & 31) * 0.02f;
		u32 a = (u32)(p[i].life > 63 ? 255 : p[i].life * 4);
		u32 col = (a << 24) | (p[i].kind ? 0x40A0FFu : 0x2060FFu);
		v[k].u = 0; v[k].v = 0; v[k].c = col;
		v[k].x = x - (rx + ux) * s; v[k].y = y - (ry + uy) * s; v[k].z = z - (rz + uz) * s; k++;
		v[k].u = 32767; v[k].v = 32767; v[k].c = col;
		v[k].x = x + (rx + ux) * s; v[k].y = y + (ry + uy) * s; v[k].z = z + (rz + uz) * s; k++;
	}
	if (!k) return;
	ge(C_LIGHTING, 0);
	ge(C_ZWRITEDISABLE, 1);
	gfx_blend(1, BF_SRCA, BF_FIX, BO_ADD, 0, blendfix);
	gfx_tex((u32)tex_part, TF_8888, 5, 5, 32, 1);
	mat4 id; mat_identity(&id); gfx_world(&id);
	gfx_draw(P_SPRITES, VT_PART, k, v, 0);
	gfx_blend(0, 0, 0, 0, 0, 0);
	ge(C_ZWRITEDISABLE, 0);
	ge(C_LIGHTING, 1);
}
