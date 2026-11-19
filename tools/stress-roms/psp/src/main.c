/* pspstress - a realistic PSP stress program for PPSSPP testing on BananaOS. Main loop, phases, HUD,
 * self-report. Deterministic (fixed seeds, reseeded per phase), needs no input, loops forever (attract mode).
 * GPL-3.0, own code: no Sony SDK, no pspsdk, no game assets. */
#include "stress.h"

u32 g_state;
int g_fbi;
u32 g_frame;

static const char *const phase_name[NPHASES] = { "3D-ACTION", "SPRITES-2D", "POSTFX", "AUDIO-CPU" };
static void (*const phase_load[NPHASES])(void) = { scene1_load, scene2_load, scene3_load, scene4_load };
static void (*const phase_frame[NPHASES])(int) = { scene1_frame, scene2_frame, scene3_frame, scene4_frame };

/* ---------------- font (own 5x7 glyphs, CLUT4 512x8 texture) ---------------- */
static const struct { char c; const char *rows; } glyphs[] = {   /* 7 rows x 5 columns, '#' = set */
	{'0', ".###.#...##..###.#.###..##...#.###."}, {'1', "..#...##....#....#....#....#...###."},
	{'2', ".###.#...#....#...#...#...#...#####"}, {'3', "####.....#....#.###.....#....#####."},
	{'4', "...#...##..#.#.#..#.#####...#....#."}, {'5', "######....####.....#....##...#.###."},
	{'6', "..##..#...#....####.#...##...#.###."}, {'7', "#####....#...#...#...#....#....#..."},
	{'8', ".###.#...##...#.###.#...##...#.###."}, {'9', ".###.#...##...#.####....#...#..##.."},
	{'A', ".###.#...##...#######...##...##...#"}, {'B', "####.#...##...#####.#...##...#####."},
	{'C', ".###.#...##....#....#....#...#.###."}, {'D', "####.#...##...##...##...##...#####."},
	{'E', "######....#....####.#....#....#####"}, {'F', "######....#....####.#....#....#...."},
	{'G', ".###.#...##....#.####...##...#.####"}, {'H', "#...##...##...#######...##...##...#"},
	{'I', ".###...#....#....#....#....#...###."}, {'J', "..###...#....#....#....#.#..#..##.."},
	{'K', "#...##..#.#.#..##...#.#..#..#.#...#"}, {'L', "#....#....#....#....#....#....#####"},
	{'M', "#...###.###.#.##.#.##...##...##...#"}, {'N', "#...##...###..##.#.##..###...##...#"},
	{'O', ".###.#...##...##...##...##...#.###."}, {'P', "####.#...##...#####.#....#....#...."},
	{'Q', ".###.#...##...##...##.#.##..#..##.#"}, {'R', "####.#...##...#####.#.#..#..#.#...#"},
	{'S', ".#####....#.....###.....#....#####."}, {'T', "#####..#....#....#....#....#....#.."},
	{'U', "#...##...##...##...##...##...#.###."}, {'V', "#...##...##...##...##...#.#.#...#.."},
	{'W', "#...##...##...##.#.##.#.##.#.#.#.#."}, {'X', "#...##...#.#.#...#...#.#.#...##...#"},
	{'Y', "#...##...#.#.#...#....#....#....#.."}, {'Z', "#####....#...#...#...#...#....#####"},
	{'-', "...............#####..............."}, {'%', "##..###..#...#...#...#...#..###..##"},
	{':', "......##...##........##...##......."}, {'.', "..........................##...##.."},
	{'/', "....#....#...#...#...#...#....#...."}, {'=', "..........#####.....#####.........."},
	{'+', ".......#....#..#####..#....#......."}, {'#', ".#.#..#.#.#####.#.#.#####.#.#..#.#."},
};
static u8 tex_font[512 * 8 / 2] __attribute__((aligned(16)));
static u32 clut_font[16] __attribute__((aligned(64)));

static void font_init(void) {
	for (unsigned g = 0; g < sizeof(glyphs) / sizeof(glyphs[0]); g++) {
		int cell = glyphs[g].c - 32;
		const char *r = glyphs[g].rows;
		if (strlen(r) != 35) continue;      /* malformed glyph: leave blank */
		for (int y = 0; y < 7; y++)
			for (int x = 0; x < 5; x++)
				if (r[y * 5 + x] == '#') {
					int px = cell * 8 + x;
					tex_font[(y * 512 + px) >> 1] |= (u8)(1 << ((px & 1) * 4));
				}
	}
	clut_font[0] = 0;
	for (int i = 1; i < 16; i++) clut_font[i] = 0xFFFFFFFFu;
}

/* HUD: text + boxes are queued during the frame and drawn last (one draw call each, like a game's 2D layer) */
#define HUD_MAXCH 512
#define HUD_MAXBX 160
static SprV *hud_ch;
static ColV *hud_bx;
static int hud_nch, hud_nbx;

void hud_text(int x, int y, const char *s, u32 color) {
	for (; *s && hud_nch < HUD_MAXCH; s++, x += 6) {
		int c = *s;
		if (c >= 'a' && c <= 'z') c -= 32;
		if (c < 32 || c > 95 || c == ' ') continue;
		spr(&hud_ch[hud_nch * 2], x, y, 6, 8, (c - 32) * 8, 0, 6, 8, color);
		hud_nch++;
	}
}
void hud_box(int x, int y, int w, int h, u32 color) {
	if (hud_nbx >= HUD_MAXBX) return;
	ColV *v = &hud_bx[hud_nbx++ * 2];
	v[0].c = color; v[0].x = (s16)x; v[0].y = (s16)y; v[0].z = 0;
	v[1].c = color; v[1].x = (s16)(x + w); v[1].y = (s16)(y + h); v[1].z = 0;
}
static void hud_flush(void) {
	gfx_mode2d();
	if (hud_nbx) { ge(C_TEXENABLE, 0); gfx_draw(P_SPRITES, VT_COL, hud_nbx * 2, hud_bx, 0); ge(C_TEXENABLE, 1); }
	if (hud_nch) {
		ge(C_CLUTFORMAT, 3u | (0xFFu << 8));
		gfx_clut(clut_font, 16);
		gfx_tex((u32)tex_font, TF_T4, 9, 3, 512, 0);
		gfx_draw(P_SPRITES, VT_SPR, hud_nch * 2, hud_ch, 0);
	}
}

void sfx(int ch) { g_sfx_req[ch & 7]++; }

/* ---------------- number formatting ---------------- */
static char *put_u(char *p, u32 v, int width) {
	char t[12]; int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
	while (n < width) t[n++] = '0';
	while (n) *p++ = t[--n];
	return p;
}
static char *put_x(char *p, u32 v) {
	for (int i = 7; i >= 0; i--) { u32 d = (v >> (i * 4)) & 15; *p++ = (char)(d < 10 ? '0' + d : 'a' + d - 10); }
	return p;
}
static char *put_s(char *p, const char *s) { while (*s) *p++ = *s++; return p; }

/* ---------------- self-report ---------------- */
typedef struct {
	u32 frames, state, fbsum, cpu_sum, cpu_max, frm_sum, frm_max, lag, lag_noload, aud0, ovl0, smc0;
} PhaseStats;
static PhaseStats ps;
static char report[8192];
static int report_len;
static u32 thumb[512 * 256] __attribute__((aligned(64)));   /* VRAM->RAM copy of the picture (save thumbnail) */
static u32 loopn;
static u32 vfpu_ok;
static char report_path[256];

static void report_phase(int phase) {
	char line[256], *p = line;
	u32 n = ps.frames ? ps.frames : 1;
	p = put_u(p, loopn, 1); *p++ = '\t';
	p = put_u(p, (u32)phase + 1, 1); *p++ = '\t';
	p = put_s(p, phase_name[phase]); *p++ = '\t';
	p = put_u(p, ps.frames, 1); *p++ = '\t';
	p = put_x(p, ps.state); *p++ = '\t';
	p = put_x(p, ps.fbsum); *p++ = '\t';
	p = put_u(p, ps.cpu_sum / n, 1); *p++ = '\t';
	p = put_u(p, ps.cpu_max, 1); *p++ = '\t';
	p = put_u(p, ps.frm_sum / n, 1); *p++ = '\t';
	p = put_u(p, ps.frm_max, 1); *p++ = '\t';
	p = put_u(p, ps.lag, 1); *p++ = '\t';
	p = put_u(p, ps.lag_noload, 1); *p++ = '\t';
	p = put_u(p, g_aud_buffers - ps.aud0, 1); *p++ = '\t';
	p = put_u(p, g_ovl_loads - ps.ovl0, 1); *p++ = '\t';
	p = put_u(p, g_ovl_patches - ps.smc0, 1); *p++ = '\t';
	p = put_u(p, vfpu_ok, 1); *p++ = '\n';
	int len = (int)(p - line);
	if (report_len + len > (int)sizeof(report)) {   /* keep the header, drop the oldest lines */
		report_len = 0;
	}
	if (report_len == 0) {
		const char *hdr = "loop\tphase\tname\tframes\tstate_crc\tfb_crc\tcpu_avg_permille\tcpu_max_permille\t"
		                  "frame_avg_permille\tframe_max_permille\tlag_frames\tlag_excl_load\taudio_bufs\tovl_loads\tsmc_patches\tvfpu_ok\n";
		report_len = (int)strlen(hdr);
		memcpy(report, hdr, (unsigned)report_len);
	}
	memcpy(report + report_len, line, (unsigned)len);
	report_len += len;
	int fd = sceIoOpen(report_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
	if (fd >= 0) { sceIoWrite(fd, report, (u32)report_len); sceIoClose(fd); }
	sceIoWrite(1, line, (u32)len);            /* stdout: PPSSPP log / headless output */
#if PCVERIFY
	sceIoDevctl("emulator:", 2, line, len, 0, 0);
#endif
}

/* thumbnail: GE block transfer of the shown picture (rows 16..271, HUD excluded) from VRAM to RAM, like a
 * game making a save-data thumbnail; the emulator has to download the framebuffer for this. */
static u32 take_thumb(int fbi) {
	static u32 tl[64] __attribute__((aligned(64)));
	u32 *save = g_list;
	g_list = tl;
	gfx_transfer(VRAM_BASE + (fbi ? FB1_OFF : FB0_OFF), 512, 0, 16, (u32)thumb, 512, 0, 0, 480, 256, 1);
	ge(C_FINISH, 0); ge(C_END, 0);
	g_list = save;
	sceKernelDcacheWritebackAll();
	sceGeListEnQueue(tl, 0, -1, 0);
	sceGeDrawSync(0);
	u32 h = 2166136261u;
	for (int y = 0; y < 256; y++)
		for (int x = 0; x < 480; x++) h = fold(h, thumb[y * 512 + x] & 0x00FFFFFFu);
	return h;
}

/* boot self-test: the VFPU kernels against the FPU reference (1 = within 1e-4; 0 flags a VFPU emulation bug) */
static void vfpu_selftest(void) {
	static mat4 a, b, r1, r2;
	static float vin[8] __attribute__((aligned(16))), vo[8] __attribute__((aligned(16)));
	g_rng = 0x5E1F7E57u;
	for (int i = 0; i < 16; i++) { a.m[i] = rndf() * 2.0f - 1.0f; b.m[i] = rndf() * 2.0f - 1.0f; }
	for (int i = 0; i < 8; i++) vin[i] = rndf() * 4.0f - 2.0f;
	mat_mul(&r1, &a, &b);
	vfpu_matmul4(r2.m, a.m, b.m);
	vfpu_xform4(a.m, vin, vo, 2);
	u32 mm = 1, tf = 1;
	for (int i = 0; i < 16; i++) if (fabsf_(r1.m[i] - r2.m[i]) > 1e-4f) mm = 0;
	for (int v = 0; v < 2; v++)
		for (int r = 0; r < 4; r++) {
			float e = 0.0f;
			for (int k = 0; k < 4; k++) e += a.m[k * 4 + r] * vin[v * 4 + k];
			if (fabsf_(e - vo[v * 4 + r]) > 1e-4f) tf = 0;
		}
	vfpu_ok = mm & tf;
}

static int main_thread(u32 args, void *argp) {
	(void)args; (void)argp;
	scePowerSetClockFrequency(333, 333, 166);   /* what demanding games select */
	sceDisplaySetMode(0, 480, 272);
	(void)sceGeEdramGetAddr();
	vfpu_selftest();
	font_init();
	res_gen_char();
	audio_start();
	hud_ch = 0;
	int vc_prev = sceDisplayGetVcount();
	u32 fr = 0, last_cpu = 0;
	for (;;) {
		int phase = (int)((fr / PHASE_FRAMES) % NPHASES);
		int f = (int)(fr % PHASE_FRAMES);
		u32 t0 = sceKernelGetSystemTimeLow();
		if (f == 0) {
			memset(&ps, 0, sizeof(ps));
			ps.aud0 = g_aud_buffers; ps.ovl0 = g_ovl_loads; ps.smc0 = g_ovl_patches;
			g_state = 2166136261u;
			g_aud_heavy = (phase == 3);
			phase_load[phase]();
		}
		gfx_frame_begin(g_fbi);
		hud_ch = frame_alloc(HUD_MAXCH * 2 * sizeof(SprV));
		hud_bx = frame_alloc(HUD_MAXBX * 2 * sizeof(ColV));
		hud_nch = hud_nbx = 0;
#ifdef DEBUGTRACE
		if (fr < 4 || (fr % 100) == 0) { char t[32], *q = put_s(t, "frame "); q = put_u(q, fr, 1); *q++ = '\n'; sceIoDevctl("emulator:", 2, t, (int)(q - t), 0, 0); }
#endif
		phase_frame[phase](f);
		/* HUD: phase, frame counter, last frame's CPU load, lag frames - small, top-left */
		{
			char t[64], *p = t;
			*p++ = 'P'; p = put_u(p, (u32)phase + 1, 1); *p++ = ' ';
			p = put_s(p, phase_name[phase]); *p++ = ' '; *p++ = 'F';
			p = put_u(p, (u32)f, 4); p = put_s(p, " CPU");          /* last frame / phase max, % */
			p = put_u(p, last_cpu / 10, 3); *p++ = '/';
			p = put_u(p, ps.frames ? ps.cpu_max / 10 : 0, 3); *p++ = '%';
			p = put_s(p, " LAG"); p = put_u(p, ps.lag, 1); *p = 0;
			hud_box(0, 0, 6 * (int)(p - t) + 4, 11, 0xA0000000u);
			hud_text(2, 2, t, 0xFFFFFFFFu);
		}
		hud_flush();
		u32 *list = gfx_finish();
		sceKernelDcacheWritebackAll();
		sceGeListEnQueue(list, 0, -1, 0);
		u32 t1 = sceKernelGetSystemTimeLow();      /* CPU work done (list built + submitted) */
		sceGeDrawSync(0);
		u32 t2 = sceKernelGetSystemTimeLow();      /* GE done too */
		u32 cpu = (t1 - t0) * 1000u / 16683u, frm = (t2 - t0) * 1000u / 16683u;
#ifdef DEBUGTRACE
		if (phase == 3 && f < 80) { char t[48], *q = put_s(t, "f "); q = put_u(q, (u32)f, 1); *q++ = ' '; q = put_u(q, cpu, 1); *q++ = ' '; q = put_u(q, frm, 1); *q++ = '\n'; sceIoDevctl("emulator:", 2, t, (int)(q - t), 0, 0); }
#endif
		last_cpu = cpu;
		ps.frames++;
		ps.cpu_sum += cpu; if (cpu > ps.cpu_max && f) ps.cpu_max = cpu;
		ps.frm_sum += frm; if (frm > ps.frm_max && f) ps.frm_max = frm;
#if PCVERIFY
		if (f == PHASE_FRAMES / 2 || f == PHASE_FRAMES - 2) sceIoDevctl("emulator:", 0x20, 0, 0, 0, 0);
#endif
		if (f == PHASE_FRAMES - 1) {
			ps.state = g_state;
			ps.fbsum = take_thumb(g_fbi);
			report_phase(phase);
			if (phase == NPHASES - 1) {
				loopn++;
				if (LOOPS && loopn >= LOOPS) sceKernelExitGame();
			}
		}
		sceDisplayWaitVblankStart();
		sceDisplaySetFrameBuf((void *)(VRAM_BASE + (g_fbi ? FB1_OFF : FB0_OFF)), 512, 3, 1);
		int vc = sceDisplayGetVcount();
		int late = vc - vc_prev - 1;
		if (late > 0) { ps.lag += (u32)late; if (f > 2) ps.lag_noload += (u32)late; }
		vc_prev = vc;
		g_fbi ^= 1;
		fr++;
		g_frame = fr;
	}
	return 0;
}

/* report path: the program's own folder, from argv[0] as the loader passes it (e.g. "umd0:/x.elf" or
 * "ms0:/PSP/GAME/x/EBOOT.PBP"); relative paths fail with NOCWD in threads without a chdir. */
void crt_main(u32 argc, void *argp) {
	const char *a = argp;
	int n = 0, slash = -1;
	if (a && argc > 0)
		for (; n < (int)argc && n < 200 && a[n]; n++) { report_path[n] = a[n]; if (a[n] == '/' || a[n] == ':') slash = n; }
	if (slash < 0) { memcpy(report_path, "ms0:/", 5); slash = 4; }
	memcpy(report_path + slash + 1, "pspstress.report.tsv", 21);
	int th = sceKernelCreateThread("user_main", main_thread, 0x20, 0x40000, THREAD_ATTR_USER | THREAD_ATTR_VFPU, 0);
	sceKernelStartThread(th, 0, 0);
	sceKernelExitDeleteThread(0);
	for (;;) {}
}
