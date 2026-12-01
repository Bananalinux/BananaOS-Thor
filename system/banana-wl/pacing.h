/* banana-wl's frame pacing for clients: wp_fifo_v1 and wp_commit_timing_v1 (pacing.c).
 * wlroots 0.19 has neither manager (they came with 0.20), so banana-wl carries its own, on wlroots 0.19's surface
 * commit locks (wlr_surface_lock_pending) and synced state (wlr_surface_synced). */
#ifndef BANANA_WL_PACING_H
#define BANANA_WL_PACING_H

#include <wayland-server-core.h>

struct wlr_output;
struct pacing;

// the two globals on the display (freed with it)
struct pacing *pacing_create(struct wl_display *display);
// an output's refresh (its frame event, after the frame was committed): the fifo barriers of the surfaces on it (and of
// those on no output) cleared, the content updates that waited for them let go, one per refresh
void pacing_output_frame(struct pacing *p, struct wlr_output *output);
// outputs turned off or gone: whatever waits for a refresh or a time is let go now (no client waits on a dark panel)
void pacing_release_all(struct pacing *p);

#endif
