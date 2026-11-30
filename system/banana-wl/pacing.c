/* banana-wl's frame pacing for clients (pacing.h): wp_fifo_v1 and wp_commit_timing_v1, which Mesa's Vulkan WSI (and
 * SDL3, GTK) use when the compositor offers them: FIFO presentation paced by the display's refresh instead of frame
 * callbacks (which stop for a hidden window and come late for one that misses a frame), and a content update shown at
 * a time the client names. wlroots 0.19 has no managers for them, so they are here, on what wlroots 0.19 has: a
 * content update held back is a locked pending state (wlr_surface_lock_pending), cached by wlroots, applied in order
 * when its lock goes (wlr_surface_unlock_cached); the requests' double-buffered state is a wlr_surface_synced.
 *
 * wp_fifo_v1: a content update with set_barrier, once applied, sets the surface's barrier; the barrier is cleared at
 * the next refresh of the output the surface is on (banana-wl calls pacing_output_frame from the output's frame event,
 * after the frame is committed: the latching point). A content update with wait_barrier is held while there is a
 * barrier (or an earlier one is held), and let go at that refresh: one per refresh. As the protocol allows, the
 * constraint is ignored for a surface that isn't on any output that is on (hidden, its panel off), and everything held
 * is let go when an output goes off or away (pacing_release_all): a client never waits on a dark panel.
 *
 * wp_commit_timing_v1: a content update with a timestamp (CLOCK_MONOTONIC, the presentation clock of wlroots 0.19) is
 * held until one refresh period before it (the period of the surface's output, else 60 Hz), so that it is drawn in
 * the next frame and shown at the refresh after: as close to the time as the display allows, not before it. One already
 * due is applied at once. A timer per held update, nothing while none is held. */
#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wayland-server-core.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_subcompositor.h>
#include "pacing.h"
#include "fifo-v1-protocol.h"
#include "commit-timing-v1-protocol.h"

#define MAX_HELD 64	// content updates held per surface (a swapchain has 2-4; beyond 64 a commit goes in unpaced)

struct pacing {
	struct wl_display *display;
	struct wl_event_loop *loop;
	struct wl_global *fifo_global, *timing_global;
	struct wl_list fifos, timers;
	struct wl_listener display_destroy;
};

/* ---- the surface's outputs ---- */

// the surface is shown on an output that is on (the scene tells surfaces which outputs they are on)
static bool surface_shown(struct wlr_surface *surface) {
	struct wlr_surface_output *so;
	wl_list_for_each(so, &surface->current_outputs, link)
		if (so->output->enabled) return true;
	return false;
}

static bool surface_on(struct wlr_surface *surface, struct wlr_output *output) {
	struct wlr_surface_output *so;
	wl_list_for_each(so, &surface->current_outputs, link)
		if (so->output == output) return true;
	return false;
}

// a frame on the outputs the surface is on, also with nothing new to draw (a refresh to clear a barrier at)
static void surface_schedule_frames(struct wlr_surface *surface) {
	struct wlr_surface_output *so;
	wl_list_for_each(so, &surface->current_outputs, link)
		if (so->output->enabled) wlr_output_schedule_frame(so->output);
}

// a synchronized subsurface's updates are applied with its parent's: the fifo constraint is ignored for it
static bool sync_subsurface(struct wlr_surface *surface) {
	struct wlr_subsurface *sub = wlr_subsurface_try_from_wlr_surface(surface);
	return sub && sub->synchronized;
}

/* ---- wp_fifo_v1 ---- */

struct fifo_state {
	bool set_barrier, wait_barrier;
};

struct fifo {
	struct wl_list link;	// pacing.fifos
	struct pacing *p;
	struct wl_resource *resource;
	struct wlr_surface *surface;	// NULL once it is gone
	struct wlr_surface_synced synced;
	struct fifo_state pending, current;
	bool barrier;
	uint32_t held[MAX_HELD];	// the held content updates' sequence numbers, the oldest first
	int nheld;
	struct wl_listener client_commit, surface_destroy;
};

// (double-buffered: what a commit carries is taken with it, the next one starts clean)
static void fifo_state_move(void *dst, void *src) {
	*(struct fifo_state *)dst = *(struct fifo_state *)src;
	*(struct fifo_state *)src = (struct fifo_state){0};
}

// a content update applied (wlroots moved it to current): its set_barrier sets the barrier
static void fifo_state_commit(struct wlr_surface_synced *synced) {
	struct fifo *f = wl_container_of(synced, f, synced);
	if (f->current.set_barrier) f->barrier = true;
}

static const struct wlr_surface_synced_impl fifo_synced_impl = {
	.state_size = sizeof(struct fifo_state),
	.move_state = fifo_state_move,
	.commit = fifo_state_commit,
};

// the barrier cleared: the held updates let go in order, until one of them sets the barrier again
static void fifo_release(struct fifo *f) {
	f->barrier = false;
	while (f->nheld > 0 && !f->barrier) {
		uint32_t seq = f->held[0];
		f->nheld--;
		memmove(f->held, f->held + 1, f->nheld * sizeof *f->held);
		wlr_surface_unlock_cached(f->surface, seq);	// (applies it, and fifo_state_commit sees its set_barrier)
	}
}

static void fifo_client_commit(struct wl_listener *l, void *data) {
	struct fifo *f = wl_container_of(l, f, client_commit);
	if (!f->pending.wait_barrier || sync_subsurface(f->surface)) return;
	if ((!f->barrier && f->nheld == 0) || f->nheld >= MAX_HELD || !surface_shown(f->surface)) return;
	f->held[f->nheld++] = wlr_surface_lock_pending(f->surface);
	surface_schedule_frames(f->surface);
}

static void fifo_detach(struct fifo *f) {
	if (!f->surface) return;
	wl_list_remove(&f->client_commit.link);
	wl_list_remove(&f->surface_destroy.link);
	wlr_surface_synced_finish(&f->synced);
	f->surface = NULL;
	f->nheld = 0;
}

static void fifo_surface_destroy(struct wl_listener *l, void *data) {
	struct fifo *f = wl_container_of(l, f, surface_destroy);
	fifo_detach(f);	// (its held states go with the surface)
}

static void fifo_resource_destroy(struct wl_resource *resource) {
	struct fifo *f = wl_resource_get_user_data(resource);
	if (f->surface) {
		// (nothing stays held for an object that is gone)
		while (f->nheld > 0) wlr_surface_unlock_cached(f->surface, f->held[--f->nheld]);
		fifo_detach(f);
	}
	wl_list_remove(&f->link);
	free(f);
}

static void fifo_set_barrier(struct wl_client *client, struct wl_resource *resource) {
	struct fifo *f = wl_resource_get_user_data(resource);
	if (!f->surface) {
		wl_resource_post_error(resource, WP_FIFO_V1_ERROR_SURFACE_DESTROYED, "the surface is gone");
		return;
	}
	f->pending.set_barrier = true;
}

static void fifo_wait_barrier(struct wl_client *client, struct wl_resource *resource) {
	struct fifo *f = wl_resource_get_user_data(resource);
	if (!f->surface) {
		wl_resource_post_error(resource, WP_FIFO_V1_ERROR_SURFACE_DESTROYED, "the surface is gone");
		return;
	}
	f->pending.wait_barrier = true;
}

static void resource_destroy(struct wl_client *client, struct wl_resource *resource) {
	wl_resource_destroy(resource);
}

static const struct wp_fifo_v1_interface fifo_impl = {
	.set_barrier = fifo_set_barrier,
	.wait_barrier = fifo_wait_barrier,
	.destroy = resource_destroy,
};

static void fifo_manager_get_fifo(struct wl_client *client, struct wl_resource *resource, uint32_t id,
				  struct wl_resource *surface_resource) {
	struct pacing *p = wl_resource_get_user_data(resource);
	struct wlr_surface *surface = wlr_surface_from_resource(surface_resource);
	struct fifo *f;
	wl_list_for_each(f, &p->fifos, link)
		if (f->surface == surface) {
			wl_resource_post_error(resource, WP_FIFO_MANAGER_V1_ERROR_ALREADY_EXISTS, "the surface has a fifo");
			return;
		}
	f = calloc(1, sizeof *f);
	if (!f) { wl_client_post_no_memory(client); return; }
	f->resource = wl_resource_create(client, &wp_fifo_v1_interface, wl_resource_get_version(resource), id);
	if (!f->resource) { free(f); wl_client_post_no_memory(client); return; }
	if (!wlr_surface_synced_init(&f->synced, surface, &fifo_synced_impl, &f->pending, &f->current)) {
		wl_resource_destroy(f->resource);	// (not yet ours: no destructor set)
		free(f);
		wl_client_post_no_memory(client);
		return;
	}
	f->p = p;
	f->surface = surface;
	wl_resource_set_implementation(f->resource, &fifo_impl, f, fifo_resource_destroy);
	f->client_commit.notify = fifo_client_commit;
	wl_signal_add(&surface->events.client_commit, &f->client_commit);
	f->surface_destroy.notify = fifo_surface_destroy;
	wl_signal_add(&surface->events.destroy, &f->surface_destroy);
	wl_list_insert(&p->fifos, &f->link);
}

static const struct wp_fifo_manager_v1_interface fifo_manager_impl = {
	.destroy = resource_destroy,
	.get_fifo = fifo_manager_get_fifo,
};

static void fifo_manager_bind(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
	struct wl_resource *r = wl_resource_create(client, &wp_fifo_manager_v1_interface, version, id);
	if (!r) { wl_client_post_no_memory(client); return; }
	wl_resource_set_implementation(r, &fifo_manager_impl, data, NULL);
}

/* ---- wp_commit_timing_v1 ---- */

struct timer_state {
	bool has;
	struct timespec when;
};

struct ctimer;

struct hold {	// one content update held until its time
	struct wl_list link;	// ctimer.holds
	struct ctimer *t;
	uint32_t seq;
	struct wl_event_source *source;
};

struct ctimer {
	struct wl_list link;	// pacing.timers
	struct pacing *p;
	struct wl_resource *resource;
	struct wlr_surface *surface;	// NULL once it is gone
	struct wlr_surface_synced synced;
	struct timer_state pending, current;
	struct wl_list holds;
	int nheld;
	struct wl_listener client_commit, surface_destroy;
};

static void timer_state_move(void *dst, void *src) {
	*(struct timer_state *)dst = *(struct timer_state *)src;
	*(struct timer_state *)src = (struct timer_state){0};
}

static const struct wlr_surface_synced_impl timer_synced_impl = {
	.state_size = sizeof(struct timer_state),
	.move_state = timer_state_move,
};

static int64_t ns_of(const struct timespec *t) {
	return (int64_t)t->tv_sec * 1000000000 + t->tv_nsec;
}

// the refresh period of the output the surface is on (60 Hz when it is on none, or the output has no fixed rate)
static int64_t surface_period_ns(struct wlr_surface *surface) {
	struct wlr_surface_output *so;
	wl_list_for_each(so, &surface->current_outputs, link)
		if (so->output->enabled && so->output->refresh > 0) return 1000000000000LL / so->output->refresh;
	return 16666667;
}

static void hold_release(struct hold *h, bool unlock) {
	struct ctimer *t = h->t;
	wl_event_source_remove(h->source);
	wl_list_remove(&h->link);
	t->nheld--;
	uint32_t seq = h->seq;
	free(h);
	if (unlock && t->surface) {
		wlr_surface_unlock_cached(t->surface, seq);
		surface_schedule_frames(t->surface);
	}
}

static int hold_due(void *data) {
	hold_release(data, true);
	return 0;
}

static void timer_client_commit(struct wl_listener *l, void *data) {
	struct ctimer *t = wl_container_of(l, t, client_commit);
	if (!t->pending.has || t->nheld >= MAX_HELD) return;
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	// (drawn in the frame after this time, it is shown a refresh later: at the time or just after)
	int64_t wait = ns_of(&t->pending.when) - surface_period_ns(t->surface) - ns_of(&now);
	if (wait < 1000000 || !surface_shown(t->surface)) return;	// (due, or nowhere to be shown: at once)
	struct hold *h = calloc(1, sizeof *h);
	if (!h) return;
	h->t = t;
	h->source = wl_event_loop_add_timer(t->p->loop, hold_due, h);
	if (!h->source) { free(h); return; }
	h->seq = wlr_surface_lock_pending(t->surface);
	wl_event_source_timer_update(h->source, (int)((wait + 999999) / 1000000));
	wl_list_insert(t->holds.prev, &h->link);
	t->nheld++;
}

static void timer_detach(struct ctimer *t, bool unlock) {
	struct hold *h, *tmp;
	wl_list_for_each_safe(h, tmp, &t->holds, link)
		hold_release(h, unlock);
	if (!t->surface) return;
	wl_list_remove(&t->client_commit.link);
	wl_list_remove(&t->surface_destroy.link);
	wlr_surface_synced_finish(&t->synced);
	t->surface = NULL;
}

static void timer_surface_destroy(struct wl_listener *l, void *data) {
	struct ctimer *t = wl_container_of(l, t, surface_destroy);
	timer_detach(t, false);	// (its held states go with the surface)
}

static void timer_resource_destroy(struct wl_resource *resource) {
	struct ctimer *t = wl_resource_get_user_data(resource);
	timer_detach(t, true);
	wl_list_remove(&t->link);
	free(t);
}

static void timer_set_timestamp(struct wl_client *client, struct wl_resource *resource, uint32_t sec_hi, uint32_t sec_lo,
				uint32_t nsec) {
	struct ctimer *t = wl_resource_get_user_data(resource);
	if (!t->surface) {
		wl_resource_post_error(resource, WP_COMMIT_TIMER_V1_ERROR_SURFACE_DESTROYED, "the surface is gone");
		return;
	}
	if (nsec >= 1000000000) {
		wl_resource_post_error(resource, WP_COMMIT_TIMER_V1_ERROR_INVALID_TIMESTAMP, "tv_nsec %u", nsec);
		return;
	}
	if (t->pending.has) {
		wl_resource_post_error(resource, WP_COMMIT_TIMER_V1_ERROR_TIMESTAMP_EXISTS, "a timestamp for this commit already");
		return;
	}
	t->pending.has = true;
	t->pending.when.tv_sec = (time_t)(((uint64_t)sec_hi << 32) | sec_lo);
	t->pending.when.tv_nsec = nsec;
}

static const struct wp_commit_timer_v1_interface timer_impl = {
	.set_timestamp = timer_set_timestamp,
	.destroy = resource_destroy,
};

static void timing_manager_get_timer(struct wl_client *client, struct wl_resource *resource, uint32_t id,
				     struct wl_resource *surface_resource) {
	struct pacing *p = wl_resource_get_user_data(resource);
	struct wlr_surface *surface = wlr_surface_from_resource(surface_resource);
	struct ctimer *t;
	wl_list_for_each(t, &p->timers, link)
		if (t->surface == surface) {
			wl_resource_post_error(resource, WP_COMMIT_TIMING_MANAGER_V1_ERROR_COMMIT_TIMER_EXISTS,
					       "the surface has a commit timer");
			return;
		}
	t = calloc(1, sizeof *t);
	if (!t) { wl_client_post_no_memory(client); return; }
	t->resource = wl_resource_create(client, &wp_commit_timer_v1_interface, wl_resource_get_version(resource), id);
	if (!t->resource) { free(t); wl_client_post_no_memory(client); return; }
	if (!wlr_surface_synced_init(&t->synced, surface, &timer_synced_impl, &t->pending, &t->current)) {
		wl_resource_destroy(t->resource);
		free(t);
		wl_client_post_no_memory(client);
		return;
	}
	t->p = p;
	t->surface = surface;
	wl_list_init(&t->holds);
	wl_resource_set_implementation(t->resource, &timer_impl, t, timer_resource_destroy);
	t->client_commit.notify = timer_client_commit;
	wl_signal_add(&surface->events.client_commit, &t->client_commit);
	t->surface_destroy.notify = timer_surface_destroy;
	wl_signal_add(&surface->events.destroy, &t->surface_destroy);
	wl_list_insert(&p->timers, &t->link);
}

static const struct wp_commit_timing_manager_v1_interface timing_manager_impl = {
	.destroy = resource_destroy,
	.get_timer = timing_manager_get_timer,
};

static void timing_manager_bind(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
	struct wl_resource *r = wl_resource_create(client, &wp_commit_timing_manager_v1_interface, version, id);
	if (!r) { wl_client_post_no_memory(client); return; }
	wl_resource_set_implementation(r, &timing_manager_impl, data, NULL);
}

/* ---- the globals ---- */

void pacing_output_frame(struct pacing *p, struct wlr_output *output) {
	struct fifo *f, *tmp;
	wl_list_for_each_safe(f, tmp, &p->fifos, link)
		if (f->surface && (f->barrier || f->nheld) &&
		    (surface_on(f->surface, output) || !surface_shown(f->surface)))
			fifo_release(f);
}

void pacing_release_all(struct pacing *p) {
	struct fifo *f, *ftmp;
	wl_list_for_each_safe(f, ftmp, &p->fifos, link)
		if (f->surface) fifo_release(f);
	struct ctimer *t, *ttmp;
	wl_list_for_each_safe(t, ttmp, &p->timers, link) {
		struct hold *h, *htmp;
		wl_list_for_each_safe(h, htmp, &t->holds, link)
			hold_release(h, true);
	}
}

static void display_destroy(struct wl_listener *l, void *data) {
	struct pacing *p = wl_container_of(l, p, display_destroy);
	// (the clients, and with them every fifo and timer, are gone by now)
	wl_list_remove(&p->display_destroy.link);
	wl_global_destroy(p->fifo_global);
	wl_global_destroy(p->timing_global);
	free(p);
}

struct pacing *pacing_create(struct wl_display *display) {
	struct pacing *p = calloc(1, sizeof *p);
	if (!p) return NULL;
	p->display = display;
	p->loop = wl_display_get_event_loop(display);
	wl_list_init(&p->fifos);
	wl_list_init(&p->timers);
	p->fifo_global = wl_global_create(display, &wp_fifo_manager_v1_interface, 1, p, fifo_manager_bind);
	p->timing_global = wl_global_create(display, &wp_commit_timing_manager_v1_interface, 1, p, timing_manager_bind);
	if (!p->fifo_global || !p->timing_global) {
		if (p->fifo_global) wl_global_destroy(p->fifo_global);
		if (p->timing_global) wl_global_destroy(p->timing_global);
		free(p);
		return NULL;
	}
	p->display_destroy.notify = display_destroy;
	wl_display_add_destroy_listener(display, &p->display_destroy);
	return p;
}
