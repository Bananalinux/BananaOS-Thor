/* n64stress - audio the way an N64 audio library works, but mixed on the CPU (own code, GPL-3.0):
 * a sequencer advanced once per vblank, up to 16 resampling voices with envelopes and pan, an ADPCM voice streamed
 * from the cart by PI DMA, and 16-bit stereo buffers queued to the AI (2-entry FIFO) at 32 kHz. */
#include "audio.h"
#include "gen/data.h"

#define BUF_BYTES 0x1A00
#define RING_BYTES 0x8000
#define CHUNK 512

typedef struct {
	const s16 *d; u32 len, loop; s32 loops;     /* loop < 0: one-shot */
	u32 pos, step;                              /* 16.16 */
	s32 env, att, dec, sus, rel, stage;          /* env 0..65535; stage 0 attack 1 decay 2 sustain 3 release 4 off */
	s32 vl, vr;
} Voice;

static Voice v[NVOICES];
static s32 mix[1100 * 2];          /* interleaved L/R accumulators, 8 extra bits */
u32 mix_run(const s16 *d, u32 pos, u32 step, s32 *lr, u32 n, s32 vl, s32 vr);
static u32 buf_i, seq_vbl, seq_step, scene_voices, stream_on, nominal_vbl, samples_done;
static u32 rng = 0x1234567u;
s16 *audio_last;
u32 audio_last_n, audio_active, audio_ai_full, audio_stream_dmas;
s32 audio_vu[NVOICES + 1];

/* ADPCM stream state */
static u32 st_rom_off, st_wr, st_rd_nib, st_avail_nib, st_pos_nib;
static s32 st_pred, st_idx;

static u32 rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }

static void voice_on(int i, int ins, int note, s32 vol, s32 pan)
{
	Voice *p = &v[i];
	p->d = ins_pcm + ins_off[ins];
	p->len = ins_len[ins];
	p->loop = ins_loop[ins];
	p->loops = ins_loop[ins] >= 0;
	p->pos = 0;
	p->step = ins_loop[ins] >= 0 ? note_step[note & 127] : (u32)(65536 + ((note - 60) * 3000));
	p->att = ins_env[ins][0]; p->dec = ins_env[ins][1]; p->sus = ins_env[ins][2]; p->rel = ins_env[ins][3];
	p->env = 0; p->stage = 0;
	p->vl = (vol * (128 - pan)) >> 7; p->vr = (vol * (128 + pan)) >> 7;
}
static void voice_off(int i) { if (v[i].stage < 3) v[i].stage = 3; }

void audio_init(void)
{
	AI_DACRATE = 48681812 / AUDIO_RATE - 1;   /* NTSC VI clock / rate */
	AI_BITRATE = 15;
	AI_CONTROL = 1;
	memset(v, 0, sizeof v);
	for (int i = 0; i < NVOICES; i++) v[i].stage = 4;
	audio_scene(8, 0);
}

void audio_scene(u32 voices, int stream)
{
	/* every phase starts from the same audio state, so its checksum is the same in every loop */
	scene_voices = voices > NVOICES ? NVOICES : voices;
	memset(v, 0, sizeof v);
	for (int i = 0; i < NVOICES; i++) v[i].stage = 4;
	rng = 0x1234567u;
	nominal_vbl = 0; samples_done = 0;
	stream_on = stream;
	st_rom_off = 0; st_wr = 0; st_rd_nib = 0; st_pos_nib = 0; st_avail_nib = 0; st_pred = 0; st_idx = 0;
	seq_step = 0; seq_vbl = 0;
}

void audio_trigger_sfx(u32 kind)
{
	int i = scene_voices - 1;
	voice_on(i, INS_BOOM, 48 + (kind & 7) * 3, 220, (s32)(kind * 37 % 200) - 100);
}

/* chord progression + patterns: deterministic, no tables from any game */
static const s8 prog[8] = { 0, 5, 3, 4, 0, 5, 7, 4 };
static const s8 scale[7] = { 0, 2, 3, 5, 7, 8, 10 };

static void seq_vblank(void)
{
	if (++seq_vbl < 7) return;
	seq_vbl = 0;
	u32 s = seq_step++, bar = (s >> 4) & 7, st = s & 15;
	int root = 45 + prog[bar];
	u32 n = scene_voices;
	if (n > 0 && (st & 3) == 0) voice_on(0, INS_KICK, 60, 230, 0);
	if (n > 1 && (st & 7) == 4) voice_on(1, INS_SNARE, 60, 180, 10);
	if (n > 2) voice_on(2, INS_HAT, 60 + (st & 1) * 7, (st & 1) ? 70 : 110, 40);
	if (n > 3 && (st & 1) == 0) voice_on(3, INS_BASS, root - 12 + ((st & 4) ? 7 : 0), 200, -10);
	if (n > 4 && (st % 3) == 0) voice_on(4, INS_LEAD, root + 12 + scale[rnd() % 7], 150, -30);
	if (n > 5 && st == 0) { for (u32 k = 5; k < 8 && k < n; k++) voice_on(k, INS_PAD, root + 12 + scale[(k - 5) * 2], 90, (s32)k * 20 - 120); }
	if (n > 8) voice_on(8, INS_ARP, root + 24 + scale[(st * 3) % 7], 100, 60);
	if (n > 9 && (st & 7) == 0) voice_on(9, INS_PAD, root + 7, 80, -60);
	/* 10..14: fake-echo doubles of lead/arp a step later (a common N64 music trick), plus a string section */
	for (u32 k = 10; k < n && k < 15; k++) {
		u32 src = (k & 1) ? 4 : 8;
		if (v[src].stage < 2 && ((st + k) & 1)) voice_on(k, (k & 1) ? INS_LEAD : INS_ARP, root + 24 + scale[(st + k) % 7], 60, (s32)(k * 23 % 200) - 100);
	}
	if (n > 15 && (st & 15) == 8) voice_on(15, INS_PAD, root + 19, 70, 90);
	if ((st & 3) == 2) for (u32 k = 4; k < n; k++) if (v[k].loops && (rnd() & 3) == 0) voice_off(k);
}

static void env_vblank(Voice *p)
{
	switch (p->stage) {
	case 0: p->env += p->att; if (p->env >= 65535) { p->env = 65535; p->stage = 1; } break;
	case 1: p->env -= p->dec; if (p->env <= p->sus) { p->env = p->sus; p->stage = 2; } break;
	case 2: if (!p->loops) { p->env -= p->dec >> 2; if (p->env <= 0) p->stage = 4; } break;
	case 3: p->env -= p->rel; if (p->env <= 0) { p->env = 0; p->stage = 4; } break;
	}
}

static void mix_voice(Voice *p, u32 n, int vi)
{
	/* resample with linear interpolation, pan to L/R; like an audio microcode's resampler + envelope mixer. The
	 * accumulators keep 8 extra bits (>> 8 at the output). The inner loop runs up to the loop/end point. */
	const s16 *d = p->d;
	u32 pos = p->pos, step = p->step, end = (p->len - 1) << 16;
	s32 g = p->env >> 8, vl = (p->vl * g) >> 8, vr = (p->vr * g) >> 8;
	u32 i = 0;
	while (i < n) {
		if (pos >= end) {
			if (!p->loops) { p->stage = 4; break; }
			pos -= (p->len - 1 - p->loop) << 16;
			continue;
		}
		u32 run = (end - pos + step - 1) / step;
		if (run > n - i) run = n - i;
		pos = mix_run(d, pos, step, mix + i * 2, run, vl, vr);
		i += run;
	}
	p->pos = pos;
	s32 m = d[(pos >> 16) < p->len ? (pos >> 16) : 0];
	audio_vu[vi] = ((m < 0 ? -m : m) * g) >> 8;
}

static void stream_fill(void)
{
	/* keep the ring topped up with PI DMA from the cart, 512 B (1024 samples) per transfer */
	while (st_avail_nib + CHUNK * 2 <= RING_BYTES * 2) {
		u32 dst = RAM_STREAM + st_wr;
		pi_read(dst, ROM_STREAM + st_rom_off, CHUNK);
		dcache_inv((void *)KSEG0(dst), CHUNK);
		audio_stream_dmas++;
		st_wr = (st_wr + CHUNK) % RING_BYTES;
		st_rom_off += CHUNK;
		if (st_rom_off >= STREAM_BYTES) st_rom_off = 0;
		st_avail_nib += CHUNK * 2;
	}
}

static void mix_stream(u32 n)
{
	const u8 *ring = (const u8 *)KSEG0(RAM_STREAM);
	s32 pred = st_pred, idx = st_idx, peak = 0;
	u32 rd = st_rd_nib;
	for (u32 i = 0; i < n; i++) {
		if (st_pos_nib == 0) { pred = 0; idx = 0; }       /* the encoder starts the stream from state 0 */
		if (++st_pos_nib >= STREAM_BYTES * 2) st_pos_nib = 0;
		u32 byte = ring[(rd >> 1) % RING_BYTES];
		u32 nib = (rd & 1) ? (byte & 15) : (byte >> 4);
		rd++;
		s32 step = ima_step[idx], diff = step >> 3;
		if (nib & 1) diff += step >> 2;
		if (nib & 2) diff += step >> 1;
		if (nib & 4) diff += step;
		pred += (nib & 8) ? -diff : diff;
		if (pred > 32767) pred = 32767; else if (pred < -32768) pred = -32768;
		idx += ima_index[nib];
		if (idx < 0) idx = 0; else if (idx > 88) idx = 88;
		mix[i * 2] += pred * 150;
		mix[i * 2 + 1] += pred * 150;
		if ((i & 31) == 0) { s32 m = pred < 0 ? -pred : pred; if (m > peak) peak = m; }
	}
	st_avail_nib -= rd - st_rd_nib;
	st_rd_nib = rd % (RING_BYTES * 2);
	st_pred = pred; st_idx = idx;
	audio_vu[NVOICES] = peak;
}

u32 audio_tick(u32 vblanks)
{
	/* 32000 / 60 = 533.33 samples a vblank; even counts (AI lengths are multiples of 8 bytes) */
	u32 total = 0;
	s16 *out = (s16 *)KSEG0(RAM_AUDIO + buf_i * BUF_BYTES);
	audio_active = 0;
	for (u32 k = 0; k < vblanks; k++) {
		nominal_vbl++;
		u32 want = (nominal_vbl * 1600u / 3u) & ~1u;
		u32 n = want - samples_done;
		samples_done = want;
		if (nominal_vbl >= 3u * 0x100000u) { nominal_vbl = 0; samples_done = 0; }
		seq_vblank();
		for (u32 i = 0; i < n * 2; i++) mix[i] = 0;
		for (u32 i = 0; i < scene_voices; i++) {
			Voice *p = &v[i];
			env_vblank(p);
			if (p->stage >= 4) { audio_vu[i] = 0; continue; }
			mix_voice(p, n, i);
			audio_active++;
		}
		if (stream_on) {
			if (st_avail_nib < n + 2) stream_fill();
			if (st_avail_nib >= n) mix_stream(n);
		}
		for (u32 i = 0; i < n; i++) {
			s32 l = mix[i * 2] >> 8, r = mix[i * 2 + 1] >> 8;
			if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
			if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
			out[(total + i) * 2] = (s16)l;
			out[(total + i) * 2 + 1] = (s16)r;
		}
		total += n;
	}
	if (stream_on) stream_fill();
	dcache_wb(out, total * 4);
	if (AI_STATUS & 0x80000000u) audio_ai_full++;    /* FIFO full: this buffer is dropped, like a late game */
	else { AI_DRAM_ADDR = PHYS(out); AI_LEN = total * 4; }
	audio_last = out; audio_last_n = total;
	buf_i = (buf_i + 1) % 3;
	return total;
}
