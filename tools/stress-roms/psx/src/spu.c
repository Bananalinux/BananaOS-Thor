/* psxstress - SPU: sample bank upload by DMA4, own reverb set-up, a 24-track sequencer that keys voices on/off
   every frame like a game's sound driver, and a streamed stereo voice pair fed through a ring in SPU RAM.
   Own code, GPL-3.0. */
#include "spu.h"
#include "data.h"

#define BANK_ADDR 0x1000
#define RING_L 0x40000
#define RING_R 0x44000
#define RING_SIZE 0x4000
#define STREAM_CHUNK 256        /* bytes per channel per frame: 16 blocks = 448 samples */
#define STREAM_PITCH 2497       /* 448 samples * 60 Hz / 44100 Hz * 4096 */
#define REVERB_BASE 0x70000

struct track {
	u8 on, inst, voice, len;
	u8 gate, vib, pan, step_note;
	u16 pattern, vol;
	u16 base_pitch, vphase;
	u8 notes[16];
};

static struct track trk[24];
static int ntracks, tempo, tick, step, bar;
static u32 seq_h;
static int stream_on;
static u32 stream_src, stream_wr;
static u8 stage[STREAM_CHUNK] __attribute__((aligned(4)));

static void spu_wait(void)
{
	for (int i = 0; i < 2000; i++)
		if ((SPU_STAT & 0x3F) == (SPU_CNT & 0x3F)) break;
}

void spu_upload(u32 addr, const void *src, u32 bytes)
{
	u16 cnt = SPU_CNT & ~0x30;
	SPU_CNT = cnt; spu_wait();
	SPU_XFER = 0x0004;
	SPU_ADDR = addr >> 3;
	SPU_CNT = cnt | 0x20; spu_wait();           /* DMA write */
	DMA_MADR(4) = (u32)src;
	DMA_BCR(4) = ((bytes + 63) / 64) << 16 | 16;
	DMA_CHCR(4) = 0x01000201u;
	while (DMA_CHCR(4) & (1u << 24));
	SPU_CNT = cnt; spu_wait();
}

/* own reverb: delays in 8-byte units inside a 64 KB work area, comb + all-pass taps chosen for this ROM */
static const u16 reverb_regs[32] = {
	0x0071, 0x0047,                 /* dAPF1 dAPF2 */
	0x7000, 0x5000, 0xD000, 0x3000, 0xE000, /* vIIR vCOMB1-4 */
	0x6000, 0x5000, 0xB000,         /* vWALL vAPF1 vAPF2 */
	0x05DB, 0x0587,                 /* mLSAME mRSAME */
	0x04B1, 0x0473, 0x03D1, 0x03FD, /* mLCOMB1 mRCOMB1 mLCOMB2 mRCOMB2 */
	0x0508, 0x04B2,                 /* dLSAME dRSAME */
	0x0599, 0x05C3,                 /* mLDIFF mRDIFF */
	0x0355, 0x032B, 0x02DD, 0x02B3, /* mLCOMB3 mRCOMB3 mLCOMB4 mRCOMB4 */
	0x0521, 0x0567,                 /* dLDIFF dRDIFF */
	0x01B1, 0x0191, 0x00DF, 0x00C7, /* mLAPF1 mRAPF1 mLAPF2 mRAPF2 */
	0x6000, 0x6000,                 /* vLIN vRIN */
};

void spu_init(void)
{
	SPU_CNT = 0;
	spu_wait();
	SPU_MAINVOL_L = 0x3FFF; SPU_MAINVOL_R = 0x3FFF;
	SPU_REVVOL_L = 0; SPU_REVVOL_R = 0;
	SPU_KOFF_LO = 0xFFFF; SPU_KOFF_HI = 0x00FF;
	SPU_PMON_LO = 0; SPU_PMON_HI = 0; SPU_NON_LO = 0; SPU_NON_HI = 0;
	SPU_EON_LO = 0; SPU_EON_HI = 0;
	SPU_CDVOL_L = 0; SPU_CDVOL_R = 0; SPU_EXTVOL_L = 0; SPU_EXTVOL_R = 0;
	SPU_XFER = 0x0004;
	for (int v = 0; v < 24; v++) {
		SPU_VOICE(v, 0) = 0; SPU_VOICE(v, 2) = 0; SPU_VOICE(v, 4) = 0;
		SPU_VOICE(v, 6) = BANK_ADDR >> 3;
	}
	SPU_CNT = 0xC000;                          /* SPU on, unmuted */
	spu_wait();
	spu_upload(BANK_ADDR, adpcm_bank, adpcm_bank_size);
	SPU_REVBASE = REVERB_BASE >> 3;
	for (int i = 0; i < 32; i++) SPU_REG(0x1C0 + 2 * i) = reverb_regs[i];
	SPU_CNT = 0xC080;                          /* + reverb master enable */
	SPU_REVVOL_L = 0x2800; SPU_REVVOL_R = 0x2800;
}

/* scene load: re-upload part of the bank (a level's sound effects) - a load spike like a VAB transfer */
void spu_scene_load(int scene)
{
	u32 half = (adpcm_bank_size / 2) & ~63u;
	spu_upload(BANK_ADDR + half, adpcm_bank + half, adpcm_bank_size - half);
	(void)scene;
}

static void key_masks(u32 on, u32 off)
{
	if (off) { SPU_KOFF_LO = off & 0xFFFF; SPU_KOFF_HI = off >> 16; }
	if (on) { SPU_KON_LO = on & 0xFFFF; SPU_KON_HI = on >> 16; }
}

void seq_start(int tracks, int tempo_frames)
{
	key_masks(0, (1u << 24) - 1);
	ntracks = tracks; tempo = tempo_frames; tick = step = bar = 0;
	seq_h = 0;
	u32 eon = 0;
	for (int i = 0; i < 24; i++) {
		struct track *t = &trk[i];
		t->on = i < tracks;
		t->voice = i;
		/* drums on 0-3, bass 4-5, the rest melodic instruments */
		t->inst = i < 4 ? 7 + i : i < 6 ? 0 : 1 + (i % 6);
		t->pattern = (u16)rnd();
		if (i < 4) t->pattern = i == 0 ? 0x1111 : i == 1 ? 0x0808 : i == 2 ? 0xAAAA : 0x8000;
		t->len = i < 4 ? 4 : 2 + (rnd() & 7);
		t->vib = i >= 6 ? (rnd() & 31) : 0;
		t->pan = rnd() & 127;
		t->vol = 0x1800 + (rnd() & 0x7FF);
		t->vphase = rnd() & 4095;
		t->gate = 0;
		u8 root = 24 + (rnd() % 24);
		for (int s = 0; s < 16; s++) {
			static const u8 scale[8] = { 0, 2, 3, 5, 7, 8, 10, 12 };
			t->notes[s] = root + scale[rnd() & 7] + (i >= 6 ? 12 : 0);
		}
		if (t->on && i >= 4) eon |= 1u << i;
	}
	SPU_EON_LO = eon & 0xFFFF; SPU_EON_HI = eon >> 16;
}

void seq_tick(void)
{
	u32 on = 0, off = 0;
	if (++tick >= tempo) {
		tick = 0;
		step = (step + 1) & 15;
		if (step == 0 && (++bar & 3) == 0)        /* every 4 bars: vary the melodic patterns */
			for (int i = 6; i < ntracks; i++) trk[i].pattern ^= (u16)(rnd() & 0x5A5A);
		for (int i = 0; i < ntracks; i++) {
			struct track *t = &trk[i];
			if (!(t->pattern & (1u << step))) continue;
			const struct inst *in = &inst_table[t->inst];
			u32 note = t->notes[step];
			u32 pitch = (in->root_pitch * note_pitch[note]) >> 12;
			if (pitch > 0x3FFF) pitch = 0x3FFF;
			t->base_pitch = pitch;
			int v = t->voice;
			u32 vl = (t->vol * (127 - t->pan)) >> 7, vr = (t->vol * t->pan) >> 7;
			SPU_VOICE(v, 0) = vl; SPU_VOICE(v, 2) = vr;
			SPU_VOICE(v, 4) = pitch;
			SPU_VOICE(v, 6) = (BANK_ADDR + in->offset) >> 3;
			SPU_VOICE(v, 8) = in->adsr1; SPU_VOICE(v, 10) = in->adsr2;
			on |= 1u << v;
			t->gate = t->len * tempo;
			t->step_note = note;
			seq_h = hmix(seq_h, (u32)i << 24 | note << 16 | pitch);
		}
	}
	for (int i = 0; i < ntracks; i++) {
		struct track *t = &trk[i];
		if (t->gate && --t->gate == 0) off |= 1u << t->voice;
		if (t->vib && t->gate) {                 /* vibrato: a pitch write every frame */
			t->vphase += 300;
			u32 p = t->base_pitch + ((isin(t->vphase) * t->vib) >> 12);
			SPU_VOICE(t->voice, 4) = p > 0x3FFF ? 0x3FFF : p;
		}
	}
	key_masks(on, off);
}

u32 seq_hash(void) { return seq_h; }

/* ---- streamed voice pair (22 = L, 23 = R): decode-and-feed like streamed music */
static void stream_fill(u32 ring, u32 src, u32 wr)
{
	memcpy(stage, stream_adpcm + src, STREAM_CHUNK);
	for (u32 b = 0; b < STREAM_CHUNK; b += 16) {
		u32 pos = wr + b;
		stage[b + 1] = pos == 0 ? 4 : pos == RING_SIZE - 16 ? 3 : 0;
	}
	spu_upload(ring + wr, stage, STREAM_CHUNK);
}

void stream_start(void)
{
	stream_src = 0; stream_wr = 0;
	for (u32 i = 0; i < RING_SIZE / 2; i += STREAM_CHUNK) {
		stream_fill(RING_L, stream_src, stream_wr);
		stream_fill(RING_R, (stream_src + stream_adpcm_size / 2) % stream_adpcm_size, stream_wr);
		stream_src = (stream_src + STREAM_CHUNK) % stream_adpcm_size;
		stream_wr = (stream_wr + STREAM_CHUNK) % RING_SIZE;
	}
	for (int v = 22; v < 24; v++) {
		SPU_VOICE(v, 0) = v == 22 ? 0x3000 : 0x0800;
		SPU_VOICE(v, 2) = v == 22 ? 0x0800 : 0x3000;
		SPU_VOICE(v, 4) = STREAM_PITCH;
		SPU_VOICE(v, 6) = (v == 22 ? RING_L : RING_R) >> 3;
		SPU_VOICE(v, 14) = (v == 22 ? RING_L : RING_R) >> 3;
		SPU_VOICE(v, 8) = 0x00FF; SPU_VOICE(v, 10) = 0x0000;   /* instant attack, hold */
	}
	key_masks(3u << 22, 0);
	stream_on = 1;
}

void stream_tick(void)
{
	if (!stream_on) return;
	stream_fill(RING_L, stream_src, stream_wr);
	stream_fill(RING_R, (stream_src + stream_adpcm_size / 2) % stream_adpcm_size, stream_wr);
	seq_h = hmix(seq_h, stream_src);
	stream_src = (stream_src + STREAM_CHUNK) % stream_adpcm_size;
	stream_wr = (stream_wr + STREAM_CHUNK) % RING_SIZE;
}

void stream_stop(void)
{
	if (stream_on) key_masks(0, 3u << 22);
	stream_on = 0;
}

int seq_gate(int i) { return i < ntracks ? trk[i].gate : 0; }
int seq_note(int i) { return trk[i].step_note; }
