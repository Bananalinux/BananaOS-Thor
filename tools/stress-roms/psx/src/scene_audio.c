/* psxstress scene 4 - "audio": all 24 SPU voices + reverb, with the CPU busy unpacking streamed data, 60 fps.
   22 sequencer tracks keyed on/off every step with per-frame vibrato pitch writes, 2 streamed voices fed through
   ring buffers in SPU RAM (DMA4 every frame, loop flags patched by the CPU), and the LZSS decoder unpacking
   ~12 KB a frame with a 24 KB "sector burst" every second - the stand-in for CD streaming (a bare EXE has no
   disc). On screen: a menu/loading screen - 24 VU bars, a lit rotating 3D logo, a starfield, scrolling text.
   GPL-3.0. */
#include "stress.h"

#define LZ_FRAME L(3072, 12288)       /* L5: ~7 KB a frame = 2x CD (300 KB/s) unpacked at this data's 1.34:1 */
#define LZ_BURST L(1024, 4096)
#define NSTAR L(80, 240)

static struct mesh logo[2];
static SVEC logo_v[2][110], logo_n[2][60];
static struct face logo_f[2][60];
static struct agent notes[32];
static MATRIX lworld;
static u32 st_hash;
static u8 vu[24];

static const struct tilespec audio_tiles[16] = {
	{ T_PAINT, 0, C555(20, 40, 120), C555(140, 200, 255) }, { T_PAINT, 0, C555(120, 30, 20), C555(255, 200, 120) },
	{ T_CHECKER, 0, C555(30, 30, 40), C555(120, 120, 140) }, { T_RADIAL, 0, C555(40, 40, 120), C555(220, 230, 255) },
	{ T_WINDOWS, 7, C555(20, 20, 30), C555(140, 240, 160) }, { T_STRIPE, 0, C555(20, 20, 20), C555(250, 200, 40) },
	{ T_NOISE, 0, C555(10, 10, 20), C555(60, 60, 90) },     { T_SMOKE, 0, C555(30, 20, 40), C555(200, 160, 240) },
	{ T_BRICK, 0, C555(40, 40, 40), C555(160, 160, 160) },  { T_WATER, 0, C555(10, 30, 90), C555(120, 200, 255) },
	{ T_TIRE, 0, C555(10, 10, 10), C555(200, 200, 200) },   { T_TREE, 0, C555(20, 60, 20), C555(120, 200, 80) },
	{ T_MOUNT, 1, C555(60, 70, 110), C555(230, 230, 250) }, { T_RADIAL, 0, C555(140, 30, 0), C555(255, 240, 160) },
	{ T_CHAR, 1, C555(60, 20, 20), C555(250, 200, 160) },   { T_PAINT, 0, C555(60, 60, 60), C555(250, 250, 250) },
};

static void audio_load(void)
{
	tex_build(audio_tiles, 640, 640, 480);
	r3d_tpage = TPAGE(640, 0, 0, 0); r3d_clut_y = 480; r3d_semi = 0;
	struct mesh_build b;
	mb_begin(&b, &logo[0], logo_v[0], logo_n[0], logo_f[0], 110, 60);
	mb_box(&b, 0, 0, 0, 900, 260, 260, 3, 0, 0x808080);
	mb_end(&b);
	mb_begin(&b, &logo[1], logo_v[1], logo_n[1], logo_f[1], 110, 60);
	mb_box(&b, 0, 0, 0, 260, 900, 260, 3, 1, 0x808080);
	mb_end(&b);
	for (int i = 0; i < 32; i++) {
		notes[i].x = (rnd() % 320) << 8; notes[i].y = (rnd() % 200) << 8;
		notes[i].vx = notes[i].vy = notes[i].tx = notes[i].ty = 0; notes[i].kind = i; notes[i].timer = 0;
	}
	gte_scene_setup(256, 1365, 1024, RGB(0, 0, 0), RGB(40, 40, 60));
	memset(&lworld, 0, sizeof lworld);
	lworld.m[0][0] = -2000; lworld.m[0][1] = -2500; lworld.m[0][2] = -2400;
	lworld.m[1][0] = 3000; lworld.m[1][2] = -2600;
	lworld.m[2][1] = 3500;
	memset(vu, 0, sizeof vu);
	stream_start();
}

static void audio_frame(u32 f)
{
	u32 *p;
	/* the streaming work: unpack data as it "arrives", a whole sector run every second */
	lz_run(LZ_FRAME + (f % 60 == 30 ? LZ_BURST : 0));
	stream_tick();
	ovl->update(notes, 32, f, 320, 200);
	u32 h = hmix(0x41554449, f);

	add_fill(OT_LEN - 1, 0, 0, 320, 240, RGB(8, 6, 20));
	/* starfield (3 speeds) */
	for (int i = 0; i < NSTAR; i++) {
		if (!(p = prim(OT_LEN - 2, 3))) break;
		s32 sp = 1 + (i % 3), x = 320 - (s32)((i * 97 + f * sp) % 330), y = (i * 53) % 240;
		u32 lum = 40 + sp * 30;
		p[1] = 0x74000000u | RGB(lum, lum, lum); p[2] = XY(x, y);
		p[3] = ((u32)CLUT(640, 483) << 16) | ((28) << 8) | (192 + 28);
	}
	add_tpage(OT_LEN - 2, TPAGE(640, 0, 1, 0));
	/* VU bars: one per voice, from the sequencer's gates (G4 gradients) */
	for (int v = 0; v < 24; v++) {
		int g = v < 22 ? seq_gate(v) : 40 + ((isin(f * 50 + v * 1000) * 20) >> 12);
		u32 lvl = g > 0 ? 30 + (seq_note(v) & 31) + g : 0;
		vu[v] = lvl > vu[v] ? lvl : vu[v] > 2 ? vu[v] - 2 : 0;
		if (!(p = prim(20, 8))) break;
		s32 x = 16 + v * 12, top = 228 - vu[v];
		p[1] = 0x38000000u | RGB(255, 40, 40); p[2] = XY(x, top);
		p[3] = RGB(255, 40, 40); p[4] = XY(x + 9, top);
		p[5] = RGB(40, 220, 60); p[6] = XY(x, 228);
		p[7] = RGB(40, 220, 60); p[8] = XY(x + 9, 228);
		h = hmix(h, vu[v]);
	}
	/* rotating, lit 3D logo */
	MATRIX r1, r2, rm;
	mat_roty(&r1, f * 23);
	mat_rotx(&r2, f * 11);
	mat_mul(&r1, &r2, &rm);
	for (int k = 0; k < 2; k++) {
		rm.t[0] = 0; rm.t[1] = -400; rm.t[2] = 4200;
		gte_set_rot(&rm);
		gte_set_trans(&rm);
		gte_set_lights(&lworld, &rm);
		xform_verts(logo[k].v, logo[k].nv);
		draw_faces(&logo[k], 3, 0);
	}
	/* floating notes (overlay AI) as small additive sprites */
	for (int i = 0; i < 32; i++) {
		if (!(p = prim(30, 3))) break;
		p[1] = 0x7E606060u; p[2] = XY(notes[i].x >> 8, notes[i].y >> 8);
		p[3] = ((u32)CLUT(640, 483) << 16) | (16 << 8) | (192 + 16);
		h = hmix(h, notes[i].x ^ notes[i].y);
	}
	add_tpage(30, TPAGE(640, 0, 1, 0));
	/* scrolling credits line */
	static const char msg[] = "PSXSTRESS - 24 VOICES - REVERB - STREAMED MUSIC - DATA UNPACKED EVERY FRAME - ";
	char line[54];
	u32 off = (f / 4) % (sizeof msg - 1);
	for (int i = 0; i < 53; i++) line[i] = msg[(off + i) % (sizeof msg - 1)];
	line[53] = 0;
	text(2, 26, line, RGB(100, 120, 128));
	st_hash = hmix(h, r3d_faces_drawn);
}

static u32 audio_hash(void) { return st_hash; }

const struct scene scene_audio = { "audio", 1, audio_load, audio_frame, audio_hash };
