/* pspstress - the engine work a PSP game frame does besides its scene logic, sized per scene:
 *  - LZ77 stream decode (games decompress streamed assets in software every frame: GTA LCS/VCS streaming,
 *    Monster Hunter area data, most titles' packed archives)
 *  - visibility: bounding spheres against the 6 frustum planes + LOD by distance
 *  - render queue: sort keys (material/depth) radix-sorted, as engines order their draws
 *  - skeletal animation: keyframe quaternion nlerp, quaternion->matrix, parent concat on the VFPU (vmmul)
 *  - collision: ray vs terrain triangles (Moller-Trumbore) for grounding / line of sight
 * All deterministic; each returns a hash folded into the phase checksum. GPL-3.0, own code. */
#include "engine.h"

/* ---------------- LZ77 ---------------- */
#define LZ_CHUNK 16384
#define LZ_NCHUNK 8
static u8 lz_raw[LZ_CHUNK] __attribute__((aligned(16)));
static u8 lz_pack[LZ_NCHUNK][LZ_CHUNK + LZ_CHUNK / 64 + 64] __attribute__((aligned(16)));
static u32 lz_len[LZ_NCHUNK];
static u8 lz_out[LZ_CHUNK] __attribute__((aligned(16)));
static u16 lz_hash[4096];
static int lz_next;

/* token t < 0x80: t+1 literals follow; t >= 0x80: match of (t & 0x7F) + 3 bytes at 16-bit distance */
static u32 lz_compress(const u8 *in, u32 n, u8 *out) {
	u32 i = 0, o = 0, lit = 0;
	memset(lz_hash, 0, sizeof(lz_hash));
	while (i < n) {
		u32 best = 0, dist = 0;
		if (i + 3 <= n) {
			u32 h = ((u32)in[i] * 2654435761u ^ (u32)in[i + 1] * 40503u ^ in[i + 2]) & 4095;
			u32 c = lz_hash[h];
			lz_hash[h] = (u16)i;
			if (c < i && i - c < 65536) {
				u32 l = 0;
				while (l < 130 && i + l < n && in[c + l] == in[i + l]) l++;
				if (l >= 3) { best = l; dist = i - c; }
			}
		}
		if (best) {
			if (lit) { out[o - lit - 1] = (u8)(lit - 1); lit = 0; }
			out[o++] = (u8)(0x80 | (best - 3));
			out[o++] = (u8)dist; out[o++] = (u8)(dist >> 8);
			i += best;
		} else {
			if (!lit) o++;                     /* room for the literal-run token */
			out[o++] = in[i++];
			if (++lit == 128) { out[o - lit - 1] = 127; lit = 0; }
		}
	}
	if (lit) out[o - lit - 1] = (u8)(lit - 1);
	return o;
}

static u32 lz_decode(const u8 *in, u32 n, u8 *out) {
	u32 i = 0, o = 0;
	while (i < n) {
		u32 t = in[i++];
		if (t < 0x80) { for (u32 k = 0; k <= t; k++) out[o++] = in[i++]; }
		else {
			u32 l = (t & 0x7F) + 3, d = in[i] | ((u32)in[i + 1] << 8);
			i += 2;
			const u8 *s = out + o - d;
			for (u32 k = 0; k < l; k++) out[o + k] = s[k];
			o += l;
		}
	}
	return o;
}

/* ---------------- frustum + spheres ---------------- */
#define MAXOBJ 4096
static float obj[MAXOBJ][4] __attribute__((aligned(16)));   /* x, y, z, radius */
static u32 keys[MAXOBJ], keys2[MAXOBJ];
static u16 vals[MAXOBJ], vals2[MAXOBJ];

/* ---------------- skeletons ---------------- */
#define MAXSKEL 16
#define NBONE 32
#define NKEY 8
static float keyq[NBONE][NKEY][4];
static mat4 pal[MAXSKEL][NBONE];

void engine_init(u32 seed) {
	g_rng = seed;
	/* asset chunks: texture-like rows + repeating tables, compressible about 2-3:1 like packed game data */
	for (int c = 0; c < LZ_NCHUNK; c++) {
		for (int i = 0; i < LZ_CHUNK; i++) {
			int row = i >> 7;
			u8 v = (u8)(((i & 127) * (c + 3) / 7 + row * 5) & 0xF0);
			if ((i & 63) < 20) v = (u8)rnd();
			if (row & 4) v = lz_raw[i - 512 > 0 ? i - 512 : 0];
			lz_raw[i] = v;
		}
		lz_len[c] = lz_compress(lz_raw, LZ_CHUNK, lz_pack[c]);
	}
	lz_next = 0;
	for (int i = 0; i < MAXOBJ; i++) {
		obj[i][0] = (rndf() - 0.5f) * 200.0f; obj[i][1] = rndf() * 10.0f;
		obj[i][2] = (rndf() - 0.5f) * 200.0f; obj[i][3] = 0.5f + rndf() * 3.0f;
	}
	for (int b = 0; b < NBONE; b++)
		for (int k = 0; k < NKEY; k++) {
			float ax = rndf() - 0.5f, ay = rndf() - 0.5f, az = rndf() - 0.5f, a = (rndf() - 0.5f) * 1.2f;
			float l = 1.0f / fsqrt(ax * ax + ay * ay + az * az + 1e-6f), s = fsin(a * 0.5f);
			keyq[b][k][0] = ax * l * s; keyq[b][k][1] = ay * l * s; keyq[b][k][2] = az * l * s; keyq[b][k][3] = fcos(a * 0.5f);
		}
}

u32 engine_lz(int kb) {
	u32 h = 0;
	for (int done = 0; done < kb; done += LZ_CHUNK / 1024) {
		int c = lz_next++ & (LZ_NCHUNK - 1);
		u32 n = lz_decode(lz_pack[c], lz_len[c], lz_out);
		h = fold(h, n);
		h = fold(h, ((const u32 *)lz_out)[(lz_next * 97) & (LZ_CHUNK / 4 - 1)]);
	}
	return h;
}

/* cull n spheres against the frustum of vp (column-major clip = vp * p), then sort the visible ones */
u32 engine_cull_sort(const mat4 *vp, int n, float camx, float camz) {
	if (n > MAXOBJ) n = MAXOBJ;
	float pl[6][4];
	const float *m = vp->m;
	for (int i = 0; i < 3; i++)
		for (int s = 0; s < 2; s++) {
			float sg = s ? -1.0f : 1.0f;
			float *p = pl[i * 2 + s];
			for (int k = 0; k < 4; k++) p[k] = m[k * 4 + 3] + sg * m[k * 4 + i];
			float l = 1.0f / fsqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2] + 1e-12f);
			for (int k = 0; k < 4; k++) p[k] *= l;
		}
	int nv = 0;
	for (int i = 0; i < n; i++) {
		const float *o = obj[i];
		int vis = 1;
		for (int k = 0; k < 6; k++)
			if (pl[k][0] * o[0] + pl[k][1] * o[1] + pl[k][2] * o[2] + pl[k][3] < -o[3]) { vis = 0; break; }
		if (!vis) continue;
		float dx = o[0] - camx, dz = o[2] - camz, d = dx * dx + dz * dz;
		u32 lod = d < 400.0f ? 0 : d < 2500.0f ? 1 : 2;
		u32 depth = (u32)(d * 4.0f) & 0xFFFFF;
		keys[nv] = ((u32)(i & 63) << 24) | (lod << 22) | (depth >> 2);
		vals[nv] = (u16)i;
		nv++;
	}
	/* LSD radix sort, 4 x 8 bits */
	u32 *ka = keys, *kb = keys2; u16 *va = vals, *vb = vals2;
	for (int sh = 0; sh < 32; sh += 8) {
		u32 cnt[256];
		memset(cnt, 0, sizeof(cnt));
		for (int i = 0; i < nv; i++) cnt[(ka[i] >> sh) & 255]++;
		u32 sum = 0;
		for (int i = 0; i < 256; i++) { u32 t = cnt[i]; cnt[i] = sum; sum += t; }
		for (int i = 0; i < nv; i++) { u32 d = cnt[(ka[i] >> sh) & 255]++; kb[d] = ka[i]; vb[d] = va[i]; }
		u32 *tk = ka; ka = kb; kb = tk; u16 *tv = va; va = vb; vb = tv;
	}
	u32 h = (u32)nv;
	for (int i = 0; i < nv; i += 16) h = fold(h, ka[i] ^ va[i]);
	return h;
}

/* nskel skeletons x NBONE bones: keyframe nlerp, quaternion -> matrix, parent concat on the VFPU */
u32 engine_anim(int nskel, int frame) {
	if (nskel > MAXSKEL) nskel = MAXSKEL;
	u32 h = 0;
	for (int s = 0; s < nskel; s++) {
		int t = frame * 3 + s * 17;
		int k0 = (t >> 4) & (NKEY - 1), k1 = (k0 + 1) & (NKEY - 1);
		float w = (float)(t & 15) * (1.0f / 16.0f);
		for (int b = 0; b < NBONE; b++) {
			const float *a = keyq[b][k0], *c = keyq[b][k1];
			float dot = a[0] * c[0] + a[1] * c[1] + a[2] * c[2] + a[3] * c[3];
			float sg = dot < 0.0f ? -1.0f : 1.0f;
			float q[4];
			for (int i = 0; i < 4; i++) q[i] = a[i] * (1.0f - w) + c[i] * w * sg;
			float l = 1.0f / fsqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
			float x = q[0] * l, y = q[1] * l, z = q[2] * l, ww = q[3] * l;
			mat4 lm;
			lm.m[0] = 1.0f - 2.0f * (y * y + z * z); lm.m[1] = 2.0f * (x * y + z * ww); lm.m[2] = 2.0f * (x * z - y * ww); lm.m[3] = 0.0f;
			lm.m[4] = 2.0f * (x * y - z * ww); lm.m[5] = 1.0f - 2.0f * (x * x + z * z); lm.m[6] = 2.0f * (y * z + x * ww); lm.m[7] = 0.0f;
			lm.m[8] = 2.0f * (x * z + y * ww); lm.m[9] = 2.0f * (y * z - x * ww); lm.m[10] = 1.0f - 2.0f * (x * x + y * y); lm.m[11] = 0.0f;
			lm.m[12] = 0.0f; lm.m[13] = (float)(b & 7) * 0.12f; lm.m[14] = 0.0f; lm.m[15] = 1.0f;
			if (b == 0) pal[s][0] = lm;
			else vfpu_matmul4(pal[s][b].m, pal[s][(b & 3) ? b - 1 : 0].m, lm.m);   /* limb chains of 4 off the root */
		}
		h = fold(h, (u32)(s32)(pal[s][NBONE - 1].m[12] * 4096.0f));
	}
	return h;
}

/* n rays straight down onto the terrain triangles under them (grounding), Moller-Trumbore */
u32 engine_rays(int n, int frame) {
	u32 h = 0;
	const int N = TERR_N + 1;
	for (int r = 0; r < n; r++) {
		float ox = (float)((r * 37 + frame * 3) % (TERR_N * 2 - 4) - TERR_N + 2) + 0.37f;
		float oz = (float)((r * 53 + frame) % (TERR_N * 2 - 4) - TERR_N + 2) + 0.61f;
		int ci = (int)((ox + TERR_N) * 0.5f), cj = (int)((oz + TERR_N) * 0.5f);
		float best = 1e9f;
		for (int dj = -1; dj <= 1; dj++)
			for (int di = -1; di <= 1; di++) {
				int i = ci + di, j = cj + dj;
				if (i < 0 || j < 0 || i >= TERR_N || j >= TERR_N) continue;
				int a = j * N + i;
				int tri[2][3] = { { a, a + N, a + 1 }, { a + 1, a + N, a + N + 1 } };
				for (int t = 0; t < 2; t++) {
					const MeshV *v0 = &terr_v[tri[t][0]], *v1 = &terr_v[tri[t][1]], *v2 = &terr_v[tri[t][2]];
					float e1x = v1->x - v0->x, e1y = v1->y - v0->y, e1z = v1->z - v0->z;
					float e2x = v2->x - v0->x, e2y = v2->y - v0->y, e2z = v2->z - v0->z;
					/* dir = (0,-1,0): p = dir x e2 */
					float px = -e2z, pz = e2x;
					float det = e1x * px + e1z * pz;
					if (det > -1e-6f && det < 1e-6f) continue;
					float inv = 1.0f / det;
					float tx = ox - v0->x, ty = 100.0f - v0->y, tz = oz - v0->z;
					float u = (tx * px + tz * pz) * inv;
					if (u < 0.0f || u > 1.0f) continue;
					float qx = ty * e1z - tz * e1y, qy = tz * e1x - tx * e1z, qz = tx * e1y - ty * e1x;
					float vv = -qy * inv;
					if (vv < 0.0f || u + vv > 1.0f) continue;
					float dist = (e2x * qx + e2y * qy + e2z * qz) * inv;
					if (dist < best) best = dist;
				}
			}
		h = fold(h, (u32)(s32)(best * 64.0f));
	}
	return h;
}
