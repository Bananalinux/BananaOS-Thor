/* lrrun-n64: ~/banana-emu/BananaSNES/tools/lrrun.c plus core options from the environment
 *   (LRRUN_OPTS="key=value;key=value") and LRRUN_LOG=1 for the core's log - needed to pick mupen64plus-next's
 *   software renderer (angrylion) since this host has no GL/Vulkan context.
 * lrrun: minimal libretro host for correctness checks (no display, no audio device).
 *   lrrun core.so rom [-n frames] [-d dumpdir] [-p pngframes,..] [-s sramfile] [-i input_script]
 * Prints "F <frame> <video crc32> <audio crc32>" per frame to stdout (for exactness diffs), dumps PPM frames
 * on request. Host timing from this tool means nothing for the handhelds. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "libretro.h"
static uint32_t crctab[256];
static void crcinit(void) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crctab[i] = c; } }
static uint32_t crc(uint32_t c, const void *p, size_t n) { const uint8_t *b = p; c = ~c; while (n--) c = crctab[(c ^ *b++) & 255] ^ (c >> 8); return ~c; }

static int nocrc; static uint32_t hv, ha; static uint32_t vcrc, acrc; static int vw, vh, fmt = RETRO_PIXEL_FORMAT_0RGB1555; static uint16_t padmask;
static const void *lastfb; static size_t lastpitch;
static char *sysdir = ".";
#include <stdarg.h>
static void log_cb(enum retro_log_level l, const char *f, ...) { if (!getenv("LRRUN_LOG")) return; va_list a; va_start(a, f); fprintf(stderr, "[%d] ", l); vfprintf(stderr, f, a); va_end(a); }
static bool env(unsigned cmd, void *d) {
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback *)d)->log = log_cb; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: fmt = *(int *)d; return true;
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)d = sysdir; return true;
	case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned *)d = 0; return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		/* LRRUN_OPTS="key=value;key=value" (lrrun-n64 addition) */
		struct retro_variable *v = d; v->value = NULL; const char *o = getenv("LRRUN_OPTS"); if (!o || !v->key) return false;
		static char buf[64][128]; static int bi; size_t kl = strlen(v->key);
		for (const char *p = o; p && *p; ) { const char *e = strchr(p, ';'); size_t l = e ? (size_t)(e - p) : strlen(p);
			if (l > kl && !strncmp(p, v->key, kl) && p[kl] == '=') { char *b = buf[bi++ & 63]; size_t vl = l - kl - 1; if (vl > 127) vl = 127; memcpy(b, p + kl + 1, vl); b[vl] = 0; v->value = b; return true; }
			p = e ? e + 1 : NULL; }
		return false; }
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)d = false; return true;
	case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
		if (getenv("LRRUN_MAPS")) { const struct retro_memory_map *m = d; for (unsigned i = 0; i < m->num_descriptors; i++) { const struct retro_memory_descriptor *e = &m->descriptors[i]; fprintf(stderr, "MAP %u: flags=%llx start=%llx len=%zx ptr=%p space=%s\n", i, (unsigned long long)e->flags, (unsigned long long)e->start, e->len, e->ptr, e->addrspace ? e->addrspace : ""); } }
		return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES: case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS: case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
	case RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO: return true;
	}
	return false;
}
static void video(const void *d, unsigned w, unsigned h, size_t pitch) {
	if (!d) return; vw = w; vh = h; lastfb = d; lastpitch = pitch;
	if (nocrc) return;
	int bpp = fmt == RETRO_PIXEL_FORMAT_XRGB8888 ? 4 : 2;
	for (unsigned y = 0; y < h; y++) vcrc = crc(vcrc, (const uint8_t *)d + y * pitch, w * bpp);
}
static int afr, curfr; static FILE *af; static FILE *aall; static uint32_t astream; static unsigned long acount; static size_t audio_batch(const int16_t *d, size_t n) { astream = crc(astream, d, n * 4); if (aall) fwrite(d, 4, n, aall); if (afr && curfr == afr) { if (!af) af = fopen(getenv("LRRUN_AUDIO_OUT"), "wb"); fwrite(d, 4, n, af); } acount += n; if (nocrc) return n; acrc = crc(acrc, d, n * 4); return n; }
static void audio1(int16_t l, int16_t r) { int16_t b[2] = { l, r }; acrc = crc(acrc, b, 4); }
static void poll(void) {}
static int16_t input(unsigned port, unsigned dev, unsigned idx, unsigned id) {
	(void)idx; if (port != 0 || dev != RETRO_DEVICE_JOYPAD) return 0;
	if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return padmask; return (padmask >> id) & 1;
}
static void dump(const char *dir, int f) {
	char n[512]; snprintf(n, sizeof n, "%s/f%05d.ppm", dir, f); FILE *o = fopen(n, "wb"); if (!o || !lastfb) return;
	fprintf(o, "P6\n%d %d\n255\n", vw, vh);
	for (int y = 0; y < vh; y++) for (int x = 0; x < vw; x++) {
		uint8_t px[3];
		if (fmt == RETRO_PIXEL_FORMAT_XRGB8888) { uint32_t v = ((const uint32_t *)((const uint8_t *)lastfb + y * lastpitch))[x]; px[0] = v >> 16; px[1] = v >> 8; px[2] = v; }
		else { uint16_t v = ((const uint16_t *)((const uint8_t *)lastfb + y * lastpitch))[x];
			if (fmt == RETRO_PIXEL_FORMAT_RGB565) { px[0] = (v >> 11) << 3; px[1] = ((v >> 5) & 63) << 2; px[2] = (v & 31) << 3; }
			else { px[0] = ((v >> 10) & 31) << 3; px[1] = ((v >> 5) & 31) << 3; px[2] = (v & 31) << 3; } }
		fwrite(px, 1, 3, o);
	}
	fclose(o);
}
int main(int argc, char **argv) {
	if (argc < 3) { fprintf(stderr, "usage: lrrun core rom [-n N] [-d dir] [-p f1,f2] [-s sram.out] [-q]\n"); return 2; }
	int n = 600, quiet = 0, hn = 0, sfr = 0; const char *sfile = NULL, *lfile = NULL; const char *dd = NULL, *pf = NULL, *sram = NULL, *wram = NULL;
	for (int i = 3; i < argc; i++) { if (!strcmp(argv[i], "-n")) n = atoi(argv[++i]); else if (!strcmp(argv[i], "-d")) dd = argv[++i]; else if (!strcmp(argv[i], "-p")) pf = argv[++i]; else if (!strcmp(argv[i], "-s")) sram = argv[++i]; else if (!strcmp(argv[i], "-q")) quiet = 1; else if (!strcmp(argv[i], "-w")) wram = argv[++i]; else if (!strcmp(argv[i], "-H")) hn = atoi(argv[++i]); else if (!strcmp(argv[i], "-S")) { sfr = atoi(argv[++i]); sfile = argv[++i]; } else if (!strcmp(argv[i], "-L")) lfile = argv[++i]; }
	nocrc = quiet && !dd && !hn; crcinit();
	void *h = dlopen(argv[1], RTLD_NOW); if (!h) { fprintf(stderr, "%s\n", dlerror()); return 1; }
#define SYM(s) __typeof__(&s) s##_p = NULL; *(void **)&s##_p = dlsym(h, #s); if (!s##_p) { fprintf(stderr, "no " #s "\n"); return 1; }
	void (*retro_set_environment_)(retro_environment_t) = dlsym(h, "retro_set_environment");
	void (*retro_set_video_refresh_)(retro_video_refresh_t) = dlsym(h, "retro_set_video_refresh");
	void (*retro_set_audio_sample_)(retro_audio_sample_t) = dlsym(h, "retro_set_audio_sample");
	void (*retro_set_audio_sample_batch_)(retro_audio_sample_batch_t) = dlsym(h, "retro_set_audio_sample_batch");
	void (*retro_set_input_poll_)(retro_input_poll_t) = dlsym(h, "retro_set_input_poll");
	void (*retro_set_input_state_)(retro_input_state_t) = dlsym(h, "retro_set_input_state");
	void (*retro_init_)(void) = dlsym(h, "retro_init");
	bool (*retro_load_game_)(const struct retro_game_info *) = dlsym(h, "retro_load_game");
	void (*retro_run_)(void) = dlsym(h, "retro_run");
	void (*retro_deinit_)(void) = dlsym(h, "retro_deinit");
	size_t (*retro_serialize_size_)(void) = dlsym(h, "retro_serialize_size");
	bool (*retro_serialize_)(void *, size_t) = dlsym(h, "retro_serialize");
	bool (*retro_unserialize_)(const void *, size_t) = dlsym(h, "retro_unserialize");
	void *(*retro_get_memory_data_)(unsigned) = dlsym(h, "retro_get_memory_data");
	size_t (*retro_get_memory_size_)(unsigned) = dlsym(h, "retro_get_memory_size");
	if (!retro_run_ || !retro_load_game_) { fprintf(stderr, "bad core\n"); return 1; }
	retro_set_environment_(env); retro_set_video_refresh_(video); retro_set_audio_sample_(audio1); retro_set_audio_sample_batch_(audio_batch);
	retro_set_input_poll_(poll); retro_set_input_state_(input); retro_init_();
	FILE *f = fopen(argv[2], "rb"); if (!f) { perror(argv[2]); return 1; }
	fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET); uint8_t *rom = malloc(sz); if (fread(rom, 1, sz, f) != (size_t)sz) return 1; fclose(f);
	struct retro_game_info gi = { argv[2], rom, sz, NULL };
	if (!retro_load_game_(&gi)) { fprintf(stderr, "load failed\n"); return 1; }
	if (lfile) { FILE *lf = fopen(lfile, "rb"); fseek(lf, 0, SEEK_END); long ls = ftell(lf); fseek(lf, 0, SEEK_SET); void *lb = malloc(ls); if (fread(lb, 1, ls, lf) != (size_t)ls || !retro_unserialize_(lb, ls)) { fprintf(stderr, "state load failed\n"); return 1; } fclose(lf); }
	if (getenv("LRRUN_AUDIO_ALL")) aall = fopen(getenv("LRRUN_AUDIO_ALL"), "wb");
	if (getenv("LRRUN_AUDIO_FRAME")) afr = atoi(getenv("LRRUN_AUDIO_FRAME"));
	for (int fr = 1; fr <= n; fr++) {
		curfr = fr; vcrc = acrc = 0; retro_run_();
		if (hn) { hv = hv * 31u + vcrc; ha = ha * 31u + acrc; if (fr % hn == 0) printf("H %d %08x %08x\n", fr, hv, ha); }
		if (sfile && fr == sfr) { size_t z = retro_serialize_size_(); void *b = malloc(z); retro_serialize_(b, z); FILE *sf = fopen(sfile, "wb"); fwrite(b, 1, z, sf); fclose(sf); hv = ha = 0; }
		if (!quiet) printf("F %d %08x %08x %lu\n", fr, vcrc, acrc, acount);
		if (dd && pf) { for (const char *p = pf; p && *p; ) { if (atoi(p) == fr) dump(dd, fr); p = strchr(p, ','); if (p) p++; } }
	}
	if (sram) { void *m = retro_get_memory_data_(RETRO_MEMORY_SAVE_RAM); size_t s = retro_get_memory_size_(RETRO_MEMORY_SAVE_RAM); FILE *o = fopen(sram, "wb"); if (o && m) fwrite(m, 1, s, o); if (o) fclose(o); }
	if (wram) { void *m = retro_get_memory_data_(RETRO_MEMORY_SYSTEM_RAM); size_t s2 = retro_get_memory_size_(RETRO_MEMORY_SYSTEM_RAM); FILE *o = fopen(wram, "wb"); if (o && m) fwrite(m, 1, s2, o); if (o) fclose(o); }
	printf("S audio-stream %08x samples %lu\n", astream, acount);
	if (aall) fclose(aall);
	if (af) fclose(af);
	if (retro_deinit_) retro_deinit_();
	return 0;
}
