/*
 * padmap: the built-in pad's remap layer (PROTOCOL.md "PAD REMAP"). Pure: input_event frames in, events out through
 * a callback, no file descriptors, so the whole transform runs on a PC (tests/padmap-test.c). The device side
 * (grab the pad, create the virtual pad and mouse with uinput) is pad.c.
 *
 * What it does to the pad, each optional, all off by default:
 *   - a radial dead zone and an outer saturation radius on both sticks (the kernel's calibration is per axis, so on
 *     the Thor's not-quite-round gate the diagonals stop short of full scale; a radius fixes that, as AYN's own ROM
 *     did in userspace), and a response curve (exponent)
 *   - each stick axis inverted on its own
 *   - the D-pad and the left stick swapped (either way), or the D-pad driving the left stick
 *   - A/B and X/Y swapped (Nintendo positions in software, for a game that reads button codes)
 *   - any key to any key, or to nothing
 *   - Home only after a hold (stock's "prevent accidental Home press")
 *   - mouse mode: a key combination toggles it; the right stick moves a pointer, R1 and L1 click
 */
#ifndef HYPNOS_PADMAP_H
#define HYPNOS_PADMAP_H

#include <linux/input.h>
#include <stddef.h>

#define PADMAP_MAX_REMAP 32
#define PADMAP_MAX_COMBO 4

enum { PADMAP_PAD = 0, PADMAP_MOUSE = 1 };
enum { PADMAP_DPAD_NONE = 0, PADMAP_DPAD_SWAP, PADMAP_DPAD_TO_STICK, PADMAP_STICK_TO_DPAD };

struct padmap_cfg {
    int deadzone_pct;            /* radial, 0-50 (0: none) */
    int outer_pct;               /* the radius that reads as full deflection, 50-100 (100: none) */
    int curve_pct;               /* response exponent x100: 100 linear, 50-300 */
    int invert_lx, invert_ly, invert_rx, invert_ry;
    int dpad;                    /* PADMAP_DPAD_* */
    int swap_ab, swap_xy;
    int remap_from[PADMAP_MAX_REMAP], remap_to[PADMAP_MAX_REMAP]; /* to 0: dropped */
    int nremap;
    int home_guard_ms;           /* KEY_HOME passes only after this hold (0: as it comes) */
    int mouse_enabled;           /* the combination below toggles mouse mode (0: it does nothing) */
    int mouse_combo[PADMAP_MAX_COMBO];   /* all down together: mouse mode on/off */
    int ncombo;
    int mouse_speed;             /* pixels per second at full deflection */
};

struct padmap_axis { int min, max; };

struct padmap {
    struct padmap_cfg cfg;
    struct padmap_axis range[ABS_CNT];
    int raw[ABS_CNT];            /* the pad's last values */
    int out[ABS_CNT];            /* what was last sent */
    int dirty;                   /* an axis changed since the last SYN_REPORT */
    unsigned char down[KEY_CNT / 8 + 1];   /* the pad's keys held (codes as they come) */
    int combo_latched;
    int mouse;                   /* mouse mode on */
    double mouse_dx, mouse_dy;   /* the right stick's direction while in mouse mode, -1..1 */
    double mouse_fx, mouse_fy;   /* sub-pixel remainders */
    int home_down;
    long long home_since;
    int home_sent;
    int dropped;                 /* the kernel dropped events (SYN_DROPPED): skipping to the next SYN_REPORT */
    void (*emit)(void *ctx, int dev, int type, int code, int value);
    void *ctx;
};

void padmap_cfg_defaults(struct padmap_cfg *c);
/* "deadzone=8 outer=92 curve=100 invert=ly,ry dpad=swap|to_stick|from_stick|none abxy=1 remap=158:304,309:0
 *  home_guard=300 mouse=1 mouse_combo=314,318 mouse_speed=1200": every key optional; returns -1 on a bad word */
int padmap_cfg_parse(struct padmap_cfg *c, const char *spec);
void padmap_cfg_format(const struct padmap_cfg *c, char *out, size_t n);
int padmap_cfg_is_identity(const struct padmap_cfg *c);

void padmap_init(struct padmap *m, const struct padmap_cfg *c);
void padmap_set_range(struct padmap *m, int code, int min, int max);
/* one event from the pad; returns 1 when the caller must now call padmap_resync with the pad's state (the kernel
 * dropped events, SYN_DROPPED, and the report after the gap has come: a key's release may have been lost) */
int padmap_event(struct padmap *m, long long now_ms, int type, int code, int value);
/* the pad's state as the kernel has it (EVIOCGKEY's bits; EVIOCGABS values for the axes set in abs_have): what
 * differs from what was last seen is passed on as if it had come as events, then a SYN_REPORT */
void padmap_resync(struct padmap *m, long long now_ms, const unsigned char *keys, size_t nkeys, const int *abs,
                   const unsigned char *abs_have, size_t nhave);
/* every 10 ms or so: the pointer moves by elapsed_ms at the stick's deflection, a guarded Home goes through;
 * returns 1 while it wants to be ticked (a held guarded Home, the pointer moving). The caller passes 0 elapsed on
 * the first tick after one that returned 0, so a long idle wait is not taken for pointer travel. */
int padmap_tick(struct padmap *m, long long now_ms, int elapsed_ms);

#endif
