// 3dsstress - a realistic Nintendo 3DS stress program (own code, GPL-3.0 like BananaOS). Built with devkitARM,
// libctru and citro3d (open-source homebrew libraries, zlib licence); no Nintendo SDK, firmware or game assets.
// README.md lists the scenes, what each stresses and which games it models.
//
// Deterministic (fixed seeds, reseeded at every phase start), needs no input, loops forever (attract mode / soak).
// Each frame: one logic tick, both screens drawn, waited on the display's vblank (C3D_FrameRate: 60 or 30 fps).
// Self-reporting: the phase, frame and measured fps small on the top screen; a line per phase in
// sdmc:/3dsstress.log (frames, missed vblanks, CPU and GPU ms, the simulation's checksum).
#include <3ds.h>
#include <citro3d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plain_shbin.h"
#include "lit_shbin.h"

#ifndef LEVEL
#define LEVEL 5          // the load: 5 = realistic, 1 = a fifth, 10 = twice
#endif
#ifndef PHASE_FRAMES60
#define PHASE_FRAMES60 1500   // a phase: 25 s of 60 Hz vblanks
#endif
#ifndef LOOPS
#define LOOPS 0               // 0: forever; PCVERIFY builds stop after 2
#endif
#define SCALE(n) ((n) * LEVEL / 5 > 0 ? (n) * LEVEL / 5 : 1)
// TRACE builds: each step of the start and of the first frames written to sdmc:/3dsstress-trace.log as it happens
// (where an emulator stops, when one does)
#ifdef TRACE
static FILE* tr; static int trFrames;
#define T(...) do { if (!tr) tr = fopen("sdmc:/3dsstress-trace.log", "w"); if (tr && (trFrames < 40 || trFrames % 30 == 0)) { fprintf(tr, "%8.1f ", svcGetSystemTick() / (double)CPU_TICKS_PER_MSEC); fprintf(tr, __VA_ARGS__); fputc('\n', tr); fflush(tr); } } while (0)
#else
#define T(...) do { } while (0)
#endif

#define DISPLAY_FLAGS (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | \
	GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

// ---- the deterministic random numbers (xorshift32, reseeded per phase) -------------------------------------------
static u32 rs = 1;
static u32 rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static float frnd(void) { return (rnd() & 0xffffff) / 16777216.0f; }
static u32 chk;   // the phase's checksum of the simulation (FNV-1a over what the logic produced)
static void mix32(u32 v) { for (int i = 0; i < 4; i++) { chk ^= (v >> (i * 8)) & 0xff; chk *= 16777619u; } }

// ---- vertices: position, texcoord, normal (32 bytes, the attribute loaders 0/1/2) ---------------------------------
typedef struct { float p[3], t[2], n[3]; } V;
typedef struct { V* v; u16* i; int nv, ni; } Mesh;
static Mesh meshNew(int nv, int ni) { Mesh m = { linearAlloc(sizeof(V) * nv), linearAlloc(2 * ni), 0, 0 }; return m; }
static void vtx(Mesh* m, float x, float y, float z, float u, float v, float nx, float ny, float nz) {
	V* p = &m->v[m->nv++]; p->p[0] = x; p->p[1] = y; p->p[2] = z; p->t[0] = u; p->t[1] = v; p->n[0] = nx; p->n[1] = ny; p->n[2] = nz;
}
static void tri(Mesh* m, int a, int b, int c) { m->i[m->ni++] = a; m->i[m->ni++] = b; m->i[m->ni++] = c; }
static void meshDone(Mesh* m) { GSPGPU_FlushDataCache(m->v, sizeof(V) * m->nv); GSPGPU_FlushDataCache(m->i, 2 * m->ni); }
// a grid nx x nz over [-w,w] in x/z, height by f
static Mesh grid(int nx, int nz, float w, float (*f)(float, float)) {
	Mesh m = meshNew((nx + 1) * (nz + 1), nx * nz * 6);
	for (int z = 0; z <= nz; z++) for (int x = 0; x <= nx; x++) {
		float fx = -w + 2 * w * x / nx, fz = -w + 2 * w * z / nz, h = f ? f(fx, fz) : 0;
		float hx = f ? f(fx + 0.1f, fz) - h : 0, hz = f ? f(fx, fz + 0.1f) - h : 0;
		float nx_ = -hx * 10, ny_ = 1, nz_ = -hz * 10, l = sqrtf(nx_ * nx_ + ny_ * ny_ + nz_ * nz_);
		vtx(&m, fx, h, fz, (float)x / 8, (float)z / 8, nx_ / l, ny_ / l, nz_ / l);
	}
	for (int z = 0; z < nz; z++) for (int x = 0; x < nx; x++) {
		int a = z * (nx + 1) + x, b = a + 1, c = a + nx + 1, d = c + 1;
		tri(&m, a, c, b); tri(&m, b, c, d);
	}
	meshDone(&m); return m;
}
// a lat-long sphere / ellipsoid (karts, NPCs, monsters)
static Mesh sphere(int seg, float rx, float ry, float rz) {
	Mesh m = meshNew((seg + 1) * (seg + 1), seg * seg * 6);
	for (int a = 0; a <= seg; a++) for (int b = 0; b <= seg; b++) {
		float th = M_PI * a / seg, ph = 2 * M_PI * b / seg, sx = sinf(th) * cosf(ph), sy = cosf(th), sz = sinf(th) * sinf(ph);
		vtx(&m, sx * rx, sy * ry, sz * rz, (float)b / seg, (float)a / seg, sx, sy, sz);
	}
	for (int a = 0; a < seg; a++) for (int b = 0; b < seg; b++) {
		int p = a * (seg + 1) + b, q = p + seg + 1;
		tri(&m, p, q, p + 1); tri(&m, p + 1, q, q + 1);
	}
	meshDone(&m); return m;
}
// the kart track: a closed ribbon of segs x lanes quads round a wavy oval, with its banks
static Mesh track(int segs, int lanes) {
	Mesh m = meshNew((segs + 1) * (lanes + 1), segs * lanes * 6);
	for (int s = 0; s <= segs; s++) {
		float a = 2 * M_PI * s / segs, r = 30 + 6 * sinf(3 * a), cx = cosf(a) * r, cz = sinf(a) * r * 0.6f, y = 2 * sinf(2 * a);
		for (int l = 0; l <= lanes; l++) {
			float w = (float)l / lanes - 0.5f, k = 1 + w * 0.25f;
			vtx(&m, cx * k, y + fabsf(w) * 1.5f, cz * k, w + 0.5f, s * 0.5f, 0, 1, 0);
		}
	}
	for (int s = 0; s < segs; s++) for (int l = 0; l < lanes; l++) {
		int a = s * (lanes + 1) + l, b = a + 1, c = a + lanes + 1, d = c + 1;
		tri(&m, a, b, c); tri(&m, b, d, c);
	}
	meshDone(&m); return m;
}

// ---- textures: made on the CPU in the GPU's tiled (8x8 Morton) layout, RGBA8 --------------------------------------
static u32 morton(u32 x, u32 y) {
	u32 i = 0;
	for (int b = 0; b < 3; b++) i |= ((x >> b) & 1) << (2 * b) | ((y >> b) & 1) << (2 * b + 1);
	return i;
}
static void texPixel(u32* buf, int w, int h, int x, int y, u32 rgba) {
	(void)h;   // (row 0 of the data is v = 1, the top: checked by the font's atlas drawn whole, FONTDBG)
	buf[((y >> 3) * (w >> 3) + (x >> 3)) * 64 + morton(x & 7, y & 7)] = rgba;
}
static u32* texScratch;
static void texMake(C3D_Tex* t, int w, int h, int kind, u32 seed) {
	for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
		u32 c;
		if (kind == 0) c = ((x / 8 + y / 8) & 1) ? 0x506070ff : 0x303840ff;                                  // asphalt check
		else if (kind == 1) { u32 n = (x * 73856093u ^ y * 19349663u ^ seed) >> 24; c = (0x30 + n / 4) << 24 | (0x80 + n / 3) << 16 | 0x30 << 8 | 0xff; } // grass
		else if (kind == 2) { float d = hypotf(x - w / 2.0f, y - h / 2.0f) / (w / 2.0f); u32 a = d < 1 ? (u32)((1 - d) * 255) : 0; c = 0xffffff00 | a; } // particle
		else { u32 v = (u32)(128 + 127 * sinf((x + seed) * 0.11f) * cosf((y - seed) * 0.07f)); c = v << 24 | (255 - v) << 16 | ((v * 3) & 255) << 8 | 0xff; } // effect
		texPixel(texScratch, w, h, x, y, c);
	}
	C3D_TexUpload(t, texScratch);
}

// ---- the tiny font for the HUD: 3x5 glyphs for 0-9, A-Z, ".", ":", "/", "-", " " in a 64x64 texture -----------------
static const char* const GLYPHS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.:/- ";
static const char* const FONT[] = {   // 3x5, rows from the top
	"###" "#.#" "#.#" "#.#" "###", ".#." "##." ".#." ".#." "###", "###" "..#" "###" "#.." "###", "###" "..#" ".##" "..#" "###",
	"#.#" "#.#" "###" "..#" "..#", "###" "#.." "###" "..#" "###", "###" "#.." "###" "#.#" "###", "###" "..#" ".#." ".#." ".#.",
	"###" "#.#" "###" "#.#" "###", "###" "#.#" "###" "..#" "###",
	".#." "#.#" "###" "#.#" "#.#", "##." "#.#" "##." "#.#" "##.", ".##" "#.." "#.." "#.." ".##", "##." "#.#" "#.#" "#.#" "##.",
	"###" "#.." "##." "#.." "###", "###" "#.." "##." "#.." "#..", ".##" "#.." "#.#" "#.#" ".##", "#.#" "#.#" "###" "#.#" "#.#",
	"###" ".#." ".#." ".#." "###", "..#" "..#" "..#" "#.#" ".#.", "#.#" "#.#" "##." "#.#" "#.#", "#.." "#.." "#.." "#.." "###",
	"#.#" "###" "###" "#.#" "#.#", "##." "#.#" "#.#" "#.#" "#.#", ".#." "#.#" "#.#" "#.#" ".#.", "##." "#.#" "##." "#.." "#..",
	".#." "#.#" "#.#" "##." ".##", "##." "#.#" "##." "#.#" "#.#", ".##" "#.." ".#." "..#" "##.", "###" ".#." ".#." ".#." ".#.",
	"#.#" "#.#" "#.#" "#.#" "###", "#.#" "#.#" "#.#" "#.#" ".#.", "#.#" "#.#" "###" "###" "#.#", "#.#" "#.#" ".#." "#.#" "#.#",
	"#.#" "#.#" ".#." ".#." ".#.", "###" "..#" ".#." "#.." "###",
	"..." "..." "..." "..." ".#.", "..." ".#." "..." ".#." "...", "..#" "..#" ".#." "#.." "#..", "..." "..." "###" "..." "...", "..." "..." "..." "..." "..." };
static C3D_Tex fontTex;
static void fontMake(void) {
	C3D_TexInit(&fontTex, 64, 64, GPU_RGBA8);
	memset(texScratch, 0, 64 * 64 * 4);
	for (int g = 0; GLYPHS[g]; g++) {
		int cx = (g % 8) * 8, cy = (g / 8) * 8;
		for (int r = 0; r < 5; r++) for (int c = 0; c < 3; c++)
			if (FONT[g][r * 3 + c] == '#') texPixel(texScratch, 64, 64, cx + c, cy + r, 0xffffffff);
	}
	C3D_TexUpload(&fontTex, texScratch);
	C3D_TexSetFilter(&fontTex, GPU_NEAREST, GPU_NEAREST);
}

// ---- the GPU state ---------------------------------------------------------------------------------------------------
static DVLB_s *plainDvlb, *litDvlb;
static shaderProgram_s plainProg, litProg;
static int uPlainProj, uPlainMv, uPlainWob, uPlainUv, uPlainTint, uLitProj, uLitMv, uLitTint;
static C3D_RenderTarget *top, *bot;
static C3D_Mtx projTop, projBot, orthoTop, orthoBot;
static int curProg = -1;
static void useProg(int lit) {
	if (curProg == lit) return;
	curProg = lit;
	C3D_BindProgram(lit ? &litProg : &plainProg);
}
static void setTint(float r, float g, float b, float a) {
	if (curProg) C3D_FVUnifSet(GPU_VERTEX_SHADER, uLitTint, r, g, b, a); else C3D_FVUnifSet(GPU_VERTEX_SHADER, uPlainTint, r, g, b, a);
}
static void setMv(const C3D_Mtx* mv) { C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, curProg ? uLitMv : uPlainMv, mv); }
static void setProj(const C3D_Mtx* p) { C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, curProg ? uLitProj : uPlainProj, p); }
static void plainExtras(float wob, float u, float v) { C3D_FVUnifSet(GPU_VERTEX_SHADER, uPlainWob, wob, 0, 0, 0); C3D_FVUnifSet(GPU_VERTEX_SHADER, uPlainUv, u, v, 0, 0); }
static void bindVerts(const void* vbo) {
	C3D_BufInfo* bi = C3D_GetBufInfo(); BufInfo_Init(bi); BufInfo_Add(bi, vbo, sizeof(V), 3, 0x210);
}
static void drawMesh(const Mesh* m) { bindVerts(m->v); C3D_DrawElements(GPU_TRIANGLES, m->ni, C3D_UNSIGNED_SHORT, m->i); }
// the texture environment: texture x tint (mode 0), tint only (1), texture x tint added (2: particles, blend set apart)
static void texEnv(int mode) {
	C3D_TexEnv* e = C3D_GetTexEnv(0); C3D_TexEnvInit(e);
	if (mode == 1) { C3D_TexEnvSrc(e, C3D_Both, GPU_PRIMARY_COLOR, 0, 0); C3D_TexEnvFunc(e, C3D_Both, GPU_REPLACE); }
	else { C3D_TexEnvSrc(e, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0); C3D_TexEnvFunc(e, C3D_Both, GPU_MODULATE); }
}
static void blendNormal(void) { C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA); }
static void blendAdd(void) { C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE, GPU_SRC_ALPHA, GPU_ONE); }

// ---- dynamic quads (HUD text, particles, 2D tiles): rebuilt each frame into a ring of linear buffers ----------------
#define QMAX 6000
static V* qbuf[2]; static int qcur, qn, qbase;
static void quad(float x0, float y0, float x1, float y1, float z, float u0, float v0, float u1, float v1) {
	if (qn + 6 > QMAX * 6) return;
	V* q = &qbuf[qcur][qn];
	float P[6][4] = { { x0, y0, u0, v0 }, { x1, y0, u1, v0 }, { x0, y1, u0, v1 }, { x1, y0, u1, v0 }, { x1, y1, u1, v1 }, { x0, y1, u0, v1 } };
	for (int i = 0; i < 6; i++) { q[i].p[0] = P[i][0]; q[i].p[1] = P[i][1]; q[i].p[2] = z; q[i].t[0] = P[i][2]; q[i].t[1] = P[i][3]; q[i].n[0] = q[i].n[1] = 0; q[i].n[2] = 1; }
	qn += 6;
}
static void quadsDraw(void) {
	if (qn <= qbase) return;
	GSPGPU_FlushDataCache(&qbuf[qcur][qbase], sizeof(V) * (qn - qbase));
	bindVerts(qbuf[qcur]); C3D_DrawArrays(GPU_TRIANGLES, qbase, qn - qbase);
	qbase = qn;
}
static void quadsFlip(void) { qcur ^= 1; qn = qbase = 0; }
// text in the 3x5 font, s px a font pixel, at x,y (top-left, y down: the ortho matrix is set that way)
static void text(const char* t, float x, float y, float s) {
	for (; *t; t++, x += 4 * s) {
		const char* g = strchr(GLYPHS, *t >= 'a' && *t <= 'z' ? *t - 32 : *t);
		int gi = g ? (int)(g - GLYPHS) : 40;
		float u0 = (gi % 8) * 8 / 64.0f, v1 = 1 - (gi / 8) * 8 / 64.0f, u1 = u0 + 3 / 64.0f, v0 = v1 - 5 / 64.0f;
		quad(x, y, x + 3 * s, y + 5 * s, 0, u0, v1, u1, v0);
	}
}

// ---- audio: 8 ndsp channels, PCM16 mono at 32 kHz, two buffers each, refilled when played -------------------------
#define AUD_RATE 32728
#define AUD_N 1024
static int audioOn;
static ndspWaveBuf wb[8][2];
static s16* abuf[8][2];
static u32 aphase[8];
static int voices = 4;   // per phase: the music's voices (the CPU's synth work, as a game's mixing)
static void audioFill(int ch, int k, u32 frame) {
	s16* o = abuf[ch][k];
	float base = ch < 2 ? 110.0f * (1 + (frame / 30 % 4) * 0.25f) : 220.0f * (1 + ch);
	for (int i = 0; i < AUD_N; i++) {
		float s = 0;
		int nv = ch < 2 ? voices : 1;
		for (int v = 0; v < nv; v++) {
			u32 ph = aphase[ch] += (u32)((base * (v + 1) * 1.5f) * 65536.0f / AUD_RATE);
			s += ((ph >> 15) & 1 ? 1 : -1) * (0.15f / (v + 1));
		}
		if (ch >= 2 && ((frame + ch * 37) % 90) > 6) s = 0;   // (sound effects: short bursts)
		o[i] = (s16)(s * 12000);
	}
	DSP_FlushDataCache(o, AUD_N * 2);
	ndspChnWaveBufAdd(ch, &wb[ch][k]);
}
static void audioInit(void) {
	if (R_FAILED(ndspInit())) return;   // (no DSP firmware: no sound, logged)
	audioOn = 1;
	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	for (int ch = 0; ch < 8; ch++) {
		ndspChnReset(ch); ndspChnSetInterp(ch, NDSP_INTERP_LINEAR); ndspChnSetRate(ch, AUD_RATE); ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
		float mix[12] = { 0.5f, 0.5f };
		ndspChnSetMix(ch, mix);
		for (int k = 0; k < 2; k++) {
			abuf[ch][k] = linearAlloc(AUD_N * 2);
			memset(&wb[ch][k], 0, sizeof wb[ch][k]);
			wb[ch][k].data_vaddr = abuf[ch][k]; wb[ch][k].nsamples = AUD_N;
			audioFill(ch, k, 0);
		}
	}
}
static void audioTick(u32 frame) {
	if (!audioOn) return;
	for (int ch = 0; ch < 8; ch++) for (int k = 0; k < 2; k++) if (wb[ch][k].status == NDSP_WBUF_DONE) audioFill(ch, k, frame);
}

// ---- the CPU side of the scenes ---------------------------------------------------------------------------------------
// karts: positions along the track, physics in fixed point, ranks sorted each frame
typedef struct { s32 t, v, lane; } Kart;
static Kart karts[16];
// the RPG's NPCs: walking with simple collision against each other
typedef struct { float x, z, dx, dz, ph; } Npc;
static Npc npcs[96];
// A* on a 64x64 grid (the map scene's units), a binary heap
#define G 64
static u8 walls[G * G];
static u16 gcost[G * G], heapv[G * G]; static u32 heapk[G * G]; static int heapn;
static void hpush(u32 k, u16 v) { int i = heapn++; while (i && heapk[(i - 1) / 2] > k) { heapk[i] = heapk[(i - 1) / 2]; heapv[i] = heapv[(i - 1) / 2]; i = (i - 1) / 2; } heapk[i] = k; heapv[i] = v; }
static u16 hpop(void) {
	u16 r = heapv[0]; u32 k = heapk[--heapn]; u16 v = heapv[heapn]; int i = 0;
	for (;;) { int c = 2 * i + 1; if (c >= heapn) break; if (c + 1 < heapn && heapk[c + 1] < heapk[c]) c++; if (heapk[c] >= k) break; heapk[i] = heapk[c]; heapv[i] = heapv[c]; i = c; }
	heapk[i] = k; heapv[i] = v; return r;
}
static int astar(int s, int g) {
	memset(gcost, 0xff, sizeof gcost); heapn = 0; gcost[s] = 0; hpush(0, s);
	int n = 0;
	while (heapn) {
		int c = hpop(); n++;
		if (c == g) return gcost[c];
		int cx = c % G, cy = c / G;
		static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		for (int d = 0; d < 4; d++) {
			int x = cx + D[d][0], y = cy + D[d][1];
			if (x < 0 || y < 0 || x >= G || y >= G || walls[y * G + x]) continue;
			int i = y * G + x; u16 nc = gcost[c] + 1;
			if (nc < gcost[i]) { gcost[i] = nc; hpush(nc + abs(x - g % G) + abs(y - g / G), i); }
		}
	}
	return -n;
}
// LZ77 decode (the streamed assets: chunks made by build.py, read from romfs)
static u8 *lzIn, *lzOut; static u32 lzInN;
static u32 lzDecode(const u8* in, u32 n, u8* out, u32 cap) {
	u32 i = 0, o = 0;
	while (i < n && o < cap) {
		u8 f = in[i++];
		for (int b = 0; b < 8 && i < n && o < cap; b++, f >>= 1) {
			if (f & 1) { if (i + 1 >= n) return o; u16 t = in[i] | in[i + 1] << 8; i += 2; u32 off = (t >> 4) + 1, len = (t & 15) + 3; for (u32 k = 0; k < len && o < cap; k++, o++) out[o] = off <= o ? out[o - off] : 0; }
			else out[o++] = in[i++];
		}
	}
	return o;
}
static FILE* romfsChunk(int k) { char p[48]; snprintf(p, sizeof p, "romfs:/chunk%02d.lz", k % 8); return fopen(p, "rb"); }

// ---- the engine's per-frame work in the 3D scenes (what a game's CPU does besides its own logic): frustum culling of
// the level's bounding spheres against the camera's planes, then skeletons animated (bone matrices from quaternions,
// concatenated down the hierarchy), as character-heavy 3D games do every frame ----------------------------------------
#define SPHERES 4096
static float sph[SPHERES][4];
static C3D_Mtx bones[24][20];
static void engineInit(void) { for (int i = 0; i < SPHERES; i++) { sph[i][0] = frnd() * 80 - 40; sph[i][1] = frnd() * 6; sph[i][2] = frnd() * 80 - 40; sph[i][3] = 0.5f + frnd() * 2; } }
static void engineTick(const C3D_Mtx* view, int nSph, int nSkel, int f) {
	int vis = 0;
	// (three passes: the camera, the shadow's view, the LOD pick - as engines cull for each)
	for (int i = 0; i < 3 * nSph; i++) { const int ii = i % SPHERES; (void)ii;   // (the view matrix's rows as planes: near/left/right/top/bottom, roughly)
		const float* c = sph[i % SPHERES]; float z = view->r[2].x * c[0] + view->r[2].y * c[1] + view->r[2].z * c[2] + view->r[2].w;
		float x = view->r[0].x * c[0] + view->r[0].y * c[1] + view->r[0].z * c[2] + view->r[0].w;
		float y = view->r[1].x * c[0] + view->r[1].y * c[1] + view->r[1].z * c[2] + view->r[1].w;
		if (z < c[3] && fabsf(x) < -z * 0.75f + c[3] && fabsf(y) < -z * 0.5f + c[3]) vis++;
	}
	mix32(vis);
	for (int k = 0; k < nSkel; k++) {
		C3D_Mtx* b = bones[k % 24];
		for (int j = 0; j < 20; j++) {
			float a = sinf((f + j * 7 + k * 13) * 0.05f) * 0.6f; C3D_FQuat q = Quat_RotateY(Quat_RotateX(Quat_Identity(), a, false), a * 0.5f, false);
			C3D_Mtx local; Mtx_FromQuat(&local, q); Mtx_Translate(&local, 0, 0.3f, 0, true);
			if (j == 0) Mtx_Copy(&b[0], &local); else Mtx_Multiply(&b[j], &b[(j - 1) / 2], &local);
		}
		mix32((u32)(b[19].r[0].w * 1000));
	}
}

// ---- the scenes ------------------------------------------------------------------------------------------------------
enum { KART, RPG, BATTLE, STREAM, NSCENES };
static const char* const NAMES[NSCENES] = { "KART-RACE", "RPG-OVERWORLD", "BATTLE-FX", "STREAM-CPU" };
static const int FPS[NSCENES] = { 60, 30, 30, 30 };
static Mesh mTrack, mKart, mWheel, mTerrain, mNpc, mTree, mMonster, mRing;
static C3D_Tex tAsphalt, tGrass, tPart, tFx, tScene, tHalf, tBlur, tMap;
static C3D_RenderTarget *rtScene, *rtHalf, *rtBlur;
static C3D_LightEnv lenv; static C3D_Light lsun, lspot; static C3D_LightLut lutPhong, lutSpot; static C3D_FogLut fog;
static float hill(float x, float z) { return 1.5f * sinf(x * 0.15f) * cosf(z * 0.12f) + 0.6f * sinf(x * 0.5f + z * 0.3f); }

static void sceneInit(void) {
	mTrack = track(SCALE(384), 8);
	mKart = sphere(12, 1.0f, 0.5f, 1.6f); mWheel = sphere(6, 0.35f, 0.35f, 0.2f);
	mTerrain = grid(SCALE(96) < 96 ? SCALE(96) : 96, SCALE(96) < 96 ? SCALE(96) : 96, 40, hill);   // (u16 indices: at most 96x96)
	mNpc = sphere(10, 0.5f, 1.0f, 0.5f); mTree = sphere(6, 1.2f, 2.5f, 1.2f);
	mMonster = sphere(48, 3, 3, 3); mRing = sphere(16, 6, 0.3f, 6);
	C3D_TexInit(&tAsphalt, 64, 64, GPU_RGBA8); texMake(&tAsphalt, 64, 64, 0, 1);
	C3D_TexInit(&tGrass, 128, 128, GPU_RGBA8); texMake(&tGrass, 128, 128, 1, 2);
	C3D_TexInit(&tPart, 32, 32, GPU_RGBA8); texMake(&tPart, 32, 32, 2, 3);
	C3D_TexInit(&tFx, 128, 128, GPU_RGBA8); texMake(&tFx, 128, 128, 3, 4);
	C3D_TexInit(&tMap, 128, 128, GPU_RGBA8); texMake(&tMap, 128, 128, 1, 9);
	for (int i = 0; i < 4; i++) { C3D_TexSetWrap(i == 0 ? &tAsphalt : i == 1 ? &tGrass : i == 2 ? &tFx : &tMap, GPU_REPEAT, GPU_REPEAT); }
	// the battle's render targets: the scene, a half-size bright pass, a quarter-size blur (bloom)
	C3D_TexInitVRAM(&tScene, 256, 512, GPU_RGBA8); rtScene = C3D_RenderTargetCreateFromTex(&tScene, GPU_TEXFACE_2D, 0, GPU_RB_DEPTH24_STENCIL8);
	C3D_TexInitVRAM(&tHalf, 128, 256, GPU_RGBA8); rtHalf = C3D_RenderTargetCreateFromTex(&tHalf, GPU_TEXFACE_2D, 0, -1);
	C3D_TexInitVRAM(&tBlur, 64, 128, GPU_RGBA8); rtBlur = C3D_RenderTargetCreateFromTex(&tBlur, GPU_TEXFACE_2D, 0, -1);
	C3D_TexSetFilter(&tScene, GPU_LINEAR, GPU_LINEAR); C3D_TexSetFilter(&tHalf, GPU_LINEAR, GPU_LINEAR); C3D_TexSetFilter(&tBlur, GPU_LINEAR, GPU_LINEAR);
	// the overworld's lights: a sun (Phong) and a spot light following the player, per fragment
	static const C3D_Material mat = { { 0.25f, 0.25f, 0.25f }, { 0.7f, 0.7f, 0.7f }, { 0.4f, 0.4f, 0.4f }, { 0, 0, 0 }, { 0, 0, 0 } };
	C3D_LightEnvInit(&lenv); C3D_LightEnvMaterial(&lenv, &mat);
	LightLut_Phong(&lutPhong, 20); C3D_LightEnvLut(&lenv, GPU_LUT_D0, GPU_LUTINPUT_LN, false, &lutPhong);
	C3D_LightInit(&lsun, &lenv); C3D_LightColor(&lsun, 1, 0.95f, 0.85f);
	C3D_LightInit(&lspot, &lenv); C3D_LightColor(&lspot, 0.6f, 0.7f, 1.0f);
	LightLut_Spotlight(&lutSpot, C3D_AngleFromDegrees(25)); C3D_LightSpotLut(&lspot, &lutSpot); C3D_LightSpotEnable(&lspot, true);
	FogLut_Exp(&fog, 0.04f, 1.5f, 0.1f, 60.0f);
	for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) walls[y * G + x] = ((x * 7 + y * 13) % 11 == 0) && x % 16 && y % 16;
	lzOut = malloc(256 * 1024);
}

// the camera's matrices: top screen perspective (tilted for the 3DS's portrait-mounted LCDs), bottom too
static void cam(C3D_Mtx* mv, float ex, float ey, float ez, float tx, float ty, float tz) {
	C3D_FVec e = FVec3_New(ex, ey, ez), t = FVec3_New(tx, ty, tz), up = FVec3_New(0, 1, 0);
	Mtx_LookAt(mv, e, t, up, false);
}
static void model(C3D_Mtx* out, const C3D_Mtx* view, float x, float y, float z, float ry, float s) {
	C3D_Mtx m; Mtx_Identity(&m); Mtx_Translate(&m, x, y, z, true); Mtx_RotateY(&m, ry, true); Mtx_Scale(&m, s, s, s);
	Mtx_Multiply(out, view, &m);
}

static int lastFps10 = 600;
static void hud(int scene, int frame, int loop) {
	// the top screen's corner: phase, frame, measured fps (2D, ortho, on top of the scene)
	useProg(0); setProj(&orthoTop); C3D_Mtx id; Mtx_Identity(&id); setMv(&id); plainExtras(0, 0, 0);
	C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); C3D_CullFace(GPU_CULL_NONE); C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
	blendNormal(); C3D_TexBind(0, &fontTex); texEnv(0);
	setTint(0, 0, 0, 0.6f);
	char b[64]; snprintf(b, sizeof b, "%s L%d %05d %d.%d FPS %d", NAMES[scene], LEVEL, frame, lastFps10 / 10, lastFps10 % 10, loop);
	text(b, 3, 3, 2); quadsDraw();
	setTint(1, 1, 0.6f, 1); text(b, 2, 2, 2); quadsDraw();
}

static void drawKart(int f) {
	// logic: 8 karts (x level) round the track, drafting and bumping in fixed point, ranks sorted
	int nk = SCALE(8) > 16 ? 16 : SCALE(8);
	for (int k = 0; k < nk; k++) {
		Kart* q = &karts[k];
		q->v += (rnd() & 31) - 15 + (k * 3); if (q->v < 600) q->v = 600; if (q->v > 1100) q->v = 1100;
		for (int o = 0; o < nk; o++) if (o != k && abs(karts[o].t - q->t) < 200 && karts[o].lane == q->lane) { q->v -= 20; q->lane = (q->lane + 1) & 3; }
		q->t += q->v; mix32(q->t);
	}
	// top: the race (60 fps)
	T("kart: draw on top"); C3D_FrameDrawOn(top); T("kart: on top");
	useProg(0); setProj(&projTop); plainExtras(0, 0, -f * 0.02f);
	C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL); C3D_CullFace(GPU_CULL_BACK_CCW);
	C3D_FogGasMode(GPU_FOG, GPU_PLAIN_DENSITY, false); C3D_FogColor(0x806040); C3D_FogLutBind(&fog);
	float a = karts[0].t / 65536.0f * 0.05f, r = 30 + 6 * sinf(3 * a);
	C3D_Mtx view, mv; cam(&view, cosf(a - 0.12f) * r, 4.5f, sinf(a - 0.12f) * r * 0.6f, cosf(a + 0.08f) * r, 1.0f, sinf(a + 0.08f) * r * 0.6f);
	engineTick(&view, SCALE(4096), SCALE(24), f);
	C3D_TexBind(0, &tAsphalt); texEnv(0); setTint(1, 1, 1, 1); setMv(&view); drawMesh(&mTrack); T("kart: track");
	C3D_TexBind(0, &tGrass); setTint(0.6f, 0.9f, 0.6f, 1); plainExtras(0, 0, 0);
	C3D_Mtx g; Mtx_Identity(&g); Mtx_Translate(&g, 0, -1.5f, 0, true); Mtx_Scale(&g, 1.2f, 0.4f, 1.2f); Mtx_Multiply(&mv, &view, &g); setMv(&mv); drawMesh(&mTerrain);
	for (int k = 0; k < nk; k++) {   // each kart: its body and four wheels, each its own draw (as a game's model parts)
		float ka = karts[k].t / 65536.0f * 0.05f, kr = 30 + 6 * sinf(3 * ka), lane = (karts[k].lane - 1.5f) * 0.12f;
		float x = cosf(ka) * kr * (1 + lane), z = sinf(ka) * kr * 0.6f * (1 + lane), y = 2 * sinf(2 * ka) + 0.6f;
		setTint(0.3f + 0.08f * k, 0.9f - 0.05f * k, 0.4f, 1); texEnv(1);
		model(&mv, &view, x, y, z, -ka, 1); setMv(&mv); drawMesh(&mKart);
		for (int w = 0; w < 4; w++) { model(&mv, &view, x + (w & 1 ? 0.8f : -0.8f), y - 0.4f, z + (w & 2 ? 1 : -1), -ka, 1); setMv(&mv); drawMesh(&mWheel); }
	}
	// dust and boost particles: billboards rebuilt every frame, additive
	C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_COLOR); C3D_CullFace(GPU_CULL_NONE); blendAdd(); C3D_TexBind(0, &tPart); texEnv(0); setTint(1, 0.8f, 0.5f, 0.5f); setMv(&view);
	int np = SCALE(160);
	for (int i = 0; i < np; i++) { float pa = a + (i % 40) * 0.01f, pr = r + ((i * 7) % 9 - 4) * 0.3f, py = (i * 13 % 17) * 0.1f + 0.3f;
		float px = cosf(pa) * pr, pz = sinf(pa) * pr * 0.6f; quad(px - 0.3f, py - 0.3f, px + 0.3f, py + 0.3f, pz, 0, 0, 1, 1); }
	quadsDraw(); blendNormal(); C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false); T("kart: particles");
	// bottom: the map and the ranking (2D)
	C3D_FrameDrawOn(bot);
	useProg(0); setProj(&orthoBot); C3D_Mtx id; Mtx_Identity(&id); setMv(&id); C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); C3D_CullFace(GPU_CULL_NONE);
	C3D_TexBind(0, &tMap); texEnv(0); setTint(0.5f, 0.6f, 0.5f, 1); quad(0, 0, 320, 240, 0, 0, 0, 2, 2); quadsDraw();
	texEnv(1); setTint(0.9f, 0.9f, 0.9f, 1);
	for (int s = 0; s < 96; s++) { float ta = 2 * M_PI * s / 96, tr = 30 + 6 * sinf(3 * ta); float x = 160 + cosf(ta) * tr * 3.2f, y = 120 + sinf(ta) * tr * 2.4f; quad(x - 2, y - 2, x + 2, y + 2, 0, 0, 0, 0, 0); }
	quadsDraw();
	for (int k = 0; k < nk; k++) { float ka = karts[k].t / 65536.0f * 0.05f, kr = 30 + 6 * sinf(3 * ka); float x = 160 + cosf(ka) * kr * 3.2f, y = 120 + sinf(ka) * kr * 2.4f;
		setTint(0.3f + 0.08f * k, 0.9f - 0.05f * k, 0.4f, 1); quad(x - 4, y - 4, x + 4, y + 4, 0, 0, 0, 0, 0); quadsDraw(); }
	C3D_TexBind(0, &fontTex); texEnv(0); setTint(1, 1, 1, 1);
	for (int k = 0; k < nk && k < 8; k++) { char b[24]; snprintf(b, sizeof b, "%d. KART %02d %4ld", k + 1, k, (long)(karts[k].t >> 10)); text(b, 220, 8 + k * 14, 2); }
	quadsDraw();
}

static void drawRpg(int f) {
	int nn = SCALE(32) > 96 ? 96 : SCALE(32);
	for (int i = 0; i < nn; i++) {   // NPCs wander, turn at the edges, keep apart
		Npc* n = &npcs[i];
		if ((rnd() & 63) == 0) { n->dx = frnd() - 0.5f; n->dz = frnd() - 0.5f; }
		n->x += n->dx * 0.1f; n->z += n->dz * 0.1f;
		if (fabsf(n->x) > 30) n->dx = -n->dx;
		if (fabsf(n->z) > 30) n->dz = -n->dz;
		for (int o = i + 1; o < nn; o++) { float dx = npcs[o].x - n->x, dz = npcs[o].z - n->z; if (dx * dx + dz * dz < 1) { n->dx -= dx; n->dz -= dz; } }
		mix32((u32)(n->x * 100) ^ (u32)(n->z * 100) << 16);
	}
	C3D_FrameDrawOn(top);
	useProg(1); setProj(&projTop);
	C3D_LightEnvBind(&lenv);
	float px = sinf(f * 0.004f) * 20, pz = cosf(f * 0.003f) * 20;
	C3D_Mtx view, mv; cam(&view, px, 14, pz + 16, px, 0, pz);
	engineTick(&view, SCALE(8192), SCALE(48), f);
	C3D_FVec sun = FVec4_New(-0.4f, -1, -0.3f, 0); C3D_LightPosition(&lsun, &sun);
	C3D_FVec sp = FVec4_New(0, 6, -4, 1); C3D_LightPosition(&lspot, &sp); C3D_LightSpotDir(&lspot, 0, -1, 0.3f);
	C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL); C3D_CullFace(GPU_CULL_BACK_CCW);
	C3D_FogGasMode(GPU_FOG, GPU_PLAIN_DENSITY, false); C3D_FogColor(0xa0c0e0); C3D_FogLutBind(&fog);
	// lit: texture x the fragment lighting's colours
	C3D_TexEnv* e = C3D_GetTexEnv(0); C3D_TexEnvInit(e); C3D_TexEnvSrc(e, C3D_Both, GPU_TEXTURE0, GPU_FRAGMENT_PRIMARY_COLOR, 0); C3D_TexEnvFunc(e, C3D_Both, GPU_MODULATE);
	C3D_TexEnv* e1 = C3D_GetTexEnv(1); C3D_TexEnvInit(e1); C3D_TexEnvSrc(e1, C3D_Both, GPU_PREVIOUS, GPU_FRAGMENT_SECONDARY_COLOR, 0); C3D_TexEnvFunc(e1, C3D_Both, GPU_ADD);
	C3D_TexBind(0, &tGrass); setTint(1, 1, 1, 1); setMv(&view); drawMesh(&mTerrain);
	int nt = SCALE(40);
	for (int t = 0; t < nt; t++) { float tx = ((t * 37) % 60) - 30.0f, tz = ((t * 53) % 60) - 30.0f; model(&mv, &view, tx, hill(tx, tz) + 2, tz, 0, 1); setMv(&mv); drawMesh(&mTree); }
	for (int i = 0; i < nn; i++) { model(&mv, &view, npcs[i].x, hill(npcs[i].x, npcs[i].z) + 1, npcs[i].z, f * 0.01f + i, 1); setMv(&mv); drawMesh(&mNpc); }
	C3D_TexEnvInit(C3D_GetTexEnv(1)); C3D_LightEnvBind(NULL); C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
	// water: a plain, scrolled, blended plane
	useProg(0); setProj(&projTop); plainExtras(0, f * 0.003f, f * 0.002f); blendNormal(); C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_COLOR);
	C3D_TexBind(0, &tFx); texEnv(0); setTint(0.3f, 0.5f, 0.9f, 0.5f); C3D_Mtx w; Mtx_Identity(&w); Mtx_Translate(&w, 0, -0.6f, 0, true); Mtx_Multiply(&mv, &view, &w); setMv(&mv); drawMesh(&mTerrain);
	// bottom: the party menu (panels and text, redrawn each frame)
	C3D_FrameDrawOn(bot);
	useProg(0); setProj(&orthoBot); C3D_Mtx id; Mtx_Identity(&id); setMv(&id); plainExtras(0, 0, 0); C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); C3D_CullFace(GPU_CULL_NONE);
	texEnv(1);
	for (int p = 0; p < 6; p++) { setTint(0.15f + 0.03f * p, 0.2f, 0.35f, 1); quad(8 + (p % 2) * 156, 8 + (p / 2) * 76, 156 + (p % 2) * 156, 78 + (p / 2) * 76, 0, 0, 0, 0, 0); quadsDraw();
		setTint(0.3f, 0.85f, 0.4f, 1); float hp = 0.5f + 0.5f * sinf(f * 0.02f + p); quad(16 + (p % 2) * 156, 60 + (p / 2) * 76, 16 + (p % 2) * 156 + 120 * hp, 66 + (p / 2) * 76, 0, 0, 0, 0, 0); quadsDraw(); }
	C3D_TexBind(0, &fontTex); texEnv(0); setTint(1, 1, 1, 1);
	for (int p = 0; p < 6; p++) { char b[32]; snprintf(b, sizeof b, "MON %d LV%02d", p + 1, 10 + p * 7); text(b, 16 + (p % 2) * 156, 16 + (p / 2) * 76, 2);
		snprintf(b, sizeof b, "HP %03d/120", (int)(60 + 60 * sinf(f * 0.02f + p))); text(b, 16 + (p % 2) * 156, 36 + (p / 2) * 76, 2); }
	quadsDraw();
}

static void drawBattle(int f) {
	// a new effect texture every 15 frames (a move's animation streamed in): made on the CPU, uploaded (cache flush + DMA)
	if (f % 15 == 0) { texMake(&tFx, 128, 128, 3, f); mix32(f); }
	for (int i = 0; i < 256; i++) mix32(rnd());   // (the battle's damage rolls / AI)
	C3D_Mtx view, mv; cam(&view, 12 * sinf(f * 0.01f), 6, 14 * cosf(f * 0.01f), 0, 2, 0);
	engineTick(&view, SCALE(4096), SCALE(40), f);
	// 1: the scene into its texture (a render target), the two monsters breathing (the GPU wobbles them), particles
	C3D_RenderTargetClear(rtScene, C3D_CLEAR_ALL, 0x102030ff, 0);
	C3D_FrameDrawOn(rtScene);
	C3D_Mtx proj; Mtx_PerspTilt(&proj, C3D_AngleFromDegrees(55), C3D_AspectRatioTop, 0.1f, 100, false);
	useProg(0); setProj(&proj); C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL); C3D_CullFace(GPU_CULL_BACK_CCW); blendNormal();
	C3D_TexBind(0, &tGrass); texEnv(0); setTint(0.7f, 0.8f, 0.7f, 1); plainExtras(0, 0, 0); setMv(&view); drawMesh(&mTerrain);
	C3D_TexBind(0, &tFx);
	int nm = SCALE(2) > 6 ? 6 : SCALE(2);
	for (int m = 0; m < nm; m++) { setTint(m & 1 ? 0.9f : 0.4f, 0.5f, m & 1 ? 0.4f : 0.9f, 1); plainExtras(0.25f * sinf(f * 0.08f + m), 0, f * 0.01f);
		model(&mv, &view, m & 1 ? 5 : -5, 3, (m / 2) * 4.0f - 2, f * 0.01f * (m & 1 ? 1 : -1), 1); setMv(&mv); drawMesh(&mMonster); }
	plainExtras(0, f * 0.02f, 0); setTint(1, 0.9f, 0.3f, 0.7f); model(&mv, &view, 0, 0.5f, 0, f * 0.05f, 1); setMv(&mv); drawMesh(&mRing);
	blendAdd(); C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_COLOR); C3D_CullFace(GPU_CULL_NONE); C3D_TexBind(0, &tPart); setTint(1, 0.6f, 0.2f, 0.6f); plainExtras(0, 0, 0); setMv(&view);
	int np = SCALE(400);
	for (int i = 0; i < np; i++) { float ang = i * 0.37f + f * 0.05f, rr = (i % 50) * 0.1f, h = (i * 7 % 30) * 0.2f;
		float x = cosf(ang) * rr + ((i & 1) ? 5 : -5), z = sinf(ang) * rr; quad(x - 0.25f, h, x + 0.25f, h + 0.5f, z, 0, 0, 1, 1); }
	quadsDraw(); blendNormal();
	// 2: the bright pass at half size, 3: the blur at quarter size (each reads the last as a texture). The render
	// targets are in the screens' own layout (the 3DS's LCDs are mounted sideways: 240 x 400 for the top), so these
	// passes draw in that buffer space with a plain ortho, texel for texel
	C3D_Mtx id; Mtx_Identity(&id);
	C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); C3D_CullFace(GPU_CULL_NONE);
	C3D_Mtx oH, oB, oT; Mtx_Ortho(&oH, 0, 120, 0, 200, 0, 1, true); Mtx_Ortho(&oB, 0, 60, 0, 100, 0, 1, true); Mtx_Ortho(&oT, 0, 240, 0, 400, 0, 1, true);
	C3D_FrameDrawOn(rtHalf); setProj(&oH); setMv(&id); C3D_TexBind(0, &tScene); texEnv(0); setTint(0.55f, 0.5f, 0.45f, 1); quad(0, 0, 120, 200, 0, 0, 0, 240 / 256.0f, 400 / 512.0f); quadsDraw();
	C3D_FrameDrawOn(rtBlur); setProj(&oB); C3D_TexBind(0, &tHalf); blendAdd(); setTint(0.25f, 0.25f, 0.25f, 1);
	for (int k = 0; k < 4; k++) { float dx = (k & 1 ? 1 : -1) / 128.0f, dy = (k & 2 ? 1 : -1) / 256.0f; quad(0, 0, 60, 100, 0, dx, dy, 120 / 128.0f + dx, 200 / 256.0f + dy); }
	quadsDraw(); blendNormal();
	// 4: the top screen: the scene, the bloom added
	C3D_FrameDrawOn(top); setProj(&oT); setMv(&id); C3D_TexBind(0, &tScene); setTint(1, 1, 1, 1); quad(0, 0, 240, 400, 0, 0, 0, 240 / 256.0f, 400 / 512.0f); quadsDraw();
	blendAdd(); C3D_TexBind(0, &tBlur); setTint(0.35f, 0.35f, 0.35f, 1); quad(0, 0, 240, 400, 0, 0, 0, 60 / 64.0f, 100 / 128.0f); quadsDraw(); blendNormal();
	// bottom: the move buttons and the HP bars
	C3D_FrameDrawOn(bot); setProj(&orthoBot); setMv(&id); texEnv(1);
	for (int b = 0; b < 4; b++) { int sel = (f / 40) % 4 == b; setTint(sel ? 0.9f : 0.3f, sel ? 0.6f : 0.3f, 0.2f, 1); quad(10 + (b % 2) * 152, 120 + (b / 2) * 58, 158 + (b % 2) * 152, 172 + (b / 2) * 58, 0, 0, 0, 0, 0); }
	setTint(0.2f, 0.8f, 0.3f, 1); quad(10, 20, 10 + 300 * (0.5f + 0.5f * sinf(f * 0.03f)), 34, 0, 0, 0, 0, 0); setTint(0.8f, 0.3f, 0.2f, 1); quad(10, 60, 10 + 300 * (0.5f + 0.5f * cosf(f * 0.025f)), 74, 0, 0, 0, 0, 0);
	quadsDraw();
	C3D_TexBind(0, &fontTex); texEnv(0); setTint(1, 1, 1, 1); static const char* const MV[4] = { "TACKLE", "EMBER", "SURF", "PROTECT" };
	for (int b = 0; b < 4; b++) text(MV[b], 24 + (b % 2) * 152, 140 + (b / 2) * 58, 3);
	quadsDraw();
}

static u32 streamBytes;
static void drawStream(int f) {
	// the CPU's turn: A* for the map's units, LZ chunks decoded, a romfs file read and memory churned at intervals,
	// a texture copied by the GX DMA every frame (as games move streamed data into VRAM-side buffers)
	int ns = SCALE(4);
	for (int s = 0; s < ns; s++) { int a = (rnd() % G) + (rnd() % G) * G, b = (rnd() % G) + (rnd() % G) * G; if (!walls[a] && !walls[b]) mix32(astar(a, b)); }
	if (f % 120 == 0) {   // a "map load": the next chunk from romfs, and allocations made and freed
		FILE* fp = romfsChunk(f / 120);
		if (fp) { fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET); free(lzIn); lzIn = malloc(n); lzInN = fread(lzIn, 1, n, fp); fclose(fp); mix32(lzInN); }
		void* blk[24]; for (int i = 0; i < 24; i++) blk[i] = linearAlloc(16 * 1024 + (rnd() & 0x3fff)); for (int i = 0; i < 24; i++) linearFree(blk[i]);
	}
	if (lzIn && lzInN) { u32 want = SCALE(48) * 1024, done = 0; while (done < want) { u32 n = lzDecode(lzIn, lzInN, lzOut, 256 * 1024); done += n ? n : want; mix32(lzOut[n / 2]); } streamBytes += done; }
	C3D_SyncTextureCopy((u32*)tGrass.data, 0, (u32*)tMap.data, 0, 128 * 128 * 4, 8);
	// top and bottom: a tile map and the units, 2D, many small quads in one batch each
	C3D_FrameDrawOn(top);
	useProg(0); setProj(&orthoTop); C3D_Mtx id; Mtx_Identity(&id); setMv(&id); plainExtras(0, 0, 0); C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); C3D_CullFace(GPU_CULL_NONE);
	C3D_TexBind(0, &tMap); texEnv(0); setTint(1, 1, 1, 1);
	int scx = f % 16;
	for (int y = 0; y < 15; y++) for (int x = 0; x < 26; x++) { float u = ((x + y * 3 + f / 16) % 8) / 8.0f; quad(x * 16 - scx, y * 16, x * 16 + 16 - scx, y * 16 + 16, 0, u, 1, u + 0.125f, 0.875f); }
	quadsDraw();
	C3D_TexBind(0, &tPart); setTint(1, 0.9f, 0.4f, 1);
	int nu = SCALE(200);
	for (int i = 0; i < nu; i++) { float x = (i * 37 + f) % 400, y = (i * 53 + f / 2) % 240; quad(x, y, x + 12, y + 12, 0, 0, 0, 1, 1); }
	quadsDraw();
	C3D_FrameDrawOn(bot); setProj(&orthoBot); C3D_TexBind(0, &tMap); setTint(0.8f, 0.8f, 1, 1);
	for (int y = 0; y < 15; y++) for (int x = 0; x < 20; x++) quad(x * 16, y * 16, x * 16 + 16, y * 16 + 16, 0, 0, 1, 0.125f, 0.875f);
	quadsDraw();
	C3D_TexBind(0, &fontTex); setTint(1, 1, 1, 1); char b[48]; snprintf(b, sizeof b, "STREAMED %lu KB", (unsigned long)(streamBytes >> 10)); text(b, 8, 220, 2); quadsDraw();
#ifdef FONTDBG
	texEnv(1); setTint(0, 0, 0, 1); quad(0, 0, 192, 192, 0, 0, 0, 0, 0); quadsDraw(); texEnv(0); setTint(1, 1, 1, 1);
	quad(0, 0, 192, 192, 0, 0, 1, 1, 0); quadsDraw(); text("0123456789 ABCDEFGHIJKLM", 200, 10, 2); text("NOPQRSTUVWXYZ .:/-", 200, 30, 2); quadsDraw();
#endif
}

int main(void) {
	gfxInitDefault(); T("gfx");
	romfsInit(); T("romfs");
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 4); T("c3d");
	top = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8); C3D_RenderTargetSetOutput(top, GFX_TOP, GFX_LEFT, DISPLAY_FLAGS);
	bot = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8); C3D_RenderTargetSetOutput(bot, GFX_BOTTOM, GFX_LEFT, DISPLAY_FLAGS);
	plainDvlb = DVLB_ParseFile((u32*)plain_shbin, plain_shbin_size); shaderProgramInit(&plainProg); shaderProgramSetVsh(&plainProg, &plainDvlb->DVLE[0]);
	litDvlb = DVLB_ParseFile((u32*)lit_shbin, lit_shbin_size); shaderProgramInit(&litProg); shaderProgramSetVsh(&litProg, &litDvlb->DVLE[0]);
	uPlainProj = shaderInstanceGetUniformLocation(plainProg.vertexShader, "projection"); uPlainMv = shaderInstanceGetUniformLocation(plainProg.vertexShader, "modelView");
	uPlainWob = shaderInstanceGetUniformLocation(plainProg.vertexShader, "wobble"); uPlainUv = shaderInstanceGetUniformLocation(plainProg.vertexShader, "uvoff");
	uPlainTint = shaderInstanceGetUniformLocation(plainProg.vertexShader, "tint");
	uLitProj = shaderInstanceGetUniformLocation(litProg.vertexShader, "projection"); uLitMv = shaderInstanceGetUniformLocation(litProg.vertexShader, "modelView");
	uLitTint = shaderInstanceGetUniformLocation(litProg.vertexShader, "tint");
	C3D_AttrInfo* ai = C3D_GetAttrInfo(); AttrInfo_Init(ai); AttrInfo_AddLoader(ai, 0, GPU_FLOAT, 3); AttrInfo_AddLoader(ai, 1, GPU_FLOAT, 2); AttrInfo_AddLoader(ai, 2, GPU_FLOAT, 3);
	Mtx_PerspTilt(&projTop, C3D_AngleFromDegrees(55), C3D_AspectRatioTop, 0.1f, 200, false);
	Mtx_PerspTilt(&projBot, C3D_AngleFromDegrees(55), C3D_AspectRatioBot, 0.1f, 200, false);
	Mtx_OrthoTilt(&orthoTop, 0, 400, 240, 0, 0, 1, true); Mtx_OrthoTilt(&orthoBot, 0, 320, 240, 0, 0, 1, true);
	texScratch = linearAlloc(128 * 128 * 4);
	qbuf[0] = linearAlloc(sizeof(V) * QMAX * 6); qbuf[1] = linearAlloc(sizeof(V) * QMAX * 6);
	T("targets+shaders"); fontMake(); T("font"); engineInit(); sceneInit(); T("scenes"); audioInit(); T("audio %d", audioOn);
	FILE* log = fopen("sdmc:/3dsstress.log", "a");
	if (log) { fprintf(log, "# 3dsstress level %d, %d frames a phase at 60 Hz, audio %s\nloop\tphase\tframes\tmissed_vblanks\tcpu_ms\tgpu_ms\tchecksum\n", LEVEL, PHASE_FRAMES60, audioOn ? "on" : "off (no DSP firmware)"); fflush(log); }
	u64 tick0 = svcGetSystemTick();
	for (int loop = 0; aptMainLoop() && (LOOPS == 0 || loop < LOOPS); loop++) {
		for (int sc = 0; sc < NSCENES && aptMainLoop(); sc++) {
			rs = 0x3d5u + sc * 7919u; chk = 2166136261u; voices = sc == STREAM ? 2 : sc == BATTLE ? 6 : 4;
			free(lzIn); lzIn = NULL; lzInN = 0; streamBytes = 0;   // (the stream starts from nothing each time: same checksum every loop)
			memset(karts, 0, sizeof karts); for (int k = 0; k < 16; k++) { karts[k].t = k * 300; karts[k].v = 700 + k * 10; karts[k].lane = k & 3; }
			for (int i = 0; i < 96; i++) { npcs[i].x = frnd() * 60 - 30; npcs[i].z = frnd() * 60 - 30; npcs[i].dx = frnd() - 0.5f; npcs[i].dz = frnd() - 0.5f; }
			C3D_FrameRate(FPS[sc]);
			int frames = PHASE_FRAMES60 * FPS[sc] / 60;
			u64 p0 = svcGetSystemTick(), w0 = p0; double cpu = 0, gpu = 0; int fpsN = 0;
			for (int f = 0; f < frames && aptMainLoop(); f++) {
				hidScanInput();
				if (hidKeysDown() & KEY_START) goto out;
				audioTick(f);
				T("frame %d begin", f); C3D_FrameBegin(C3D_FRAME_SYNCDRAW);   // (waits for the GPU and the vblank: not counted as CPU work)
				T("frame %d began", f);
				u64 c0 = svcGetSystemTick();
				quadsFlip();
				C3D_RenderTargetClear(top, C3D_CLEAR_ALL, 0x304060ff, 0); C3D_RenderTargetClear(bot, C3D_CLEAR_ALL, 0x101018ff, 0);
				T("cleared"); if (sc == KART) drawKart(f); else if (sc == RPG) drawRpg(f); else if (sc == BATTLE) drawBattle(f); else drawStream(f);
				T("scene drawn");
				C3D_FrameDrawOn(top); hud(sc, f, loop);
				cpu += (svcGetSystemTick() - c0) / (double)CPU_TICKS_PER_MSEC;
				T("frame end"); C3D_FrameEnd(0); T("frame ended");
#ifdef TRACE
				trFrames++;
#endif
				gpu += C3D_GetDrawingTime();
				if (++fpsN == FPS[sc]) { u64 t = svcGetSystemTick(); lastFps10 = (int)(10.0 * FPS[sc] * CPU_TICKS_PER_MSEC * 1000 / (double)(t - w0)); w0 = t; fpsN = 0; }
			}
			double ms = (svcGetSystemTick() - p0) / (double)CPU_TICKS_PER_MSEC;
			long missed = (long)(ms * 60 / 1000 + 0.5) - (long)frames * 60 / FPS[sc];
			if (log) { fprintf(log, "%d\t%s\t%d\t%ld\t%.2f\t%.2f\t%08lx\n", loop, NAMES[sc], frames, missed, cpu / frames, gpu / frames, (unsigned long)chk); fflush(log); }
		}
	}
out:
	if (log) { fprintf(log, "# done after %.1f s\n", (svcGetSystemTick() - tick0) / (double)CPU_TICKS_PER_MSEC / 1000); fclose(log); }
	if (audioOn) ndspExit();
	C3D_Fini(); romfsExit(); gfxExit();
	return 0;
}
