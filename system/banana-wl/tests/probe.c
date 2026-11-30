/* probe: a Wayland window that says what the compositor made of it (system/tests/banana-wl-test.sh).
 *
 *   probe <title> [<second title>] [<exit status>]
 * Opens an xdg-shell window titled <title>, draws it at the size the compositor's first configure says, and prints
 *   window <title> <width>x<height> fullscreen=<0|1> output=<the wl_output it entered>
 * With a second title, it then renames itself (the compositor may move it: the second-screen rule) and prints the same
 * line again once it has been configured and drawn anew. Ends with <exit status> (0 by default).
 * PROBE_BUFFER_TRANSFORM=90 (or 180, 270): the buffer drawn as the panel is turned (wl_surface.set_buffer_transform),
 * the way a client can let a turned output scan its buffer out (wlroots scans out only a buffer turned as the output).
 * Built by the test with xdg-shell's client code from wayland-scanner.
 */
#define _GNU_SOURCE
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *wm;
static struct { struct wl_output *o; char name[64]; } outputs[8];
static int noutputs;
static int cfg_w, cfg_h, cfg_full, configured;
static uint32_t cfg_serial;
static const char *entered = "?";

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

static void global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t version) {
	if (!strcmp(iface, wl_compositor_interface.name)) compositor = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, wl_shm_interface.name)) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, xdg_wm_base_interface.name)) {
		wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
		xdg_wm_base_add_listener(wm, &wm_listener, NULL);
	} else if (!strcmp(iface, wl_output_interface.name) && noutputs < 8 && version >= 4) {
		outputs[noutputs].o = wl_registry_bind(r, name, &wl_output_interface, 4);
		wl_output_add_listener(outputs[noutputs].o, &output_listener, outputs[noutputs].name);
		noutputs++;
	}
}
static void global_remove(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener registry_listener = {global, global_remove};

static void surface_enter(void *d, struct wl_surface *s, struct wl_output *o) {
	for (int i = 0; i < noutputs; i++)
		if (outputs[i].o == o) entered = outputs[i].name;
}
static void surface_leave(void *d, struct wl_surface *s, struct wl_output *o) {}
static const struct wl_surface_listener surface_listener = {surface_enter, surface_leave};

static void xs_configure(void *d, struct xdg_surface *xs, uint32_t serial) {
	cfg_serial = serial;
	configured = 1;
}
static const struct xdg_surface_listener xs_listener = {xs_configure};

static void tl_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *states) {
	cfg_w = w;
	cfg_h = h;
	cfg_full = 0;
	uint32_t *st;
	wl_array_for_each(st, states)
		if (*st == XDG_TOPLEVEL_STATE_FULLSCREEN) cfg_full = 1;
}
static void tl_close(void *d, struct xdg_toplevel *t) {}
static const struct xdg_toplevel_listener tl_listener = {tl_configure, tl_close};

// dispatch until *flag is set or two seconds pass
static int wait_for(struct wl_display *dpy, int *flag) {
	struct timespec t0, t;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	while (!*flag) {
		while (wl_display_prepare_read(dpy) != 0) wl_display_dispatch_pending(dpy);
		wl_display_flush(dpy);
		struct pollfd p = {wl_display_get_fd(dpy), POLLIN, 0};
		if (poll(&p, 1, 100) > 0) wl_display_read_events(dpy);
		else wl_display_cancel_read(dpy);
		wl_display_dispatch_pending(dpy);
		clock_gettime(CLOCK_MONOTONIC, &t);
		if (t.tv_sec - t0.tv_sec >= 2) return -1;
	}
	return 0;
}

static int frame_done;
static void frame_cb(void *d, struct wl_callback *cb, uint32_t t) { frame_done = 1; wl_callback_destroy(cb); }
static const struct wl_callback_listener frame_listener = {frame_cb};

// a grey buffer of the configured size, attached and committed after the configure is acked
static void draw(struct wl_display *dpy, struct wl_surface *surf, struct xdg_surface *xs, const char *title) {
	int w = cfg_w > 0 ? cfg_w : 320, h = cfg_h > 0 ? cfg_h : 240;
	int bt = getenv("PROBE_BUFFER_TRANSFORM") ? atoi(getenv("PROBE_BUFFER_TRANSFORM")) : 0;
	int bw = w, bh = h;	// (the buffer's own size: a quarter turn swaps them)
	if (bt == 90 || bt == 270) bw = h, bh = w;
	if (bt) wl_surface_set_buffer_transform(surf, bt == 90 ? WL_OUTPUT_TRANSFORM_90 : bt == 180 ? WL_OUTPUT_TRANSFORM_180 : WL_OUTPUT_TRANSFORM_270);
	xdg_surface_ack_configure(xs, cfg_serial);
	int fd = memfd_create("probe", 0);
	if (fd < 0 || ftruncate(fd, (off_t)w * h * 4) < 0) exit(90);
	void *px = mmap(NULL, (size_t)w * h * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	memset(px, 0x80, (size_t)w * h * 4);
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, w * h * 4);
	struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0, bw, bh, bw * 4, WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	wl_surface_attach(surf, buf, 0, 0);
	wl_surface_damage_buffer(surf, 0, 0, bw, bh);
	// (shown once its first frame is done: the compositor has said by then which output it is on)
	frame_done = 0;
	wl_callback_add_listener(wl_surface_frame(surf), &frame_listener, NULL);
	wl_surface_commit(surf);
	wait_for(dpy, &frame_done);
	wl_display_roundtrip(dpy);
	printf("window %s %dx%d fullscreen=%d output=%s\n", title, w, h, cfg_full, entered);
	fflush(stdout);
}

int main(int argc, char **argv) {
	if (argc < 2) { fprintf(stderr, "usage: probe <title> [<second title>] [<exit status>]\n"); return 2; }
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "probe: no Wayland display\n"); return 91; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &registry_listener, NULL);
	wl_display_roundtrip(dpy);
	wl_display_roundtrip(dpy);
	if (!compositor || !shm || !wm) { fprintf(stderr, "probe: missing globals\n"); return 92; }
	struct wl_surface *surf = wl_compositor_create_surface(compositor);
	wl_surface_add_listener(surf, &surface_listener, NULL);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
	xdg_surface_add_listener(xs, &xs_listener, NULL);
	struct xdg_toplevel *tl = xdg_surface_get_toplevel(xs);
	xdg_toplevel_add_listener(tl, &tl_listener, NULL);
	xdg_toplevel_set_title(tl, argv[1]);
	wl_surface_commit(surf);
	if (wait_for(dpy, &configured) < 0) { fprintf(stderr, "probe: no configure\n"); return 93; }
	draw(dpy, surf, xs, argv[1]);
	if (argc > 2 && argv[2][0]) {
		configured = 0;
		xdg_toplevel_set_title(tl, argv[2]);
		wl_display_flush(dpy);
		if (wait_for(dpy, &configured) < 0) { fprintf(stderr, "probe: no configure after the new title\n"); return 94; }
		draw(dpy, surf, xs, argv[2]);
	}
	usleep(300000);
	return argc > 3 ? atoi(argv[3]) : 0;
}
