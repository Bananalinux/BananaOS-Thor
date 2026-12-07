/*
 * padmap: the built-in pad's remap layer, the transform only (padmap.h). Every frame the pad sends ends in
 * SYN_REPORT; the sticks are worked on as a pair at that point (a radial dead zone needs both axes), keys as they
 * come.
 *
 * The pad is AYN's moorechip MCU as LineageOS's kernel registers it (kernel/ayn common-modules moorechip-joystick.c):
 * "Xbox Wireless Controller", 045e:028e version 0x1234, sticks ABS_X/ABS_Y and ABS_RX/ABS_RY in -32767..32767,
 * triggers ABS_Z/ABS_RZ in 0..255 (only in analog or both trigger mode), the D-pad as ABS_HAT0X/ABS_HAT0Y, keys
 * BTN_SOUTH.. and KEY_HOME, KEY_BACK. Ranges are taken from the device (padmap_set_range), not assumed.
 */
#include "padmap.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void padmap_cfg_defaults(struct padmap_cfg *c)
{
    memset(c, 0, sizeof *c);
    c->outer_pct = 100;
    c->curve_pct = 100;
    c->dpad = PADMAP_DPAD_NONE;
    c->mouse_combo[0] = BTN_SELECT;
    c->mouse_combo[1] = BTN_THUMBR;
    c->ncombo = 2;
    c->mouse_speed = 1200;
}

static int parse_int(const char *s, int lo, int hi, int *out)
{
    char *end;
    long v = strtol(s, &end, 10);
    if (end == s || *end || v < lo || v > hi)
        return -1;
    *out = (int)v;
    return 0;
}

static int parse_list(const char *s, int *out, int max, int *n)
{
    char buf[256], *save = NULL;
    *n = 0;
    if (strlen(s) >= sizeof buf)   /* (cut short, its last number could still parse, as another one) */
        return -1;
    snprintf(buf, sizeof buf, "%s", s);
    if (!strcmp(buf, "none"))
        return 0;
    for (char *t = strtok_r(buf, ",", &save); t; t = strtok_r(NULL, ",", &save)) {
        if (*n >= max || parse_int(t, 1, KEY_MAX, &out[*n]))
            return -1;
        (*n)++;
    }
    return 0;
}

int padmap_cfg_parse(struct padmap_cfg *c, const char *spec)
{
    char buf[1024], *save = NULL;
    struct padmap_cfg t = *c;
    if (strlen(spec) >= sizeof buf)
        return -1;
    snprintf(buf, sizeof buf, "%s", spec);
    for (char *w = strtok_r(buf, " \t", &save); w; w = strtok_r(NULL, " \t", &save)) {
        char *v = strchr(w, '=');
        if (!v)
            return -1;
        *v++ = 0;
        if (!strcmp(w, "deadzone")) {
            if (parse_int(v, 0, 50, &t.deadzone_pct))
                return -1;
        } else if (!strcmp(w, "outer")) {
            if (parse_int(v, 50, 100, &t.outer_pct))
                return -1;
        } else if (!strcmp(w, "curve")) {
            if (parse_int(v, 50, 300, &t.curve_pct))
                return -1;
        } else if (!strcmp(w, "invert")) {
            char ib[64], *s2 = NULL;
            t.invert_lx = t.invert_ly = t.invert_rx = t.invert_ry = 0;
            if (strlen(v) >= sizeof ib)   /* (cut short, the axes after the cut would be dropped, not refused) */
                return -1;
            snprintf(ib, sizeof ib, "%s", v);
            for (char *a = strtok_r(ib, ",", &s2); a; a = strtok_r(NULL, ",", &s2)) {
                if (!strcmp(a, "lx")) t.invert_lx = 1;
                else if (!strcmp(a, "ly")) t.invert_ly = 1;
                else if (!strcmp(a, "rx")) t.invert_rx = 1;
                else if (!strcmp(a, "ry")) t.invert_ry = 1;
                else if (strcmp(a, "none")) return -1;
            }
        } else if (!strcmp(w, "dpad")) {
            if (!strcmp(v, "none")) t.dpad = PADMAP_DPAD_NONE;
            else if (!strcmp(v, "swap")) t.dpad = PADMAP_DPAD_SWAP;
            else if (!strcmp(v, "to_stick")) t.dpad = PADMAP_DPAD_TO_STICK;
            else if (!strcmp(v, "from_stick")) t.dpad = PADMAP_STICK_TO_DPAD;
            else return -1;
        } else if (!strcmp(w, "abxy")) {
            int on;
            if (parse_int(v, 0, 1, &on))
                return -1;
            t.swap_ab = t.swap_xy = on;
        } else if (!strcmp(w, "remap")) {
            char rb[512], *s2 = NULL;
            t.nremap = 0;
            if (strlen(v) >= sizeof rb)
                return -1;
            snprintf(rb, sizeof rb, "%s", v);
            if (strcmp(rb, "none"))
                for (char *p = strtok_r(rb, ",", &s2); p; p = strtok_r(NULL, ",", &s2)) {
                    char *col = strchr(p, ':');
                    if (!col || t.nremap >= PADMAP_MAX_REMAP)
                        return -1;
                    *col++ = 0;
                    if (parse_int(p, 1, KEY_MAX, &t.remap_from[t.nremap]) ||
                        parse_int(col, 0, KEY_MAX, &t.remap_to[t.nremap]))
                        return -1;
                    t.nremap++;
                }
        } else if (!strcmp(w, "home_guard")) {
            if (parse_int(v, 0, 3000, &t.home_guard_ms))
                return -1;
        } else if (!strcmp(w, "mouse")) {
            if (parse_int(v, 0, 1, &t.mouse_enabled))
                return -1;
        } else if (!strcmp(w, "mouse_combo")) {
            if (parse_list(v, t.mouse_combo, PADMAP_MAX_COMBO, &t.ncombo))
                return -1;
        } else if (!strcmp(w, "mouse_speed")) {
            if (parse_int(v, 100, 5000, &t.mouse_speed))
                return -1;
        } else
            return -1;
    }
    *c = t;
    return 0;
}

void padmap_cfg_format(const struct padmap_cfg *c, char *out, size_t n)
{
    char inv[32] = "", rm[PADMAP_MAX_REMAP * 12 + 8] = "", combo[PADMAP_MAX_COMBO * 6 + 8] = "";
    static const char *dp[] = {"none", "swap", "to_stick", "from_stick"};
    if (c->invert_lx) strcat(inv, "lx,");
    if (c->invert_ly) strcat(inv, "ly,");
    if (c->invert_rx) strcat(inv, "rx,");
    if (c->invert_ry) strcat(inv, "ry,");
    if (*inv) inv[strlen(inv) - 1] = 0; else strcpy(inv, "none");
    for (int i = 0; i < c->nremap; i++)
        snprintf(rm + strlen(rm), sizeof rm - strlen(rm), "%s%d:%d", i ? "," : "", c->remap_from[i], c->remap_to[i]);
    if (!*rm) strcpy(rm, "none");
    for (int i = 0; i < c->ncombo; i++)
        snprintf(combo + strlen(combo), sizeof combo - strlen(combo), "%s%d", i ? "," : "", c->mouse_combo[i]);
    if (!*combo) strcpy(combo, "none");
    snprintf(out, n, "deadzone=%d outer=%d curve=%d invert=%s dpad=%s abxy=%d remap=%s home_guard=%d "
                     "mouse=%d mouse_combo=%s mouse_speed=%d",
             c->deadzone_pct, c->outer_pct, c->curve_pct, inv, dp[c->dpad], c->swap_ab, rm, c->home_guard_ms, c->mouse_enabled, combo,
             c->mouse_speed);
}

/* nothing to do: the layer is not put between the pad and Android at all (pad.c doesn't grab the pad). A mouse
 * combination only counts with mouse=1. */
int padmap_cfg_is_identity(const struct padmap_cfg *c)
{
    return !c->deadzone_pct && c->outer_pct == 100 && c->curve_pct == 100 && !c->invert_lx && !c->invert_ly &&
           !c->invert_rx && !c->invert_ry && c->dpad == PADMAP_DPAD_NONE && !c->swap_ab && !c->swap_xy &&
           !c->nremap && !c->home_guard_ms && !c->mouse_enabled;
}

void padmap_init(struct padmap *m, const struct padmap_cfg *c)
{
    memset(m->raw, 0, sizeof m->raw);
    memset(m->out, 0, sizeof m->out);
    memset(m->down, 0, sizeof m->down);
    m->cfg = *c;
    m->dirty = 0;
    m->combo_latched = 0;
    m->mouse = 0;
    m->mouse_dx = m->mouse_dy = m->mouse_fx = m->mouse_fy = 0;
    m->home_down = m->home_sent = 0;
    m->dropped = 0;
    for (int i = 0; i < ABS_CNT; i++)
        if (!m->range[i].min && !m->range[i].max)
            m->range[i] = (struct padmap_axis){-32767, 32767};
    m->range[ABS_HAT0X] = m->range[ABS_HAT0Y] = (struct padmap_axis){-1, 1};
}

void padmap_set_range(struct padmap *m, int code, int min, int max)
{
    if (code >= 0 && code < ABS_CNT && max > min)
        m->range[code] = (struct padmap_axis){min, max};
}

static void emit(struct padmap *m, int dev, int type, int code, int value)
{
    if (m->emit)
        m->emit(m->ctx, dev, type, code, value);
}

static int is_down(const struct padmap *m, int code)
{
    return code >= 0 && code < KEY_CNT && (m->down[code / 8] >> (code % 8)) & 1;
}

static void set_down(struct padmap *m, int code, int v)
{
    if (code < 0 || code >= KEY_CNT)
        return;
    if (v)
        m->down[code / 8] |= (unsigned char)(1 << (code % 8));
    else
        m->down[code / 8] &= (unsigned char)~(1 << (code % 8));
}

/* -1..1 from the device's range */
static double norm(const struct padmap *m, int code, int v)
{
    double c = (m->range[code].min + m->range[code].max) / 2.0, h = (m->range[code].max - m->range[code].min) / 2.0;
    double r = h > 0 ? (v - c) / h : 0;
    return r < -1 ? -1 : r > 1 ? 1 : r;
}

static int denorm(const struct padmap *m, int code, double r)
{
    double c = (m->range[code].min + m->range[code].max) / 2.0, h = (m->range[code].max - m->range[code].min) / 2.0;
    if (r < -1) r = -1;
    if (r > 1) r = 1;
    return (int)lround(c + r * h);
}

/* the radial dead zone, the outer radius and the curve, on one stick: the direction kept, the length rescaled */
static void radial(const struct padmap_cfg *c, double *x, double *y)
{
    double r = sqrt(*x * *x + *y * *y), dz = c->deadzone_pct / 100.0, outer = c->outer_pct / 100.0, k;
    if (r <= dz || r == 0) {
        *x = *y = 0;
        return;
    }
    k = (r - dz) / (outer - dz);
    if (k > 1)
        k = 1;
    if (c->curve_pct != 100)
        k = pow(k, c->curve_pct / 100.0);
    *x = *x / r * k;
    *y = *y / r * k;
    /* each axis clamped on its own: a diagonal past the outer radius is (0.71, 0.71) scaled up, never past 1 */
    if (*x > 1) *x = 1;
    if (*x < -1) *x = -1;
    if (*y > 1) *y = 1;
    if (*y < -1) *y = -1;
}

static void send_abs(struct padmap *m, int code, int v)
{
    if (m->out[code] != v) {
        m->out[code] = v;
        emit(m, PADMAP_PAD, EV_ABS, code, v);
    }
}

/* SYN_REPORT: the sticks and the D-pad worked out from the pad's whole frame */
static void frame(struct padmap *m)
{
    const struct padmap_cfg *c = &m->cfg;
    double lx = norm(m, ABS_X, m->raw[ABS_X]), ly = norm(m, ABS_Y, m->raw[ABS_Y]);
    double rx = norm(m, ABS_RX, m->raw[ABS_RX]), ry = norm(m, ABS_RY, m->raw[ABS_RY]);
    int hx = m->raw[ABS_HAT0X], hy = m->raw[ABS_HAT0Y];
    radial(c, &lx, &ly);
    radial(c, &rx, &ry);
    if (c->invert_lx) lx = -lx;
    if (c->invert_ly) ly = -ly;
    if (c->invert_rx) rx = -rx;
    if (c->invert_ry) ry = -ry;
    switch (c->dpad) {
    case PADMAP_DPAD_SWAP: {
        /* the left stick becomes the D-pad (past half way), the D-pad the left stick (full deflection) */
        int nhx = lx > 0.5 ? 1 : lx < -0.5 ? -1 : 0, nhy = ly > 0.5 ? 1 : ly < -0.5 ? -1 : 0;
        lx = hx;
        ly = hy;
        hx = nhx;
        hy = nhy;
        break;
    }
    case PADMAP_DPAD_TO_STICK:   /* the D-pad drives the left stick (the stick still works, the D-pad wins) */
        if (hx || hy) {
            lx = hx;
            ly = hy;
        }
        hx = hy = 0;
        break;
    case PADMAP_STICK_TO_DPAD:   /* the left stick drives the D-pad */
        if (lx > 0.5) hx = 1;
        else if (lx < -0.5) hx = -1;
        if (ly > 0.5) hy = 1;
        else if (ly < -0.5) hy = -1;
        lx = ly = 0;
        break;
    }
    if (m->mouse) {      /* the right stick is the pointer's, not the game's */
        m->mouse_dx = rx;
        m->mouse_dy = ry;
        rx = ry = 0;
    }
    send_abs(m, ABS_X, denorm(m, ABS_X, lx));
    send_abs(m, ABS_Y, denorm(m, ABS_Y, ly));
    send_abs(m, ABS_RX, denorm(m, ABS_RX, rx));
    send_abs(m, ABS_RY, denorm(m, ABS_RY, ry));
    send_abs(m, ABS_HAT0X, hx);
    send_abs(m, ABS_HAT0Y, hy);
}

static int map_key(const struct padmap_cfg *c, int code)
{
    if (c->swap_ab && (code == BTN_SOUTH || code == BTN_EAST))
        code = code == BTN_SOUTH ? BTN_EAST : BTN_SOUTH;
    else if (c->swap_xy && (code == BTN_WEST || code == BTN_NORTH))
        code = code == BTN_WEST ? BTN_NORTH : BTN_WEST;
    for (int i = 0; i < c->nremap; i++)
        if (c->remap_from[i] == code)
            return c->remap_to[i];
    return code;
}

static int combo_complete(const struct padmap *m)
{
    if (!m->cfg.mouse_enabled || !m->cfg.ncombo)
        return 0;
    for (int i = 0; i < m->cfg.ncombo; i++)
        if (!is_down(m, m->cfg.mouse_combo[i]))
            return 0;
    return 1;
}

/* R1 or L1 held across a switch of mouse mode: let go where it was pressed (the mouse's button, or the pad's key),
 * or it stays down there for good, since its release goes to the other side */
static void release_clicks(struct padmap *m, int was_mouse)
{
    static const int clicks[] = {BTN_TR, BTN_TL};
    int sent = 0;
    for (int i = 0; i < 2; i++) {
        int out;
        if (!is_down(m, clicks[i]))
            continue;
        if (was_mouse) {
            emit(m, PADMAP_MOUSE, EV_KEY, clicks[i] == BTN_TR ? BTN_LEFT : BTN_RIGHT, 0);
            emit(m, PADMAP_MOUSE, EV_SYN, SYN_REPORT, 0);
        } else if ((out = map_key(&m->cfg, clicks[i]))) {
            emit(m, PADMAP_PAD, EV_KEY, out, 0);
            sent = 1;
        }
    }
    if (sent)
        emit(m, PADMAP_PAD, EV_SYN, SYN_REPORT, 0);
}

static void key(struct padmap *m, long long now, int code, int value)
{
    int out;
    if (value == 2)      /* autorepeat: Android makes its own */
        return;
    set_down(m, code, value);
    if (combo_complete(m)) {
        if (!m->combo_latched) {
            m->combo_latched = 1;
            release_clicks(m, m->mouse);
            m->mouse = !m->mouse;
            m->mouse_dx = m->mouse_dy = 0;
            if (!m->mouse)
                frame(m);   /* the right stick back to the game */
        }
    } else
        m->combo_latched = 0;
    /* in mouse mode R1 and L1 are the buttons */
    if (m->mouse && (code == BTN_TR || code == BTN_TL)) {
        emit(m, PADMAP_MOUSE, EV_KEY, code == BTN_TR ? BTN_LEFT : BTN_RIGHT, value);
        emit(m, PADMAP_MOUSE, EV_SYN, SYN_REPORT, 0);
        return;
    }
    out = map_key(&m->cfg, code);
    if (!out)
        return;
    if (out == KEY_HOME && m->cfg.home_guard_ms) {
        if (value) {
            m->home_down = 1;
            m->home_since = now;
            m->home_sent = 0;
        } else {
            if (m->home_sent)
                emit(m, PADMAP_PAD, EV_KEY, KEY_HOME, 0);
            m->home_down = m->home_sent = 0;
        }
        return;
    }
    emit(m, PADMAP_PAD, EV_KEY, out, value);
}

int padmap_event(struct padmap *m, long long now_ms, int type, int code, int value)
{
    /* a gap: what came between SYN_DROPPED and the next SYN_REPORT is a partial report, dropped as the kernel's
     * documentation asks; then the caller reads the pad's state (padmap_resync) */
    if (type == EV_SYN && code == SYN_DROPPED) {
        m->dropped = 1;
        return 0;
    }
    if (m->dropped) {
        if (type == EV_SYN && code == SYN_REPORT) {
            m->dropped = 0;
            return 1;
        }
        return 0;
    }
    if (type == EV_ABS && code >= 0 && code < ABS_CNT) {
        if (code == ABS_X || code == ABS_Y || code == ABS_RX || code == ABS_RY || code == ABS_HAT0X ||
            code == ABS_HAT0Y) {
            m->raw[code] = value;
            m->dirty = 1;
        } else {         /* the triggers and anything else: as they come */
            m->raw[code] = value;
            m->out[code] = value;
            emit(m, PADMAP_PAD, EV_ABS, code, value);
        }
    } else if (type == EV_KEY) {
        key(m, now_ms, code, value);
    } else if (type == EV_SYN && code == SYN_REPORT) {
        if (m->dirty)
            frame(m);
        m->dirty = 0;
        emit(m, PADMAP_PAD, EV_SYN, SYN_REPORT, 0);
    } else if (type == EV_MSC) {
        /* (MSC_SCAN and the like: not passed on, the virtual pad has no scan codes) */
    } else if (type != EV_SYN) {
        emit(m, PADMAP_PAD, type, code, value);
    }
    return 0;
}

void padmap_resync(struct padmap *m, long long now_ms, const unsigned char *keys, size_t nkeys, const int *abs,
                   const unsigned char *abs_have, size_t nhave)
{
    for (int k = 0; k < KEY_CNT && (size_t)(k / 8) < nkeys; k++) {
        int now = (keys[k / 8] >> (k % 8)) & 1;
        if (now != is_down(m, k))
            key(m, now_ms, k, now);
    }
    for (int a = 0; a < ABS_CNT && (size_t)(a / 8) < nhave; a++)
        if ((abs_have[a / 8] >> (a % 8)) & 1 && abs[a] != m->raw[a])
            padmap_event(m, now_ms, EV_ABS, a, abs[a]);
    padmap_event(m, now_ms, EV_SYN, SYN_REPORT, 0);
}

int padmap_tick(struct padmap *m, long long now_ms, int elapsed_ms)
{
    int want = 0;
    if (m->home_down && !m->home_sent) {
        if (now_ms - m->home_since >= m->cfg.home_guard_ms) {
            m->home_sent = 1;
            emit(m, PADMAP_PAD, EV_KEY, KEY_HOME, 1);
            emit(m, PADMAP_PAD, EV_SYN, SYN_REPORT, 0);
        } else
            want = 1;
    }
    if (m->mouse) {
        double s;
        /* a late tick (the loop held up by a slow write) moves the pointer as one tick would, not by the whole wait:
         * a stall of a second at 5000 px/s would throw it across the screen */
        if (elapsed_ms > 100)
            elapsed_ms = 100;
        s = m->cfg.mouse_speed * elapsed_ms / 1000.0;
        int dx, dy;
        m->mouse_fx += m->mouse_dx * s;
        m->mouse_fy += m->mouse_dy * s;
        dx = (int)m->mouse_fx;
        dy = (int)m->mouse_fy;
        m->mouse_fx -= dx;
        m->mouse_fy -= dy;
        if (dx)
            emit(m, PADMAP_MOUSE, EV_REL, REL_X, dx);
        if (dy)
            emit(m, PADMAP_MOUSE, EV_REL, REL_Y, dy);
        if (dx || dy)
            emit(m, PADMAP_MOUSE, EV_SYN, SYN_REPORT, 0);
        /* ticks only while the stick is off centre: a resting pointer costs no 10 ms wakeups (the first tick after
         * a rest is given no elapsed time by the caller, hypnos-hwd.c) */
        if (m->mouse_dx != 0 || m->mouse_dy != 0)
            want = 1;
    }
    return want;
}
