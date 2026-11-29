/* psxstress - attract-mode loop: 4 scenes x PHASE_FRAMES logic frames, one logic tick per vblank, per-phase
   checksums and CPU load written to fixed RAM. Own code, GPL-3.0. */
#include "stress.h"

u32 rng_state = 0x1234567;

void *memcpy(void *d, const void *s, u32 n)
{
	u8 *dd = d; const u8 *ss = s;
	if (!(((u32)d | (u32)s | n) & 3)) return memcpy_w(d, s, n >> 2);
	while (n--) *dd++ = *ss++;
	return d;
}
void *memset(void *d, int c, u32 n)
{
	u8 *dd = d;
	while (n--) *dd++ = c;
	return d;
}

static const struct scene *const scenes[NSCENES] = { &scene_racer, &scene_sprites, &scene_field, &scene_audio };
static const char *const short_names[NSCENES] = { "RACER", "SPRITES", "FIELD", "AUDIO" };

static void phase_reset(struct phase_result *r) { memset(r, 0, sizeof *r); }

int main(void)
{
	volatile struct results *res = (volatile struct results *)RESULTS_ADDR;
	volatile struct probe *pr = (volatile struct probe *)PROBE_ADDR;
	memset((void *)RESULTS_ADDR, 0, sizeof(struct results));
	memcpy((void *)res->magic, "PSXSTRS1", 8);
	res->version = 1; res->level = LEVEL; res->phase_frames = PHASE_FRAMES; res->nscenes = NSCENES;
	memcpy((void *)pr->magic, "BNPROBE1", 8);
	for (int i = 0; i < 12; i++) pr->pad[i] = 0xA5;

	gpu_init();
	font_init();
	spu_init();
	lz_reset();

	struct frame_stats st = { 0, 0 };
	u32 total = 0, cpu_pct = 0, loop = 0;
	for (;; loop++) {
		for (int p = 0; p < NSCENES; p++) {
			const struct scene *sc = scenes[p];
			struct phase_result r;
			phase_reset(&r);
			res->loop = loop; res->phase = p; res->frame = 0;
			memcpy_w((void *)&res->cur, &r, sizeof r / 4);
			u32 sum = 0x811C9DC5u ^ p;
			u32 nf = PHASE_FRAMES / sc->vpf;
			for (u32 f = 0; f < nf; f++) {
				u32 tv = f * sc->vpf;                      /* time in vblanks */
				gpu_frame_begin();
				if (f == 0) {                          /* scene load: the spike (textures, banks, overlay, data) */
					rng_state = 0x9E3779B9u * (p + 1);
					static const u8 tracks[NSCENES] = { 16, 18, 14, 22 }, tempo[NSCENES] = { 7, 6, 9, 7 };
					ovl_load(0);
					lz_reset();
					stream_stop();
					spu_scene_load(p);
					seq_start(tracks[p], tempo[p]);
					sc->load();
				} else if (tv % 120 == 0) {
					ovl_load((tv / 120) & 1);              /* overlay swap every 2 s */
				} else if (tv % 30 == 0) {
					ovl_patch(2 + (tv / 30) % 5);          /* patch the running overlay */
				}
				seq_tick();                                /* the sound driver's tick (games run it from the vblank IRQ) */
				r3d_faces_in = r3d_faces_drawn = 0;
				sc->frame(f);
				u32 h = sc->hash();
				h = hmix(h, seq_hash());
				h = hmix(h, lz_hash());
				h = hmix(h, g_prims);
				sum = hmix(sum, h);
				/* HUD: phase name + frame (fixed corner), CPU load of the last frame + lag, not part of the hash */
				text(8, 8, short_names[p], RGB(128, 128, 128));
				text_num(8 + 6 * 8, 8, f, 5, RGB(128, 128, 128));
				text_num(8 + 6 * 14, 8, cpu_pct, 3, RGB(128, 128, 96));
				text(8 + 6 * 17, 8, "%", RGB(128, 128, 96));
				if (r.lag) text_num(8 + 6 * 19, 8, r.lag, 4, RGB(160, 60, 60));
				hud_end();
				u32 prims = g_prims;
				frame_swap(&st, sc->vpf);
				u32 load = st.lines * 1000 / (263 * sc->vpf);
				cpu_pct = load / 10;
				r.frames++;
				r.checksum = sum;
				if (!f) r.spike = load;
				else r.load_sum += load;
				if (f && load > r.load_max) r.load_max = load;
				if (f) r.lag += st.lag;                /* the load frame's lag is the scene load, not counted */
				r.prims_sum += prims;
				if (prims > r.prims_max) r.prims_max = prims;
				total++;
				memcpy_w((void *)&res->cur, &r, sizeof r / 4);
				res->frame = f; res->total_frames = total;
				res->faces_in = r3d_faces_in; res->faces_drawn = r3d_faces_drawn;
				pr->frame = total; pr->scene = p; pr->phase = p; pr->checksum = h;
			}
			memcpy_w((void *)&res->done[p], &r, sizeof r / 4);
		}
	}
}
