/* n64stress - main loop, hardware set-up, phases, self-report (own code, GPL-3.0) */
#include "game.h"
#include "ovl.h"

volatile u32 g_vi_count, g_dp_count, g_ai_count, g_pi_count, g_exc;
u32 g_tick, g_phase, g_loop, g_load_pm, g_lag_total, g_vbl, g_work;
u32 g_fb_draw, g_fb_prev;
u32 g_ck;
#ifdef PROF
u32 g_prof[16];
#endif
static u32 rng_state;
static const u32 fbs[3] = { RAM_FB0, RAM_FB1, RAM_FB2 };

/* ---------------- report block (RDRAM 0x80000400, copied to SRAM at every phase end) ---------------- */
typedef struct {
	u32 ticks, checksum, load_avg_pm, load_max_pm, lag_vbl, load_spike_pm, work_avg, fb_hash;
} PhaseRec;
typedef struct {
	char magic[8];            /* "N64STRS1" */
	u32 level, loop, phase, exc_badvaddr, exc_epc, exc_cause;
	u32 vbl_total, tick, count_per_vbl, phase_vbl;
	PhaseRec ph[NPHASES];
	struct { u32 rdp, pi, si; } wait[NPHASES];   /* average COUNT spent spinning on RDP / PI / SI per tick */
} Report;
typedef struct { char magic[8]; u32 frame; u16 scene, phase; u32 checksum; u8 pad[12]; } Probe;
#define REPORT ((volatile Report *)KSEG0(RAM_REPORT))
#define PROBE ((volatile Probe *)KSEG0(RAM_PROBE))

void *memcpy(void *d, const void *s, unsigned n)
{
	u8 *dd = d; const u8 *ss = s;
	if ((((u32)dd | (u32)ss | n) & 3) == 0) { u32 *d4 = d; const u32 *s4 = s; for (n >>= 2; n; n--) *d4++ = *s4++; return d; }
	while (n--) *dd++ = *ss++;
	return d;
}
void *memset(void *d, int c, unsigned n)
{
	u8 *dd = d;
	if ((((u32)dd | n) & 3) == 0) { u32 v = (u8)c * 0x01010101u, *d4 = d; for (n >>= 2; n; n--) *d4++ = v; return d; }
	while (n--) *dd++ = (u8)c;
	return d;
}

u32 rnd(void) { rng_state = rng_state * 1103515245u + 12345u; return rng_state >> 8; }
void rnd_seed(u32 s) { rng_state = s; }

/* ---------------- PI / SI ---------------- */
u32 g_wait_rdp, g_wait_pi, g_wait_si;
void pi_wait(void) { u32 c = c0_count(); while (PI_STATUS & 3) {} g_wait_pi += c0_count() - c; }
void pi_read_start(u32 ram, u32 cart, u32 len) { pi_wait(); PI_DRAM_ADDR = PHYS(ram); PI_CART_ADDR = CART_ROM + cart; PI_WR_LEN = len - 1; }
void pi_read(u32 ram, u32 cart, u32 len) { pi_read_start(ram, cart, len); pi_wait(); }
void pi_write(u32 ram, u32 cart, u32 len) { pi_wait(); PI_DRAM_ADDR = PHYS(ram); PI_CART_ADDR = cart; PI_RD_LEN = len - 1; pi_wait(); }

#define SI_DRAM_ADDR REG(0xA4800000)
#define SI_PIF_RD64  REG(0xA4800004)
#define SI_PIF_WR64  REG(0xA4800010)
#define SI_STATUS    REG(0xA4800018)
static u32 pif_cmd[16] __attribute__((aligned(16))), pif_rsp[16] __attribute__((aligned(16)));
static u32 si_polls;
static void si_poll(void)
{
	/* controller 1 "read buttons" through the PIF, like osContStartReadData + osContGetReadData each frame */
	pif_cmd[0] = 0xFF010401u; pif_cmd[1] = 0xFFFFFFFFu; pif_cmd[2] = 0xFE000000u;
	for (int i = 3; i < 15; i++) pif_cmd[i] = 0;
	pif_cmd[15] = 1;
	dcache_wb(pif_cmd, 64);
	u32 c = c0_count();
	while (SI_STATUS & 3) {}
	SI_DRAM_ADDR = PHYS(pif_cmd); SI_PIF_WR64 = 0x1FC007C0;
	while (SI_STATUS & 3) {}
	dcache_inv(pif_rsp, 64);
	SI_DRAM_ADDR = PHYS(pif_rsp); SI_PIF_RD64 = 0x1FC007C0;
	while (SI_STATUS & 3) {}
	g_wait_si += c0_count() - c;
	si_polls++;    /* the buttons are ignored: attract mode */
	ck(si_polls);
}

/* ---------------- VI / TLB / interrupts ---------------- */
static void vi_init(void)
{
	VI_CTRL = 0x00003202;          /* 16-bit, resample-only AA mode, pixel advance 3 */
	VI_ORIGIN = RAM_FB0;
	VI_WIDTH = FB_W;
	VI_V_INTR = 2;
	VI_V_CURRENT = 0;
	VI_BURST = 0x03E52239;
	VI_V_SYNC = 0x20D;
	VI_H_SYNC = 0x00000C15;
	VI_H_SYNC_LEAP = 0x0C150C15;
	VI_H_VIDEO = 0x006C02EC;
	VI_V_VIDEO = 0x002501FF;
	VI_V_BURST = 0x000E0204;
	VI_X_SCALE = 0x200;
	VI_Y_SCALE = 0x400;
}

static void tlb_init(void)
{
	/* entry 0 (wired): 0x7F000000..0x7F01FFFF -> RDRAM 0x300000 (two 64 KiB pages, cached, dirty, valid, global);
	 * entries 1..31 invalid with distinct unmapped VPNs */
	for (u32 i = 0; i < 32; i++) {
		u32 hi = i ? 0x80000000u + i * 0x20000u : OVL_VADDR;
		u32 lo0 = i ? 0 : (((RAM_OVL >> 12) << 6) | (3 << 3) | 7);
		u32 lo1 = i ? 0 : ((((RAM_OVL + 0x10000) >> 12) << 6) | (3 << 3) | 7);
		u32 mask = i ? 0 : 0x0001E000;
		__asm__ volatile("mtc0 %0, $0\n\tmtc0 %1, $5\n\tmtc0 %2, $10\n\tmtc0 %3, $2\n\tmtc0 %4, $3\n\tnop\n\ttlbwi\n\tnop"
		                 :: "r"(i), "r"(mask), "r"(hi), "r"(lo0), "r"(lo1));
	}
	__asm__ volatile("mtc0 %0, $6" :: "r"(1));   /* Wired = 1 */
}

static void wait_vbl(u32 target) { while ((s32)(g_vi_count - target) < 0) {} }

/* ---------------- drawing helpers ---------------- */
void frame_begin(u32 clear16, int clear_z)
{
	rdp_set_scissor(0, 0, FB_W, FB_H);
	rdp_set_other(OM_CYC_FILL);
	if (clear_z) {
		rdp_set_color_image(FMT_RGBA, SIZ_16, FB_W, RAM_ZBUF);
		rdp_set_fill(0xFFFCFFFCu);
		rdp_fill_rect(0, 0, FB_W, FB_H);
		rdp_sync_pipe();
	}
	rdp_set_color_image(FMT_RGBA, SIZ_16, FB_W, g_fb_draw);
	rdp_set_z_image(RAM_ZBUF);
	if (clear16) {
		rdp_set_fill(clear16 << 16 | clear16);
		rdp_fill_rect(0, 0, FB_W, FB_H);
	}
	rdp_sync_pipe();
}

void mode_text(void)
{
	/* the font is I4 128x32: loaded as 8-bit 64x32 (the usual 4-bit load trick), rendered as I4 */
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_1 | OM_BILERP01 | OM_RGB_DITHER_OFF | OM_A_DITHER_OFF | OM_ALPHA_COMPARE);
	CC c = { CC_ZERO_A, CC_ZERO_B, CC_ZERO_C, CC_PRIM, AC_ZERO, AC_ZERO, AC_ZERO, AC_TEX0 };
	rdp_set_combine(rdp_cc(c, c));
	rdp_set_blend(0x00000020);
	rdp_set_tex_image(FMT_I, SIZ_8, 64, tex(TEX_FONT));
	rdp_set_tile(7, FMT_I, SIZ_8, 8, 0, 0, 0, 0, 0, 0);
	rdp_sync_load();
	rdp_load_tile(7, 0, 0, 63, 31);
	rdp_sync_pipe();
	rdp_set_tile(0, FMT_I, SIZ_4, 8, 0, 0, 2, 0, 2, 0);
	rdp_tile_size(0, 0, 0, 127, 31);
}

void text(int x, int y, const char *s, u32 rgba)
{
	rdp_sync_pipe();
	rdp_set_prim(rgba);
	for (; *s; s++, x += 6) {
		u32 ch = (u8)*s;
		if (ch >= 'a' && ch <= 'z') ch -= 32;
		if (ch < 32 || ch > 95) ch = '?';
		if (ch == ' ') continue;
		ch -= 32;
		rdp_tex_rect(0, x, y, x + 8, y + 8, (ch & 15) * 8 * 32, (ch >> 4) * 8 * 32, 1 << 10, 1 << 10, 0);
	}
}

char *fmt_num(char *p, u32 v, int digits)
{
	p += digits; *p = 0;
	for (int i = 0; i < digits; i++) { *--p = '0' + v % 10; v /= 10; }
	return p + digits;
}
void text_num(int x, int y, u32 v, int digits, u32 rgba) { char b[12]; fmt_num(b, v, digits); text(x, y, b, rgba); }

/* corner overlay: phase name, frame counter, CPU load, lag */
static void hud_corner(const Scene *s, u32 t)
{
	char b[48], *p = b;
	const char *n = s->name;
	while (*n) *p++ = *n++;
	*p++ = ' '; p = fmt_num(p, g_vbl % 1000000, 6);
	*p++ = ' '; *p++ = 'C'; *p++ = 'P'; *p++ = 'U'; p = fmt_num(p, g_load_pm / 10 > 999 ? 999 : g_load_pm / 10, 3); *p++ = '%';
	*p++ = ' '; *p++ = 'L'; p = fmt_num(p, g_lag_total % 10000, 4);
	*p = 0;
	mode_text();
	rdp_sync_pipe();
	rdp_set_other(OM_CYC_FILL);
	rdp_set_fill(0x00010001u);
	rdp_fill_rect(2, 2, 2 + (p - b) * 6 + 4, 12);
	mode_text();
	text(4, 3, b, 0xFFFF60FF);
	(void)t;
}

/* ---------------- phases ---------------- */
static u32 count_per_vbl;

static void scene_load_spike(void)
{
	/* what a game does at a level change: one big PI DMA of level data, the texture bank, cache invalidation */
	pi_read(RAM_LEVEL, ROM_LEVEL, LEVEL_BYTES);
	dcache_inv((void *)KSEG0(RAM_LEVEL), LEVEL_BYTES);
	pi_read(RAM_ASSETS, ROM_ASSETS, ASSETS_BYTES);
	dcache_inv((void *)KSEG0(RAM_ASSETS), ASSETS_BYTES);
	const u32 *lv = (const u32 *)KSEG0(RAM_LEVEL);
	u32 h = 0;
	for (u32 i = 0; i < LEVEL_BYTES / 4; i += 64) h = (h ^ lv[i]) * 16777619u;
	ck(h);
}

static void run_phase(u32 ph)
{
	const Scene *s = scenes[ph];
	volatile PhaseRec *rec = &REPORT->ph[ph];
	u32 ticks = PHASE_VBL / s->vpt;
	u32 load_sum = 0, load_max = 0, lag = 0, spike = 0, work_sum = 0, cmd_sum = 0;
	u32 w_rdp = 0, w_pi = 0, w_si = 0;
	g_phase = ph;
	g_ck = 0x811C9DC5u;
	si_polls = 0;
	rnd_seed(0xC0FFEE00u + ph);
	audio_scene(s->voices, s->stream);
	REPORT->phase = ph;
	u32 target = g_vi_count;
	u32 fbi = 0;
	for (u32 t = 0; t < ticks; t++) {
		g_tick = t;
		u32 t0 = c0_count();
		g_wait_rdp = g_wait_pi = g_wait_si = 0;
		g_fb_draw = fbs[fbi];
		g_fb_prev = fbs[(fbi + 2) % 3];
		if (t == 0) { scene_load_spike(); s->load(); }
#ifdef PROF
		for (int i = 0; i < 16; i++) g_prof[i] = 0;
#endif
		PROF_BEGIN(0);
		audio_tick(s->vpt);
		PROF_END(0);
		if (audio_last) for (u32 i = 0; i < audio_last_n * 2; i += 16) ck((u16)audio_last[i]);
		si_poll();
		rdp_begin(RAM_DL);
		g_work = 0;
		s->tick(t);
		hud_corner(s, t);
		rdp_finish();
#ifdef PROF
		if (ph == PROF && t == 10) { g_prof[15] = c0_count() - t0; for (int i = 0; i < 16; i++) ((volatile u32 *)0x803C6300)[i] = g_prof[i]; ((volatile u32 *)0x803C6340)[0] = dl_tris; }
#endif
		ck(dl_cmds); ck(dl_tris); ck(g_work);
		u32 used = c0_count() - t0;
		if (t) { w_rdp += g_wait_rdp; w_pi += g_wait_pi; w_si += g_wait_si; }
		u32 den = count_per_vbl * s->vpt / 1000u, pm = used / (den ? den : 1);
		g_load_pm = pm;
		if (t == 0) spike = pm;
		else { load_sum += pm; if (pm > load_max) load_max = pm; }
		work_sum += dl_tris; cmd_sum += dl_cmds;
		/* frame pacing: one tick per vpt vblanks; finishing late = lag vblanks */
		target += s->vpt;
		if ((s32)(g_vi_count - target) >= 0) {
			/* the vblank this frame was due at has passed: it is shown late */
			u32 l = g_vi_count - target + 1;
			if (t) { lag += l; g_lag_total += l; }
			target = g_vi_count + 1;
		}
		wait_vbl(target);
		rdp_wait_idle();
		VI_ORIGIN = g_fb_draw;
		fbi = (fbi + 1) % 3;
		g_vbl = g_vi_count;
		/* probe block, every frame */
		PROBE->frame = g_vbl; PROBE->scene = ph; PROBE->phase = ph; PROBE->checksum = g_ck;
		REPORT->vbl_total = g_vbl; REPORT->tick = t;
	}
	/* renderer output sample from the last finished frame (informational: differs between renderers) */
	const volatile u16 *fb = (const volatile u16 *)KSEG1(g_fb_draw);
	u32 fh = 0;
	for (u32 i = 0; i < 64; i++) fh = (fh ^ fb[(i * 2711u) % (FB_W * FB_H)]) * 16777619u;
	rec->ticks = ticks;
	rec->checksum = g_ck;
	rec->load_avg_pm = ticks > 1 ? load_sum / (ticks - 1) : 0;
	rec->load_max_pm = load_max;
	rec->lag_vbl = lag;
	rec->load_spike_pm = spike;
	rec->work_avg = ((cmd_sum / ticks) << 16) | ((work_sum / ticks) & 0xFFFF);
	rec->fb_hash = fh;
	REPORT->wait[ph].rdp = ticks > 1 ? w_rdp / (ticks - 1) : 0;
	REPORT->wait[ph].pi = ticks > 1 ? w_pi / (ticks - 1) : 0;
	REPORT->wait[ph].si = ticks > 1 ? w_si / (ticks - 1) : 0;
	/* the occasional save write: report block -> cart SRAM by PI DMA */
	dcache_wb((void *)KSEG0(RAM_PROBE), 0x100);
	pi_write(RAM_PROBE, CART_SRAM, 0x100);
}

int main(void)
{
	MI_MASK = 0x0555;                  /* clear all masks */
	PI_STATUS = 3;
	PI_DOM2_LAT = 0x05; PI_DOM2_PWD = 0x0C; PI_DOM2_PGS = 0x0D; PI_DOM2_RLS = 0x02;   /* SRAM timing */
	tlb_init();
	memset((void *)KSEG0(RAM_PROBE), 0, 0x100);
	volatile Report *r = REPORT;
	const char *m = "N64STRS1";
	for (int i = 0; i < 8; i++) r->magic[i] = m[i];
	const char *pm = "BNPROBE1";
	for (int i = 0; i < 8; i++) PROBE->magic[i] = pm[i];
	for (int i = 0; i < 12; i++) PROBE->pad[i] = 0xA5;
	r->level = LEVEL;
	r->phase_vbl = PHASE_VBL;
	/* clear the frame buffers + Z */
	memset((void *)KSEG0(RAM_FB0), 0, RAM_ZBUF + FB_W * FB_H * 2 - RAM_FB0);
	memset((void *)KSEG0(RAM_FB2), 0, FB_W * FB_H * 2);
	dcache_wb((void *)KSEG0(RAM_FB0), RAM_ZBUF + FB_W * FB_H * 2 - RAM_FB0);
	dcache_wb((void *)KSEG0(RAM_FB2), FB_W * FB_H * 2);
	vi_init();
	audio_init();
	/* SP SI AI VI PI; DP stays masked: the frame's RDP list is polled for idle instead. mupen64plus raises the DP
	 * interrupt on every DPC_END write (hardware: only on SYNC_FULL), and its dynarec loses COUNT cycles when an
	 * interrupt is raised from inside a store, which made the CPU-load figure wrong by up to 13x. */
	MI_MASK = 0x02AA;
	c0_set_status(0x34000401);         /* CU1|CU0, FR=1 (n32 FPU), IE + IM2 (RCP) */
	/* calibrate: COUNT ticks per vblank on this machine/emulator */
	wait_vbl(g_vi_count + 1);
	u32 c0 = c0_count(), v0 = g_vi_count;
	wait_vbl(v0 + 8);
	count_per_vbl = (c0_count() - c0) / 8;
	r->count_per_vbl = count_per_vbl;
	for (g_loop = 0;; g_loop++) {
		r->loop = g_loop;
		for (u32 ph = 0; ph < NPHASES; ph++) run_phase(ph);
	}
}
