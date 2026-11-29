/* pspstress - shared declarations. GPL-3.0, own code. */
#ifndef STRESS_H
#define STRESS_H
#include "ge.h"
#include "ovl.h"

#ifndef LEVEL
#define LEVEL 5                     /* 5 = realistic; L1..L10 scale entity/polygon/sprite counts */
#endif
#define SCALE(n) (((n) * LEVEL + 2) / 5)
#ifndef PHASE_FRAMES
#define PHASE_FRAMES 1500           /* 25 s at 59.94 Hz */
#endif
#ifndef LOOPS
#define LOOPS 0                     /* 0 = attract loop forever (soak); n = exit after n loops (PC checks) */
#endif
#ifndef PCVERIFY
#define PCVERIFY 0                  /* 1 = emit PPSSPP debug screenshots + output (PC verification only) */
#endif
#define NPHASES 4
#define AUDIO_SAMPLES 1024

/* main.c */
extern u32 g_state;                 /* running per-phase state checksum (scenes fold into it) */
extern int g_fbi;                   /* framebuffer being drawn (0/1) */
extern u32 g_frame;                 /* frames since boot */
void hud_text(int x, int y, const char *s, u32 color);
void hud_box(int x, int y, int w, int h, u32 color);
void sfx(int ch);

/* audio.c */
extern volatile u32 g_aud_buffers;
extern volatile int g_aud_heavy;
extern volatile u32 g_sfx_req[8];
void audio_start(void);

/* vfpu.S */
void vfpu_xform4(const float *m, const float *in, float *out, int n);
void vfpu_matmul4(float *out, const float *a, const float *b);
void vfpu_scale_add(float *dst, const float *src, int n4, const float *k4);

/* res.c - shared assets, generated at scene load (the "loading" spike) */
#define TERR_N 48                   /* cells per side */
#define TERR_CHUNK 16
extern u8 tex_terrain[2][128 * 128];
extern u32 clut_terrain[2][256];
extern u8 tex_char[64 * 64];
extern u32 clut_team[4][256];
extern u32 tex_part[32 * 32];
extern u8 tex_prop[4][64 * 64];
extern u32 clut_prop[256];
extern u8 tex_lava[64 * 64];
extern u32 clut_lava[256];
extern u8 tex_tiles[256 * 128];     /* 256x256 CLUT4 */
extern u32 clut_tiles[256];
extern u8 tex_units[256 * 256];     /* CLUT8 unit sheet */
extern u8 tex_anim[8][64 * 64];     /* animation frames streamed into VRAM */
extern u32 clut_units[2][256];
extern u8 tex_bgfar[256 * 128];
extern u32 clut_bgfar[256];
extern MeshV terr_v[(TERR_N + 1) * (TERR_N + 1)];
extern u16 terr_i[(TERR_N / TERR_CHUNK) * (TERR_N / TERR_CHUNK)][TERR_CHUNK * TERR_CHUNK * 6];
extern SkinV char_v[];
extern u16 char_i[];
extern int char_nidx;
extern MeshV box_v[36];

void res_gen_terrain(float amp, u32 seed);
float terrain_h(float x, float z);
void res_gen_textures(int phase);
void res_gen_char(void);
void gen_tex_t8(u8 *t, int w, int h, int kind, u32 seed);
void gen_clut(u32 *c, u32 c0, u32 c1, u32 c2, int alpha0);
void lava_update(int f);

typedef struct {
	float x, z, y, head, anim, speed;
	int team, state, target, hp;
	mat4 world, bone[4];
} Char;
void char_update_bones(Char *c);
void draw_char(const Char *c);
void setup_light(u32 ambient, float lx, float ly, float lz, u32 fogcol, float fnear, float ffar);
int draw_terrain(float cx, float cz, float fx, float fz, int maxchunks);
void draw_box(const mat4 *w, u32 tex_vram_off, int clutsel);
void draw_particles3d(const Particle *p, int n, const mat4 *view, u32 blendfix);

/* scene1.c helpers shared by the 3D scenes */
void chars_init(Char *c, int n, float spread);
u32 chars_update(Char *c, int n, int f);
void upload_props(void);
void sky_gradient(u32 top, u32 bottom);
void blob_shadows(const Char *c, int n);
void burst(Particle *p, int cap, int n, float x, float y, float z, int kind);

void scene1_load(void); void scene1_frame(int f);
void scene2_load(void); void scene2_frame(int f);
void scene3_load(void); void scene3_frame(int f);
void scene4_load(void); void scene4_frame(int f);

#endif
