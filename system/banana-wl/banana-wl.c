/* banana-wl: BananaOS's Wayland compositor for the AYN Thor's two panels: around one program at a time (the Buildroot
 * image), or for the whole session with --session (the ROCKNIX image, in place of sway: docs/review/14-rocknix-compositor.md).
 *
 * usr/libexec/banana/run-wayland starts it around a program that draws through Wayland (the standalone emulators with
 * a Qt or GTK window, the web browser, Wine) and it is gone when that program ends: the menu and RetroArch draw on the
 * panels themselves (KMS), so nothing of a compositor stays in memory beside them. It replaces sway there (package
 * sway-lite), which did the same job from a configuration run-wayland wrote; banana-wl has that configuration built in
 * and nothing else: no bar, no configuration file, no cursor theme, no key bindings, no window decorations.
 *
 *   - It starts the program itself (in a session of its own, WAYLAND_DISPLAY set) once the outputs are up, and ends
 *     when the program ends, with the program's exit status (128 + the signal, if a signal ended it). What the program
 *     left behind in its process group (helpers it put in the background) is sent SIGTERM as the compositor ends.
 *   - SIGTERM, SIGINT or SIGHUP (the menu's Quit, passed on by run-wayland) go to the program's process group; the
 *     compositor stays until the program has saved and ended. One that comes before the program is started (Xwayland
 *     still coming up) ends the compositor instead, with status 1, and the program is never started.
 *   - Status 125: the compositor itself didn't come up (no backend, renderer, allocator or socket, the backend didn't
 *     start, no output could be turned on); the program was never started. run-wayland then tries sway, where it has it.
 *   - BANANA_WL_PARENT=<pid> (run-wayland's own): when that process dies (SIGKILL, the OOM killer), this is a Quit.
 *   - The top panel (--top, hw.conf's HW_TOP) is the main output: every window opens there, full screen, no borders.
 *     A window whose title names a second screen ("Secondary", "[w2]", "Sub", "Bottom", "Screen 2", "GamePad": the
 *     rule ROCKNIX has on its two-screen handhelds, so the emulators' two-window modes land right; also any of them as
 *     a word in any case, "banana-ui bottom") goes full screen on the bottom panel (--bottom, else the first other
 *     output), also when the title is set after the window is shown. A window that asks to be full screen on an
 *     output (xdg_toplevel.set_fullscreen with an output: SDL's per-display full screen) goes there when no rule says
 *     otherwise. Rules added at run time (the control socket's "rule add") come before all of that.
 *   - Stacking: per output, the window shown most recently is on top. Keyboard focus: the window shown most recently,
 *     except that a window on another output than the focused one doesn't take it from one on the top output; when
 *     the focused window goes, the most recent one on the top output gets it back.
 *   - Each panel is turned as --rotate-top / --rotate-bottom say, else as its connector's "panel orientation" says
 *     (the Thor's are portrait panels mounted on their side).
 *   - --keep-bottom leaves the bottom panel off and unused (a one-screen program: the AMOLED dark).
 *   - --keyboard starts an on-screen keyboard (wvkbd) for as long as the program runs: a layer-shell surface that
 *     names no output goes on the bottom panel (the top one with --keep-bottom); its keys come through the
 *     virtual-keyboard protocol to the focused window. A layer surface's exclusive zone (the keyboard's height) is
 *     kept free of windows on its output (with one panel: the window ends above the keyboard).
 *   - --x11 starts Xwayland (where wlroots was built with it) before the program, and sets DISPLAY for it.
 *   - Each touchscreen goes to its own panel (--touch-top / --touch-bottom: libinput's name, or sway's
 *     "vendor:product:name" identifier as hw.conf's HW_WL_TOUCH_* have it), turned with it, as sway's map_to_output.
 *   - No cursor is ever drawn (a mouse still works): nothing on a cursor plane and no software cursor, so a full
 *     screen window's buffer can go to the panel as it is (direct scan-out, wlroots' scene graph does it when one
 *     buffer covers the output). Scan-out going on and off is logged per output.
 *   - Protocols: xdg-shell, wlr-layer-shell, virtual-keyboard, linux-dmabuf (zero-copy GPU buffers, with scan-out
 *     feedback) and explicit sync where the GPU has it, presentation-time, tearing-control (a window that asks for
 *     tearing gets asynchronous page flips where the display driver allows them), content-type, viewporter,
 *     fractional-scale, single-pixel-buffer, xdg-output, xdg-decoration (always "server side", and the server draws
 *     none), idle-inhibit (accepted: there is no idle here to inhibit), data-device and primary selection, and frame
 *     pacing for clients (wp_fifo_v1, wp_commit_timing_v1: pacing.c, Mesa's Vulkan WSI uses them); in session mode
 *     also wlr-screencopy and ext-image-copy-capture (grim: the quick menu's picture, screenshots).
 *
 * Session mode (--session): the compositor of the whole session, the menu (banana-ui) and the games its clients.
 *   - The program after "--" is optional; when it ends, the compositor goes on. SIGTERM, SIGINT or SIGHUP end the
 *     compositor at once with status 0 (clients disconnected; a program it started is sent SIGTERM).
 *   - --socket NAME: the Wayland socket's fixed name (ROCKNIX's profile exports WAYLAND_DISPLAY=wayland-1).
 *   - Ready once the outputs are up and both sockets listen: "READY=1" to $NOTIFY_SOCKET (systemd's Type=notify, no
 *     libsystemd), the socket's name and a newline to --ready-fd N (then closed), and "ping" answers on the control
 *     socket.
 *   - The bottom output sits centred under the top one in the layout (sway's tests and ROCKNIX's scripts assume it).
 *   - A touch doesn't move keyboard focus (--touch-focus: it does): a tap on the menu's game panel leaves the game
 *     focused, as ROCKNIX's seat1 does under sway. --ignore-input ID leaves a device out (InputPlumber's keyboard).
 *   - The seat's keyboard is the newest keyboard with a keymap, else the seat's own (the default keymap, no keys): a
 *     client always gets a keymap before any enter, modifiers or key, also with no keyboard device (WL-10).
 *   - A layer surface naming no output goes to the bottom panel only when it is the keyboard (namespace "wvkbd...", or
 *     --keyboard's); others (mako's notifications) go to the top one.
 *   - --sway-ipc PATH: a sway-IPC bridge there (ROCKNIX's $SWAYSOCK), so ROCKNIX's own scripts that call swaymsg work
 *     unchanged: a whitelist of sway's messages and commands mapped onto the control socket's (its section below).
 *
 * The control socket, $XDG_RUNTIME_DIR/banana-wl.sock (--ctl PATH; mode 0600), in both modes: one request per line,
 * each reply zero or more lines and then "ok" (perhaps with a word) or "err <why>". "banana-wl ctl <words>" sends one
 * and prints the reply (status 0 ok, 1 err, 2 no compositor). Requests:
 *   ping | outputs | windows | power <out|*> on|off | scale <out> <s> | mode <out> <W>x<H>[@<Hz>] |
 *   touch <id> on|off | rule add title|app_id <regex> top|bottom|<output> | rule del <n> | rules | focus <window> |
 *   watch | quit
 *   (<out>: an output's name, "top" or "bottom". Windows' ids are given at their first map and never reused.)
 *
 *   banana-wl [options] -- <command> [arguments...]
 *   banana-wl --session [options] [-- <command> [arguments...]]
 *   banana-wl ctl <request...>
 *     --top NAME            the main output (default: the first one)
 *     --bottom NAME         the second-screen output (default: the first other one)
 *     --keep-bottom         the bottom output off
 *     --rotate-top T        T: normal, 90, 180, 270, flipped, flipped-90, flipped-180, flipped-270
 *     --rotate-bottom T
 *     --touch-top ID        a touchscreen's name or sway identifier, mapped to the top output (default: the top one)
 *     --touch-bottom ID
 *     --keyboard[=CMD]      an on-screen keyboard (default: wvkbd-mobintl -L 300)
 *     --x11                 Xwayland, DISPLAY for the program
 *     --two-screens         (only noted in the log: the second-screen rule is always on)
 *     --mode NAME=WxH       a custom mode for that output (host tests: headless outputs the Thor's panels' size)
 *     --no-tearing          ignore tearing requests
 *     --session             session mode (above)
 *     --socket NAME         the Wayland socket's name (default: the first free wayland-N)
 *     --ready-fd N          readiness: the socket's name written to fd N, which is then closed
 *     --ctl PATH            the control socket (default: $XDG_RUNTIME_DIR/banana-wl.sock)
 *     --touch-focus         (session mode) a touch focuses the window it lands on
 *     --ignore-input ID     an input device left out (its name or sway identifier; up to 8)
 *     --log FILE            the log appended to FILE instead of stderr
 *     --sway-ipc PATH       the sway-IPC bridge on PATH (ROCKNIX: $SWAYSOCK); SWAYSOCK set for the programs started
 *     -d, --debug           wlroots' own debug log
 *   banana-wl --version     what it was built with (ROCKNIX's patched wlroots or not, frame pacing)
 * The log goes to stderr (run-wayland: /data/banana/logs/run-wayland.log).
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <ctype.h>
#include <regex.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <xkbcommon/xkbcommon.h>
#include <wlr/config.h>
#include <wlr/backend.h>
#include <wlr/render/allocator.h>
#include <wlr/render/swapchain.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_content_type_v1.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_drm.h>
#include <wlr/types/wlr_ext_image_capture_source_v1.h>
#include <wlr/types/wlr_ext_image_copy_capture_v1.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_idle_inhibit_v1.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/interfaces/wlr_keyboard.h>	// (the seat's own keyboard: wlr_keyboard_init)
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_linux_dmabuf_v1.h>
#include <wlr/types/wlr_linux_drm_syncobj_v1.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_presentation_time.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_server_decoration.h>
#include <wlr/types/wlr_single_pixel_buffer_v1.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_tearing_control_v1.h>
#include <wlr/types/wlr_touch.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_output_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>
#include <wlr/util/transform.h>
#include <wlr/version.h>
#if WLR_HAS_DRM_BACKEND
#include <wlr/backend/drm.h>
#endif
#if WLR_HAS_LIBINPUT_BACKEND
#include <libinput.h>
#include <wlr/backend/libinput.h>
#endif
#if WLR_HAS_XWAYLAND
#include <wlr/xwayland/xwayland.h>
#endif
#ifdef BANANA_WL_PACING
#include "pacing.h"
#endif

#define MAX_MODES 4
#define MAX_IGNORE 8
#define EXIT_NO_START 125	// the compositor didn't come up (run-wayland: try sway)

/* ---- the command line ---- */
static struct {
	const char *top, *bottom, *touch_top, *touch_bottom, *keyboard;
	bool keep_bottom, x11, two_screens, no_tearing, debug;
	bool rotate_top_set, rotate_bottom_set;
	enum wl_output_transform rotate_top, rotate_bottom;
	struct { char name[32]; int w, h; } modes[MAX_MODES];
	int nmodes;
	bool session, touch_focus;
	const char *socket, *ctl, *log, *sway_ipc;
	int ready_fd;
	const char *ignore[MAX_IGNORE];
	int nignore;
	char **argv;	// the program (NULL: none, session mode)
} opt = {.ready_fd = -1};

enum role { ROLE_OTHER, ROLE_TOP, ROLE_BOTTOM };

struct server;

struct output {
	struct wl_list link;	// server.outputs, in the order the backend made them
	struct server *server;
	struct wlr_output *wlr_output;
	struct wlr_scene_output *scene_output;
	enum role role;
	bool on, scanout;	// on: turned on and in the layout (kept there while its power is off)
	bool power_off;	// "power off" (the control socket): disabled, its place and its windows kept
	struct wlr_box usable;	// the layout box less layer surfaces' exclusive zones (empty: not known yet)
	struct wl_listener frame, request_state, destroy;
};

struct view {
	struct wl_list link;	// server.views, the most recently shown first
	struct server *server;
	struct wlr_xdg_toplevel *xdg;	// one of these two
#if WLR_HAS_XWAYLAND
	struct wlr_xwayland_surface *x;
#endif
	struct wlr_scene_tree *tree;
	struct output *output;	// where it is (or goes)
	char pin[32];	// the output a "move ... to output" (the sway-IPC bridge) put it on: before every rule
	bool mapped;
	unsigned id;	// given at the first map (the control socket's), never reused
	int logged_w, logged_h;	// the size last logged
	struct output *logged_output;
	struct wlr_xdg_toplevel_decoration_v1 *deco;
	struct wl_listener map, unmap, commit, destroy, set_title, request_fullscreen, request_maximize;
	struct wl_listener deco_request_mode, deco_destroy;
#if WLR_HAS_XWAYLAND
	struct wl_listener associate, dissociate, request_configure, request_activate, set_geometry;
#endif
};

struct popup {
	struct wlr_xdg_popup *xdg_popup;
	struct wl_listener commit, destroy;
};

struct layer {
	struct wl_list link;	// server.layers
	struct server *server;
	struct wlr_layer_surface_v1 *ls;
	struct wlr_scene_layer_surface_v1 *scene;
	struct output *output;
	struct wl_listener commit, map, unmap, destroy;
};

struct keyboard {
	struct wl_list link;	// server.keyboards
	struct server *server;
	struct wlr_keyboard *wlr_keyboard;
	char ident[160];	// sway's "vendor:product:name" (the bridge's get_inputs)
	struct wl_listener key, modifiers, keymap, destroy;
};

struct device {	// a pointer or a touchscreen (the seat's capabilities count them; touchscreens are mapped)
	struct wl_list link;	// server.devices
	struct server *server;
	struct wlr_input_device *dev;
	char ident[160];	// sway's "vendor:product:name"
	bool unmapped;	// a touchscreen whose panel is off: its touches are dropped
	bool disabled;	// a touchscreen turned off (the control socket's "touch ID off"): its touches are dropped
	char map[32];	// the output the bridge's "input ID map_to_output NAME" mapped it to (before --touch-top/bottom)
	struct wl_listener destroy;
};

struct server {
	struct wl_display *display;
	struct wl_event_loop *loop;
	struct wlr_backend *backend;
	struct wlr_session *session;
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;
	struct wlr_compositor *compositor;
	struct wlr_scene *scene;
	struct wlr_scene_output_layout *scene_layout;
	struct wlr_output_layout *layout;
	struct wlr_scene_tree *layer_trees[4], *view_tree;	// background, bottom, (windows), top, overlay
	struct wlr_xdg_shell *xdg_shell;
	struct wlr_layer_shell_v1 *layer_shell;
	struct wlr_virtual_keyboard_manager_v1 *vkbd;
	struct wlr_xdg_decoration_manager_v1 *deco;
	struct wlr_tearing_control_manager_v1 *tearing;
	struct wlr_content_type_manager_v1 *content_type;
	struct wlr_seat *seat;
	struct wlr_keyboard seat_kb;	// the seat's own keyboard while no other has a keymap (seat_keyboard)
	bool seat_kb_ok;
	struct wlr_cursor *cursor;
#if WLR_HAS_XWAYLAND
	struct wlr_xwayland *xwayland;
	struct wl_listener xw_ready, xw_new_surface;
#endif
	struct wl_list outputs, views, layers, devices, keyboards;
	struct output *top, *bottom;
	struct view *focused;
	int npointers, ntouch;
	bool started;	// the backend has made its first outputs
	struct { int32_t id; double ox, oy; } touch[16];	// each touch point's surface origin, in the layout

	struct wl_listener new_output, new_input, new_xdg_toplevel, new_xdg_popup, new_layer_surface, new_vkbd, new_deco;
	struct wl_listener cursor_motion, cursor_motion_absolute, cursor_button, cursor_axis, cursor_frame;
	struct wl_listener touch_down, touch_up, touch_motion, touch_cancel, touch_frame;

	pid_t child, helper;	// the program, the on-screen keyboard
	pid_t child_group;	// the program's process group (kept after it ended: what it left behind is signalled)
	int status;		// the program's, for our own exit
	bool quit;		// a Quit came before the program was started
	bool xwayland_waiting;
	struct wl_event_source *xwayland_timer;

	unsigned next_view_id, next_rule_id;
	struct wl_list rules;	// struct rule, in the order added
	int ctl_fd;	// the control socket (-1: none)
	char ctl_path[108];
	struct wl_event_source *ctl_source;
	struct wl_list ctl_clients;
	int ipc_fd;	// the sway-IPC bridge's socket (--sway-ipc; -1: none)
	char ipc_path[108];
	struct wl_event_source *ipc_source;
	struct wl_list ipc_clients;
#ifdef BANANA_WL_PACING
	struct pacing *pacing;	// wp_fifo_v1, wp_commit_timing_v1 (pacing.c)
#endif
};

/* ---- the log: stderr, a time on each line ---- */
static void say(const char *fmt, ...) {
	char t[16];
	time_t now = time(NULL);
	strftime(t, sizeof t, "%H:%M:%S", localtime(&now));
	fprintf(stderr, "%s banana-wl: ", t);
	va_list ap;
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}

// wlroots' messages: its errors, everything with -d (the level only says what wlroots hands over: it hands over all)
static void wlr_log_cb(enum wlr_log_importance importance, const char *fmt, va_list args) {
	if (importance > (opt.debug ? WLR_DEBUG : WLR_ERROR)) return;
	char t[16];
	time_t now = time(NULL);
	strftime(t, sizeof t, "%H:%M:%S", localtime(&now));
	fprintf(stderr, "%s wlroots: ", t);
	vfprintf(stderr, fmt, args);
	fputc('\n', stderr);
}

static const char *transform_name(enum wl_output_transform t) {
	static const char *n[] = {"normal", "90", "180", "270", "flipped", "flipped-90", "flipped-180", "flipped-270"};
	return (unsigned)t < 8 ? n[t] : "?";
}

static bool parse_transform(const char *s, enum wl_output_transform *t) {
	if (!strcmp(s, "0")) { *t = WL_OUTPUT_TRANSFORM_NORMAL; return true; }
	for (int i = 0; i < 8; i++)
		if (!strcmp(s, transform_name(i))) { *t = i; return true; }
	return false;
}

static const char *role_name(enum role r) {
	return r == ROLE_TOP ? "top" : r == ROLE_BOTTOM ? "bottom" : "other";
}

static void ctl_event(struct server *s, const char *fmt, ...);

/* ---- where a window goes ---- */

struct rule {	// the control socket's "rule add": a title or app_id regex and the output its windows go to
	struct wl_list link;
	unsigned id;
	bool app_id;	// (else the title)
	regex_t re;	// (a pattern starting "(?i)", PCRE's and so sway's, is compiled without it and case-blind)
	char pattern[256], target[32];
};

// the second-screen rule (run-wayland's sway rule was the regex ".*(Secondary|\[w2\]|Sub|Bottom|Screen 2|GamePad).*"):
// those words anywhere, as written; or any of them as a word of its own in any case ("banana-ui bottom", SDL titles)
static bool title_wants_bottom(const char *title) {
	static const char *words[] = {"Secondary", "[w2]", "Sub", "Bottom", "Screen 2", "GamePad"};
	if (!title) return false;
	for (size_t i = 0; i < sizeof words / sizeof *words; i++) {
		if (strstr(title, words[i])) return true;
		size_t n = strlen(words[i]);
		for (const char *p = title; (p = strcasestr(p, words[i])); p++)
			if ((p == title || !isalnum((unsigned char)p[-1])) && !isalnum((unsigned char)p[n])) return true;
	}
	return false;
}

static const char *view_app_id(struct view *v) {
#if WLR_HAS_XWAYLAND
	if (v->x) return v->x->class;
#endif
	return v->xdg->app_id;
}

static const char *view_title(struct view *v) {
#if WLR_HAS_XWAYLAND
	if (v->x) return v->x->title;
#endif
	return v->xdg->title;
}

static struct wlr_surface *view_surface(struct view *v) {
#if WLR_HAS_XWAYLAND
	if (v->x) return v->x->surface;
#endif
	return v->xdg->base->surface;
}

static struct output *output_of(struct server *s, struct wlr_output *wo) {
	struct output *o;
	wl_list_for_each(o, &s->outputs, link)
		if (o->wlr_output == wo) return o;
	return NULL;
}

// an output by the control socket's word for it: "top", "bottom" or its name
static struct output *output_named(struct server *s, const char *name) {
	if (!strcmp(name, "top")) return s->top;
	if (!strcmp(name, "bottom")) return s->bottom;
	struct output *o;
	wl_list_for_each(o, &s->outputs, link)
		if (!strcmp(o->wlr_output->name, name)) return o;
	return NULL;
}

// the output a window belongs on (of those that are on): a rule's, else the bottom one by its title, else the one it
// asked to be full screen on, else the top one, else whichever output is on
static struct output *view_target(struct view *v) {
	struct server *s = v->server;
	if (v->pin[0]) {
		struct output *o = output_named(s, v->pin);
		if (o && o->on) return o;
	}
	struct rule *r;
	wl_list_for_each(r, &s->rules, link) {
		const char *what = r->app_id ? view_app_id(v) : view_title(v);
		if (!what || regexec(&r->re, what, 0, NULL, 0)) continue;
		struct output *o = output_named(s, r->target);
		if (o && o->on) return o;
	}
	if (s->bottom && s->bottom->on && title_wants_bottom(view_title(v))) return s->bottom;
	if (v->xdg && v->xdg->requested.fullscreen && v->xdg->requested.fullscreen_output) {
		struct output *o = output_of(s, v->xdg->requested.fullscreen_output);
		if (o && o->on) return o;
	}
	if (s->top && s->top->on) return s->top;
	struct output *o;
	wl_list_for_each(o, &s->outputs, link)
		if (o->on) return o;
	return NULL;
}

static bool output_box(struct output *o, struct wlr_box *box) {
	if (!o || !o->on) return false;
	wlr_output_layout_get_box(o->server->layout, o->wlr_output, box);
	return !wlr_box_empty(box);
}

// where windows go on an output: its box less the layer surfaces' exclusive zones (the keyboard's)
static bool view_box(struct output *o, struct wlr_box *box) {
	if (!output_box(o, box)) return false;
	struct wlr_box u;
	if (!wlr_box_empty(&o->usable) && wlr_box_intersection(&u, box, &o->usable)) *box = u;
	return true;
}

// the window where it belongs: full screen on its output (a window that draws itself smaller is centred on it, the
// rest black). For an xdg window this is a configure (the client answers with a commit, which places it: view_place)
static void view_configure(struct view *v) {
	struct output *o = view_target(v);
	struct wlr_box box;
	if (!view_box(o, &box)) return;
	if (o != v->output && v->mapped)
		say("window \"%s\" to the %s output (%s)", view_title(v) ? view_title(v) : "", role_name(o->role),
		    o->wlr_output->name);
	v->output = o;
#if WLR_HAS_XWAYLAND
	if (v->x) {
		if (v->x->override_redirect) return;
		wlr_xwayland_surface_set_fullscreen(v->x, true);
		wlr_xwayland_surface_configure(v->x, box.x, box.y, box.width, box.height);
		if (v->tree) wlr_scene_node_set_position(&v->tree->node, box.x, box.y);
		return;
	}
#endif
	if (!v->xdg->base->initialized) return;
	wlr_xdg_toplevel_set_fullscreen(v->xdg, true);
	wlr_xdg_toplevel_set_maximized(v->xdg, false);
	wlr_xdg_toplevel_set_size(v->xdg, box.width, box.height);
}

// an xdg window's position from the size it drew (its geometry: what it calls the window, inside any shadow)
static void view_place(struct view *v) {
	struct wlr_box box;
	if (!v->tree || !view_box(v->output, &box)) return;
	struct wlr_box geo = v->xdg->base->geometry;
	int x = box.x - geo.x, y = box.y - geo.y;
	if (geo.width > 0 && geo.width < box.width) x += (box.width - geo.width) / 2;
	if (geo.height > 0 && geo.height < box.height) y += (box.height - geo.height) / 2;
	wlr_scene_node_set_position(&v->tree->node, x, y);
	if (v->mapped && (geo.width != v->logged_w || geo.height != v->logged_h || v->output != v->logged_output)) {
		v->logged_w = geo.width; v->logged_h = geo.height; v->logged_output = v->output;
		say("window \"%s\" on %s (%s): %dx%d at %d,%d", v->xdg->title ? v->xdg->title : "", v->output->wlr_output->name,
		    role_name(v->output->role), geo.width, geo.height, x + geo.x, y + geo.y);
	}
}

// an output's layer surfaces placed (top layer first, as sway does), and what that leaves for windows (their
// exclusive zones taken off); true when that changed
static bool arrange_layers(struct server *s, struct output *o) {
	struct wlr_box full, usable = {0};
	if (output_box(o, &full)) {
		usable = full;
		for (int l = ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY; l >= 0; l--) {
			struct layer *ly;
			wl_list_for_each(ly, &s->layers, link)
				if (ly->output == o && ly->ls->initialized && (int)ly->ls->current.layer == l)
					wlr_scene_layer_surface_v1_configure(ly->scene, &full, &usable);
		}
	}
	if (wlr_box_equal(&usable, &o->usable)) return false;
	o->usable = usable;
	return true;
}

// the windows on an output where they belong (after its free area changed)
static void arrange_views(struct server *s, struct output *o) {
	struct view *v;
	wl_list_for_each(v, &s->views, link)
		if (!o || v->output == o || !v->output) {
			view_configure(v);
			if (v->xdg) view_place(v);
		}
}

// after an output came, went or changed: every layer surface and window where it belongs
static void arrange_all(struct server *s) {
	struct output *o;
	wl_list_for_each(o, &s->outputs, link)
		arrange_layers(s, o);
	arrange_views(s, NULL);
}

/* ---- keyboard focus: the most recently shown window, a window on the bottom panel not over one on the top ---- */
static void focus_view(struct view *v) {
	struct server *s = v->server;
	struct wlr_surface *surface = view_surface(v);
	if (!surface) return;
	if (s->focused && s->focused != v) {
		if (s->focused->xdg) wlr_xdg_toplevel_set_activated(s->focused->xdg, false);
#if WLR_HAS_XWAYLAND
		else if (s->focused->x) wlr_xwayland_surface_activate(s->focused->x, false);
#endif
	}
	if (s->focused != v && v->id) ctl_event(s, "focus %u", v->id);
	s->focused = v;
	if (v->xdg) wlr_xdg_toplevel_set_activated(v->xdg, true);
#if WLR_HAS_XWAYLAND
	else if (v->x) wlr_xwayland_surface_activate(v->x, true);
#endif
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(s->seat);
	if (kb) wlr_seat_keyboard_notify_enter(s->seat, surface, kb->keycodes, kb->num_keycodes, &kb->modifiers);
	else wlr_seat_keyboard_notify_enter(s->seat, surface, NULL, 0, NULL);
}

static void refocus(struct server *s) {
	struct view *v, *best = NULL;
	s->focused = NULL;
	wl_list_for_each(v, &s->views, link) {
		if (!v->mapped) continue;
#if WLR_HAS_XWAYLAND
		if (v->x && v->x->override_redirect) continue;
#endif
		if (!best || (best->output != s->top && v->output == s->top)) best = v;
		if (best->output == s->top) break;
	}
	if (best) focus_view(best);
	else wlr_seat_keyboard_notify_clear_focus(s->seat);
}

// the newest on top: first in the list (refocus and the control socket's "windows" go by it), raised in the scene
static void view_raise(struct view *v) {
	wl_list_remove(&v->link);
	wl_list_insert(&v->server->views, &v->link);
	wlr_scene_node_raise_to_top(&v->tree->node);
}

static void view_mapped(struct view *v) {
	struct server *s = v->server;
	v->mapped = true;
	if (!v->id) v->id = ++s->next_view_id;
	view_raise(v);
	ctl_event(s, "window-mapped %u %s", v->id, v->output ? v->output->wlr_output->name : "-");
	if (!s->focused || !s->focused->mapped || v->output == s->focused->output || v->output == s->top)
		focus_view(v);
	struct wlr_surface *surface = view_surface(v);
	if (s->content_type && surface) {
		enum wp_content_type_v1_type ct = wlr_surface_get_content_type_v1(s->content_type, surface);
		if (ct != WP_CONTENT_TYPE_V1_TYPE_NONE) say("window \"%s\": content type %d", view_title(v) ? view_title(v) : "", ct);
	}
}

static void view_unmapped(struct view *v) {
	v->mapped = false;
	v->logged_w = v->logged_h = 0;
	if (v->id) ctl_event(v->server, "window-unmapped %u", v->id);
	if (v->server->focused == v) refocus(v->server);
}

/* ---- xdg-shell windows ---- */
static void xdg_map(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, map);
	view_mapped(v);
	view_place(v);
}

static void xdg_unmap(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, unmap);
	view_unmapped(v);
}

static void xdg_commit(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, commit);
	if (v->xdg->base->initial_commit) {
		// the first configure: full screen on its output, from the start (the window draws once, at its size)
		if (v->deco) wlr_xdg_toplevel_decoration_v1_set_mode(v->deco, WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
		view_configure(v);
		if (!v->output) wlr_xdg_toplevel_set_size(v->xdg, 0, 0);	// (no output yet: the client chooses)
		return;
	}
	view_place(v);
}

static void xdg_set_title(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, set_title);
	// the second-screen rule again: a window may name its screen only after it is shown
	if (view_target(v) != v->output) view_configure(v);
}

// (always full screen: a request to change that is answered with the same configure, as the protocol wants an answer;
// one that names an output moves the window there, unless a rule says otherwise)
static void xdg_request_fullscreen(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, request_fullscreen);
	if (!v->xdg->base->initialized) return;
	if (view_target(v) != v->output) view_configure(v);
	else wlr_xdg_surface_schedule_configure(v->xdg->base);
}

static void xdg_request_maximize(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, request_maximize);
	if (v->xdg->base->initialized) wlr_xdg_surface_schedule_configure(v->xdg->base);
}

static void deco_request_mode(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, deco_request_mode);
	if (v->xdg->base->initialized)
		wlr_xdg_toplevel_decoration_v1_set_mode(v->deco, WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
}

static void deco_destroy(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, deco_destroy);
	wl_list_remove(&v->deco_request_mode.link);
	wl_list_remove(&v->deco_destroy.link);
	v->deco = NULL;
}

static void xdg_destroy(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, destroy);
	if (v->deco) deco_destroy(&v->deco_destroy, NULL);
	wl_list_remove(&v->map.link);
	wl_list_remove(&v->unmap.link);
	wl_list_remove(&v->commit.link);
	wl_list_remove(&v->destroy.link);
	wl_list_remove(&v->set_title.link);
	wl_list_remove(&v->request_fullscreen.link);
	wl_list_remove(&v->request_maximize.link);
	wl_list_remove(&v->link);
	if (v->server->focused == v) v->server->focused = NULL;
	free(v);
}

static void new_xdg_toplevel(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, new_xdg_toplevel);
	struct wlr_xdg_toplevel *tl = data;
	struct view *v = calloc(1, sizeof *v);
	if (!v) return;
	v->server = s;
	v->xdg = tl;
	v->tree = wlr_scene_xdg_surface_create(s->view_tree, tl->base);
	v->tree->node.data = v;
	tl->base->data = v->tree;	// (the popups' parent)
	wl_list_insert(&s->views, &v->link);
	v->map.notify = xdg_map;
	wl_signal_add(&tl->base->surface->events.map, &v->map);
	v->unmap.notify = xdg_unmap;
	wl_signal_add(&tl->base->surface->events.unmap, &v->unmap);
	v->commit.notify = xdg_commit;
	wl_signal_add(&tl->base->surface->events.commit, &v->commit);
	v->destroy.notify = xdg_destroy;
	wl_signal_add(&tl->events.destroy, &v->destroy);
	v->set_title.notify = xdg_set_title;
	wl_signal_add(&tl->events.set_title, &v->set_title);
	v->request_fullscreen.notify = xdg_request_fullscreen;
	wl_signal_add(&tl->events.request_fullscreen, &v->request_fullscreen);
	v->request_maximize.notify = xdg_request_maximize;
	wl_signal_add(&tl->events.request_maximize, &v->request_maximize);
}

static void new_deco(struct wl_listener *l, void *data) {
	struct wlr_xdg_toplevel_decoration_v1 *deco = data;
	struct wlr_scene_tree *tree = deco->toplevel->base->data;
	struct view *v = tree ? tree->node.data : NULL;
	if (!v || v->deco) return;
	v->deco = deco;
	v->deco_request_mode.notify = deco_request_mode;
	wl_signal_add(&deco->events.request_mode, &v->deco_request_mode);
	v->deco_destroy.notify = deco_destroy;
	wl_signal_add(&deco->events.destroy, &v->deco_destroy);
	if (deco->toplevel->base->initialized)
		wlr_xdg_toplevel_decoration_v1_set_mode(deco, WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
}

/* ---- popups (menus, a page's drop-down lists): in their parent's tree, kept on its output ---- */
static void popup_commit(struct wl_listener *l, void *data) {
	struct popup *p = wl_container_of(l, p, commit);
	struct wlr_xdg_popup *xp = p->xdg_popup;
	if (!xp->base->initial_commit) return;
	// (the parent is known by the first commit, also for a layer surface's popup, whose parent is set late)
	if (!xp->base->data && xp->parent) {
		struct wlr_xdg_surface *parent = wlr_xdg_surface_try_from_wlr_surface(xp->parent);
		struct wlr_layer_surface_v1 *lparent = parent ? NULL : wlr_layer_surface_v1_try_from_wlr_surface(xp->parent);
		struct wlr_scene_tree *ptree = parent ? parent->data : lparent ? lparent->data : NULL;
		if (ptree) xp->base->data = wlr_scene_xdg_surface_create(ptree, xp->base);
		// unconstrained to the output of the window it belongs to, in that window's coordinates
		struct wlr_xdg_surface *root = parent;
		while (root && root->role == WLR_XDG_SURFACE_ROLE_POPUP && root->popup->parent)
			root = wlr_xdg_surface_try_from_wlr_surface(root->popup->parent);
		if (root && root->role == WLR_XDG_SURFACE_ROLE_TOPLEVEL && root->data) {
			struct view *v = ((struct wlr_scene_tree *)root->data)->node.data;
			struct wlr_box box;
			if (v && output_box(v->output, &box)) {
				// (the toplevel's surface coordinates: its tree is at its surface's origin. wlroots adds the
				// window geometry's offset itself, wlr_xdg_popup_get_toplevel_coords)
				box.x -= v->tree->node.x;
				box.y -= v->tree->node.y;
				wlr_xdg_popup_unconstrain_from_box(xp, &box);
			}
		}
	}
	wlr_xdg_surface_schedule_configure(xp->base);
}

static void popup_destroy(struct wl_listener *l, void *data) {
	struct popup *p = wl_container_of(l, p, destroy);
	wl_list_remove(&p->commit.link);
	wl_list_remove(&p->destroy.link);
	free(p);
}

static void new_xdg_popup(struct wl_listener *l, void *data) {
	struct wlr_xdg_popup *xp = data;
	struct popup *p = calloc(1, sizeof *p);
	if (!p) return;
	p->xdg_popup = xp;
	p->commit.notify = popup_commit;
	wl_signal_add(&xp->base->surface->events.commit, &p->commit);
	p->destroy.notify = popup_destroy;
	wl_signal_add(&xp->events.destroy, &p->destroy);
}

/* ---- layer surfaces: the on-screen keyboard (notifications in session mode) ---- */

// its output's layer surfaces placed again; the windows there too when the room left for them changed (an exclusive
// zone came or went: the keyboard shown or hidden)
static void layer_rearrange(struct server *s, struct output *o) {
	if (o && arrange_layers(s, o)) arrange_views(s, o);
}

static void layer_commit(struct wl_listener *l, void *data) {
	struct layer *ly = wl_container_of(l, ly, commit);
	struct wlr_layer_surface_v1 *ls = ly->ls;
	if (!ls->initial_commit && !ls->current.committed) return;
	if (ls->current.committed & WLR_LAYER_SURFACE_V1_STATE_LAYER)
		wlr_scene_node_reparent(&ly->scene->tree->node, ly->server->layer_trees[ls->current.layer]);
	// (every layer surface on the output configured again, this one with them)
	layer_rearrange(ly->server, ly->output);
}

// (an exclusive zone counts while the surface is mapped)
static void layer_map(struct wl_listener *l, void *data) {
	struct layer *ly = wl_container_of(l, ly, map);
	layer_rearrange(ly->server, ly->output);
}

static void layer_unmap(struct wl_listener *l, void *data) {
	struct layer *ly = wl_container_of(l, ly, unmap);
	layer_rearrange(ly->server, ly->output);
}

static void layer_destroy(struct wl_listener *l, void *data) {
	struct layer *ly = wl_container_of(l, ly, destroy);
	wl_list_remove(&ly->commit.link);
	wl_list_remove(&ly->map.link);
	wl_list_remove(&ly->unmap.link);
	wl_list_remove(&ly->destroy.link);
	wl_list_remove(&ly->link);
	struct server *s = ly->server;
	struct output *o = ly->output;
	free(ly);
	layer_rearrange(s, o);
}

static void new_layer_surface(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, new_layer_surface);
	struct wlr_layer_surface_v1 *ls = data;
	struct output *o = NULL, *it;
	if (ls->output) {
		wl_list_for_each(it, &s->outputs, link)
			if (it->wlr_output == ls->output) o = it;
	} else {
		// (one that names no output: the keyboard goes to the bottom panel, unless that one is off; anything else,
		// mako's notifications, to the top one)
		pid_t pid = 0;
		wl_client_get_credentials(wl_resource_get_client(ls->resource), &pid, NULL, NULL);
		bool keyboard = (ls->namespace && !strncmp(ls->namespace, "wvkbd", 5)) || (s->helper > 0 && pid == s->helper);
		o = keyboard && s->bottom && s->bottom->on ? s->bottom : s->top;
	}
	if (!o || !o->on) {
		say("layer surface \"%s\": no output for it", ls->namespace ? ls->namespace : "");
		wlr_layer_surface_v1_destroy(ls);
		return;
	}
	ls->output = o->wlr_output;
	struct layer *ly = calloc(1, sizeof *ly);
	if (!ly) { wlr_layer_surface_v1_destroy(ls); return; }
	ly->server = s;
	ly->ls = ls;
	ly->output = o;
	ly->scene = wlr_scene_layer_surface_v1_create(s->layer_trees[ls->pending.layer], ls);
	ls->data = ly->scene->tree;	// (its popups' parent)
	wl_list_insert(&s->layers, &ly->link);
	ly->commit.notify = layer_commit;
	wl_signal_add(&ls->surface->events.commit, &ly->commit);
	ly->map.notify = layer_map;
	wl_signal_add(&ls->surface->events.map, &ly->map);
	ly->unmap.notify = layer_unmap;
	wl_signal_add(&ls->surface->events.unmap, &ly->unmap);
	ly->destroy.notify = layer_destroy;
	wl_signal_add(&ls->events.destroy, &ly->destroy);
	say("layer surface \"%s\" on %s (%s)", ls->namespace ? ls->namespace : "", o->wlr_output->name, role_name(o->role));
}

/* ---- Xwayland windows ---- */
#if WLR_HAS_XWAYLAND
static void xw_map(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, map);
	v->tree = wlr_scene_tree_create(v->server->view_tree);
	v->tree->node.data = v;
	wlr_scene_subsurface_tree_create(v->tree, v->x->surface);
	if (v->x->override_redirect) {
		// (menus, tooltips, splash screens: where X puts them)
		wlr_scene_node_set_position(&v->tree->node, v->x->x, v->x->y);
		v->mapped = true;
		wl_list_remove(&v->link);
		wl_list_insert(&v->server->views, &v->link);
		wlr_scene_node_raise_to_top(&v->tree->node);
		return;
	}
	view_configure(v);
	view_mapped(v);
	if (v->output)
		say("window \"%s\" (X11) on %s (%s): %dx%d", v->x->title ? v->x->title : "", v->output->wlr_output->name,
		    role_name(v->output->role), v->x->width, v->x->height);
}

static void xw_unmap(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, unmap);
	view_unmapped(v);
	if (v->tree) wlr_scene_node_destroy(&v->tree->node);
	v->tree = NULL;
}

static void xw_associate(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, associate);
	v->map.notify = xw_map;
	wl_signal_add(&v->x->surface->events.map, &v->map);
	v->unmap.notify = xw_unmap;
	wl_signal_add(&v->x->surface->events.unmap, &v->unmap);
}

static void xw_dissociate(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, dissociate);
	wl_list_remove(&v->map.link);
	wl_list_remove(&v->unmap.link);
	wl_list_init(&v->map.link);
	wl_list_init(&v->unmap.link);
}

static void xw_request_configure(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, request_configure);
	struct wlr_xwayland_surface_configure_event *ev = data;
	if (v->x->override_redirect || !v->output) {
		wlr_xwayland_surface_configure(v->x, ev->x, ev->y, ev->width, ev->height);
		return;
	}
	view_configure(v);	// (always full screen)
}

static void xw_request_activate(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, request_activate);
	if (v->mapped && !v->x->override_redirect) focus_view(v);
}

static void xw_set_geometry(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, set_geometry);
	if (v->x->override_redirect && v->tree) wlr_scene_node_set_position(&v->tree->node, v->x->x, v->x->y);
}

static void xw_set_title(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, set_title);
	if (!v->x->override_redirect && view_target(v) != v->output) view_configure(v);
}

static void xw_request_fullscreen(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, request_fullscreen);
	if (!v->x->override_redirect) view_configure(v);
}

static void xw_destroy(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, destroy);
	wl_list_remove(&v->map.link);
	wl_list_remove(&v->unmap.link);
	wl_list_remove(&v->associate.link);
	wl_list_remove(&v->dissociate.link);
	wl_list_remove(&v->request_configure.link);
	wl_list_remove(&v->request_activate.link);
	wl_list_remove(&v->request_fullscreen.link);
	wl_list_remove(&v->set_geometry.link);
	wl_list_remove(&v->set_title.link);
	wl_list_remove(&v->destroy.link);
	wl_list_remove(&v->link);
	if (v->server->focused == v) v->server->focused = NULL;
	free(v);
}

static void xw_new_surface(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, xw_new_surface);
	struct wlr_xwayland_surface *x = data;
	struct view *v = calloc(1, sizeof *v);
	if (!v) return;
	v->server = s;
	v->x = x;
	wl_list_insert(&s->views, &v->link);
	wl_list_init(&v->map.link);
	wl_list_init(&v->unmap.link);
	v->associate.notify = xw_associate;
	wl_signal_add(&x->events.associate, &v->associate);
	v->dissociate.notify = xw_dissociate;
	wl_signal_add(&x->events.dissociate, &v->dissociate);
	v->request_configure.notify = xw_request_configure;
	wl_signal_add(&x->events.request_configure, &v->request_configure);
	v->request_activate.notify = xw_request_activate;
	wl_signal_add(&x->events.request_activate, &v->request_activate);
	v->request_fullscreen.notify = xw_request_fullscreen;
	wl_signal_add(&x->events.request_fullscreen, &v->request_fullscreen);
	v->set_geometry.notify = xw_set_geometry;
	wl_signal_add(&x->events.set_geometry, &v->set_geometry);
	v->set_title.notify = xw_set_title;
	wl_signal_add(&x->events.set_title, &v->set_title);
	v->destroy.notify = xw_destroy;
	wl_signal_add(&x->events.destroy, &v->destroy);
}

static void spawn_program(struct server *s);

static void xw_ready(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, xw_ready);
	wlr_xwayland_set_seat(s->xwayland, s->seat);
	say("Xwayland ready on %s", s->xwayland->display_name);
	if (s->xwayland_waiting) spawn_program(s);
}
#endif

/* ---- outputs ---- */

// one frame of an output: the scene drawn (or, when one window's buffer covers the output, handed to the display as
// it is), with an asynchronous flip when the window on it asks for tearing and the display allows one
static void output_frame(struct wl_listener *l, void *data) {
	struct output *o = wl_container_of(l, o, frame);
	struct server *s = o->server;
	struct wlr_scene_output *so = o->scene_output;
	if (wlr_scene_output_needs_frame(so)) {
		struct wlr_output_state st;
		wlr_output_state_init(&st);
		if (wlr_scene_output_build_state(so, &st, NULL)) {
			bool scanout = (st.committed & WLR_OUTPUT_STATE_BUFFER) && st.buffer &&
				!(o->wlr_output->swapchain && wlr_swapchain_has_buffer(o->wlr_output->swapchain, st.buffer));
			if (scanout != o->scanout) {
				o->scanout = scanout;
#ifdef BANANA_WLR_PLANE_ROTATION
				// (ROCKNIX's wlroots turns a scanned-out buffer on the display's plane: by how much)
				if (scanout && st.buffer_transform != WL_OUTPUT_TRANSFORM_NORMAL)
					say("output %s: direct scan-out on (the plane turns it %s)", o->wlr_output->name,
					    transform_name(st.buffer_transform));
				else
#endif
				say("output %s: direct scan-out %s", o->wlr_output->name, scanout ? "on" : "off");
			}
			if (s->tearing && !opt.no_tearing && s->focused && s->focused->output == o && view_surface(s->focused) &&
			    wlr_tearing_control_manager_v1_surface_hint_from_surface(s->tearing, view_surface(s->focused)) ==
			    WP_TEARING_CONTROL_V1_PRESENTATION_HINT_ASYNC) {
				st.tearing_page_flip = true;
				if (!wlr_output_test_state(o->wlr_output, &st)) st.tearing_page_flip = false;
			}
			// (a tearing flip the test passed can still be refused at commit time, e.g. the legacy DRM path tests
			// nothing, or the driver refuses an async flip that changes more than the framebuffer: the frame again,
			// synchronous, else it is lost and the output shows nothing new until something else is damaged)
			if (!wlr_output_commit_state(o->wlr_output, &st) && st.tearing_page_flip) {
				st.tearing_page_flip = false;
				wlr_output_commit_state(o->wlr_output, &st);
			}
		}
		wlr_output_state_finish(&st);
	}
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	wlr_scene_output_send_frame_done(so, &now);
#ifdef BANANA_WL_PACING
	// (the refresh: clients pacing with wp_fifo_v1 get their next content update in)
	if (s->pacing) pacing_output_frame(s->pacing, o->wlr_output);
#endif
}

static void output_request_state(struct wl_listener *l, void *data) {
	struct output *o = wl_container_of(l, o, request_state);
	const struct wlr_output_event_request_state *ev = data;
	wlr_output_commit_state(o->wlr_output, ev->state);
	arrange_all(o->server);
}

static void remap_touch(struct server *s);

static void output_destroy(struct wl_listener *l, void *data) {
	struct output *o = wl_container_of(l, o, destroy);
	struct server *s = o->server;
	say("output %s gone", o->wlr_output->name);
	ctl_event(s, "output-removed %s", o->wlr_output->name);
	struct layer *ly, *tmp;
	wl_list_for_each_safe(ly, tmp, &s->layers, link)
		if (ly->output == o) { ly->output = NULL; wlr_layer_surface_v1_destroy(ly->ls); }
	wl_list_remove(&o->frame.link);
	wl_list_remove(&o->request_state.link);
	wl_list_remove(&o->destroy.link);
	wl_list_remove(&o->link);
	if (s->top == o) s->top = NULL;
	if (s->bottom == o) s->bottom = NULL;
	struct view *v;
	wl_list_for_each(v, &s->views, link)
		if (v->output == o) v->output = NULL;
	free(o);
	arrange_all(s);
	remap_touch(s);
#ifdef BANANA_WL_PACING
	if (s->pacing) pacing_release_all(s->pacing);
#endif
}

// an output's place in the layout: side by side (the top one first); in session mode the bottom one centred under the
// top one, as sway's tests and ROCKNIX's scripts (vertical-check) have them
static struct wlr_output_layout_output *layout_place(struct server *s, struct output *o) {
	if (opt.session && o == s->top) return wlr_output_layout_add(s->layout, o->wlr_output, 0, 0);
	if (opt.session && o == s->bottom && s->top && s->top->on) {
		struct wlr_box t;
		int w, h;
		wlr_output_layout_get_box(s->layout, s->top->wlr_output, &t);
		wlr_output_effective_resolution(o->wlr_output, &w, &h);
		return wlr_output_layout_add(s->layout, o->wlr_output, t.x + (t.width - w) / 2, t.y + t.height);
	}
	return wlr_output_layout_add_auto(s->layout, o->wlr_output);
}

// after a mode or scale changed: the places again, then everything where it belongs
static void relayout(struct server *s) {
	if (opt.session) {
		if (s->top && s->top->on) layout_place(s, s->top);
		if (s->bottom && s->bottom->on) layout_place(s, s->bottom);
	}
	arrange_all(s);
}

// an output turned on (or, the bottom one with --keep-bottom, off), at its mode and turned as it is mounted
static void output_setup(struct output *o) {
	struct server *s = o->server;
	struct wlr_output *wo = o->wlr_output;
	struct wlr_output_state st;
	wlr_output_state_init(&st);
	if (o->role == ROLE_BOTTOM && opt.keep_bottom) {
		wlr_output_state_set_enabled(&st, false);
		wlr_output_commit_state(wo, &st);
		wlr_output_state_finish(&st);
		o->on = false;
		say("output %s: bottom, kept off", wo->name);
		return;
	}
	wlr_output_init_render(wo, s->allocator, s->renderer);
	wlr_output_state_set_enabled(&st, true);
	bool custom = false;
	for (int i = 0; i < opt.nmodes; i++)
		if (!strcmp(opt.modes[i].name, wo->name)) {
			wlr_output_state_set_custom_mode(&st, opt.modes[i].w, opt.modes[i].h, 0);
			custom = true;
		}
	struct wlr_output_mode *mode = custom ? NULL : wlr_output_preferred_mode(wo);
	if (mode) wlr_output_state_set_mode(&st, mode);
	// the turn: ours, else the panel's orientation as the kernel says (a connector property), else none
	enum wl_output_transform t = WL_OUTPUT_TRANSFORM_NORMAL;
	const char *why = "";
	if (o->role == ROLE_TOP && opt.rotate_top_set) t = opt.rotate_top, why = " (asked)";
	else if (o->role == ROLE_BOTTOM && opt.rotate_bottom_set) t = opt.rotate_bottom, why = " (asked)";
#if WLR_HAS_DRM_BACKEND
	else if (wlr_output_is_drm(wo)) t = wlr_drm_connector_get_panel_orientation(wo), why = " (panel orientation)";
#endif
	wlr_output_state_set_transform(&st, t);
	if (!wlr_output_commit_state(wo, &st)) {
		say("output %s: the mode didn't take; trying its others", wo->name);
		struct wlr_output_mode *m;
		bool ok = false;
		wl_list_for_each(m, &wo->modes, link) {
			wlr_output_state_set_mode(&st, m);
			if ((ok = wlr_output_commit_state(wo, &st))) break;
		}
		if (!ok) { wlr_output_state_finish(&st); say("output %s: can't be turned on", wo->name); return; }
	}
	wlr_output_state_finish(&st);
	o->on = true;
	struct wlr_output_layout_output *lo = layout_place(s, o);
	o->scene_output = wlr_scene_output_create(s->scene, wo);
	wlr_scene_output_layout_add_output(s->scene_layout, lo, o->scene_output);
	o->frame.notify = output_frame;
	wl_signal_add(&wo->events.frame, &o->frame);
	struct wlr_box box;
	wlr_output_layout_get_box(s->layout, wo, &box);
	say("output %s: %s, %dx%d@%.2f turned %s%s, %dx%d at %d,%d", wo->name, role_name(o->role), wo->width, wo->height,
	    wo->refresh / 1000.0, transform_name(t), why, box.width, box.height, box.x, box.y);
	ctl_event(s, "output-added %s", wo->name);
}

// the control socket's "power": off is a disabled output (no frames: its windows get no frame callbacks and draw
// nothing) that keeps its place in the layout and its windows, as sway's "output X power off"; on is its mode again
static bool output_power(struct output *o, bool on) {
	if (!o->on) return false;
	if (o->power_off == !on) return true;
	struct wlr_output *wo = o->wlr_output;
	struct wlr_output_state st;
	wlr_output_state_init(&st);
	wlr_output_state_set_enabled(&st, on);
	if (on) {
		if (wo->current_mode) wlr_output_state_set_mode(&st, wo->current_mode);
		else wlr_output_state_set_custom_mode(&st, wo->width, wo->height, wo->refresh);
	}
	bool ok = wlr_output_commit_state(wo, &st);
	wlr_output_state_finish(&st);
	if (!ok) return false;
	o->power_off = !on;
	if (on) wlr_output_schedule_frame(wo);
#ifdef BANANA_WL_PACING
	else if (o->server->pacing) pacing_release_all(o->server->pacing);	// (no client waits on a dark panel)
#endif
	say("output %s: power %s", wo->name, on ? "on" : "off");
	ctl_event(o->server, "output-changed %s", wo->name);
	return true;
}

// the roles, once the backend has made its outputs: the top one by name (else the first), the bottom one by name
// (else the first other one)
static void assign_roles(struct server *s) {
	struct output *o;
	wl_list_for_each(o, &s->outputs, link) {
		if (!s->top && opt.top && !strcmp(o->wlr_output->name, opt.top)) s->top = o;
		if (!s->bottom && opt.bottom && !strcmp(o->wlr_output->name, opt.bottom)) s->bottom = o;
	}
	if (!s->top)
		wl_list_for_each(o, &s->outputs, link)
			if (o != s->bottom) { s->top = o; break; }
	if (!s->bottom && !opt.bottom)
		wl_list_for_each(o, &s->outputs, link)
			if (o != s->top) { s->bottom = o; break; }
	if (s->top) s->top->role = ROLE_TOP;
	if (s->bottom) s->bottom->role = ROLE_BOTTOM;
}

static void new_output(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, new_output);
	struct wlr_output *wo = data;
	struct output *o = calloc(1, sizeof *o);
	if (!o) return;
	o->server = s;
	o->wlr_output = wo;
	wl_list_init(&o->frame.link);
	wl_list_insert(s->outputs.prev, &o->link);
	o->request_state.notify = output_request_state;
	wl_signal_add(&wo->events.request_state, &o->request_state);
	o->destroy.notify = output_destroy;
	wl_signal_add(&wo->events.destroy, &o->destroy);
	if (!s->started) return;	// (the first ones are set up together, roles known: main)
	// one plugged in later: a role it is named for, or one that is free, else an output with nothing on it
	if (!s->top && (!opt.top || !strcmp(wo->name, opt.top))) s->top = o, o->role = ROLE_TOP;
	else if (!s->bottom && (!opt.bottom || !strcmp(wo->name, opt.bottom))) s->bottom = o, o->role = ROLE_BOTTOM;
	output_setup(o);
	arrange_all(s);
	remap_touch(s);
}

/* ---- input ---- */
static void seat_keyboard(struct server *s);
static void update_caps(struct server *s);

static void keyboard_key(struct wl_listener *l, void *data) {
	struct keyboard *k = wl_container_of(l, k, key);
	struct wlr_keyboard_key_event *ev = data;
	if (!k->wlr_keyboard->keymap) return;	// (never the seat's keyboard without one: see seat_keyboard)
	// (no key bindings: every key goes to the window)
	wlr_seat_set_keyboard(k->server->seat, k->wlr_keyboard);
	wlr_seat_keyboard_notify_key(k->server->seat, ev->time_msec, ev->keycode, ev->state);
}

static void keyboard_modifiers(struct wl_listener *l, void *data) {
	struct keyboard *k = wl_container_of(l, k, modifiers);
	if (!k->wlr_keyboard->keymap) return;
	wlr_seat_set_keyboard(k->server->seat, k->wlr_keyboard);
	wlr_seat_keyboard_notify_modifiers(k->server->seat, &k->wlr_keyboard->modifiers);
}

// a virtual keyboard's keymap (the on-screen one sends its own after it is made): it can be the seat's keyboard now
static void keyboard_keymap(struct wl_listener *l, void *data) {
	struct keyboard *k = wl_container_of(l, k, keymap);
	seat_keyboard(k->server);
}

static void keyboard_destroy(struct wl_listener *l, void *data) {
	struct keyboard *k = wl_container_of(l, k, destroy);
	struct server *s = k->server;
	wl_list_remove(&k->link);
	wl_list_remove(&k->key.link);
	wl_list_remove(&k->modifiers.link);
	wl_list_remove(&k->keymap.link);
	wl_list_remove(&k->destroy.link);
	if (wlr_seat_get_keyboard(s->seat) == k->wlr_keyboard) wlr_seat_set_keyboard(s->seat, NULL);
	free(k);
	seat_keyboard(s);	// (another one, or the keyboard capability withdrawn)
}

static void device_ident(struct wlr_input_device *dev, char *ident, size_t size);

// a keyboard: a real one (the keymap from XKB_DEFAULT_*), or the on-screen one (its keymap its own)
static void add_keyboard(struct server *s, struct wlr_keyboard *kb, bool virtual) {
	if (!virtual) {
		struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
		struct xkb_keymap *km = ctx ? xkb_keymap_new_from_names(ctx, NULL, XKB_KEYMAP_COMPILE_NO_FLAGS) : NULL;
		if (!km) {
			say("keyboard \"%s\": no keymap (xkeyboard-config?), left out", kb->base.name);
			if (ctx) xkb_context_unref(ctx);
			return;
		}
		wlr_keyboard_set_keymap(kb, km);
		xkb_keymap_unref(km);
		xkb_context_unref(ctx);
		wlr_keyboard_set_repeat_info(kb, 25, 600);
	}
	struct keyboard *k = calloc(1, sizeof *k);
	if (!k) return;
	k->server = s;
	k->wlr_keyboard = kb;
	device_ident(&kb->base, k->ident, sizeof k->ident);
	wl_list_insert(&s->keyboards, &k->link);
	k->key.notify = keyboard_key;
	wl_signal_add(&kb->events.key, &k->key);
	k->modifiers.notify = keyboard_modifiers;
	wl_signal_add(&kb->events.modifiers, &k->modifiers);
	k->keymap.notify = keyboard_keymap;
	wl_signal_add(&kb->events.keymap, &k->keymap);
	k->destroy.notify = keyboard_destroy;
	wl_signal_add(&kb->base.events.destroy, &k->destroy);
	if (kb->keymap) wlr_seat_set_keyboard(s->seat, kb);
	seat_keyboard(s);
}

/* The seat's keyboard: the newest one with a keymap (a real one, or the on-screen one's virtual keyboard once its client
 * sent its keymap: before that it has none), else the seat's own, which has the default keymap (XKB_DEFAULT_*) and no
 * keys. A client that binds wl_keyboard gets the keymap first (wlroots sends it at bind, and to every bound one when the
 * seat's keyboard changes), so never an enter or modifiers without one; and the keyboard capability (with it keyboard
 * focus, which session mode's hand-off between the menu and a game is: SDL's window focus) stays with no keyboard
 * device. Before (WL-10) the capability was there with no keyboard, and wlroots then sends enter and modifiers with no
 * keymap: SDL 2.30 crashes in xkb_state_update_mask (--ignore-input taking InputPlumber's keyboard on the ROCKNIX Thor
 * with no other left, or a headless run). Only if no keymap can be made (no xkeyboard-config) and there is no keyboard
 * is the capability withdrawn. */
static void seat_keyboard(struct server *s) {
	struct wlr_keyboard *cur = wlr_seat_get_keyboard(s->seat);
	if (!cur || !cur->keymap || cur == &s->seat_kb) {
		struct keyboard *k;
		cur = s->seat_kb_ok ? &s->seat_kb : NULL;
		wl_list_for_each(k, &s->keyboards, link)	// (the newest first)
			if (k->wlr_keyboard->keymap) { cur = k->wlr_keyboard; break; }
		wlr_seat_set_keyboard(s->seat, cur);
	}
	update_caps(s);
}

// the seat's own keyboard (seat_keyboard)
static const struct wlr_keyboard_impl seat_kb_impl = {.name = "banana-wl"};
static void seat_kb_init(struct server *s) {
	wlr_keyboard_init(&s->seat_kb, &seat_kb_impl, "banana-wl seat keyboard");
	struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	struct xkb_keymap *km = ctx ? xkb_keymap_new_from_names(ctx, NULL, XKB_KEYMAP_COMPILE_NO_FLAGS) : NULL;
	if (km) s->seat_kb_ok = wlr_keyboard_set_keymap(&s->seat_kb, km);
	else say("no keymap (xkeyboard-config?): no keyboard until one with its own comes");
	if (km) xkb_keymap_unref(km);
	if (ctx) xkb_context_unref(ctx);
	wlr_keyboard_set_repeat_info(&s->seat_kb, 25, 600);
}

static void update_caps(struct server *s) {
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(s->seat);
	uint32_t caps = kb && kb->keymap ? WL_SEAT_CAPABILITY_KEYBOARD : 0;
	if (s->npointers) caps |= WL_SEAT_CAPABILITY_POINTER;
	if (s->ntouch) caps |= WL_SEAT_CAPABILITY_TOUCH;
	wlr_seat_set_capabilities(s->seat, caps);
}

// each touchscreen to its panel: by name (ours, or the one udev's WL_OUTPUT gives it), else the top one
static void map_touch(struct server *s, struct device *d) {
	struct wlr_touch *t = wlr_touch_from_input_device(d->dev);
	struct output *o = NULL;
	const char *name = d->dev->name ? d->dev->name : "";
	if (d->map[0]) o = output_named(s, d->map);
	if (o) ;
	else if (opt.touch_bottom && (!strcmp(opt.touch_bottom, name) || !strcmp(opt.touch_bottom, d->ident))) o = s->bottom;
	else if (opt.touch_top && (!strcmp(opt.touch_top, name) || !strcmp(opt.touch_top, d->ident))) o = s->top;
	else if (t->output_name) {
		struct output *it;
		wl_list_for_each(it, &s->outputs, link)
			if (!strcmp(it->wlr_output->name, t->output_name)) o = it;
	}
	if (!o) o = s->top;
	// (its panel is off, --keep-bottom: its touches are dropped. Unmapped, wlr_cursor would spread them over the whole
	// layout, which is then the top panel alone: a thumb on the dark bottom panel would tap the window on the top one)
	if (o && !o->on) o = NULL;
	d->unmapped = !o;
	wlr_cursor_map_input_to_output(s->cursor, d->dev, o ? o->wlr_output : NULL);
	say("touchscreen \"%s\" (%s) to %s", name, d->ident, o ? o->wlr_output->name : "(none: its touches are dropped)");
}

static void remap_touch(struct server *s) {
	struct device *d;
	wl_list_for_each(d, &s->devices, link)
		if (d->dev->type == WLR_INPUT_DEVICE_TOUCH) map_touch(s, d);
}

static void device_destroy(struct wl_listener *l, void *data) {
	struct device *d = wl_container_of(l, d, destroy);
	if (d->dev->type == WLR_INPUT_DEVICE_TOUCH) d->server->ntouch--;
	else d->server->npointers--;
	wl_list_remove(&d->destroy.link);
	wl_list_remove(&d->link);
	update_caps(d->server);
	free(d);
}

// sway's identifier of a device, "vendor:product:name" with the spaces made '_'
static void device_ident(struct wlr_input_device *dev, char *ident, size_t size) {
	int vendor = 0, product = 0;
#if WLR_HAS_LIBINPUT_BACKEND
	if (wlr_input_device_is_libinput(dev)) {
		struct libinput_device *ld = wlr_libinput_get_device_handle(dev);
		vendor = libinput_device_get_id_vendor(ld);
		product = libinput_device_get_id_product(ld);
	}
#endif
	snprintf(ident, size, "%d:%d:%s", vendor, product, dev->name ? dev->name : "");
	for (char *c = ident; *c; c++)
		if (*c == ' ') *c = '_';
}

// the bridge's "input ID events ..." and "input ID map_to_output ..." for a device that isn't there yet (sway keeps them
// for when it comes): applied to a touchscreen when it comes
#define MAX_INPUT_CFG 8
static struct { char ident[160]; int events; char map[32]; } input_cfg[MAX_INPUT_CFG];	// (events: -1 unset, 0 off, 1 on)
static int ninput_cfg;

static void new_input(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, new_input);
	struct wlr_input_device *dev = data;
	char ident[160];
	device_ident(dev, ident, sizeof ident);
	// (--ignore-input: InputPlumber's keyboard on the ROCKNIX image, whose F1 and Home would reach the game)
	for (int i = 0; i < opt.nignore; i++)
		if (!strcmp(opt.ignore[i], ident) || (dev->name && !strcmp(opt.ignore[i], dev->name))) {
			say("ignored %s (%s)", dev->name ? dev->name : "", ident);
			return;
		}
	if (dev->type == WLR_INPUT_DEVICE_KEYBOARD) {
		add_keyboard(s, wlr_keyboard_from_input_device(dev), false);
		return;
	}
	if (dev->type != WLR_INPUT_DEVICE_POINTER && dev->type != WLR_INPUT_DEVICE_TOUCH) return;
	struct device *d = calloc(1, sizeof *d);
	if (!d) return;
	d->server = s;
	d->dev = dev;
	memcpy(d->ident, ident, sizeof d->ident);
	wl_list_insert(&s->devices, &d->link);
	d->destroy.notify = device_destroy;
	wl_signal_add(&dev->events.destroy, &d->destroy);
	wlr_cursor_attach_input_device(s->cursor, dev);
	if (dev->type == WLR_INPUT_DEVICE_TOUCH) {
		s->ntouch++;
		for (int i = 0; i < ninput_cfg; i++)
			if (!strcmp(input_cfg[i].ident, ident) || (dev->name && !strcmp(input_cfg[i].ident, dev->name))) {
				if (input_cfg[i].events >= 0) d->disabled = !input_cfg[i].events;
				if (input_cfg[i].map[0]) snprintf(d->map, sizeof d->map, "%s", input_cfg[i].map);
			}
		if (s->started) map_touch(s, d);
	} else {
		s->npointers++;
	}
	update_caps(s);
}

static void new_virtual_keyboard(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, new_vkbd);
	struct wlr_virtual_keyboard_v1 *vk = data;
	say("a virtual keyboard (the on-screen one's keys)");
	add_keyboard(s, &vk->keyboard, true);
}

// the surface at a point of the layout (the window's, the keyboard's, a popup's), and the window it belongs to
static struct wlr_surface *surface_at(struct server *s, double lx, double ly, double *sx, double *sy, struct view **view) {
	*view = NULL;
	struct wlr_scene_node *node = wlr_scene_node_at(&s->scene->tree.node, lx, ly, sx, sy);
	if (!node || node->type != WLR_SCENE_NODE_BUFFER) return NULL;
	struct wlr_scene_surface *ss = wlr_scene_surface_try_from_buffer(wlr_scene_buffer_from_node(node));
	if (!ss) return NULL;
	for (struct wlr_scene_tree *t = node->parent; t; t = t->node.parent)
		if (t->node.data && t->node.parent == s->view_tree) { *view = t->node.data; break; }
	return ss->surface;
}

// a mouse: no cursor is drawn (none is ever set: no cursor plane, no software cursor), the window under it gets it
static void pointer_moved(struct server *s, uint32_t time) {
	double sx, sy;
	struct view *v;
	struct wlr_surface *surface = surface_at(s, s->cursor->x, s->cursor->y, &sx, &sy, &v);
	if (!surface) { wlr_seat_pointer_clear_focus(s->seat); return; }
	wlr_seat_pointer_notify_enter(s->seat, surface, sx, sy);
	wlr_seat_pointer_notify_motion(s->seat, time, sx, sy);
}

static void cursor_motion(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, cursor_motion);
	struct wlr_pointer_motion_event *ev = data;
	wlr_cursor_move(s->cursor, &ev->pointer->base, ev->delta_x, ev->delta_y);
	pointer_moved(s, ev->time_msec);
}

static void cursor_motion_absolute(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, cursor_motion_absolute);
	struct wlr_pointer_motion_absolute_event *ev = data;
	wlr_cursor_warp_absolute(s->cursor, &ev->pointer->base, ev->x, ev->y);
	pointer_moved(s, ev->time_msec);
}

static void cursor_button(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, cursor_button);
	struct wlr_pointer_button_event *ev = data;
	if (ev->state == WL_POINTER_BUTTON_STATE_PRESSED) {
		double sx, sy;
		struct view *v;
		surface_at(s, s->cursor->x, s->cursor->y, &sx, &sy, &v);
		if (v && v != s->focused) focus_view(v);
	}
	wlr_seat_pointer_notify_button(s->seat, ev->time_msec, ev->button, ev->state);
}

static void cursor_axis(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, cursor_axis);
	struct wlr_pointer_axis_event *ev = data;
	wlr_seat_pointer_notify_axis(s->seat, ev->time_msec, ev->orientation, ev->delta, ev->delta_discrete, ev->source,
				     ev->relative_direction);
}

static void cursor_frame(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, cursor_frame);
	wlr_seat_pointer_notify_frame(s->seat);
}

// touch: the cursor has turned the point with its panel (map_touch); here it goes to the surface under it, and stays
// with that surface until it lifts
static int touch_slot(struct server *s, int32_t id, bool make) {
	int free_slot = -1;
	for (int i = 0; i < 16; i++) {
		if (s->touch[i].id == id + 1) return i;	// (ids stored + 1: 0 is a free slot)
		if (!s->touch[i].id && free_slot < 0) free_slot = i;
	}
	if (make && free_slot >= 0) s->touch[free_slot].id = id + 1;
	return make ? free_slot : -1;
}

static void touch_down(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, touch_down);
	struct wlr_touch_down_event *ev = data;
	struct device *d;
	wl_list_for_each(d, &s->devices, link)
		if (d->dev == &ev->touch->base && (d->unmapped || d->disabled)) return;	// (no slot: its motion and up are dropped too)
	double lx, ly, sx, sy;
	wlr_cursor_absolute_to_layout_coords(s->cursor, &ev->touch->base, ev->x, ev->y, &lx, &ly);
	struct view *v;
	struct wlr_surface *surface = surface_at(s, lx, ly, &sx, &sy, &v);
	if (!surface) return;
	// (in session mode a touch leaves the keyboard where it is: a tap on the menu's game panel, under the game)
	if (v && v != s->focused && (!opt.session || opt.touch_focus)) focus_view(v);
	int i = touch_slot(s, ev->touch_id, true);
	if (i >= 0) s->touch[i].ox = lx - sx, s->touch[i].oy = ly - sy;
	wlr_seat_touch_notify_down(s->seat, surface, ev->time_msec, ev->touch_id, sx, sy);
}

static void touch_motion(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, touch_motion);
	struct wlr_touch_motion_event *ev = data;
	int i = touch_slot(s, ev->touch_id, false);
	if (i < 0 || !wlr_seat_touch_get_point(s->seat, ev->touch_id)) return;
	double lx, ly;
	wlr_cursor_absolute_to_layout_coords(s->cursor, &ev->touch->base, ev->x, ev->y, &lx, &ly);
	wlr_seat_touch_notify_motion(s->seat, ev->time_msec, ev->touch_id, lx - s->touch[i].ox, ly - s->touch[i].oy);
}

static void touch_up(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, touch_up);
	struct wlr_touch_up_event *ev = data;
	int i = touch_slot(s, ev->touch_id, false);
	if (i >= 0) s->touch[i].id = 0;
	if (wlr_seat_touch_get_point(s->seat, ev->touch_id))
		wlr_seat_touch_notify_up(s->seat, ev->time_msec, ev->touch_id);
}

static void touch_cancel(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, touch_cancel);
	struct wlr_touch_cancel_event *ev = data;
	int i = touch_slot(s, ev->touch_id, false);
	if (i >= 0) s->touch[i].id = 0;
	struct wlr_touch_point *p = wlr_seat_touch_get_point(s->seat, ev->touch_id);
	if (p && p->client) wlr_seat_touch_notify_cancel(s->seat, p->client);
}

static void touch_frame(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, touch_frame);
	wlr_seat_touch_notify_frame(s->seat);
}

/* ---- the program ---- */

// a child in a session of its own (the menu's Quit to it is a signal to its group), with the signals the event loop
// holds back (it reads them from a signalfd) let through again
static pid_t spawn(char **argv) {
	pid_t parent = getpid();
	pid_t pid = fork();
	if (pid != 0) return pid;
	sigset_t none;
	sigemptyset(&none);
	sigprocmask(SIG_SETMASK, &none, NULL);
	setsid();
	// (the compositor gone without a word, a crash: the program is told to save and end, not left without a display)
	prctl(PR_SET_PDEATHSIG, SIGTERM);
	if (getppid() != parent) _exit(1);
	execvp(argv[0], argv);
	fprintf(stderr, "banana-wl: can't run %s: %s\n", argv[0], strerror(errno));
	_exit(127);
}

static void spawn_program(struct server *s) {
	s->xwayland_waiting = false;
	if (s->xwayland_timer) { wl_event_source_remove(s->xwayland_timer); s->xwayland_timer = NULL; }
	// a Quit already here (the event loop hasn't read it yet: it is still pending): the program isn't started
	sigset_t pending;
	if (!opt.session && !s->quit && sigpending(&pending) == 0 &&
	    (sigismember(&pending, SIGTERM) || sigismember(&pending, SIGINT) || sigismember(&pending, SIGHUP))) {
		say("a Quit came while the compositor came up: the program isn't started");
		s->quit = true;
		s->status = 1;
	}
	if (s->quit) { wl_display_terminate(s->display); return; }
	if (s->top) setenv("BANANA_WL_TOP", s->top->wlr_output->name, 1);
	if (s->bottom && s->bottom->on) setenv("BANANA_WL_BOTTOM", s->bottom->wlr_output->name, 1);
	else unsetenv("BANANA_WL_BOTTOM");
	if (opt.keyboard) {
		char cmd[512];
		// (the menu's lease shim and its lease are the compositor's, as run-wayland's child script drops them for the
		// program)
		snprintf(cmd, sizeof cmd, "unset LD_PRELOAD BANANA_DRM_LEASE_FD BANANA_HOME_LEASE; exec %s", opt.keyboard);
		char *kargv[] = {"/bin/sh", "-c", cmd, NULL};
		s->helper = spawn(kargv);
		say("keyboard: %s (%d)", opt.keyboard, (int)s->helper);
	}
	if (!opt.argv) return;	// (session mode with no program)
	s->child = spawn(opt.argv);
	if (s->child < 0) {
		say("can't start %s: %s", opt.argv[0], strerror(errno));
		s->child = 0;
		if (opt.session) return;
		s->status = 127;
		wl_display_terminate(s->display);
		return;
	}
	s->child_group = s->child;
	char cmd[256] = "";
	for (char **a = opt.argv; *a && strlen(cmd) + strlen(*a) + 2 < sizeof cmd; a++)
		strcat(strcat(cmd, a == opt.argv ? "" : " "), *a);
	say("started %s (%d)", cmd, (int)s->child);
}

#if WLR_HAS_XWAYLAND
static int xwayland_timeout(void *data) {
	struct server *s = data;
	s->xwayland_timer = NULL;
	if (!s->xwayland_waiting) return 0;
	say("Xwayland didn't come up: the program is started without it");
	unsetenv("DISPLAY");
	spawn_program(s);
	return 0;
}
#endif

static void spawn_idle(void *data) {
	spawn_program(data);
}

static int on_sigchld(int sig, void *data) {
	struct server *s = data;
	int st;
	pid_t pid;
	while ((pid = waitpid(-1, &st, WNOHANG)) > 0) {
		if (pid == s->helper) { s->helper = 0; continue; }
		if (pid != s->child) continue;
		int status = WIFEXITED(st) ? WEXITSTATUS(st) : WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 1;
		s->child = 0;
		if (opt.session) { say("%s ended (%d); the session goes on", opt.argv[0], status); continue; }
		s->status = status;
		say("%s ended (%d)", opt.argv[0], s->status);
		wl_display_terminate(s->display);
	}
	return 0;
}

static int on_quit(int sig, void *data) {
	struct server *s = data;
	if (opt.session) {
		// (the session's end: systemctl stop, shutdown, Steam taking the panels. Clients aren't waited for)
		say("%s: the session ends", strsignal(sig));
		s->status = 0;
		wl_display_terminate(s->display);
	} else if (s->child > 0) {
		say("%s: passed on to the program", strsignal(sig));
		if (kill(-s->child, SIGTERM) < 0) kill(s->child, SIGTERM);
	} else if (!s->quit) {
		// (before the program is there: it is never started)
		say("%s before the program was started: ending", strsignal(sig));
		s->quit = true;
		s->status = 1;
		wl_display_terminate(s->display);
	}
	return 0;
}

/* ---- the control socket: banana-wl.sock, a line per request (banana-wl.c's header says which) ---- */
struct ctl_client {
	struct wl_list link;	// server.ctl_clients
	struct server *server;
	int fd;
	struct wl_event_source *source;
	bool watch, dead;
	size_t len;
	char buf[4096];
};

static struct ctl_client *ctl_busy;	// the one whose request is being answered (closed after it, not during)

static void ctl_close(struct ctl_client *c) {
	wl_event_source_remove(c->source);
	close(c->fd);
	wl_list_remove(&c->link);
	free(c);
}

// a line to a client; one that can't take it (gone, or not reading) is closed
static void ctl_send(struct ctl_client *c, const char *line) {
	if (c->dead) return;
	size_t n = strlen(line);
	if (send(c->fd, line, n, MSG_NOSIGNAL | MSG_DONTWAIT) != (ssize_t)n) {
		c->dead = true;
		if (c != ctl_busy) ctl_close(c);
	}
}

static void reply(struct ctl_client *c, const char *fmt, ...) {
	char line[1100];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(line, sizeof line - 1, fmt, ap);
	va_end(ap);
	if (n < 0) return;
	if (n > (int)sizeof line - 2) n = sizeof line - 2;
	line[n] = '\n';
	line[n + 1] = 0;
	ctl_send(c, line);
}

// an event to the clients that asked to watch ("event output-changed DSI-1")
static void ipc_ctl_event(struct server *s, const char *line);

static void ctl_event(struct server *s, const char *fmt, ...) {
	bool ctl = s->ctl_clients.next && !wl_list_empty(&s->ctl_clients);
	bool ipc = s->ipc_clients.next && !wl_list_empty(&s->ipc_clients);
	if (!ctl && !ipc) return;
	char line[600];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line, sizeof line, fmt, ap);
	va_end(ap);
	if (ipc) ipc_ctl_event(s, line);	// (the same news to the sway-IPC bridge's subscribers, as sway's events)
	if (!ctl) return;
	struct ctl_client *c, *tmp;
	wl_list_for_each_safe(c, tmp, &s->ctl_clients, link)
		if (c->watch) reply(c, "event %s", line);
}

static const char *transform_word(enum wl_output_transform t) {
	return t == WL_OUTPUT_TRANSFORM_NORMAL ? "0" : transform_name(t);
}

static void ctl_outputs(struct ctl_client *c) {
	struct server *s = c->server;
	struct output *o;
	wl_list_for_each(o, &s->outputs, link) {
		struct wlr_output *wo = o->wlr_output;
		struct wlr_box b = {0};
		if (o->on) wlr_output_layout_get_box(s->layout, wo, &b);
		reply(c, "output %s role=%s x=%d y=%d w=%d h=%d transform=%s scale=%g power=%s mode=%dx%d@%.3f", wo->name,
		      role_name(o->role), b.x, b.y, b.width, b.height, transform_word(wo->transform), wo->scale,
		      o->on && !o->power_off ? "on" : "off", wo->width, wo->height, wo->refresh / 1000.0);
	}
}

// the windows, the top of the stack first; visible=1: the top one on its output
static void ctl_windows(struct ctl_client *c) {
	struct server *s = c->server;
	struct output *seen[16];
	int nseen = 0;
	struct view *v;
	wl_list_for_each(v, &s->views, link) {
		if (!v->mapped || !v->id) continue;
#if WLR_HAS_XWAYLAND
		if (v->x && v->x->override_redirect) continue;
#endif
		pid_t pid = 0;
		struct wlr_surface *surface = view_surface(v);
#if WLR_HAS_XWAYLAND
		if (v->x) pid = v->x->pid;
		else
#endif
		if (surface) wl_client_get_credentials(wl_resource_get_client(surface->resource), &pid, NULL, NULL);
		bool visible = v->output != NULL;
		for (int i = 0; i < nseen && visible; i++)
			if (seen[i] == v->output) visible = false;
		if (visible && nseen < 16) seen[nseen++] = v->output;
		const char *app_id = view_app_id(v);
		reply(c, "window %u pid=%d app_id=%s output=%s focused=%d visible=%d title=%s", v->id, (int)pid,
		      app_id && *app_id ? app_id : "-", v->output ? v->output->wlr_output->name : "-", s->focused == v,
		      visible, view_title(v) ? view_title(v) : "");
	}
}

// a mode or scale for an output, committed; then the layout and everything on it again
// (transform: -1 leaves it)
static const char *output_change(struct output *o, int w, int h, int hz, double scale, int transform) {
	struct wlr_output *wo = o->wlr_output;
	if (!o->on) return "the output is off";
	if (o->power_off) return "the output's power is off";
	struct wlr_output_state st;
	wlr_output_state_init(&st);
	if (scale > 0) wlr_output_state_set_scale(&st, scale);
	if (transform >= 0) wlr_output_state_set_transform(&st, transform);
	if (w > 0) {
		struct wlr_output_mode *m, *best = NULL;
		wl_list_for_each(m, &wo->modes, link)
			if (m->width == w && m->height == h && (!hz || abs(m->refresh - hz * 1000) < 1000) &&
			    (!best || m->refresh > best->refresh)) best = m;
		if (best) wlr_output_state_set_mode(&st, best);
		else if (wl_list_empty(&wo->modes)) wlr_output_state_set_custom_mode(&st, w, h, hz * 1000);
		else { wlr_output_state_finish(&st); return "no such mode"; }
	}
	bool ok = wlr_output_commit_state(wo, &st);
	wlr_output_state_finish(&st);
	if (!ok) return "the output refused it";
	say("output %s: %dx%d@%.2f, scale %g, turned %s", wo->name, wo->width, wo->height, wo->refresh / 1000.0, wo->scale,
	    transform_name(wo->transform));
	relayout(o->server);
	ctl_event(o->server, "output-changed %s", wo->name);
	return NULL;
}

// a rule: windows whose title (or app_id) matches the POSIX extended regex go to target; "(?i)" in front (PCRE's, as
// sway's rules have it) makes it case-blind. NULL, or why not
static const char *rule_add(struct server *s, bool app_id, const char *pattern, const char *target, unsigned *id) {
	struct rule *r = calloc(1, sizeof *r);
	if (!r) return "no memory";
	if (!*pattern || strlen(pattern) >= sizeof r->pattern || !*target || strlen(target) >= sizeof r->target) {
		free(r);
		return "rule add title|app_id <regex> top|bottom|<output>";
	}
	strcpy(r->pattern, pattern);
	strcpy(r->target, target);
	r->app_id = app_id;
	bool icase = !strncmp(pattern, "(?i)", 4);
	if (regcomp(&r->re, pattern + (icase ? 4 : 0), REG_EXTENDED | REG_NOSUB | (icase ? REG_ICASE : 0))) {
		free(r);
		return "not a regular expression";
	}
	r->id = *id = ++s->next_rule_id;
	wl_list_insert(s->rules.prev, &r->link);
	say("rule %u: %s /%s/ to %s", r->id, r->app_id ? "app_id" : "title", r->pattern, r->target);
	arrange_views(s, NULL);
	return NULL;
}

static void ctl_request(struct ctl_client *c, char *line) {
	struct server *s = c->server;
	char copy[4096];
	snprintf(copy, sizeof copy, "%s", line);
	char *w[8] = {0};
	int n = 0;
	for (char *save = NULL, *t = strtok_r(copy, " \t\r", &save); t && n < 8; t = strtok_r(NULL, " \t\r", &save))
		w[n++] = t;
	if (!n) return;
	const char *cmd = w[0];
	if (!strcmp(cmd, "ping")) {
		reply(c, "ok");
	} else if (!strcmp(cmd, "outputs")) {
		ctl_outputs(c);
		reply(c, "ok");
	} else if (!strcmp(cmd, "windows")) {
		ctl_windows(c);
		reply(c, "ok");
	} else if (!strcmp(cmd, "power") && n == 3 && (!strcmp(w[2], "on") || !strcmp(w[2], "off"))) {
		bool on = !strcmp(w[2], "on"), any = false, ok = true;
		struct output *o;
		wl_list_for_each(o, &s->outputs, link)
			if (!strcmp(w[1], "*") ? o->on : o == output_named(s, w[1])) {
				any = true;
				if (!output_power(o, on)) ok = false;
			}
		if (!any) reply(c, "err no such output (or it is off)");
		else if (!ok) reply(c, "err the output refused it");
		else reply(c, "ok");
	} else if ((!strcmp(cmd, "scale") || !strcmp(cmd, "mode")) && n == 3) {
		struct output *o = output_named(s, w[1]);
		int mw = 0, mh = 0, hz = 0;
		double scale = 0;
		const char *err = NULL;
		if (!o) err = "no such output";
		else if (!strcmp(cmd, "scale") && ((scale = atof(w[2])) < 0.25 || scale > 8)) err = "scale: 0.25 to 8";
		else if (!strcmp(cmd, "mode") && (sscanf(w[2], "%dx%d@%d", &mw, &mh, &hz) < 2 || mw <= 0 || mh <= 0))
			err = "mode: WxH[@Hz]";
		if (!err) err = output_change(o, mw, mh, hz, scale, -1);
		if (err) reply(c, "err %s", err);
		else reply(c, "ok");
	} else if (!strcmp(cmd, "touch") && n == 3 && (!strcmp(w[2], "on") || !strcmp(w[2], "off"))) {
		bool any = false;
		struct device *d;
		wl_list_for_each(d, &s->devices, link)
			if (d->dev->type == WLR_INPUT_DEVICE_TOUCH &&
			    (!strcmp(d->ident, w[1]) || (d->dev->name && !strcmp(d->dev->name, w[1])))) {
				d->disabled = !strcmp(w[2], "off");
				say("touchscreen %s: %s", d->ident, w[2]);
				any = true;
			}
		if (any) reply(c, "ok");
		else reply(c, "err no such touchscreen");
	} else if (!strcmp(cmd, "rule") && n >= 5 && !strcmp(w[1], "add") &&
		   (!strcmp(w[2], "title") || !strcmp(w[2], "app_id"))) {
		// rule add <title|app_id> <regex, spaces and all> <target>: the regex is the text between the two words
		char *p = strstr(line, w[2]) + strlen(w[2]);
		while (*p == ' ' || *p == '\t') p++;
		char *end = line + strlen(line);
		while (end > p && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) end--;
		char *sp = end;
		while (sp > p && sp[-1] != ' ' && sp[-1] != '\t') sp--;
		char *target = sp;
		char *re_end = sp;
		while (re_end > p && (re_end[-1] == ' ' || re_end[-1] == '\t')) re_end--;
		*end = 0;
		*re_end = 0;
		unsigned id;
		const char *err = re_end <= p ? "rule add title|app_id <regex> top|bottom|<output>" :
			rule_add(s, !strcmp(w[2], "app_id"), p, target, &id);
		if (err) reply(c, "err %s", err);
		else reply(c, "ok %u", id);
	} else if (!strcmp(cmd, "rule") && n == 3 && !strcmp(w[1], "del")) {
		struct rule *r, *found = NULL;
		wl_list_for_each(r, &s->rules, link)
			if (r->id == (unsigned)atoi(w[2])) found = r;
		if (!found) { reply(c, "err no such rule"); return; }
		wl_list_remove(&found->link);
		regfree(&found->re);
		free(found);
		arrange_views(s, NULL);
		reply(c, "ok");
	} else if (!strcmp(cmd, "rules")) {
		struct rule *r;
		wl_list_for_each(r, &s->rules, link)
			reply(c, "rule %u %s %s %s", r->id, r->app_id ? "app_id" : "title", r->target, r->pattern);
		reply(c, "ok");
	} else if (!strcmp(cmd, "focus") && n == 2) {
		struct view *v, *found = NULL;
		wl_list_for_each(v, &s->views, link)
			if (v->mapped && v->id == (unsigned)atoi(w[1])) found = v;
		if (!found || !view_surface(found)) { reply(c, "err no such window"); return; }
		view_raise(found);
		focus_view(found);
		reply(c, "ok");
	} else if (!strcmp(cmd, "watch")) {
		c->watch = true;
		reply(c, "ok");
	} else if (!strcmp(cmd, "quit")) {
		say("quit (the control socket)");
		reply(c, "ok");
		s->status = 0;
		wl_display_terminate(s->display);
	} else {
		reply(c, "err unknown request (ping outputs windows power scale mode touch rule rules focus watch quit)");
	}
}

static int ctl_readable(int fd, uint32_t mask, void *data) {
	struct ctl_client *c = data;
	ssize_t n = read(fd, c->buf + c->len, sizeof c->buf - c->len);
	if (n < 0 && (errno == EAGAIN || errno == EINTR)) return 0;
	if (n <= 0) { ctl_close(c); return 0; }
	c->len += n;
	ctl_busy = c;
	char *nl;
	while (!c->dead && (nl = memchr(c->buf, '\n', c->len))) {
		*nl = 0;
		ctl_request(c, c->buf);
		size_t used = nl + 1 - c->buf;
		memmove(c->buf, nl + 1, c->len - used);
		c->len -= used;
	}
	if (!c->dead && c->len == sizeof c->buf) {
		reply(c, "err too long");
		c->dead = true;
	}
	ctl_busy = NULL;
	if (c->dead) ctl_close(c);
	return 0;
}

static int ctl_accept(int fd, uint32_t mask, void *data) {
	struct server *s = data;
	int cfd = accept4(fd, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
	if (cfd < 0) return 0;
	struct ctl_client *c = calloc(1, sizeof *c);
	if (!c) { close(cfd); return 0; }
	c->server = s;
	c->fd = cfd;
	c->source = wl_event_loop_add_fd(s->loop, cfd, WL_EVENT_READABLE, ctl_readable, c);
	if (!c->source) { close(cfd); free(c); return 0; }
	wl_list_insert(&s->ctl_clients, &c->link);
	return 0;
}

static int ctl_path(char *path, size_t size) {
	if (opt.ctl) return snprintf(path, size, "%s", opt.ctl);
	const char *rt = getenv("XDG_RUNTIME_DIR");
	return rt ? snprintf(path, size, "%s/banana-wl.sock", rt) : -1;
}

// a listening socket at path, mode 0600 (one another compositor answers on is left to it: -1)
static int unix_listen(const char *what, const char *path) {
	struct sockaddr_un a = {.sun_family = AF_UNIX};
	if (strlen(path) >= sizeof a.sun_path) { say("%s %s: the path is too long", what, path); return -1; }
	strcpy(a.sun_path, path);
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (fd < 0) return -1;
	if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0) {
		say("%s %s: another compositor has it", what, a.sun_path);
		close(fd);
		return -1;
	}
	close(fd);
	unlink(a.sun_path);
	fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (fd < 0) return -1;
	mode_t um = umask(0077);	// (0600: root's, as sway's socket)
	int r = bind(fd, (struct sockaddr *)&a, sizeof a);
	umask(um);
	if (r < 0 || listen(fd, 8) < 0) {
		say("%s %s: %s", what, a.sun_path, strerror(errno));
		close(fd);
		return -1;
	}
	return fd;
}

// the control socket listening
static bool ctl_listen(struct server *s) {
	struct sockaddr_un a = {.sun_family = AF_UNIX};
	int n = ctl_path(a.sun_path, sizeof a.sun_path);
	if (n < 0 || n >= (int)sizeof a.sun_path) { say("control socket: no path for it (XDG_RUNTIME_DIR?)"); return false; }
	int fd = unix_listen("control socket", a.sun_path);
	if (fd < 0) return false;
	s->ctl_source = wl_event_loop_add_fd(s->loop, fd, WL_EVENT_READABLE, ctl_accept, s);
	s->ctl_fd = fd;
	snprintf(s->ctl_path, sizeof s->ctl_path, "%s", a.sun_path);
	return true;
}

static void ctl_shutdown(struct server *s) {
	struct ctl_client *c, *ctmp;
	wl_list_for_each_safe(c, ctmp, &s->ctl_clients, link)
		ctl_close(c);
	if (s->ctl_fd >= 0) {
		wl_event_source_remove(s->ctl_source);
		close(s->ctl_fd);
		unlink(s->ctl_path);
		s->ctl_fd = -1;
	}
	struct rule *r, *rtmp;
	wl_list_for_each_safe(r, rtmp, &s->rules, link) {
		wl_list_remove(&r->link);
		regfree(&r->re);
		free(r);
	}
}

// banana-wl ctl <request...>: the request sent, the reply printed (0: ok, 1: err, 2: no compositor)
static int ctl_main(int argc, char **argv) {
	struct sockaddr_un a = {.sun_family = AF_UNIX};
	const char *env = getenv("BANANA_WL_CTL");
	int n = env ? snprintf(a.sun_path, sizeof a.sun_path, "%s", env) : ctl_path(a.sun_path, sizeof a.sun_path);
	if (argc < 3) { fputs("usage: banana-wl ctl <request...>\n", stderr); return 1; }
	char line[4096] = "";
	size_t len = 0;
	for (int i = 2; i < argc; i++) {
		int k = snprintf(line + len, sizeof line - len, "%s%s", i > 2 ? " " : "", argv[i]);
		if (k < 0 || (size_t)k >= sizeof line - len - 1) { fputs("banana-wl ctl: too long\n", stderr); return 1; }
		len += k;
	}
	line[len++] = '\n';
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (n < 0 || n >= (int)sizeof a.sun_path || fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof a) < 0) {
		fprintf(stderr, "banana-wl ctl: no compositor at %s\n", n > 0 ? a.sun_path : "(no XDG_RUNTIME_DIR)");
		return 2;
	}
	if (write(fd, line, len) != (ssize_t)len) return 2;
	bool watch = !strcmp(argv[2], "watch");
	FILE *f = fdopen(fd, "r");
	char l[4096];
	while (f && fgets(l, sizeof l, f)) {
		l[strcspn(l, "\n")] = 0;
		if (!strcmp(l, "ok")) { if (watch) continue; return 0; }
		if (!strncmp(l, "ok ", 3)) { puts(l + 3); return 0; }
		if (!strncmp(l, "err", 3)) { fprintf(stderr, "banana-wl ctl: %s\n", l[3] ? l + 4 : "error"); return 1; }
		puts(l);
		fflush(stdout);
	}
	return watch ? 0 : 2;
}

/* ---- the sway-IPC bridge (--sway-ipc PATH: ROCKNIX's $SWAYSOCK): what ROCKNIX's own scripts ask sway, unpatched ----
 * i3's IPC framing ("i3-ipc", the payload's length and the message's type, both u32 in the machine's order, then the
 * payload), so the real swaymsg works. A whitelist (docs/review/14-rocknix-compositor.md 3e), mapped onto what the
 * control socket does:
 *   get_outputs, get_tree (root, an output, a workspace per output, a con per window: id = the control socket's window
 *   id, pid, app_id, name, rect, focused, visible, fullscreen_mode), get_workspaces (one per output, named 1, 2...),
 *   get_inputs, get_seats, get_version (variant "banana-wl"), get_marks, get_binding_modes, get_binding_state,
 *   get_config, send_tick, subscribe (output, window, workspace, shutdown events), and run_command with:
 *     output <name|*> power|dpms on|off|toggle, scale S, transform T, mode WxH[@R], pos X Y (only where it already
 *       is: the layout is the compositor's), enable, bg/allow_tearing/max_render_time/adaptive_sync (nothing to do)
 *     input <id|*> events enabled|disabled, map_to_output NAME (a touchscreen; kept for one that isn't there yet)
 *     [criteria] focus | fullscreen ... | move [window|container] [to] output NAME | ... workspace NAME
 *       (criteria: con_id, pid, app_id, class, title: regexes as POSIX extended ones, "(?i)" case-blind)
 *     for_window [title|app_id|class=...] move ... output NAME[, fullscreen enable]: a rule (the control socket's)
 *     focus output NAME, seat ..., exec CMD, exit, nop
 *   Anything else answers {"success":false,...} and is logged once. */

struct ipc_client {
	struct wl_list link;	// server.ipc_clients
	struct server *server;
	int fd;
	struct wl_event_source *source;
	uint32_t events;	// subscribed: 1 << (event type & 0x7f)
	bool dead;
	size_t len;
	char *buf;	// (header + payload, up to IPC_MAX)
};

#define IPC_MAX (256 * 1024)
#define IPC_EVENT 0x80000000u
enum { IPC_COMMAND = 0, IPC_WORKSPACES = 1, IPC_SUBSCRIBE = 2, IPC_OUTPUTS = 3, IPC_TREE = 4, IPC_MARKS = 5,
       IPC_BAR_CONFIG = 6, IPC_VERSION = 7, IPC_BINDING_MODES = 8, IPC_CONFIG = 9, IPC_TICK = 10, IPC_SYNC = 11,
       IPC_BINDING_STATE = 12, IPC_INPUTS = 100, IPC_SEATS = 101 };
enum { EV_WORKSPACE = 0, EV_OUTPUT = 1, EV_WINDOW = 3, EV_SHUTDOWN = 6 };
#define IPC_ROOT_ID 1000000u	// (the windows' ids are the control socket's; the tree's other nodes far above them)

static struct ipc_client *ipc_busy;	// the one whose message is being answered (closed after it, not during)

/* JSON, written into a growing buffer */
struct jb {
	char *s;
	size_t len, cap;
	bool oom;
};

static void jb_raw(struct jb *j, const char *t, size_t n) {
	if (j->oom) return;
	if (j->len + n + 1 > j->cap) {
		size_t cap = j->cap ? j->cap : 1024;
		while (j->len + n + 1 > cap) cap *= 2;
		char *ns = cap <= IPC_MAX * 4 ? realloc(j->s, cap) : NULL;
		if (!ns) { j->oom = true; return; }
		j->s = ns;
		j->cap = cap;
	}
	memcpy(j->s + j->len, t, n);
	j->len += n;
	j->s[j->len] = 0;
}

#define jb_lit(j, lit) jb_raw(j, lit, sizeof(lit) - 1)

static void jb_put(struct jb *j, const char *fmt, ...) {
	char t[512];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(t, sizeof t, fmt, ap);
	va_end(ap);
	if (n > 0) jb_raw(j, t, (size_t)n < sizeof t ? (size_t)n : sizeof t - 1);
}

// a string as JSON (NULL: null): quotes, backslashes and control characters escaped, bytes that aren't UTF-8 as '?'
static void jb_str(struct jb *j, const char *v) {
	if (!v) { jb_lit(j, "null"); return; }
	jb_lit(j, "\"");
	for (const unsigned char *p = (const unsigned char *)v; *p;) {
		int n = *p < 0x80 ? 1 : (*p & 0xe0) == 0xc0 ? 2 : (*p & 0xf0) == 0xe0 ? 3 : (*p & 0xf8) == 0xf0 ? 4 : 0;
		for (int i = 1; i < n; i++)
			if ((p[i] & 0xc0) != 0x80) n = 0;
		if (n == 0) { jb_lit(j, "?"); p++; continue; }
		if (n > 1) { jb_raw(j, (const char *)p, n); p += n; continue; }
		if (*p == '"' || *p == '\\') { char e[2] = {'\\', (char)*p}; jb_raw(j, e, 2); }
		else if (*p < 0x20) jb_put(j, "\\u%04x", *p);
		else jb_raw(j, (const char *)p, 1);
		p++;
	}
	jb_lit(j, "\"");
}

static void jb_rect(struct jb *j, const char *key, int x, int y, int w, int h) {
	jb_put(j, "\"%s\":{\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d}", key, x, y, w, h);
}

/* the replies' parts */

static pid_t view_pid(struct view *v) {
	pid_t pid = 0;
#if WLR_HAS_XWAYLAND
	if (v->x) return v->x->pid;
#endif
	struct wlr_surface *surface = view_surface(v);
	if (surface) wl_client_get_credentials(wl_resource_get_client(surface->resource), &pid, NULL, NULL);
	return pid;
}

static bool view_listed(struct view *v) {
#if WLR_HAS_XWAYLAND
	if (v->x && v->x->override_redirect) return false;
#endif
	return v->mapped && v->id && v->output;
}

// the top of the stack on its output (what the output shows)
static bool view_visible(struct view *v) {
	struct view *it;
	wl_list_for_each(it, &v->server->views, link)
		if (view_listed(it) && it->output == v->output) return it == v;
	return false;
}

// the output sway would call focused: the focused window's, else the top one
static struct output *focused_output(struct server *s) {
	if (s->focused && s->focused->mapped && s->focused->output) return s->focused->output;
	if (s->top && s->top->on) return s->top;
	struct output *o;
	wl_list_for_each(o, &s->outputs, link)
		if (o->on) return o;
	return NULL;
}

// the outputs in sway's order here: the top one, the bottom one, the others (workspace 1 is the top output's, 2 the
// bottom one's: ROCKNIX's sway has workspace 1 on its main output)
static int outputs_ordered(struct server *s, struct output **out, int max) {
	int n = 0;
	if (s->top && n < max) out[n++] = s->top;
	if (s->bottom && n < max) out[n++] = s->bottom;
	struct output *o;
	wl_list_for_each(o, &s->outputs, link)
		if (o != s->top && o != s->bottom && n < max) out[n++] = o;
	return n;
}

static int output_index(struct output *o) {
	struct output *all[16];
	int n = outputs_ordered(o->server, all, 16);
	for (int i = 0; i < n; i++)
		if (all[i] == o) return i;
	return 15;
}

static void jb_output(struct jb *j, struct output *o) {
	struct server *s = o->server;
	struct wlr_output *wo = o->wlr_output;
	struct wlr_box b = {0};
	if (o->on) wlr_output_layout_get_box(s->layout, wo, &b);
	bool power = o->on && !o->power_off;
	jb_put(j, "{\"id\":%u,\"type\":\"output\",\"name\":", IPC_ROOT_ID + 1 + 2 * output_index(o));
	jb_str(j, wo->name);
	jb_lit(j, ",\"make\":");
	jb_str(j, wo->make ? wo->make : "Unknown");
	jb_lit(j, ",\"model\":");
	jb_str(j, wo->model ? wo->model : "Unknown");
	jb_lit(j, ",\"serial\":");
	jb_str(j, wo->serial ? wo->serial : "Unknown");
	jb_put(j, ",\"active\":%s,\"dpms\":%s,\"power\":%s,\"primary\":false,\"non_desktop\":false,\"focused\":%s,",
	       o->on ? "true" : "false", power ? "true" : "false", power ? "true" : "false",
	       o == focused_output(s) ? "true" : "false");
	jb_put(j, "\"scale\":%g,\"scale_filter\":\"nearest\",\"subpixel_hinting\":\"unknown\",\"transform\":\"%s\",", wo->scale,
	       transform_name(wo->transform));
	jb_put(j, "\"adaptive_sync_status\":\"disabled\",\"max_render_time\":0,\"allow_tearing\":true,");
	jb_put(j, "\"layout\":\"output\",\"orientation\":\"none\",\"border\":\"none\",\"marks\":[],\"urgent\":false,");
	jb_rect(j, "rect", b.x, b.y, b.width, b.height);
	jb_lit(j, ",\"modes\":[");
	struct wlr_output_mode *m;
	bool first = true;
	wl_list_for_each(m, &wo->modes, link) {
		jb_put(j, "%s{\"width\":%d,\"height\":%d,\"refresh\":%d,\"picture_aspect_ratio\":\"none\"}", first ? "" : ",",
		       m->width, m->height, m->refresh);
		first = false;
	}
	jb_lit(j, "]");
	if (o->on) {
		jb_put(j, ",\"current_workspace\":\"%d\",\"current_mode\":{\"width\":%d,\"height\":%d,\"refresh\":%d,"
		       "\"picture_aspect_ratio\":\"none\"}", output_index(o) + 1, wo->width, wo->height, wo->refresh);
	} else {
		jb_lit(j, ",\"current_workspace\":null");
	}
	jb_lit(j, "}");
}

static void jb_con(struct jb *j, struct view *v) {
	struct server *s = v->server;
	struct wlr_box b = {0};
	view_box(v->output, &b);
	const char *app_id = view_app_id(v);
	jb_put(j, "{\"id\":%u,\"type\":\"con\",\"name\":", v->id);
	jb_str(j, view_title(v) ? view_title(v) : "");
	jb_put(j, ",\"pid\":%d,\"app_id\":", (int)view_pid(v));
#if WLR_HAS_XWAYLAND
	if (v->x) {
		jb_lit(j, "null,\"shell\":\"xwayland\",\"window\":");
		jb_put(j, "%u,\"window_properties\":{\"class\":", (unsigned)v->x->window_id);
		jb_str(j, app_id);
		jb_lit(j, ",\"title\":");
		jb_str(j, view_title(v));
		jb_lit(j, "}");
	} else
#endif
	{
		jb_str(j, app_id ? app_id : "");
		jb_lit(j, ",\"shell\":\"xdg_shell\",\"window\":null");
	}
	jb_put(j, ",\"focused\":%s,\"visible\":%s,\"fullscreen_mode\":1,\"sticky\":false,\"urgent\":false,\"marks\":[],"
	       "\"layout\":\"none\",\"orientation\":\"none\",\"border\":\"none\",\"current_border_width\":0,\"percent\":1.0,"
	       "\"inhibit_idle\":false,\"focus\":[],\"nodes\":[],\"floating_nodes\":[],", s->focused == v ? "true" : "false",
	       view_visible(v) ? "true" : "false");
	jb_rect(j, "rect", b.x, b.y, b.width, b.height);
	jb_lit(j, ",");
	jb_rect(j, "window_rect", 0, 0, b.width, b.height);
	jb_lit(j, ",");
	jb_rect(j, "deco_rect", 0, 0, 0, 0);
	jb_lit(j, ",");
	jb_rect(j, "geometry", 0, 0, b.width, b.height);
	jb_lit(j, "}");
}

static void jb_workspace(struct jb *j, struct output *o, bool with_nodes) {
	struct server *s = o->server;
	struct wlr_box b = {0};
	wlr_output_layout_get_box(s->layout, o->wlr_output, &b);
	int n = output_index(o) + 1;
	jb_put(j, "{\"id\":%u,\"type\":\"workspace\",\"name\":\"%d\",\"num\":%d,\"output\":", IPC_ROOT_ID + 2 + 2 * (n - 1), n, n);
	jb_str(j, o->wlr_output->name);
	jb_put(j, ",\"visible\":true,\"focused\":%s,\"urgent\":false,\"layout\":\"splith\",\"orientation\":\"horizontal\","
	       "\"border\":\"none\",\"marks\":[],\"fullscreen_mode\":0,\"representation\":null,\"focus\":[],\"floating_nodes\":[],",
	       !with_nodes && o == focused_output(s) ? "true" : "false");	// (in the tree only the focused window is)
	jb_rect(j, "rect", b.x, b.y, b.width, b.height);
	if (with_nodes) {
		jb_lit(j, ",\"nodes\":[");
		bool first = true;
		struct view *v;
		wl_list_for_each(v, &s->views, link)
			if (view_listed(v) && v->output == o) {
				if (!first) jb_lit(j, ",");
				jb_con(j, v);
				first = false;
			}
		jb_lit(j, "]");
	}
	jb_lit(j, "}");
}

static void jb_tree(struct jb *j, struct server *s) {
	struct wlr_box bbox;
	wlr_output_layout_get_box(s->layout, NULL, &bbox);
	jb_put(j, "{\"id\":%u,\"type\":\"root\",\"name\":\"root\",\"focused\":false,\"layout\":\"splith\",\"orientation\":"
	       "\"horizontal\",\"border\":\"none\",\"marks\":[],\"fullscreen_mode\":0,\"focus\":[],\"floating_nodes\":[],", IPC_ROOT_ID);
	jb_rect(j, "rect", bbox.x, bbox.y, bbox.width, bbox.height);
	jb_lit(j, ",\"nodes\":[");
	bool first = true;
	struct output *all[16];
	int nall = outputs_ordered(s, all, 16);
	for (int i = 0; i < nall; i++) {
		struct output *o = all[i];
		if (!o->on) continue;
		struct wlr_box b;
		wlr_output_layout_get_box(s->layout, o->wlr_output, &b);
		jb_put(j, "%s{\"id\":%u,\"type\":\"output\",\"name\":", first ? "" : ",", IPC_ROOT_ID + 1 + 2 * output_index(o));
		jb_str(j, o->wlr_output->name);
		jb_put(j, ",\"active\":true,\"focused\":false,\"layout\":\"output\",\"border\":\"none\",\"marks\":[],"
		       "\"fullscreen_mode\":0,\"current_workspace\":\"%d\",\"focus\":[],\"floating_nodes\":[],", output_index(o) + 1);
		jb_rect(j, "rect", b.x, b.y, b.width, b.height);
		jb_lit(j, ",\"nodes\":[");
		jb_workspace(j, o, true);
		jb_lit(j, "]}");
		first = false;
	}
	jb_lit(j, "]}");
}

static void jb_input(struct jb *j, const char *ident, const char *name, const char *type, struct wlr_input_device *dev,
		     int send_events) {
	int vendor = 0, product = 0;
	sscanf(ident, "%d:%d:", &vendor, &product);
	jb_lit(j, "{\"identifier\":");
	jb_str(j, ident);
	jb_lit(j, ",\"name\":");
	jb_str(j, name);
	jb_put(j, ",\"vendor\":%d,\"product\":%d,\"type\":\"%s\"", vendor, product, type);
	if (send_events >= 0) jb_put(j, ",\"libinput\":{\"send_events\":\"%s\"}", send_events ? "enabled" : "disabled");
	jb_lit(j, "}");
}

static void jb_inputs(struct jb *j, struct server *s) {
	jb_lit(j, "[");
	bool first = true;
	struct keyboard *k;
	wl_list_for_each(k, &s->keyboards, link) {
		if (!first) jb_lit(j, ",");
		jb_input(j, k->ident, k->wlr_keyboard->base.name ? k->wlr_keyboard->base.name : "", "keyboard", NULL, -1);
		first = false;
	}
	struct device *d;
	wl_list_for_each(d, &s->devices, link) {
		if (!first) jb_lit(j, ",");
		bool touch = d->dev->type == WLR_INPUT_DEVICE_TOUCH;
		jb_input(j, d->ident, d->dev->name ? d->dev->name : "", touch ? "touch" : "pointer", d->dev, touch ? !d->disabled : 1);
		first = false;
	}
	jb_lit(j, "]");
}

/* run_command */

// "logged once": each distinct unsupported command once (the bridge is a compatibility debt: this log says what to add)
static void ipc_unsupported_log(const char *cmd) {
	static char seen[64][96];
	static int nseen;
	char key[96];
	snprintf(key, sizeof key, "%.95s", cmd);
	for (int i = 0; i < nseen; i++)
		if (!strcmp(seen[i], key)) return;
	if (nseen < 64) strcpy(seen[nseen++], key);
	say("sway IPC: not supported: %s", cmd);
}

struct criteria {
	bool any;
	unsigned con_id;
	int pid;
	bool has_con_id, has_pid;
	bool has_title, has_app_id, has_class;
	regex_t title, app_id, class;
	char title_src[256], app_id_src[256], class_src[256];	// (as written: for a rule)
};

static void criteria_free(struct criteria *c) {
	if (c->has_title) regfree(&c->title);
	if (c->has_app_id) regfree(&c->app_id);
	if (c->has_class) regfree(&c->class);
	memset(c, 0, sizeof *c);
}

static bool re_compile(regex_t *re, const char *src) {
	bool icase = !strncmp(src, "(?i)", 4);
	return regcomp(re, src + (icase ? 4 : 0), REG_EXTENDED | REG_NOSUB | (icase ? REG_ICASE : 0)) == 0;
}

// "[key=value key="value" ...]" at *p (moved past it); false: not criteria banana-wl knows
static bool criteria_parse(const char **pp, struct criteria *c, char *err, size_t errsize) {
	const char *p = *pp + 1;
	memset(c, 0, sizeof *c);
	c->any = true;
	for (;;) {
		while (*p == ' ' || *p == '\t') p++;
		if (*p == ']') { p++; break; }
		if (!*p) { snprintf(err, errsize, "unterminated criteria"); return false; }
		char key[32], val[256];
		size_t k = 0, n = 0;
		while (*p && *p != '=' && *p != ']' && *p != ' ' && k < sizeof key - 1) key[k++] = *p++;
		key[k] = 0;
		if (*p == '=') {
			p++;
			char q = (*p == '"' || *p == '\'') ? *p++ : 0;
			while (*p && (q ? *p != q : (*p != ' ' && *p != ']'))) {
				if (q && *p == '\\' && p[1] == q) p++;
				if (n < sizeof val - 1) val[n++] = *p;
				p++;
			}
			if (q && *p == q) p++;
		}
		val[n] = 0;
		if (!strcmp(key, "con_id")) c->has_con_id = true, c->con_id = strtoul(val, NULL, 10);
		else if (!strcmp(key, "pid")) c->has_pid = true, c->pid = atoi(val);
		else if (!strcmp(key, "title") && !c->has_title && re_compile(&c->title, val))
			c->has_title = true, snprintf(c->title_src, sizeof c->title_src, "%s", val);
		else if (!strcmp(key, "app_id") && !c->has_app_id && re_compile(&c->app_id, val))
			c->has_app_id = true, snprintf(c->app_id_src, sizeof c->app_id_src, "%s", val);
		else if (!strcmp(key, "class") && !c->has_class && re_compile(&c->class, val))
			c->has_class = true, snprintf(c->class_src, sizeof c->class_src, "%s", val);
		else { snprintf(err, errsize, "criteria %s=%s not supported by banana-wl", key, val); return false; }
	}
	*pp = p;
	return true;
}

static bool criteria_match(struct criteria *c, struct view *v) {
	if (!view_listed(v)) return false;
	if (c->has_con_id && v->id != c->con_id) return false;
	if (c->has_pid && view_pid(v) != c->pid) return false;
	const char *title = view_title(v) ? view_title(v) : "", *app_id = view_app_id(v) ? view_app_id(v) : "";
	if (c->has_title && regexec(&c->title, title, 0, NULL, 0)) return false;
	if (c->has_app_id && regexec(&c->app_id, app_id, 0, NULL, 0)) return false;
#if WLR_HAS_XWAYLAND
	if (c->has_class && (!v->x || regexec(&c->class, app_id, 0, NULL, 0))) return false;
#else
	if (c->has_class) return false;
#endif
	return true;
}

// a command's words, quotes taken off ("output \"DSI-1\" power on" -> output, DSI-1, power, on)
static int split_words(const char *cmd, char words[][256], int max) {
	int n = 0;
	const char *p = cmd;
	while (n < max) {
		while (*p == ' ' || *p == '\t' || *p == '\n') p++;
		if (!*p) break;
		size_t k = 0;
		while (*p && *p != ' ' && *p != '\t' && *p != '\n') {
			if (*p == '"' || *p == '\'') {
				char q = *p++;
				while (*p && *p != q) {
					if (*p == '\\' && p[1] == q) p++;
					if (k < 255) words[n][k++] = *p;
					p++;
				}
				if (*p) p++;
			} else {
				if (k < 255) words[n][k++] = *p;
				p++;
			}
		}
		words[n++][k] = 0;
	}
	return n;
}

// the end of a command at p: the next ',' or ';' (with_commas: only ';') outside quotes and brackets
static const char *command_end(const char *p, bool with_commas) {
	char q = 0;
	int depth = 0;
	for (; *p; p++) {
		if (q) { if (*p == '\\' && p[1]) p++; else if (*p == q) q = 0; continue; }
		if (*p == '"' || *p == '\'') q = *p;
		else if (*p == '[') depth++;
		else if (*p == ']' && depth) depth--;
		else if (!depth && (*p == ';' || (*p == ',' && !with_commas))) break;
	}
	return p;
}

static void spawn_exec(struct server *s, const char *cmd) {
	char *argv[] = {"/bin/sh", "-c", (char *)cmd, NULL};
	pid_t pid = spawn(argv);
	say("sway IPC: exec %s (%d)", cmd, (int)pid);
}

// the output that "move ... workspace NAME" means: workspace N is the N-th output's
static struct output *workspace_output(struct server *s, const char *name) {
	struct output *all[16];
	int n = outputs_ordered(s, all, 16), i = atoi(name);
	return i >= 1 && i <= n && all[i - 1]->on ? all[i - 1] : NULL;
}

// "move [window|container|--no-auto-back-and-forth] [to] output|workspace NAME": the output, or NULL
static struct output *move_target(struct server *s, char w[][256], int n, bool *understood) {
	int i = 1;
	*understood = false;
	while (i < n && (!strcmp(w[i], "window") || !strcmp(w[i], "container") || !strcmp(w[i], "--no-auto-back-and-forth")))
		i++;
	if (i < n && !strcmp(w[i], "to")) i++;
	if (i + 1 >= n) return NULL;
	if (!strcmp(w[i], "output")) {
		*understood = true;
		return output_named(s, w[i + 1]);
	}
	if (!strcmp(w[i], "workspace")) {
		*understood = true;
		return workspace_output(s, !strcmp(w[i + 1], "number") && i + 2 < n ? w[i + 2] : w[i + 1]);
	}
	return NULL;
}

static void view_pin(struct view *v, struct output *o) {
	snprintf(v->pin, sizeof v->pin, "%s", o->wlr_output->name);
	view_configure(v);
	if (v->xdg) view_place(v);
}

// "output NAME|* <setting value...>...": each setting to each output named; NULL or why not
static const char *ipc_output(struct server *s, char w[][256], int n, char *err, size_t errsize) {
	if (n < 3) return "output: what?";
	bool any = false;
	struct output *o;
	wl_list_for_each(o, &s->outputs, link) {
		if (strcmp(w[1], "*") && strcmp(w[1], o->wlr_output->name)) continue;
		any = true;
		for (int i = 2; i < n; i++) {
			const char *k = w[i], *v = i + 1 < n ? w[i + 1] : "";
			if (!strcmp(k, "power") || !strcmp(k, "dpms")) {
				bool on = !strcmp(v, "on") || (!strcmp(v, "toggle") && o->power_off);
				if (strcmp(v, "on") && strcmp(v, "off") && strcmp(v, "toggle")) return "power on|off|toggle";
				if (!o->on && !strcmp(w[1], "*")) { i++; continue; }	// ("*": the outputs that are on)
				if (!output_power(o, on)) return "the output refused it";
				i++;
			} else if (!strcmp(k, "scale")) {
				double sc = atof(v);
				if (sc < 0.25 || sc > 8) return "scale: 0.25 to 8";
				const char *e = (sc - o->wlr_output->scale < 1e-6 && o->wlr_output->scale - sc < 1e-6) ? NULL : output_change(o, 0, 0, 0, sc, -1);
				if (e) return e;
				i++;
			} else if (!strcmp(k, "transform")) {
				enum wl_output_transform t;
				if (!parse_transform(v, &t)) return "transform: normal, 90, 180, 270, flipped, flipped-90...";
				i++;
				if (i + 1 < n && (!strcmp(w[i + 1], "clockwise") || !strcmp(w[i + 1], "anticlockwise"))) {
					// (relative to what it is now)
					bool anti = !strcmp(w[++i], "anticlockwise");
					t = wlr_output_transform_compose(o->wlr_output->transform, anti ? wlr_output_transform_invert(t) : t);
				}
				const char *e = t == o->wlr_output->transform ? NULL : output_change(o, 0, 0, 0, 0, t);
				if (e) return e;
			} else if (!strcmp(k, "mode") || !strcmp(k, "res") || !strcmp(k, "resolution")) {
				int mw = 0, mh = 0;
				double hz = 0;
				if (sscanf(v, "%dx%d@%lf", &mw, &mh, &hz) < 2 || mw <= 0 || mh <= 0) return "mode WxH[@R]";
				const char *e = output_change(o, mw, mh, (int)(hz + 0.5), 0, -1);
				if (e) return e;
				i++;
			} else if (!strcmp(k, "pos") || !strcmp(k, "position")) {
				// (the layout is banana-wl's: the bottom output centred under the top one. Asked for where it is
				// already, fine; elsewhere, not done)
				struct wlr_box b = {0};
				if (o->on) wlr_output_layout_get_box(s->layout, o->wlr_output, &b);
				if (i + 2 >= n) return "pos X Y";
				if (atoi(w[i + 1]) != b.x || atoi(w[i + 2]) != b.y) {
					snprintf(err, errsize, "not supported by banana-wl: output %s pos %s %s (it is at %d %d)",
						 o->wlr_output->name, w[i + 1], w[i + 2], b.x, b.y);
					return err;
				}
				i += 2;
			} else if (!strcmp(k, "enable")) {
				if (!o->on) return "not supported by banana-wl: output enable (an output left off)";
			} else if (!strcmp(k, "bg") || !strcmp(k, "background")) {
				i = n;	// (no background: black)
			} else if (!strcmp(k, "allow_tearing") || !strcmp(k, "max_render_time") || !strcmp(k, "adaptive_sync") ||
				   !strcmp(k, "subpixel") || !strcmp(k, "scale_filter") || !strcmp(k, "render_bit_depth")) {
				i++;	// (tearing as the window asks, frames at the refresh: nothing to set)
			} else {
				snprintf(err, errsize, "not supported by banana-wl: output ... %s", k);
				return err;
			}
		}
	}
	if (!any) return "no such output";
	return NULL;
}

// "input ID|* events enabled|disabled | map_to_output NAME"
static const char *ipc_input(struct server *s, char w[][256], int n, char *err, size_t errsize) {
	if (n < 4) return "input: what?";
	int events = -1;
	const char *map = NULL;
	if (!strcmp(w[2], "events")) {
		if (!strcmp(w[3], "enabled")) events = 1;
		else if (!strcmp(w[3], "disabled") || !strcmp(w[3], "disabled_on_external_mouse")) events = 0;
		else return "events enabled|disabled";
	} else if (!strcmp(w[2], "map_to_output")) {
		if (strcmp(w[3], "*") && !output_named(s, w[3])) return "no such output";
		map = w[3];
	} else {
		snprintf(err, errsize, "not supported by banana-wl: input ... %s", w[2]);
		return err;
	}
	bool any = false;
	struct device *d;
	wl_list_for_each(d, &s->devices, link) {
		if (strcmp(w[1], "*") && strcmp(w[1], d->ident) && strcmp(w[1], "type:touch")) continue;
		if (d->dev->type != WLR_INPUT_DEVICE_TOUCH) { any = true; continue; }	// (a mouse: its events stay)
		any = true;
		if (events >= 0) {
			d->disabled = !events;
			say("touchscreen %s: %s (sway IPC)", d->ident, events ? "on" : "off");
		}
		if (map) {
			snprintf(d->map, sizeof d->map, "%s", strcmp(map, "*") ? map : "");
			map_touch(s, d);
		}
	}
	struct keyboard *k;
	wl_list_for_each(k, &s->keyboards, link)
		if (!strcmp(w[1], k->ident)) any = true;
	if (!any && strcmp(w[1], "*") && strncmp(w[1], "type:", 5)) {
		// (not there yet: kept for when it comes, as sway keeps an input's configuration)
		int i = 0;
		while (i < ninput_cfg && strcmp(input_cfg[i].ident, w[1])) i++;
		if (i == ninput_cfg) {
			if (ninput_cfg == MAX_INPUT_CFG) return "too many inputs configured";
			memset(&input_cfg[i], 0, sizeof input_cfg[i]);
			snprintf(input_cfg[i].ident, sizeof input_cfg[i].ident, "%s", w[1]);
			input_cfg[i].events = -1;
			ninput_cfg++;
		}
		if (events >= 0) input_cfg[i].events = events;
		if (map) snprintf(input_cfg[i].map, sizeof input_cfg[i].map, "%s", strcmp(map, "*") ? map : "");
	}
	return NULL;
}

// "for_window [criteria] commands": a "move ... output|workspace" among them becomes a rule (the control socket's:
// rules decide where windows go, those already there too); "fullscreen ..." needs nothing (every window is)
static const char *ipc_for_window(struct server *s, const char *rest, char *err, size_t errsize) {
	while (*rest == ' ' || *rest == '\t') rest++;
	struct criteria c;
	if (*rest != '[') return "for_window [criteria] command";
	if (!criteria_parse(&rest, &c, err, errsize)) return err;
	const char *e = NULL;
	int ncrit = c.has_title + c.has_app_id + c.has_class;
	if (c.has_con_id || c.has_pid || ncrit != 1) {
		e = "not supported by banana-wl: for_window with criteria other than one title, app_id or class";
		criteria_free(&c);
		return e;
	}
	const char *field_src = c.has_title ? c.title_src : c.has_app_id ? c.app_id_src : c.class_src;
	bool app_id = !c.has_title;
	for (const char *p = rest; *p && !e;) {
		const char *end = command_end(p, false);
		char cmd[512];
		snprintf(cmd, sizeof cmd, "%.*s", (int)(end - p), p);
		p = *end ? end + 1 : end;
		char w[8][256];
		int n = split_words(cmd, w, 8);
		if (n == 0 || !strcmp(w[0], "fullscreen")) continue;
		bool understood;
		struct output *o = !strcmp(w[0], "move") ? move_target(s, w, n, &understood) : NULL;
		if (!strcmp(w[0], "move") && understood && o) {
			unsigned id;
			e = rule_add(s, app_id, field_src, o->wlr_output->name, &id);
		} else if (!strcmp(w[0], "move") && understood) {
			e = "no such output";
		} else {
			snprintf(err, errsize, "not supported by banana-wl: for_window ... %.400s", cmd);
			e = err;
		}
	}
	criteria_free(&c);
	return e;
}

// one command (criteria from its ';' group, if any); NULL: done, else why not
static const char *ipc_one(struct server *s, struct criteria *crit, const char *cmd, const char *rest, char *err,
			   size_t errsize) {
	char w[12][256];
	int n = split_words(cmd, w, 12);
	if (n == 0) return NULL;
	const char *c0 = w[0];
	if (!strcmp(c0, "nop")) return NULL;
	if (!strcmp(c0, "exec") || !strcmp(c0, "exec_always")) {
		const char *p = cmd + strspn(cmd, " \t");
		p += strlen(c0);
		p += strspn(p, " \t");
		if (!strncmp(p, "--", 2) && (p[2] == ' ' || p[2] == '\t')) p += 2 + strspn(p + 2, " \t");
		if (!*p) return "exec what?";
		spawn_exec(s, p);
		return NULL;
	}
	if (!strcmp(c0, "exit")) {
		say("exit (sway IPC)");
		s->status = 0;
		wl_display_terminate(s->display);
		return NULL;
	}
	if (!strcmp(c0, "output")) return ipc_output(s, w, n, err, errsize);
	if (!strcmp(c0, "input")) return ipc_input(s, w, n, err, errsize);
	if (!strcmp(c0, "seat")) return NULL;	// (one seat; no cursor drawn; touch never moves the focus: nothing to do)
	if (!strcmp(c0, "for_window")) return ipc_for_window(s, rest, err, errsize);
	if (!strcmp(c0, "focus") && n >= 2 && !strcmp(w[1], "output")) return NULL;	// (new windows open on the top output)
	// the window commands: the windows the criteria match, else the focused one
	struct view *vs[64];
	int nv = 0;
	struct view *v;
	if (crit && crit->any) {
		wl_list_for_each(v, &s->views, link)
			if (nv < 64 && criteria_match(crit, v)) vs[nv++] = v;
	} else if (s->focused && view_listed(s->focused)) {
		vs[nv++] = s->focused;
	}
	if (!strcmp(c0, "fullscreen")) return NULL;	// (always full screen)
	if (!strcmp(c0, "focus") && n == 1) {
		if (!nv) return "no window matches";
		for (int i = nv - 1; i >= 0; i--) {	// (the first match ends focused and on top)
			view_raise(vs[i]);
			focus_view(vs[i]);
		}
		return NULL;
	}
	if (!strcmp(c0, "move")) {
		bool understood;
		struct output *o = move_target(s, w, n, &understood);
		if (understood) {
			if (!o) return "no such output";
			if (!nv) return "no window matches";
			for (int i = 0; i < nv; i++) view_pin(vs[i], o);
			return NULL;
		}
	}
	snprintf(err, errsize, "not supported by banana-wl: %s", cmd + strspn(cmd, " \t"));
	return err;
}

static void ipc_run_command(struct server *s, const char *payload, struct jb *j) {
	jb_lit(j, "[");
	bool first = true;
	const char *p = payload;
	struct criteria crit = {0};
	bool group_start = true;
	while (*p) {
		p += strspn(p, " \t\n");
		if (!*p) break;
		char err[512] = "";
		const char *e = NULL;
		if (group_start) {
			criteria_free(&crit);
			if (*p == '[' && !criteria_parse(&p, &crit, err, sizeof err)) e = err;
			p += strspn(p, " \t\n");
			group_start = false;
		}
		bool fw = !strncmp(p, "for_window", 10) && (p[10] == ' ' || p[10] == '\t');
		const char *end = command_end(p, fw);
		char cmd[1024];
		snprintf(cmd, sizeof cmd, "%.*s", (int)(end - p), p);
		if (!e) e = ipc_one(s, &crit, cmd, fw ? cmd + 10 : "", err, sizeof err);
		if (e && !strncmp(e, "not supported", 13)) ipc_unsupported_log(cmd);
		if (!first) jb_lit(j, ",");
		first = false;
		if (!e) {
			jb_lit(j, "{\"success\":true}");
		} else {
			jb_lit(j, "{\"success\":false,\"parse_error\":false,\"error\":");
			jb_str(j, e);
			jb_lit(j, "}");
		}
		if (*end == ';') group_start = true;
		p = *end ? end + 1 : end;
	}
	criteria_free(&crit);
	if (first) jb_lit(j, "{\"success\":true}");
	jb_lit(j, "]");
}

/* the socket */

static void ipc_close(struct ipc_client *c) {
	wl_event_source_remove(c->source);
	close(c->fd);
	wl_list_remove(&c->link);
	free(c->buf);
	free(c);
}

static void ipc_send(struct ipc_client *c, uint32_t type, const char *payload, size_t len) {
	if (c->dead) return;
	char head[14];
	uint32_t l = len;
	memcpy(head, "i3-ipc", 6);
	memcpy(head + 6, &l, 4);
	memcpy(head + 10, &type, 4);
	struct iovec iov[2] = {{head, 14}, {(void *)payload, len}};
	struct msghdr m = {.msg_iov = iov, .msg_iovlen = 2};
	// (a reader that doesn't keep up, a subscriber that went away, is closed rather than waited for)
	if (sendmsg(c->fd, &m, MSG_NOSIGNAL | MSG_DONTWAIT) != (ssize_t)(14 + len)) {
		c->dead = true;
		if (c != ipc_busy) ipc_close(c);
	}
}

static void ipc_event(struct server *s, int ev, struct jb *j) {
	struct ipc_client *c, *tmp;
	wl_list_for_each_safe(c, tmp, &s->ipc_clients, link)
		if (c->events & (1u << ev)) ipc_send(c, IPC_EVENT | ev, j->s ? j->s : "", j->len);
}

// the control socket's events, as sway's: output (any change), window (new, close, focus)
static void ipc_ctl_event(struct server *s, const char *line) {
	struct jb j = {0};
	unsigned id = 0;
	if (!strncmp(line, "output-", 7)) {
		jb_lit(&j, "{\"change\":\"unspecified\"}");
		ipc_event(s, EV_OUTPUT, &j);
	} else if (sscanf(line, "window-mapped %u", &id) == 1 || sscanf(line, "window-unmapped %u", &id) == 1 ||
		   sscanf(line, "focus %u", &id) == 1) {
		struct view *v, *found = NULL;
		wl_list_for_each(v, &s->views, link)
			if (v->id == id) found = v;
		if (found && found->output) {
			jb_put(&j, "{\"change\":\"%s\",\"container\":", line[0] == 'f' ? "focus" : line[7] == 'm' ? "new" : "close");
			bool mapped = found->mapped;
			found->mapped = true;	// (an unmapping one described as it was)
			jb_con(&j, found);
			found->mapped = mapped;
			jb_lit(&j, "}");
			ipc_event(s, EV_WINDOW, &j);
		}
	}
	free(j.s);
}

// SUBSCRIBE's payload, a JSON array of event names: all of them known, or none subscribed (as sway)
static bool ipc_subscribe(struct ipc_client *c, const char *payload) {
	static const struct { const char *name; int ev; } known[] = {
		{"workspace", EV_WORKSPACE}, {"output", EV_OUTPUT}, {"window", EV_WINDOW}, {"shutdown", EV_SHUTDOWN}};
	uint32_t want = 0;
	const char *p = strchr(payload, '[');
	if (!p) return false;
	while ((p = strchr(p, '"'))) {
		const char *e = strchr(p + 1, '"');
		if (!e) return false;
		bool ok = false;
		for (size_t i = 0; i < sizeof known / sizeof *known; i++)
			if ((size_t)(e - p - 1) == strlen(known[i].name) && !strncmp(p + 1, known[i].name, e - p - 1)) {
				want |= 1u << known[i].ev;
				ok = true;
			}
		if (!ok) {
			char ev[64];
			snprintf(ev, sizeof ev, "subscribe %.*s", (int)(e - p - 1 < 40 ? e - p - 1 : 40), p + 1);
			ipc_unsupported_log(ev);
			return false;
		}
		p = e + 1;
	}
	c->events |= want;
	return true;
}

static void ipc_message(struct ipc_client *c, uint32_t type, const char *payload) {
	struct server *s = c->server;
	struct jb j = {0};
	bool first = true;
	switch (type) {
	case IPC_COMMAND:
		ipc_run_command(s, payload, &j);
		break;
	case IPC_OUTPUTS: {
		jb_lit(&j, "[");
		struct output *all[16];
		int nall = outputs_ordered(s, all, 16);
		for (int i = 0; i < nall; i++) {
			if (!first) jb_lit(&j, ",");
			jb_output(&j, all[i]);
			first = false;
		}
		jb_lit(&j, "]");
		break;
	}
	case IPC_WORKSPACES: {
		jb_lit(&j, "[");
		struct output *all[16];
		int nall = outputs_ordered(s, all, 16);
		for (int i = 0; i < nall; i++) {
			if (!all[i]->on) continue;
			if (!first) jb_lit(&j, ",");
			jb_workspace(&j, all[i], false);
			first = false;
		}
		jb_lit(&j, "]");
		break;
	}
	case IPC_TREE:
		jb_tree(&j, s);
		break;
	case IPC_INPUTS:
		jb_inputs(&j, s);
		break;
	case IPC_SEATS:
		jb_put(&j, "[{\"name\":\"seat0\",\"capabilities\":%u,\"focus\":%u,\"devices\":", s->seat->capabilities,
		       s->focused && s->focused->mapped ? s->focused->id : 0);
		jb_inputs(&j, s);
		jb_lit(&j, "}]");
		break;
	case IPC_VERSION:
		jb_lit(&j, "{\"human_readable\":\"banana-wl (sway IPC bridge)\",\"variant\":\"banana-wl\",\"major\":1,"
		       "\"minor\":11,\"patch\":0,\"loaded_config_file_name\":\"\"}");
		break;
	case IPC_SUBSCRIBE: {
		bool ok = ipc_subscribe(c, payload);
		jb_put(&j, "{\"success\":%s}", ok ? "true" : "false");
		break;
	}
	case IPC_MARKS: case IPC_BAR_CONFIG:
		jb_lit(&j, "[]");
		break;
	case IPC_BINDING_MODES:
		jb_lit(&j, "[\"default\"]");
		break;
	case IPC_BINDING_STATE:
		jb_lit(&j, "{\"name\":\"default\"}");
		break;
	case IPC_CONFIG:
		jb_lit(&j, "{\"config\":\"\"}");
		break;
	case IPC_TICK:
		jb_lit(&j, "{\"success\":true}");
		break;
	default: {
		char what[32];
		snprintf(what, sizeof what, "message type %u", type);
		ipc_unsupported_log(what);
		jb_lit(&j, "{\"success\":false,\"error\":\"not supported by banana-wl\"}");
	}
	}
	if (j.oom) {
		free(j.s);
		j = (struct jb){0};
		jb_lit(&j, "{\"success\":false,\"error\":\"too big\"}");
	}
	ipc_send(c, type, j.s ? j.s : "", j.len);
	free(j.s);
}

static int ipc_readable(int fd, uint32_t mask, void *data) {
	struct ipc_client *c = data;
	if (!c->buf && !(c->buf = malloc(IPC_MAX + 15))) { ipc_close(c); return 0; }
	ssize_t n = read(fd, c->buf + c->len, IPC_MAX + 14 - c->len);
	if (n < 0 && (errno == EAGAIN || errno == EINTR)) return 0;
	if (n <= 0) { ipc_close(c); return 0; }
	c->len += n;
	ipc_busy = c;
	while (!c->dead && c->len >= 14) {
		uint32_t len, type;
		memcpy(&len, c->buf + 6, 4);
		memcpy(&type, c->buf + 10, 4);
		if (memcmp(c->buf, "i3-ipc", 6) || len > IPC_MAX) { c->dead = true; break; }	// (not i3's IPC, or too big)
		if (c->len < 14 + (size_t)len) break;
		char save = c->buf[14 + len];
		c->buf[14 + len] = 0;	// (the payload as a string)
		ipc_message(c, type, c->buf + 14);
		c->buf[14 + len] = save;
		memmove(c->buf, c->buf + 14 + len, c->len - 14 - len);
		c->len -= 14 + len;
	}
	ipc_busy = NULL;
	if (c->dead) ipc_close(c);
	return 0;
}

static int ipc_accept(int fd, uint32_t mask, void *data) {
	struct server *s = data;
	int cfd = accept4(fd, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
	if (cfd < 0) return 0;
	struct ipc_client *c = calloc(1, sizeof *c);
	if (!c) { close(cfd); return 0; }
	c->server = s;
	c->fd = cfd;
	c->source = wl_event_loop_add_fd(s->loop, cfd, WL_EVENT_READABLE, ipc_readable, c);
	if (!c->source) { close(cfd); free(c); return 0; }
	wl_list_insert(&s->ipc_clients, &c->link);
	return 0;
}

static void ipc_listen(struct server *s) {
	int fd = unix_listen("sway IPC", opt.sway_ipc);
	if (fd < 0) return;	// (not fatal: ROCKNIX's scripts then find no sway, as with none running)
	s->ipc_source = wl_event_loop_add_fd(s->loop, fd, WL_EVENT_READABLE, ipc_accept, s);
	s->ipc_fd = fd;
	snprintf(s->ipc_path, sizeof s->ipc_path, "%s", opt.sway_ipc);
	setenv("SWAYSOCK", opt.sway_ipc, 1);	// (the programs it starts, exec's: as under sway)
	say("sway IPC on %s", opt.sway_ipc);
}

static void ipc_shutdown(struct server *s) {
	struct jb j = {0};
	jb_lit(&j, "{\"change\":\"exit\"}");
	ipc_event(s, EV_SHUTDOWN, &j);
	free(j.s);
	struct ipc_client *c, *tmp;
	wl_list_for_each_safe(c, tmp, &s->ipc_clients, link)
		ipc_close(c);
	if (s->ipc_fd >= 0) {
		wl_event_source_remove(s->ipc_source);
		close(s->ipc_fd);
		unlink(s->ipc_path);
		s->ipc_fd = -1;
	}
}

/* ---- readiness: systemd's notify socket (Type=notify, without libsystemd), and --ready-fd ---- */
static void notify_ready(const char *display_name) {
	const char *ns = getenv("NOTIFY_SOCKET");
	if (ns && (ns[0] == '/' || ns[0] == '@') && strlen(ns) < sizeof(((struct sockaddr_un *)0)->sun_path)) {
		struct sockaddr_un a = {.sun_family = AF_UNIX};
		strcpy(a.sun_path, ns);
		if (a.sun_path[0] == '@') a.sun_path[0] = 0;	// (an abstract socket)
		int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
		char msg[160];
		int n = snprintf(msg, sizeof msg, "READY=1\nSTATUS=on %s\nMAINPID=%d", display_name, (int)getpid());
		if (fd >= 0) {
			socklen_t alen = offsetof(struct sockaddr_un, sun_path) + strlen(ns);
			if (sendto(fd, msg, n, MSG_NOSIGNAL, (struct sockaddr *)&a, alen) < 0)
				say("NOTIFY_SOCKET %s: %s", ns, strerror(errno));
			close(fd);
		}
	}
	unsetenv("NOTIFY_SOCKET");	// (not the clients')
	if (opt.ready_fd >= 0) {
		dprintf(opt.ready_fd, "%s\n", display_name);
		close(opt.ready_fd);
		opt.ready_fd = -1;
	}
}

/* ---- the command line ---- */
static void usage(FILE *f) {
	fputs("usage: banana-wl [--top NAME] [--bottom NAME] [--keep-bottom] [--rotate-top T] [--rotate-bottom T]\n"
	      "                 [--touch-top ID] [--touch-bottom ID] [--keyboard[=CMD]] [--x11] [--two-screens]\n"
	      "                 [--mode NAME=WxH] [--no-tearing] [--socket NAME] [--ready-fd N] [--ctl PATH]\n"
	      "                 [--ignore-input ID] [--log FILE] [--sway-ipc PATH] [-d] --\n"
	      "                 <command> [arguments...]\n"
	      "       banana-wl --session [--touch-focus] [the options above] [-- <command> [arguments...]]\n"
	      "       banana-wl ctl <request...>\n", f);
}

static int parse_args(int argc, char **argv) {
	enum { O_TOP = 256, O_BOTTOM, O_KEEP, O_RT, O_RB, O_TT, O_TB, O_KBD, O_X11, O_TWO, O_MODE, O_NOTEAR,
	       O_SESSION, O_SOCKET, O_READY, O_CTL, O_TFOCUS, O_IGNORE, O_LOG, O_SWAYIPC };
	static const struct option longopts[] = {
		{"top", required_argument, 0, O_TOP}, {"bottom", required_argument, 0, O_BOTTOM},
		{"keep-bottom", no_argument, 0, O_KEEP}, {"rotate-top", required_argument, 0, O_RT},
		{"rotate-bottom", required_argument, 0, O_RB}, {"touch-top", required_argument, 0, O_TT},
		{"touch-bottom", required_argument, 0, O_TB}, {"keyboard", optional_argument, 0, O_KBD},
		{"x11", no_argument, 0, O_X11}, {"two-screens", no_argument, 0, O_TWO}, {"mode", required_argument, 0, O_MODE},
		{"no-tearing", no_argument, 0, O_NOTEAR}, {"debug", no_argument, 0, 'd'}, {"help", no_argument, 0, 'h'},
		{"session", no_argument, 0, O_SESSION}, {"socket", required_argument, 0, O_SOCKET},
		{"ready-fd", required_argument, 0, O_READY}, {"ctl", required_argument, 0, O_CTL},
		{"touch-focus", no_argument, 0, O_TFOCUS}, {"ignore-input", required_argument, 0, O_IGNORE},
		{"log", required_argument, 0, O_LOG}, {"sway-ipc", required_argument, 0, O_SWAYIPC}, {0, 0, 0, 0}};
	int c;
	while ((c = getopt_long(argc, argv, "+dh", longopts, NULL)) != -1) {
		switch (c) {
		case O_TOP: opt.top = optarg; break;
		case O_BOTTOM: opt.bottom = optarg; break;
		case O_KEEP: opt.keep_bottom = true; break;
		case O_RT:
			if (!parse_transform(optarg, &opt.rotate_top)) { fprintf(stderr, "banana-wl: no such turn: %s\n", optarg); return -1; }
			opt.rotate_top_set = true;
			break;
		case O_RB:
			if (!parse_transform(optarg, &opt.rotate_bottom)) { fprintf(stderr, "banana-wl: no such turn: %s\n", optarg); return -1; }
			opt.rotate_bottom_set = true;
			break;
		case O_TT: opt.touch_top = optarg; break;
		case O_TB: opt.touch_bottom = optarg; break;
		case O_KBD: opt.keyboard = optarg ? optarg : "wvkbd-mobintl -L 300"; break;
		case O_X11: opt.x11 = true; break;
		case O_TWO: opt.two_screens = true; break;
		case O_MODE: {
			const char *eq = strchr(optarg, '=');
			int w, h;
			if (!eq || eq - optarg >= 32 || opt.nmodes >= MAX_MODES || sscanf(eq + 1, "%dx%d", &w, &h) != 2 || w <= 0 || h <= 0) {
				fprintf(stderr, "banana-wl: --mode NAME=WxH: %s\n", optarg);
				return -1;
			}
			memcpy(opt.modes[opt.nmodes].name, optarg, eq - optarg);
			opt.modes[opt.nmodes].name[eq - optarg] = 0;
			opt.modes[opt.nmodes].w = w;
			opt.modes[opt.nmodes].h = h;
			opt.nmodes++;
			break;
		}
		case O_NOTEAR: opt.no_tearing = true; break;
		case O_SESSION: opt.session = true; break;
		case O_SOCKET: opt.socket = optarg; break;
		case O_READY:
			opt.ready_fd = atoi(optarg);
			if (opt.ready_fd < 0 || fcntl(opt.ready_fd, F_SETFD, FD_CLOEXEC) < 0) {
				fprintf(stderr, "banana-wl: --ready-fd %s: not an open fd\n", optarg);
				return -1;
			}
			break;
		case O_CTL: opt.ctl = optarg; break;
		case O_TFOCUS: opt.touch_focus = true; break;
		case O_IGNORE:
			if (opt.nignore >= MAX_IGNORE) { fprintf(stderr, "banana-wl: too many --ignore-input\n"); return -1; }
			opt.ignore[opt.nignore++] = optarg;
			break;
		case O_LOG: opt.log = optarg; break;
		case O_SWAYIPC: opt.sway_ipc = optarg; break;
		case 'd': opt.debug = true; break;
		case 'h': usage(stdout); exit(0);
		default: usage(stderr); return -1;
		}
	}
	if (optind >= argc) {
		if (!opt.session) { usage(stderr); return -1; }
		return 0;	// (session mode: no program)
	}
	opt.argv = argv + optind;
	return 0;
}

// the compositor didn't come up (before any of its listeners are on wlroots' objects): what there is undone, 125
static int no_start(struct server *s, struct wl_event_source **sigs, size_t nsigs, const char *why) {
	say("%s: the compositor didn't come up", why);
	if (s->allocator) wlr_allocator_destroy(s->allocator);
	if (s->renderer) wlr_renderer_destroy(s->renderer);
	if (s->backend) wlr_backend_destroy(s->backend);
	for (size_t i = 0; i < nsigs; i++)
		if (sigs[i]) wl_event_source_remove(sigs[i]);
	wl_display_destroy(s->display);
	return EXIT_NO_START;
}

// what this binary was built with (tools/rocknix-sideload.sh reads the ROCKNIX line out of an aarch64 build)
static const char build_info[] = "banana-wl 0.2: wlroots " WLR_VERSION_STR
#ifdef BANANA_WLR_PLANE_ROTATION
	", built against ROCKNIX's wlroots (plane rotation)"
#endif
#ifdef BANANA_WL_PACING
	", frame pacing (fifo-v1, commit-timing-v1)"
#endif
	", sway IPC bridge";

int main(int argc, char **argv) {
	if (argc > 1 && !strcmp(argv[1], "ctl")) return ctl_main(argc, argv);
	if (argc > 1 && !strcmp(argv[1], "--version")) { puts(build_info); return 0; }
	if (parse_args(argc, argv) < 0) return 2;
	if (opt.log && !freopen(opt.log, "a", stderr)) return EXIT_NO_START;
	setvbuf(stderr, NULL, _IOLBF, 0);
	wlr_log_init(opt.debug ? WLR_DEBUG : WLR_ERROR, wlr_log_cb);
	if (opt.session) say("%s", build_info);
	// the menu's DRM lease (banana-leaseshim.so hands it to us when we open the display device) is ours alone: not
	// passed on to the program, the keyboard or Xwayland, which would hold a DRM master of both panels
	const char *lease_fd = getenv("BANANA_DRM_LEASE_FD");
	if (lease_fd && atoi(lease_fd) > 2) fcntl(atoi(lease_fd), F_SETFD, FD_CLOEXEC);

	struct server s = {.ctl_fd = -1, .ipc_fd = -1};
	wl_list_init(&s.outputs);
	wl_list_init(&s.views);
	wl_list_init(&s.layers);
	wl_list_init(&s.devices);
	wl_list_init(&s.rules);
	wl_list_init(&s.ctl_clients);
	wl_list_init(&s.keyboards);
	wl_list_init(&s.ipc_clients);
	s.display = wl_display_create();
	// (a client the Thor button froze doesn't read its socket for minutes: room for what queues up meanwhile, rather
	// than libwayland's 4 KiB default and a disconnect)
	wl_display_set_default_max_buffer_size(s.display, 1 << 20);
	s.loop = wl_display_get_event_loop(s.display);
	// (signals first: a Quit that comes while the compositor comes up is seen)
	struct wl_event_source *sigs[] = {
		wl_event_loop_add_signal(s.loop, SIGCHLD, on_sigchld, &s),
		wl_event_loop_add_signal(s.loop, SIGTERM, on_quit, &s),
		wl_event_loop_add_signal(s.loop, SIGINT, on_quit, &s),
		wl_event_loop_add_signal(s.loop, SIGHUP, on_quit, &s),
	};
	const size_t nsigs = sizeof sigs / sizeof *sigs;
	// the launcher (run-wayland) killed outright, SIGKILL or the OOM killer: a Quit, not a compositor and a program
	// left holding the panels. (Only when it is the parent: setsid(1) forks when its caller leads a process group)
	const char *par = getenv("BANANA_WL_PARENT");
	if (par && atoi(par) > 1) {
		pid_t ppid = atoi(par);
		prctl(PR_SET_PDEATHSIG, SIGTERM);
		if (getppid() != ppid) {
			if (kill(ppid, 0) < 0 && errno == ESRCH) kill(getpid(), SIGTERM);	// (gone already: on_quit)
			else say("the launcher (%d) isn't the parent: not watched", (int)ppid);
		}
	}
	unsetenv("BANANA_WL_PARENT");

	s.backend = wlr_backend_autocreate(s.loop, &s.session);
	if (!s.backend) return no_start(&s, sigs, nsigs, "no backend (the display, or the seat: LIBSEAT_BACKEND)");
	s.renderer = wlr_renderer_autocreate(s.backend);
	if (!s.renderer) return no_start(&s, sigs, nsigs, "no renderer");
	wlr_renderer_init_wl_shm(s.renderer, s.display);
	// GPU clients' buffers as they are (dma-bufs), with feedback that steers them to a format the display can scan out
	if (wlr_renderer_get_texture_formats(s.renderer, WLR_BUFFER_CAP_DMABUF)) {
		wlr_drm_create(s.display, s.renderer);
		struct wlr_linux_dmabuf_v1 *dmabuf = wlr_linux_dmabuf_v1_create_with_renderer(s.display, 5, s.renderer);
		s.scene = wlr_scene_create();
		if (dmabuf) wlr_scene_set_linux_dmabuf_v1(s.scene, dmabuf);
	}
	if (!s.scene) s.scene = wlr_scene_create();
	int drm_fd = wlr_renderer_get_drm_fd(s.renderer);
	if (drm_fd >= 0 && s.renderer->features.timeline && s.backend->features.timeline)
		wlr_linux_drm_syncobj_manager_v1_create(s.display, 1, drm_fd);
	s.allocator = wlr_allocator_autocreate(s.backend, s.renderer);
	if (!s.allocator) {
		if (s.scene) wlr_scene_node_destroy(&s.scene->tree.node);
		return no_start(&s, sigs, nsigs, "no allocator");
	}

	s.compositor = wlr_compositor_create(s.display, 6, s.renderer);
	wlr_subcompositor_create(s.display);
	wlr_data_device_manager_create(s.display);
	wlr_primary_selection_v1_device_manager_create(s.display);
	wlr_viewporter_create(s.display);
	wlr_single_pixel_buffer_manager_v1_create(s.display);
	wlr_fractional_scale_manager_v1_create(s.display, 1);
	wlr_presentation_create(s.display, s.backend, 2);
	wlr_idle_inhibit_v1_create(s.display);
	s.tearing = wlr_tearing_control_manager_v1_create(s.display, 1);
	s.content_type = wlr_content_type_manager_v1_create(s.display, 1);
#ifdef BANANA_WL_PACING
	// (FIFO presentation paced by the refresh, and content shown at a time: Mesa's Vulkan WSI uses both when offered)
	s.pacing = pacing_create(s.display);
#endif

	if (opt.session) {
		// (grim: the quick menu's picture of what is under it, ROCKNIX's screenshot hotkey)
		wlr_screencopy_manager_v1_create(s.display);
		wlr_ext_image_copy_capture_manager_v1_create(s.display, 1);
		wlr_ext_output_image_capture_source_manager_v1_create(s.display, 1);
	}
	s.layout = wlr_output_layout_create(s.display);
	wlr_xdg_output_manager_v1_create(s.display, s.layout);
	s.scene_layout = wlr_scene_attach_output_layout(s.scene, s.layout);
	s.layer_trees[ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND] = wlr_scene_tree_create(&s.scene->tree);
	s.layer_trees[ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM] = wlr_scene_tree_create(&s.scene->tree);
	s.view_tree = wlr_scene_tree_create(&s.scene->tree);
	s.layer_trees[ZWLR_LAYER_SHELL_V1_LAYER_TOP] = wlr_scene_tree_create(&s.scene->tree);
	s.layer_trees[ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY] = wlr_scene_tree_create(&s.scene->tree);

	s.new_output.notify = new_output;
	wl_signal_add(&s.backend->events.new_output, &s.new_output);

	s.xdg_shell = wlr_xdg_shell_create(s.display, 6);
	s.new_xdg_toplevel.notify = new_xdg_toplevel;
	wl_signal_add(&s.xdg_shell->events.new_toplevel, &s.new_xdg_toplevel);
	s.new_xdg_popup.notify = new_xdg_popup;
	wl_signal_add(&s.xdg_shell->events.new_popup, &s.new_xdg_popup);
	s.deco = wlr_xdg_decoration_manager_v1_create(s.display);
	s.new_deco.notify = new_deco;
	wl_signal_add(&s.deco->events.new_toplevel_decoration, &s.new_deco);
	// (older Qt and GTK ask with KDE's protocol: also "server side", also none drawn)
	wlr_server_decoration_manager_set_default_mode(wlr_server_decoration_manager_create(s.display),
						       WLR_SERVER_DECORATION_MANAGER_MODE_SERVER);
	s.layer_shell = wlr_layer_shell_v1_create(s.display, 4);
	s.new_layer_surface.notify = new_layer_surface;
	wl_signal_add(&s.layer_shell->events.new_surface, &s.new_layer_surface);

	s.seat = wlr_seat_create(s.display, "seat0");
	seat_kb_init(&s);
	s.vkbd = wlr_virtual_keyboard_manager_v1_create(s.display);
	s.new_vkbd.notify = new_virtual_keyboard;
	wl_signal_add(&s.vkbd->events.new_virtual_keyboard, &s.new_vkbd);
	s.cursor = wlr_cursor_create();
	wlr_cursor_attach_output_layout(s.cursor, s.layout);
	s.cursor_motion.notify = cursor_motion;
	wl_signal_add(&s.cursor->events.motion, &s.cursor_motion);
	s.cursor_motion_absolute.notify = cursor_motion_absolute;
	wl_signal_add(&s.cursor->events.motion_absolute, &s.cursor_motion_absolute);
	s.cursor_button.notify = cursor_button;
	wl_signal_add(&s.cursor->events.button, &s.cursor_button);
	s.cursor_axis.notify = cursor_axis;
	wl_signal_add(&s.cursor->events.axis, &s.cursor_axis);
	s.cursor_frame.notify = cursor_frame;
	wl_signal_add(&s.cursor->events.frame, &s.cursor_frame);
	s.touch_down.notify = touch_down;
	wl_signal_add(&s.cursor->events.touch_down, &s.touch_down);
	s.touch_up.notify = touch_up;
	wl_signal_add(&s.cursor->events.touch_up, &s.touch_up);
	s.touch_motion.notify = touch_motion;
	wl_signal_add(&s.cursor->events.touch_motion, &s.touch_motion);
	s.touch_cancel.notify = touch_cancel;
	wl_signal_add(&s.cursor->events.touch_cancel, &s.touch_cancel);
	s.touch_frame.notify = touch_frame;
	wl_signal_add(&s.cursor->events.touch_frame, &s.touch_frame);
	s.new_input.notify = new_input;
	wl_signal_add(&s.backend->events.new_input, &s.new_input);
	seat_keyboard(&s);

	// (from here on a start that fails ends through the shutdown below, with status 125)
	struct output *o;
	const char *socket = opt.socket ? (wl_display_add_socket(s.display, opt.socket) == 0 ? opt.socket : NULL)
					: wl_display_add_socket_auto(s.display);
	if (!socket) {
		say("no Wayland socket %s (XDG_RUNTIME_DIR? in use?): the compositor didn't come up", opt.socket ? opt.socket : "");
		s.status = EXIT_NO_START;
		goto shutdown;
	}
	if (!ctl_listen(&s) && opt.session) {
		say("no control socket: the compositor didn't come up");
		s.status = EXIT_NO_START;
		goto shutdown;
	}
	if (opt.sway_ipc) ipc_listen(&s);
	if (!wlr_backend_start(s.backend)) {
		say("the backend didn't start: the compositor didn't come up");
		s.status = EXIT_NO_START;
		goto shutdown;
	}
	// the outputs the backend found, set up with their roles known
	s.started = true;
	assign_roles(&s);
	// (the top one first: it is at 0,0 of the layout, the bottom one beside it (session mode: under it), any other after)
	if (s.top) output_setup(s.top);
	if (s.bottom) output_setup(s.bottom);
	wl_list_for_each(o, &s.outputs, link)
		if (o != s.top && o != s.bottom) output_setup(o);
	remap_touch(&s);
	bool any_on = false;
	wl_list_for_each(o, &s.outputs, link)
		any_on |= o->on;
	if (!any_on && !opt.session) {
		say("no output could be turned on: the compositor didn't come up");
		s.status = EXIT_NO_START;
		goto shutdown;
	}
	say("on %s%s: top %s, bottom %s%s%s", socket, opt.session ? " (session)" : "",
	    s.top ? s.top->wlr_output->name : "(none)", s.bottom ? s.bottom->wlr_output->name : "(none)",
	    opt.keep_bottom ? " (off)" : "", opt.two_screens ? ", a window for each screen" : "");

	setenv("WAYLAND_DISPLAY", socket, 1);
	unsetenv("DISPLAY");
	s.xwayland_waiting = true;
	if (opt.x11) {
#if WLR_HAS_XWAYLAND
		// (session mode: started when an X client first connects)
		s.xwayland = wlr_xwayland_create(s.display, s.compositor, opt.session);
		if (s.xwayland) {
			setenv("DISPLAY", s.xwayland->display_name, 1);
			s.xw_ready.notify = xw_ready;
			wl_signal_add(&s.xwayland->events.ready, &s.xw_ready);
			s.xw_new_surface.notify = xw_new_surface;
			wl_signal_add(&s.xwayland->events.new_surface, &s.xw_new_surface);
			if (!opt.session) {
				s.xwayland_timer = wl_event_loop_add_timer(s.loop, xwayland_timeout, &s);
				wl_event_source_timer_update(s.xwayland_timer, 10000);
			}
		} else {
			say("Xwayland didn't start: the program is started without it");
		}
#else
		say("--x11: this wlroots has no Xwayland; the program is started without it");
#endif
	}
	// (from inside the event loop, which is running by then: a Quit can end it)
#if WLR_HAS_XWAYLAND
	if (!s.xwayland || opt.session)
#endif
		wl_event_loop_add_idle(s.loop, spawn_idle, &s);
	notify_ready(socket);

	wl_display_run(s.display);

shutdown:
	// the program is gone (or never came): the keyboard and the clients with it, then everything in the order it
	// depends on (our listeners first: wlroots checks that none is left on what it destroys)
	if (s.helper > 0) kill(-s.helper, SIGTERM);
	if (s.child > 0) say("ending with the program still running (%d)", (int)s.child);
	// what the program left behind in its process group (a launcher script's background helpers, wineserver): told
	// to end too, rather than left running without a display
	if (s.child_group > 0 && kill(-s.child_group, SIGTERM) == 0 && s.child <= 0)
		say("what the program left running was sent SIGTERM");
	ipc_shutdown(&s);
	ctl_shutdown(&s);
#if WLR_HAS_XWAYLAND
	if (s.xwayland) {
		wl_list_remove(&s.xw_ready.link);
		wl_list_remove(&s.xw_new_surface.link);
		wlr_xwayland_destroy(s.xwayland);
	}
#endif
	wl_display_destroy_clients(s.display);
	struct wl_listener *ls[] = {&s.new_output, &s.new_input, &s.new_xdg_toplevel, &s.new_xdg_popup, &s.new_layer_surface,
		&s.new_vkbd, &s.new_deco, &s.cursor_motion, &s.cursor_motion_absolute, &s.cursor_button, &s.cursor_axis,
		&s.cursor_frame, &s.touch_down, &s.touch_up, &s.touch_motion, &s.touch_cancel, &s.touch_frame};
	for (size_t i = 0; i < sizeof ls / sizeof *ls; i++)
		wl_list_remove(&ls[i]->link);
	struct output *otmp;
	wl_list_for_each_safe(o, otmp, &s.outputs, link) {
		wl_list_remove(&o->frame.link);
		wl_list_remove(&o->request_state.link);
		wl_list_remove(&o->destroy.link);
		free(o);
	}
	struct device *d, *dtmp;
	wl_list_for_each_safe(d, dtmp, &s.devices, link) {
		wl_list_remove(&d->destroy.link);
		free(d);
	}
	wlr_scene_node_destroy(&s.scene->tree.node);
	wlr_cursor_destroy(s.cursor);
	wlr_allocator_destroy(s.allocator);
	wlr_renderer_destroy(s.renderer);
	wlr_backend_destroy(s.backend);
	wlr_keyboard_finish(&s.seat_kb);	// (after the devices: the seat's keyboard falls back to it as they go)
	for (size_t i = 0; i < nsigs; i++)
		if (sigs[i]) wl_event_source_remove(sigs[i]);
	wl_display_destroy(s.display);
	return s.status;
}
