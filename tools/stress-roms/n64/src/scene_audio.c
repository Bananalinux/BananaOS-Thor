/* n64stress scene 4 "audio+cpu": a busy 60 fps frame where the CPU is the bottleneck (own code, GPL-3.0).
 * All 16 voices + the ADPCM stream voice mixed on the CPU (an audio microcode's job on real games), 16 KiB of
 * "streamed level data" PI-DMA'd from the cart every frame and parsed, a code overlay in a TLB-mapped segment that is
 * re-DMA'd every 2 s and self-modified every 8 frames (D-cache write-back + I-cache invalidate), a routine copied
 * into RAM and run from there every 30 frames, a bytecode VM, 256 overlay-driven particles. Display: oscilloscope,
 * VU meters, particles, text. Also holds the scene table. */
#include "game.h"
#include "ovl.h"

#define NPARTS LV(128)
#define VM_STEPS LV(150)
#define STREAM_CHUNK 0x2000

extern const Scene scene_racer, scene_sprites, scene_fill;
extern const Scene scene_audio;
const Scene *const scenes[NPHASES] = { &scene_racer, &scene_sprites, &scene_fill, &scene_audio };

u32 pic_sum(const u32 *p, u32 n, u32 seed);
extern const u8 pic_sum_end[];
extern const u8 __ovl_size[];

static Part parts[NPARTS];
static s16 floor_h[512];
static u8 vm_code[1024];
static VM vm;
static u32 ram_code[64] __attribute__((aligned(32)));
static u32 lvl_off, ovl_loads, smc_count, pic_runs, lvl_hash;

static void load_overlay(void)
{
	u32 size = ((u32)__ovl_size + 15) & ~15u;
	pi_read(RAM_OVL, ROM_OVL, size);
	/* invalidate through the mapped addresses the code runs from */
	dcache_inv((void *)OVL_VADDR, size);
	icache_inv((void *)OVL_VADDR, size);
	ovl_loads++;
}

static void audio_load(void)
{
	load_overlay();
	for (int i = 0; i < NPARTS; i++) parts[i].life = 0;
	for (int i = 0; i < 512; i++) floor_h[i] = 200 + (s16)(fsin(i * 0.05f) * 14.0f);
	for (int i = 0; i < 1024; i++) vm_code[i] = (u8)rnd();
	memset(&vm, 0, sizeof vm);
	vm.code = vm_code; vm.len = 1024;
	lvl_hash = 0; ovl_loads = 0; smc_count = 0; pic_runs = 0;
	for (int i = 0; i < 8; i++) vm.regs[i] = rnd();
	lvl_off = 0;
	ck(OVL->magic);
}

static void audio_scene_tick(u32 t)
{
	PROF_BEGIN(9);
	/* streamed level data: 8 KiB from the cart every frame into a ring, invalidated, parsed (RLE-ish decode) */
	u32 slot = RAM_LEVEL + (t % 64) * STREAM_CHUNK;
	pi_read(slot, ROM_LEVEL + lvl_off, STREAM_CHUNK);
	dcache_inv((void *)KSEG0(slot), STREAM_CHUNK);
	lvl_off = (lvl_off + STREAM_CHUNK) % LEVEL_BYTES;
	const u8 *src = (const u8 *)KSEG0(slot);
	u32 h = lvl_hash, outn = 0;
	for (u32 i = 0; i < 1024; ) {
		u8 c = src[i++];
		if (c & 0x80) { u32 run = (c & 15) + 2; u8 v = src[i++]; while (run--) { h = (h + v) * 31u; outn++; } }
		else { h ^= c * 0x01000193u; outn++; }
	}
	lvl_hash = h;
	ck(h); ck(outn);
	PROF_END(9);
	PROF_BEGIN(10);
	/* overlay management: reload every 2 s, patch the immediate every 8 frames */
	if (t % 120 == 119) load_overlay();
	if ((t & 7) == 0) {
		volatile u32 *site = OVL->smc_site;
		*site = 0x24820000u | ((t >> 3) & 0x7FFF);     /* addiu v0, a0, imm */
		dcache_wb((void *)site, 4);
		icache_inv((void *)site, 4);
		smc_count++;
	}
	ck(OVL->smc(t));
	ck(OVL->particles(parts, NPARTS, floor_h, t));
	ck(OVL->script(&vm, VM_STEPS));
	/* code copied into RAM and run from there */
	if (t % 30 == 0) {
		u32 n = (u32)pic_sum_end - (u32)pic_sum;
		memcpy(ram_code, (const void *)pic_sum, n);
		dcache_wb(ram_code, n);
		icache_inv(ram_code, n);
		pic_runs++;
	}
	u32 (*fn)(const u32 *, u32, u32) = (u32 (*)(const u32 *, u32, u32))(void *)ram_code;
	ck(fn((const u32 *)src, 512, t));
	PROF_END(10);
	PROF_BEGIN(11);

	/* ---- draw ---- */
	frame_begin(rgba16(8, 10, 24), 0);
	/* oscilloscope: one fill rect per column from the last mixed buffer */
	u32 n = audio_last_n;
	const s16 *a = audio_last;
	u32 c1 = rgba16(80, 255, 120), c2 = rgba16(255, 160, 60);
	rdp_set_fill(c1 << 16 | c1);
	for (int x = 0; x < 320 && a; x++) {
		u32 i = (u32)x * n / 320;
		int y = 70 - (a[i * 2] >> 9);
		rdp_fill_rect(x, y < 70 ? y : 70, x + 1, (y < 70 ? 70 : y) + 1);
	}
	rdp_set_fill(c2 << 16 | c2);
	for (int x = 0; x < 320 && a; x += 2) {
		u32 i = (u32)x * n / 320;
		int y = 130 - (a[i * 2 + 1] >> 9);
		rdp_fill_rect(x, y < 130 ? y : 130, x + 2, (y < 130 ? 130 : y) + 1);
	}
	/* VU meters: 16 voices + stream */
	for (int v = 0; v <= NVOICES; v++) {
		int h = audio_vu[v] >> 9;
		if (h > 60) h = 60;
		u32 c = rgba16(60 + v * 11, 220 - v * 8, 255 - v * 10);
		rdp_set_fill(c << 16 | c);
		rdp_fill_rect(8 + v * 18, 210 - h, 22 + v * 18, 210);
	}
	/* particles (simulated in the overlay) */
	for (int i = 0; i < NPARTS; i++) {
		Part *p = &parts[i];
		if (p->life <= 0) continue;
		u32 c = (p->col >> 16) | 1;
		rdp_set_fill(c << 16 | c);
		int x = p->x >> 16, y = p->y >> 16;
		rdp_fill_rect(x, y, x + 2, y + 2);
		g_work++;
	}
	PROF_END(11);
	PROF_BEGIN(12);
	mode_text();
	text(8, 140, "VOICES", 0xFFFFFFFF); text_num(50, 140, audio_active, 2, 0x80FF80FF);
	text(70, 140, "STREAM DMAS", 0xFFFFFFFF); text_num(140, 140, audio_stream_dmas % 100000, 5, 0x80FF80FF);
	text(176, 140, "AI FULL", 0xFFFFFFFF); text_num(222, 140, audio_ai_full % 1000, 3, 0xFF8080FF);
	text(8, 150, "OVL LOADS", 0xFFFFFFFF); text_num(66, 150, ovl_loads % 1000, 3, 0x80C0FFFF);
	text(90, 150, "SMC", 0xFFFFFFFF); text_num(112, 150, smc_count % 10000, 4, 0x80C0FFFF);
	text(142, 150, "RAMCODE", 0xFFFFFFFF); text_num(190, 150, pic_runs % 1000, 3, 0x80C0FFFF);
	text(214, 150, "VM", 0xFFFFFFFF); text_num(230, 150, vm.steps % 1000000, 6, 0x80C0FFFF);
	text(8, 160, "LEVEL KB", 0xFFFFFFFF); text_num(60, 160, (t * 8) % 100000, 5, 0xFFFF80FF);
	text(8, 216, "16 VOICES 32KHZ  ADPCM  TLB OVL", 0xC0C0C0FF);
	PROF_END(12);
}

const Scene scene_audio = { "AUDIO+CPU", 1, 16, 1, audio_load, audio_scene_tick };
