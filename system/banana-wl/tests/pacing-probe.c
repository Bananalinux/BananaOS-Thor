/* pacing-probe: wp_fifo_v1 and wp_commit_timing_v1 as a client sees them (system/tests/banana-wl-test.sh).
 *
 *   pacing-probe [<frames>]
 * Binds both managers (prints "globals fifo=<0|1> commit-timing=<0|1>"), opens a full-screen window and then:
 *   - fifo: <frames> content updates (30 by default) committed at once, each with set_barrier, wait_barrier and a frame
 *     callback: with FIFO pacing the compositor applies one per refresh, so their frame callbacks come in about
 *     <frames> different frames;
 *     "fifo <frames> updates <ms> ms <distinct frame times> frames"
 *   - the same without the fifo requests (all applied at once):
 *     "unpaced <frames> updates <ms> ms <distinct frame times> frames"
 *   - commit timing: an update for 300 ms from now, and one for a time already past:
 *     "timed 300 ms: shown after <ms> ms" and "timed past: shown after <ms> ms"
 *   pacing-probe --errors
 * The protocols' errors, each on a connection of its own: a second fifo for a surface, a second timestamp before a
 * commit, a tv_nsec of a second or more; prints "error <interface> <code>" for each (or "error none").
 * Built by the test with the client code of xdg-shell, fifo-v1 and commit-timing-v1 from wayland-scanner.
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
#include "fifo-v1-client-protocol.h"
#include "commit-timing-v1-client-protocol.h"

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *wm;
static struct wp_fifo_manager_v1 *fifo_manager;
static struct wp_commit_timing_manager_v1 *timing_manager;
static int configured, cfg_w, cfg_h;
static uint32_t cfg_serial;

static void wm_ping(void *d, struct xdg_wm_base *b, uint32_t serial) { xdg_wm_base_pong(b, serial); }
static const struct xdg_wm_base_listener wm_listener = {wm_ping};

static void global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t version) {
	if (!strcmp(iface, wl_compositor_interface.name)) compositor = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, wl_shm_interface.name)) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, xdg_wm_base_interface.name)) {
		wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
		xdg_wm_base_add_listener(wm, &wm_listener, NULL);
	} else if (!strcmp(iface, wp_fifo_manager_v1_interface.name))
		fifo_manager = wl_registry_bind(r, name, &wp_fifo_manager_v1_interface, 1);
	else if (!strcmp(iface, wp_commit_timing_manager_v1_interface.name))
		timing_manager = wl_registry_bind(r, name, &wp_commit_timing_manager_v1_interface, 1);
}
static void global_remove(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener registry_listener = {global, global_remove};

static void xs_configure(void *d, struct xdg_surface *xs, uint32_t serial) { cfg_serial = serial; configured = 1; }
static const struct xdg_surface_listener xs_listener = {xs_configure};
static void tl_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st) { cfg_w = w; cfg_h = h; }
static void tl_close(void *d, struct xdg_toplevel *t) {}
static const struct xdg_toplevel_listener tl_listener = {tl_configure, tl_close};

static long long now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// frame callbacks: how many came, and at how many different frame times
static int ndone;
static uint32_t times[256];
static int ntimes;
static void done_cb(void *d, struct wl_callback *cb, uint32_t t) {
	ndone++;
	bool seen = false;
	for (int i = 0; i < ntimes; i++) seen |= times[i] == t;
	if (!seen && ntimes < 256) times[ntimes++] = t;
	wl_callback_destroy(cb);
}
static const struct wl_callback_listener done_listener = {done_cb};

// dispatch until *n reaches want, or ms pass
static void wait_count(struct wl_display *dpy, int *n, int want, int ms) {
	long long end = now_ms() + ms;
	while (*n < want && now_ms() < end) {
		while (wl_display_prepare_read(dpy) != 0) wl_display_dispatch_pending(dpy);
		wl_display_flush(dpy);
		struct pollfd p = {wl_display_get_fd(dpy), POLLIN, 0};
		if (poll(&p, 1, 20) > 0) { if (wl_display_read_events(dpy) < 0) exit(96); }
		else wl_display_cancel_read(dpy);
		if (wl_display_dispatch_pending(dpy) < 0) exit(96);
	}
}

static struct wl_buffer *make_buffer(int w, int h, uint32_t color) {
	int fd = memfd_create("pacing", 0);
	if (fd < 0 || ftruncate(fd, (off_t)w * h * 4) < 0) exit(90);
	uint32_t *px = mmap(NULL, (size_t)w * h * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (px == MAP_FAILED) exit(90);
	for (size_t i = 0; i < (size_t)w * h; i++) px[i] = color;
	munmap(px, (size_t)w * h * 4);
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, w * h * 4);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return b;
}

static struct wl_display *open_display(void) {
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "pacing-probe: no Wayland display\n"); exit(91); }
	compositor = NULL, shm = NULL, wm = NULL, fifo_manager = NULL, timing_manager = NULL;
	wl_registry_add_listener(wl_display_get_registry(dpy), &registry_listener, NULL);
	wl_display_roundtrip(dpy);
	if (!compositor || !shm || !wm) { fprintf(stderr, "pacing-probe: missing globals\n"); exit(92); }
	return dpy;
}

static void say_error(struct wl_display *dpy) {
	wl_display_roundtrip(dpy);
	const struct wl_interface *iface = NULL;
	uint32_t code = wl_display_get_protocol_error(dpy, &iface, NULL);
	if (iface) printf("error %s %u\n", iface->name, code);
	else printf("error none\n");
	wl_display_disconnect(dpy);
}

int main(int argc, char **argv) {
	if (argc > 1 && !strcmp(argv[1], "--errors")) {
		struct wl_display *dpy = open_display();
		if (!fifo_manager || !timing_manager) { printf("globals missing\n"); return 1; }
		struct wl_surface *s = wl_compositor_create_surface(compositor);
		wp_fifo_manager_v1_get_fifo(fifo_manager, s);
		wp_fifo_manager_v1_get_fifo(fifo_manager, s);
		say_error(dpy);
		dpy = open_display();
		s = wl_compositor_create_surface(compositor);
		struct wp_commit_timer_v1 *t = wp_commit_timing_manager_v1_get_timer(timing_manager, s);
		wp_commit_timer_v1_set_timestamp(t, 0, 1, 0);
		wp_commit_timer_v1_set_timestamp(t, 0, 2, 0);
		say_error(dpy);
		dpy = open_display();
		s = wl_compositor_create_surface(compositor);
		t = wp_commit_timing_manager_v1_get_timer(timing_manager, s);
		wp_commit_timer_v1_set_timestamp(t, 0, 1, 1000000000);
		say_error(dpy);
		fflush(stdout);
		return 0;
	}
	int n = argc > 1 ? atoi(argv[1]) : 30;
	if (n < 2 || n > 200) n = 30;
	struct wl_display *dpy = open_display();
	printf("globals fifo=%d commit-timing=%d\n", fifo_manager != NULL, timing_manager != NULL);
	fflush(stdout);
	if (!fifo_manager || !timing_manager) return 1;

	struct wl_surface *surf = wl_compositor_create_surface(compositor);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
	xdg_surface_add_listener(xs, &xs_listener, NULL);
	struct xdg_toplevel *tl = xdg_surface_get_toplevel(xs);
	xdg_toplevel_add_listener(tl, &tl_listener, NULL);
	xdg_toplevel_set_title(tl, "pacing");
	wl_surface_commit(surf);
	wait_count(dpy, &configured, 1, 2000);
	if (!configured) { fprintf(stderr, "pacing-probe: no configure\n"); return 93; }
	int w = cfg_w > 0 ? cfg_w : 320, h = cfg_h > 0 ? cfg_h : 240;
	xdg_surface_ack_configure(xs, cfg_serial);
	struct wl_buffer *buf[2] = {make_buffer(w, h, 0x203040), make_buffer(w, h, 0x405060)};
	struct wp_fifo_v1 *fifo = wp_fifo_manager_v1_get_fifo(fifo_manager, surf);
	struct wp_commit_timer_v1 *timer = wp_commit_timing_manager_v1_get_timer(timing_manager, surf);
	// shown first (and on an output: the constraint counts only for a surface that is shown)
	ndone = 0;
	wl_surface_attach(surf, buf[0], 0, 0);
	wl_surface_damage_buffer(surf, 0, 0, w, h);
	wl_callback_add_listener(wl_surface_frame(surf), &done_listener, NULL);
	wl_surface_commit(surf);
	wait_count(dpy, &ndone, 1, 2000);
	wl_display_roundtrip(dpy);
	usleep(100000);

	for (int paced = 1; paced >= 0; paced--) {
		ndone = 0, ntimes = 0;
		long long t0 = now_ms();
		for (int i = 0; i < n; i++) {
			wl_surface_attach(surf, buf[i & 1], 0, 0);
			wl_surface_damage_buffer(surf, 0, 0, w, h);
			wl_callback_add_listener(wl_surface_frame(surf), &done_listener, NULL);
			if (paced) {
				wp_fifo_v1_set_barrier(fifo);
				wp_fifo_v1_wait_barrier(fifo);
			}
			wl_surface_commit(surf);
		}
		wl_display_flush(dpy);
		wait_count(dpy, &ndone, n, 5000);
		printf("%s %d updates %lld ms %d frames\n", paced ? "fifo" : "unpaced", ndone, now_ms() - t0, ntimes);
		fflush(stdout);
		usleep(100000);
	}

	// commit timing: 300 ms ahead, then a time already past
	for (int ahead = 300; ahead >= -100; ahead -= 400) {
		struct timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		long long target = (long long)now.tv_sec * 1000000000LL + now.tv_nsec + (long long)ahead * 1000000;
		ndone = 0;
		long long t0 = now_ms();
		wl_surface_attach(surf, buf[ahead > 0], 0, 0);
		wl_surface_damage_buffer(surf, 0, 0, w, h);
		wl_callback_add_listener(wl_surface_frame(surf), &done_listener, NULL);
		wp_commit_timer_v1_set_timestamp(timer, (uint32_t)((target / 1000000000) >> 32),
						 (uint32_t)(target / 1000000000), (uint32_t)(target % 1000000000));
		wl_surface_commit(surf);
		wait_count(dpy, &ndone, 1, 3000);
		if (ahead > 0) printf("timed %d ms: shown after %lld ms\n", ahead, ndone ? now_ms() - t0 : -1);
		else printf("timed past: shown after %lld ms\n", ndone ? now_ms() - t0 : -1);
		fflush(stdout);
	}
	wp_fifo_v1_destroy(fifo);
	wp_commit_timer_v1_destroy(timer);
	xdg_toplevel_destroy(tl);
	xdg_surface_destroy(xs);
	wl_surface_destroy(surf);
	wl_display_roundtrip(dpy);
	wl_display_disconnect(dpy);
	return 0;
}
