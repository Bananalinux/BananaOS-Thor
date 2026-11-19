/* n64stress - shared game-frame state (own code, GPL-3.0) */
#ifndef GAME_H
#define GAME_H
#include "n64.h"
#include "rdp.h"
#include "g3d.h"
#include "audio.h"
#include "gen/data.h"

#ifndef LEVEL
#define LEVEL 5
#endif
#define LV(x) ((x) * LEVEL / 5)

typedef struct {
	const char *name;
	u32 vpt;          /* vblanks per logic tick: 1 = 60 fps, 2 = 30 fps */
	u32 voices;       /* sequencer voices mixed */
	int stream;       /* ADPCM stream voice */
	void (*load)(void);
	void (*tick)(u32 t);
} Scene;

extern const Scene *const scenes[NPHASES];
extern u32 g_tick, g_phase, g_loop, g_load_pm, g_lag_total, g_vbl, g_work;
extern u32 g_fb_draw, g_fb_prev;
extern u32 g_ck;
static inline void ck(u32 v) { g_ck = (g_ck ^ v) * 16777619u; }
u32 rnd(void);
void rnd_seed(u32 s);

static inline u32 tex(u32 off) { return KSEG0(RAM_ASSETS + off); }
static inline u32 rgba16(u32 r, u32 g, u32 b) { return ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | 1; }

void frame_begin(u32 clear16, int clear_z);    /* color image, scissor, clear (fill mode) */
void mode_text(void);
void text(int x, int y, const char *s, u32 rgba);
void text_num(int x, int y, u32 v, int digits, u32 rgba);
char *fmt_num(char *p, u32 v, int digits);
#endif
