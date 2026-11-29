/* pspstress - audio: one mixing thread feeds all 8 sceAudio hardware channels with blocking output, double
 * buffered, the way games run a sound thread (BGM + SE channels). Fixed-point synthesis: a 3-voice sequenced
 * BGM, bass, noise drums, and SE channels triggered by the game thread (explosions, hits, UI). In the
 * audio+CPU phase every channel runs 4 voices through a state-variable filter and an echo line, like the
 * software mixers games do on the CPU. GPL-3.0, own code. */
#include "stress.h"

#define NS AUDIO_SAMPLES
static s16 abuf[8][2][NS * 2] __attribute__((aligned(64)));
static s16 echo[8][2048];

typedef struct { u32 ph, inc; s32 env, decay, vol; u32 wave; } Voice;
static Voice vo[8][6];
static s32 flt_lp[8], flt_bp[8];
static u32 noise = 0xACE1u;
static u32 echo_pos;

volatile u32 g_aud_buffers;      /* buffers output since boot (all channels) */
volatile int g_aud_heavy;        /* set by the game thread in the audio+CPU phase */
volatile u32 g_sfx_req[8];       /* game thread bumps these to trigger SE */
static u32 sfx_seen[8];

static const u16 note_inc[24] = {   /* 44.1 kHz 32-bit phase increments >> 13, 2 octaves from A3 */
	2612, 2767, 2932, 3106, 3291, 3487, 3694, 3914, 4146, 4393, 4654, 4931,
	5224, 5535, 5864, 6212, 6582, 6973, 7388, 7827, 8292, 8785, 9308, 9861 };

static inline s32 osc(Voice *v) {
	v->ph += v->inc;
	s32 s;
	switch (v->wave) {
	case 0: s = (v->ph & 0x80000000u) ? 0x3000 : -0x3000; break;          /* square */
	case 1: s = (s32)(v->ph >> 18) - 0x2000; break;                        /* saw */
	case 2: { s32 t = (s32)(v->ph >> 17); s = (t < 0x4000 ? t : 0x7FFF - t) - 0x2000; break; } /* triangle */
	default: noise = (noise >> 1) ^ (-(noise & 1u) & 0xB400u); s = (s32)(noise & 0x3FFF) - 0x2000; break;
	}
	s = (s * (v->env >> 16)) >> 15;
	v->env -= v->decay;
	if (v->env < 0) v->env = 0;
	return s;
}

static void trigger(Voice *v, int note, int wave, s32 decay) {
	v->ph = 0;
	v->inc = (u32)note_inc[note % 24] << ((note / 24) + 13);
	v->wave = (u32)wave;
	v->env = 0x7FFF0000;
	v->decay = decay;
}

static void render(int ch, s16 *out, u32 blk) {
	int nv = g_aud_heavy ? 4 : (ch < 3 ? 3 : 1);
	/* sequencer: one step per buffer (~23 ms), patterns from the buffer index */
	if (ch == 0 && (blk & 3) == 0) {
		static const u8 mel[16] = { 0, 3, 7, 10, 12, 10, 7, 3, 5, 8, 12, 15, 17, 15, 12, 8 };
		trigger(&vo[0][(blk >> 2) % 3], mel[(blk >> 2) & 15] + 12, (int)((blk >> 6) % 3), 0x00300000);
	}
	if (ch == 1 && (blk & 7) == 0) trigger(&vo[1][0], (int)((blk >> 5) & 7), 1, 0x00100000);
	if (ch == 2 && (blk & 3) == 0) trigger(&vo[2][(blk >> 2) & 1], 0, 3, (blk & 4) ? 0x01000000 : 0x00400000);
	if (ch >= 3 && g_sfx_req[ch] != sfx_seen[ch]) {
		sfx_seen[ch] = g_sfx_req[ch];
		for (int i = 0; i < nv; i++) trigger(&vo[ch][i], (int)((sfx_seen[ch] * 7 + (u32)i * 5) % 36), (ch + i) & 3, 0x00200000 + i * 0x40000);
	}
	if (g_aud_heavy && (blk & 1) == 0)   /* dense SE / ambience in the audio phase */
		trigger(&vo[ch][(blk >> 1) % 4], (int)((blk * 5 + (u32)ch * 3) % 48), (int)(blk + (u32)ch) & 3, 0x00080000);
	s32 lp = flt_lp[ch], bp = flt_bp[ch];
	s16 *ec = echo[ch];
	for (int i = 0; i < NS; i++) {
		s32 s = 0;
		for (int v = 0; v < nv; v++) s += osc(&vo[ch][v]);
		if (g_aud_heavy) {   /* Chamberlin state-variable filter + echo */
			lp += (bp * 3) >> 4;
			s32 hp = s - lp - ((bp * 5) >> 3);
			bp += (hp * 3) >> 4;
			if (bp > 0x20000) bp = 0x20000; if (bp < -0x20000) bp = -0x20000;
			if (lp > 0x20000) lp = 0x20000; if (lp < -0x20000) lp = -0x20000;
			u32 ep = (echo_pos + (u32)i) & 2047;
			s = lp + (ec[ep] >> 1);
			ec[ep] = (s16)(s >> 1);
		}
		if (s > 32767) s = 32767; if (s < -32768) s = -32768;
		out[i * 2] = (s16)s;
		out[i * 2 + 1] = (s16)((s * 3) >> 2);
	}
	flt_lp[ch] = lp; flt_bp[ch] = bp;
}

static int audio_thread(u32 args, void *argp) {
	(void)args; (void)argp;
	for (int c = 0; c < 8; c++) sceAudioChReserve(c, NS, 0);
	u32 blk = 0;
	for (;;) {
		for (int c = 0; c < 8; c++) {
			s16 *b = abuf[c][blk & 1];
			render(c, b, blk);
			sceAudioOutputPannedBlocking(c, 0x2800, 0x2800, b);
			g_aud_buffers++;
		}
		echo_pos += NS;
		blk++;
	}
	return 0;
}

void audio_start(void) {
	int th = sceKernelCreateThread("snd_mix", audio_thread, 0x12, 0x8000, THREAD_ATTR_USER, 0);
	sceKernelStartThread(th, 0, 0);
}
