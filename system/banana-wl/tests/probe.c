/* probe: a Wayland client that says what the compositor made of it (system/tests/banana-wl-test.sh).
 *
 *   probe <title> [<second title>] [<exit status>]
 * Opens an xdg-shell window titled <title>, draws it at the size the compositor's first configure says, and prints
 *   window <title> <width>x<height> fullscreen=<0|1> output=<the wl_output it entered>
 * With a second title, it then renames itself (the compositor may move it: the second-screen rule) and prints the same
 * line again once it has been configured and drawn anew. Ends with <exit status> (0 by default).
 *
 *   probe --multi <title>[@<output>] ...
 * A client with several windows (a stand-in for banana-ui's "banana-ui top" and "banana-ui bottom", or a game). Each
 * one asks to be full screen on <output> (xdg_toplevel.set_fullscreen with that wl_output, as SDL does for a display)
 * when one is named, and prints the line above when it is first drawn and whenever a configure changes its size or it
 * enters another output; then
 *   color <title> <rrggbb>      the colour it is filled with (from its title: tells the windows apart in a screenshot)
 *   focus <title> / unfocus <title>   keyboard focus coming and going (wl_keyboard enter and leave)
 * It stays until killed (or PROBE_STAY seconds).
 *
 *   probe --layer <height>
 * A stand-in for the on-screen keyboard: a layer-shell surface of that height, namespace "wvkbd-probe", anchored to the
 * bottom, left and right, naming no output, with an exclusive zone of its height. Prints
 *   layer <width>x<height> output=<output>
 * and stays until killed.
 *
 * Every form: a wl_keyboard enter, key or modifiers before an XKB keymap is an error (SDL 2.30 crashes on one), the
 * probe prints "keyboard: <event> before a keymap" and ends with status 3. PROBE_SEAT=1: it also prints
 *   seat keyboard=<0|1>          on each wl_seat.capabilities
 *   keymap <xkb|none>            on each wl_keyboard.keymap
 *
 * PROBE_APP_ID=<id>: the windows' app_id (xdg_toplevel.set_app_id).
 * PROBE_STAY=<seconds>: (the first form) stay that long after drawing, answering configures, before ending.
 * PROBE_ANIMATE=<file>: (--multi) the first window draws a frame on every frame callback and writes their count to <file>
 * (whether the compositor still sends frames: an output whose power is off doesn't).
 * PROBE_BUFFER_TRANSFORM=90 (or 180, 270): the buffer drawn as the panel is turned (wl_surface.set_buffer_transform),
 * the way a client can let a turned output scan its buffer out (wlroots scans out only a buffer turned as the output).
 * Built by the test with xdg-shell's and wlr-layer-shell's client code from wayland-scanner.
 */
#define _GNU_SOURCE
#include <poll.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *wm;
static struct zwlr_layer_shell_v1 *layer_shell;
static struct wl_seat *seat;
static struct { struct wl_output *o; char name[64]; } outputs[8];
static int noutputs;
static bool multi;
static const char *animate;
static long frames;

struct win {
	const char *title;
	char want[64];	// the output it asks for (--multi title@output)
	struct wl_surface *surf;
	struct xdg_surface *xs;
	struct xdg_toplevel *tl;
	struct zwlr_layer_surface_v1 *ls;
	int cfg_w, cfg_h, cfg_full, configured;
	uint32_t cfg_serial;
	const char *entered;
	int frame_done;
	uint32_t color;
	struct wl_buffer *buf;
	int buf_w, buf_h;
	int printed_w, printed_h;
	const char *printed_out;
};
static struct win wins[8];
static int nwins;

static void output_geometry(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph, int32_t sp,
			    const char *make, const char *model, int32_t t) {}
static void output_mode(void *d, struct wl_output *o, uint32_t f, int32_t w, int32_t h, int32_t r) {}
static void output_done(void *d, struct wl_output *o) {}
static void output_scale(void *d, struct wl_output *o, int32_t s) {}
static void output_name(void *d, struct wl_output *o, const char *name) {
	snprintf(((char *)d), 64, "%s", name);
}
static void output_description(void *d, struct wl_output *o, const char *s) {}
static const struct wl_output_listener output_listener = {
	output_geometry, output_mode, output_done, output_scale, output_name, output_description};

static void wm_ping(void *d, struct xdg_wm_base *b, uint32_t serial) { xdg_wm_base_pong(b, serial); }
static const struct xdg_wm_base_listener wm_listener = {wm_ping};

static struct win *win_of(struct wl_surface *s) {
	for (int i = 0; i < nwins; i++)
		if (wins[i].surf == s) return &wins[i];
	return NULL;
}

static bool keymap;
static void kb_keymap(void *d, struct wl_keyboard *k, uint32_t format, int32_t fd, uint32_t size) {
	keymap = format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 && size > 0;
	const char *e = getenv("PROBE_SEAT");
	if (e && *e == '1') { printf("keymap %s\n", keymap ? "xkb" : "none"); fflush(stdout); }
	close(fd);
}
static void need_keymap(const char *event) {
	if (keymap) return;
	printf("keyboard: %s before a keymap\n", event);
	fflush(stdout);
	exit(3);
}
static void kb_enter(void *d, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s, struct wl_array *keys) {
	need_keymap("enter");
	struct win *w = win_of(s);
	if (w && multi) { printf("focus %s\n", w->title); fflush(stdout); }
}
static void kb_leave(void *d, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s) {
	struct win *w = win_of(s);
	if (w && multi) { printf("unfocus %s\n", w->title); fflush(stdout); }
}
static void kb_key(void *d, struct wl_keyboard *k, uint32_t serial, uint32_t time, uint32_t key, uint32_t state) {
	need_keymap("key");
}
static void kb_modifiers(void *d, struct wl_keyboard *k, uint32_t serial, uint32_t dep, uint32_t lat, uint32_t lock,
			 uint32_t group) {
	need_keymap("modifiers");
}
static void kb_repeat(void *d, struct wl_keyboard *k, int32_t rate, int32_t delay) {}
static const struct wl_keyboard_listener kb_listener = {kb_keymap, kb_enter, kb_leave, kb_key, kb_modifiers, kb_repeat};

static struct wl_keyboard *keyboard;
static void seat_caps(void *d, struct wl_seat *s, uint32_t caps) {
	const char *e = getenv("PROBE_SEAT");
	if (e && *e == '1') { printf("seat keyboard=%d\n", !!(caps & WL_SEAT_CAPABILITY_KEYBOARD)); fflush(stdout); }
	if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !keyboard) {
		keyboard = wl_seat_get_keyboard(s);
		wl_keyboard_add_listener(keyboard, &kb_listener, NULL);
	}
}
static void seat_name(void *d, struct wl_seat *s, const char *name) {}
static const struct wl_seat_listener seat_listener = {seat_caps, seat_name};

static void global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t version) {
	if (!strcmp(iface, wl_compositor_interface.name)) compositor = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, wl_shm_interface.name)) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, xdg_wm_base_interface.name)) {
		wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
		xdg_wm_base_add_listener(wm, &wm_listener, NULL);
	} else if (!strcmp(iface, zwlr_layer_shell_v1_interface.name)) {
		layer_shell = wl_registry_bind(r, name, &zwlr_layer_shell_v1_interface, 1);
	} else if (!strcmp(iface, wl_seat_interface.name) && !seat) {
		seat = wl_registry_bind(r, name, &wl_seat_interface, 1);
		wl_seat_add_listener(seat, &seat_listener, NULL);
	} else if (!strcmp(iface, wl_output_interface.name) && noutputs < 8 && version >= 4) {
		outputs[noutputs].o = wl_registry_bind(r, name, &wl_output_interface, 4);
		wl_output_add_listener(outputs[noutputs].o, &output_listener, outputs[noutputs].name);
		noutputs++;
	}
}
static void global_remove(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener registry_listener = {global, global_remove};

static void surface_enter(void *d, struct wl_surface *s, struct wl_output *o) {
	struct win *w = d;
	for (int i = 0; i < noutputs; i++)
		if (outputs[i].o == o) w->entered = outputs[i].name;
}
static void surface_leave(void *d, struct wl_surface *s, struct wl_output *o) {}
static const struct wl_surface_listener surface_listener = {surface_enter, surface_leave};

static void xs_configure(void *d, struct xdg_surface *xs, uint32_t serial) {
	struct win *w = d;
	w->cfg_serial = serial;
	w->configured = 1;
}
static const struct xdg_surface_listener xs_listener = {xs_configure};

static void tl_configure(void *d, struct xdg_toplevel *t, int32_t width, int32_t height, struct wl_array *states) {
	struct win *w = d;
	w->cfg_w = width;
	w->cfg_h = height;
	w->cfg_full = 0;
	uint32_t *st;
	wl_array_for_each(st, states)
		if (*st == XDG_TOPLEVEL_STATE_FULLSCREEN) w->cfg_full = 1;
}
static void tl_close(void *d, struct xdg_toplevel *t) {}
static const struct xdg_toplevel_listener tl_listener = {tl_configure, tl_close};

static void ls_configure(void *d, struct zwlr_layer_surface_v1 *ls, uint32_t serial, uint32_t width, uint32_t height) {
	struct win *w = d;
	w->cfg_w = width;
	w->cfg_h = height;
	w->cfg_serial = serial;
	w->configured = 1;
}
static void ls_closed(void *d, struct zwlr_layer_surface_v1 *ls) { exit(0); }
static const struct zwlr_layer_surface_v1_listener ls_listener = {ls_configure, ls_closed};

// dispatch until *flag is set or <secs> seconds pass (secs < 0: for ever)
static int wait_for(struct wl_display *dpy, int *flag, int secs) {
	struct timespec t0, t;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	int never = 0;
	if (!flag) flag = &never;
	while (!*flag) {
		while (wl_display_prepare_read(dpy) != 0) wl_display_dispatch_pending(dpy);
		if (wl_display_flush(dpy) < 0) exit(95);
		struct pollfd p = {wl_display_get_fd(dpy), POLLIN, 0};
		int r = poll(&p, 1, secs < 0 ? -1 : 100);
		if (r > 0) { if (wl_display_read_events(dpy) < 0) exit(96); }
		else wl_display_cancel_read(dpy);
		wl_display_dispatch_pending(dpy);
		clock_gettime(CLOCK_MONOTONIC, &t);
		if (secs >= 0 && t.tv_sec - t0.tv_sec >= secs) return -1;
	}
	return 0;
}

static void frame_cb(void *d, struct wl_callback *cb, uint32_t t);
static const struct wl_callback_listener frame_listener = {frame_cb};
static void frame_cb(void *d, struct wl_callback *cb, uint32_t t) {
	struct win *w = d;
	w->frame_done = 1;
	wl_callback_destroy(cb);
	if (animate && w == &wins[0] && w->buf) {
		// (another frame: the same buffer again, damaged, and the count where the test reads it)
		char tmp[4200];
		snprintf(tmp, sizeof tmp, "%s.new", animate);
		FILE *f = fopen(tmp, "w");
		if (f) { fprintf(f, "%ld\n", ++frames); fclose(f); rename(tmp, animate); }
		wl_surface_attach(w->surf, w->buf, 0, 0);
		wl_surface_damage_buffer(w->surf, 0, 0, w->buf_w, w->buf_h);
		wl_callback_add_listener(wl_surface_frame(w->surf), &frame_listener, w);
		wl_surface_commit(w->surf);
	}
}

// a buffer of the configured size in the window's colour, attached and committed after the configure is acked
static void draw(struct wl_display *dpy, struct win *w, bool print) {
	int width = w->cfg_w > 0 ? w->cfg_w : 320, height = w->cfg_h > 0 ? w->cfg_h : 240;
	int bt = getenv("PROBE_BUFFER_TRANSFORM") ? atoi(getenv("PROBE_BUFFER_TRANSFORM")) : 0;
	int bw = width, bh = height;	// (the buffer's own size: a quarter turn swaps them)
	if (bt == 90 || bt == 270) bw = height, bh = width;
	if (bt) wl_surface_set_buffer_transform(w->surf, bt == 90 ? WL_OUTPUT_TRANSFORM_90 : bt == 180 ? WL_OUTPUT_TRANSFORM_180 : WL_OUTPUT_TRANSFORM_270);
	w->configured = 0;
	if (w->ls) zwlr_layer_surface_v1_ack_configure(w->ls, w->cfg_serial);
	else xdg_surface_ack_configure(w->xs, w->cfg_serial);
	if (!w->buf || w->buf_w != bw || w->buf_h != bh) {
		int fd = memfd_create("probe", 0);
		if (fd < 0 || ftruncate(fd, (off_t)width * height * 4) < 0) exit(90);
		uint32_t *px = mmap(NULL, (size_t)width * height * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		if (px == MAP_FAILED) exit(90);
		for (size_t i = 0; i < (size_t)width * height; i++) px[i] = w->color;
		munmap(px, (size_t)width * height * 4);
		struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, width * height * 4);
		if (w->buf) wl_buffer_destroy(w->buf);
		w->buf = wl_shm_pool_create_buffer(pool, 0, bw, bh, bw * 4, WL_SHM_FORMAT_XRGB8888);
		w->buf_w = bw;
		w->buf_h = bh;
		wl_shm_pool_destroy(pool);
		close(fd);
	}
	wl_surface_attach(w->surf, w->buf, 0, 0);
	wl_surface_damage_buffer(w->surf, 0, 0, bw, bh);
	// (shown once its first frame is done: the compositor has said by then which output it is on)
	w->frame_done = 0;
	wl_callback_add_listener(wl_surface_frame(w->surf), &frame_listener, w);
	wl_surface_commit(w->surf);
	wait_for(dpy, &w->frame_done, 2);
	wl_display_roundtrip(dpy);
	if (!print) return;
	if (w->ls) printf("layer %dx%d output=%s\n", width, height, w->entered);
	else printf("window %s %dx%d fullscreen=%d output=%s\n", w->title, width, height, w->cfg_full, w->entered);
	fflush(stdout);
	w->printed_w = width;
	w->printed_h = height;
	w->printed_out = w->entered;
}

static uint32_t title_color(const char *t) {
	uint32_t h = 2166136261u;
	for (; *t; t++) h = (h ^ (unsigned char)*t) * 16777619u;
	return (h & 0x7f7f7f) | 0x404040;	// (never black: the compositor's background)
}

static struct win *new_window(const char *title) {
	struct win *w = &wins[nwins++];
	w->title = title;
	w->entered = "?";
	w->color = title_color(title);
	w->surf = wl_compositor_create_surface(compositor);
	wl_surface_add_listener(w->surf, &surface_listener, w);
	return w;
}

static void make_toplevel(struct win *w) {
	w->xs = xdg_wm_base_get_xdg_surface(wm, w->surf);
	xdg_surface_add_listener(w->xs, &xs_listener, w);
	w->tl = xdg_surface_get_toplevel(w->xs);
	xdg_toplevel_add_listener(w->tl, &tl_listener, w);
	xdg_toplevel_set_title(w->tl, w->title);
	if (getenv("PROBE_APP_ID")) xdg_toplevel_set_app_id(w->tl, getenv("PROBE_APP_ID"));
	if (w->want[0]) {
		for (int i = 0; i < noutputs; i++)
			if (!strcmp(outputs[i].name, w->want)) xdg_toplevel_set_fullscreen(w->tl, outputs[i].o);
	}
	wl_surface_commit(w->surf);
}

// for <secs> seconds (< 0: for ever): configures answered, a window drawn anew (and said, in --multi, when it changed)
static void stay(struct wl_display *dpy, int secs) {
	struct timespec t0, t;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	for (;;) {
		for (int i = 0; i < nwins; i++) {
			struct win *w = &wins[i];
			if (!w->configured) continue;
			int width = w->cfg_w > 0 ? w->cfg_w : 320, height = w->cfg_h > 0 ? w->cfg_h : 240;
			draw(dpy, w, multi && (width != w->printed_w || height != w->printed_h));
		}
		for (int i = 0; i < nwins; i++)
			if (multi && wins[i].printed_out && strcmp(wins[i].printed_out, wins[i].entered)) {
				printf("window %s %dx%d fullscreen=%d output=%s\n", wins[i].title, wins[i].printed_w,
				       wins[i].printed_h, wins[i].cfg_full, wins[i].entered);
				fflush(stdout);
				wins[i].printed_out = wins[i].entered;
			}
		int any = 0;
		for (int i = 0; i < nwins; i++) any |= wins[i].configured;
		if (any) continue;
		clock_gettime(CLOCK_MONOTONIC, &t);
		int left = secs < 0 ? -1 : secs - (int)(t.tv_sec - t0.tv_sec);
		if (secs >= 0 && left <= 0) return;
		// (asleep in poll until the compositor says something: no timer, so an idle client costs nothing)
		while (wl_display_prepare_read(dpy) != 0) wl_display_dispatch_pending(dpy);
		if (wl_display_flush(dpy) < 0) exit(95);
		struct pollfd p = {wl_display_get_fd(dpy), POLLIN, 0};
		if (poll(&p, 1, left < 0 ? -1 : left * 1000) > 0) { if (wl_display_read_events(dpy) < 0) exit(96); }
		else wl_display_cancel_read(dpy);
		if (wl_display_dispatch_pending(dpy) < 0) exit(96);
	}
}

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: probe <title> [<second title>] [<exit status>] | --multi <title>[@<output>]... | --layer <height>\n");
		return 2;
	}
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "probe: no Wayland display\n"); return 91; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &registry_listener, NULL);
	wl_display_roundtrip(dpy);
	wl_display_roundtrip(dpy);
	if (!compositor || !shm || !wm) { fprintf(stderr, "probe: missing globals\n"); return 92; }
	const char *st = getenv("PROBE_STAY");
	int stay_secs = st ? atoi(st) : -1;

	if (!strcmp(argv[1], "--layer")) {
		if (!layer_shell || argc < 3) { fprintf(stderr, "probe: no layer shell\n"); return 92; }
		int h = atoi(argv[2]);
		struct win *w = new_window("layer");
		w->ls = zwlr_layer_shell_v1_get_layer_surface(layer_shell, w->surf, NULL, ZWLR_LAYER_SHELL_V1_LAYER_TOP,
							     "wvkbd-probe");
		zwlr_layer_surface_v1_add_listener(w->ls, &ls_listener, w);
		zwlr_layer_surface_v1_set_size(w->ls, 0, h);
		zwlr_layer_surface_v1_set_anchor(w->ls, ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
							 ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
		zwlr_layer_surface_v1_set_exclusive_zone(w->ls, h);
		wl_surface_commit(w->surf);
		if (wait_for(dpy, &w->configured, 2) < 0) { fprintf(stderr, "probe: no configure\n"); return 93; }
		draw(dpy, w, true);
		stay(dpy, stay_secs);
		return 0;
	}

	if (!strcmp(argv[1], "--multi")) {
		multi = true;
		animate = getenv("PROBE_ANIMATE");
		for (int i = 2; i < argc && nwins < 8; i++) {
			char *at = strrchr(argv[i], '@');
			struct win *w = new_window(argv[i]);
			if (at) { snprintf(w->want, sizeof w->want, "%s", at + 1); *at = 0; w->color = title_color(argv[i]); }
			printf("color %s %06x\n", w->title, w->color);
			make_toplevel(w);
		}
		fflush(stdout);
		for (int i = 0; i < nwins; i++) {
			if (!wins[i].configured && wait_for(dpy, &wins[i].configured, 2) < 0) {
				fprintf(stderr, "probe: no configure for %s\n", wins[i].title);
				return 93;
			}
			draw(dpy, &wins[i], true);
		}
		stay(dpy, stay_secs);
		return 0;
	}

	struct win *w = new_window(argv[1]);
	make_toplevel(w);
	if (wait_for(dpy, &w->configured, 2) < 0) { fprintf(stderr, "probe: no configure\n"); return 93; }
	draw(dpy, w, true);
	if (argc > 2 && argv[2][0]) {
		w->configured = 0;
		w->title = argv[2];
		xdg_toplevel_set_title(w->tl, argv[2]);
		wl_display_flush(dpy);
		if (wait_for(dpy, &w->configured, 2) < 0) { fprintf(stderr, "probe: no configure after the new title\n"); return 94; }
		draw(dpy, w, true);
	}
	if (st) stay(dpy, stay_secs);
	else usleep(300000);
	return argc > 3 ? atoi(argv[3]) : 0;
}
