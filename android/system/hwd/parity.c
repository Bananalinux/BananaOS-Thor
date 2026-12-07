/*
 * Stock parity (parity.h): the Thor's own features that LineageOS 24.0 leaves out or leaves to an app that writes
 * the same nodes, each found by looking and each answering "ERR unsupported" where this kernel doesn't have it.
 *
 * Sources for every node (read, not guessed):
 *   the pad      LineageOS kernel/ayn common-modules moorechip-joystick.c: class "moorechip-joystick", device
 *                "joystick", attributes layout (xbox|nintendo), triggers (digital|analog|both),
 *                digital_trigger_threshold (0-255), ignore_mask (hex; bits 0-15 buttons, 16/17 the triggers, 18/19
 *                the sticks), calibration (20 integers joined by ':'), m0_function/m1_function (only where the
 *                device tree has the keys; names from moorechip_function_map), firmware_version.
 *                LineageOS hardware/ayn AynParts writes the same nodes (res/xml/ayn_panel.xml, arrays.xml, whose
 *                names and values are used here unchanged) and puts its own back at boot (BootCompletedReceiver):
 *                one writer only, see PROTOCOL.md.
 *   touch        the digitisers "fts_ts" (top) and "fts_ts_secondary" (bottom), device/ayn/odin2thor configs/idc.
 *                Off is EVIOCGRAB on the digitiser's /dev/input/event node: Android's InputReader then gets nothing
 *                from it, with no driver node written (a core domain may use input_device, not the driver's sysfs:
 *                android/system/sepolicy/README.md). The panel itself goes off through the framework's device states.
 *   bypass       kernel/ayn qcs8550 drivers/power/supply/qti_battery_charger.c: class "qcom-battery",
 *                charging_enabled; 0 sets the battery's charge current to 0 while the charger keeps supplying the
 *                handheld (the same node LineageOS's charging control uses: qcs8550-common common.mk
 *                lineage_health charging_control_charging_path). There is no input-suspend node on this driver.
 */
#include "parity.h"

#include <ctype.h>
#include <errno.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

static void copy(char *dst, size_t n, const char *src)
{
    snprintf(dst, n, "%s", src ? src : "");
}

static void sysp(struct hwd *h, char *out, size_t n, const char *rel)
{
    hwd_join(out, n, h->cfg.sys, rel);
}

static int exists(const char *p)
{
    return access(p, F_OK) == 0;
}

/* ---- configuration and state ------------------------------------------------------------------------------ */

static void config_defaults(struct parity_config *c)
{
    memset(c, 0, sizeof *c);
    copy(c->joystick, sizeof c->joystick, "class/moorechip-joystick/joystick");
    copy(c->touch_top, sizeof c->touch_top, "fts_ts");
    copy(c->touch_bottom, sizeof c->touch_bottom, "fts_ts_secondary");
    copy(c->battery_class, sizeof c->battery_class, "class/qcom-battery");
    copy(c->battery_psy, sizeof c->battery_psy, "class/power_supply/battery");
    copy(c->pad_name, sizeof c->pad_name, "Xbox Wireless Controller");
    c->bypass_floor_pct = 15;
    c->bypass_resume_pct = 20;
    copy(c->reassert_ms, sizeof c->reassert_ms, "10000,30000,60000,120000");
}

static void trim(char *s)
{
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
}

static void config_load(struct parity_config *c, const char *file)
{
    char line[600];
    FILE *f = fopen(file, "re");
    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        char *k = line, *v, *eq;
        line[strcspn(line, "\r\n")] = 0;
        while (isspace((unsigned char)*k))
            k++;
        if (!*k || *k == '#' || !(eq = strchr(k, '=')))
            continue;
        *eq = 0;
        v = eq + 1;
        trim(k);
        while (isspace((unsigned char)*v))
            v++;
        trim(v);
        if (!*v)
            continue;
        if (!strcmp(k, "joystick")) copy(c->joystick, sizeof c->joystick, v);
        else if (!strcmp(k, "touch_top")) copy(c->touch_top, sizeof c->touch_top, v);
        else if (!strcmp(k, "touch_bottom")) copy(c->touch_bottom, sizeof c->touch_bottom, v);
        else if (!strcmp(k, "battery_class")) copy(c->battery_class, sizeof c->battery_class, v);
        else if (!strcmp(k, "battery_psy")) copy(c->battery_psy, sizeof c->battery_psy, v);
        else if (!strcmp(k, "pad_name")) copy(c->pad_name, sizeof c->pad_name, v);
        else if (!strcmp(k, "bypass_floor_pct")) c->bypass_floor_pct = atoi(v);
        else if (!strcmp(k, "bypass_resume_pct")) c->bypass_resume_pct = atoi(v);
        else if (!strcmp(k, "reassert_ms")) copy(c->reassert_ms, sizeof c->reassert_ms, v);
    }
    fclose(f);
    /* a floor under 0 would let bypass keep charging off while the level can't be read (-1, never under it),
     * so the battery could run flat; the pair is kept in 0..100 with resume at or above the floor */
    if (c->bypass_floor_pct < 0 || c->bypass_floor_pct > 100 || c->bypass_resume_pct < c->bypass_floor_pct ||
        c->bypass_resume_pct > 100) {
        hwd_log("bypass_floor_pct %d, bypass_resume_pct %d: out of range, 15 and 20 used", c->bypass_floor_pct,
                c->bypass_resume_pct);
        c->bypass_floor_pct = 15;
        c->bypass_resume_pct = 20;
    }
}

static void state_defaults(struct parity_state *s)
{
    memset(s, 0, sizeof *s);
    s->threshold = -1;
}

static void state_load(struct parity *p)
{
    char line[700];
    FILE *f = fopen(p->state_file, "re");
    struct parity_state *s = &p->st;
    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        char *v = strchr(line, '=');
        line[strcspn(line, "\r\n")] = 0;
        if (!v)
            continue;
        *v++ = 0;
        if (!strcmp(line, "pad_layout")) copy(s->layout, sizeof s->layout, v);
        else if (!strcmp(line, "pad_triggers")) copy(s->triggers, sizeof s->triggers, v);
        else if (!strcmp(line, "pad_threshold")) s->threshold = *v ? atoi(v) : -1;
        else if (!strcmp(line, "pad_m1")) copy(s->m1, sizeof s->m1, v);
        else if (!strcmp(line, "pad_m2")) copy(s->m2, sizeof s->m2, v);
        else if (!strcmp(line, "pad_ignore")) copy(s->ignore, sizeof s->ignore, v);
        else if (!strcmp(line, "pad_calibration")) copy(s->calibration, sizeof s->calibration, v);
        else if (!strcmp(line, "pad_remap")) copy(s->remap, sizeof s->remap, v);
        else if (!strcmp(line, "bypass")) s->bypass = atoi(v) ? 1 : 0;
    }
    fclose(f);
}

int parity_save(const struct parity *p)
{
    char text[1200], thr[16] = "";
    const struct parity_state *s = &p->st;
    if (s->threshold >= 0)
        snprintf(thr, sizeof thr, "%d", s->threshold);
    snprintf(text, sizeof text, "pad_layout=%s\npad_triggers=%s\npad_threshold=%s\npad_m1=%s\npad_m2=%s\n"
             "pad_ignore=%s\npad_calibration=%s\npad_remap=%s\nbypass=%d\n",
             s->layout, s->triggers, thr, s->m1, s->m2, s->ignore, s->calibration, s->remap, s->bypass);
    if (hwd_write_file_atomic(p->state_file, text)) {
        /* (the change is on the pad already; only the next boot loses it) */
        hwd_log("could not keep the pad's settings in %s: %s", p->state_file, strerror(errno));
        return -1;
    }
    return 0;
}

/* ---- the pad's own settings (moorechip sysfs) -------------------------------------------------------------- */

static const char *pad_functions[] = {"none", "home", "select", "start", "back", "a", "b", "x", "y", "l1", "l2", "l3",
                                      "r1", "r2", "r3", "down", "up", "left", "right", "c", "z", "mode", "assist",
                                      "app_switch", "dnd", "brightness_down", "brightness_up", "volume_down",
                                      "volume_up", "screenshot", "power", NULL};

static int pad_node(struct parity *p, struct hwd *h, const char *attr, char *out, size_t n)
{
    char rel[HWD_PATH + 64];
    snprintf(rel, sizeof rel, "%s/%s", p->cfg.joystick, attr);
    sysp(h, out, n, rel);
    return exists(out) ? 0 : -1;
}

/* a node's value as read against one as written: case-blind, and any run of zeros is zero (hex masks) */
static int same_value(const char *a, const char *b)
{
    return !strcasecmp(a, b) || (*a && *b && strspn(a, "0") == strlen(a) && strspn(b, "0") == strlen(b));
}

static int pad_write(struct parity *p, struct hwd *h, const char *attr, const char *v)
{
    char path[HWD_PATH + 128], back[192];
    if (pad_node(p, h, attr, path, sizeof path))
        return -2;
    if (hwd_write_str(path, v))
        return -3;
    /* read back where the node can be read (left_stick_axis_swap can't) */
    if (!hwd_read_line(path, back, sizeof back) && !same_value(back, v))
        return -3;
    return 0;
}

static int valid_function(const char *f)
{
    for (int i = 0; pad_functions[i]; i++)
        if (!strcmp(f, pad_functions[i]))
            return 1;
    return 0;
}

/* AynParts' names for the ignore mask (arrays.xml gamepad_ignore_mask_*), or a hex mask of the kernel's bits */
static int ignore_mask(const char *spec, char *out, size_t n)
{
    static const struct { const char *name, *hex; } names[] = {
        {"none", "0"}, {"all", "fffff"}, {"buttons", "ffff"}, {"triggers", "30000"}, {"sticks", "c0000"},
        {"triggers_sticks", "f0000"}, {NULL, NULL}};
    char *end;
    unsigned long v;
    for (int i = 0; names[i].name; i++)
        if (!strcmp(spec, names[i].name)) {
            copy(out, n, names[i].hex);
            return 0;
        }
    v = strtoul(spec, &end, 16);
    if (!*spec || *end || v > 0xfffff)
        return -1;
    snprintf(out, n, "%lx", v);
    return 0;
}

static int threshold_value(const char *spec)
{
    char *end;
    long v;
    if (!strcmp(spec, "half")) return 127;
    if (!strcmp(spec, "quarter")) return 63;
    if (!strcmp(spec, "three_quarters")) return 189;
    if (!strcmp(spec, "full")) return 230;
    v = strtol(spec, &end, 10);
    return (*end || end == spec || v < 0 || v > 255) ? -1 : (int)v;
}

static int valid_calibration(const char *s)
{
    int n = 0;
    const char *q = s;
    while (*q) {
        char *end;
        strtol(q, &end, 10);
        if (end == q)
            return 0;
        n++;
        q = end;
        if (*q == ':')
            q++;
        else if (*q)
            return 0;
    }
    /* (and short enough to keep whole: a calibration cut short would be another one, written back at each start) */
    return n == 20 && s[strlen(s) - 1] != ':' && strlen(s) < sizeof ((struct parity_state *)0)->calibration;
}

/* a stored value none of the commands would take (a damaged or hand-edited file) is dropped: not set, so not
 * written to the pad at start, rather than handed to the driver */
static void state_check(struct parity_state *s)
{
    char v[16];
    struct padmap_cfg c;
    if (strcmp(s->layout, "xbox") && strcmp(s->layout, "nintendo"))
        s->layout[0] = 0;
    if (strcmp(s->triggers, "both") && strcmp(s->triggers, "analog") && strcmp(s->triggers, "digital"))
        s->triggers[0] = 0;
    if (s->threshold < -1 || s->threshold > 255)
        s->threshold = -1;
    if (!valid_function(s->m1))
        s->m1[0] = 0;
    if (!valid_function(s->m2))
        s->m2[0] = 0;
    if (*s->ignore && ignore_mask(s->ignore, v, sizeof v))
        s->ignore[0] = 0;
    if (*s->calibration && !valid_calibration(s->calibration))
        s->calibration[0] = 0;
    padmap_cfg_defaults(&c);
    if (*s->remap && padmap_cfg_parse(&c, s->remap))
        s->remap[0] = 0;
}

static void pad_apply(struct parity *p, struct hwd *h)
{
    struct parity_state *s = &p->st;
    if (*s->layout) pad_write(p, h, "layout", s->layout);
    if (*s->triggers) pad_write(p, h, "triggers", s->triggers);
    if (s->threshold >= 0) {
        char v[8];
        snprintf(v, sizeof v, "%d", s->threshold);
        pad_write(p, h, "digital_trigger_threshold", v);
    }
    if (*s->m1) pad_write(p, h, "m0_function", s->m1);
    if (*s->m2) pad_write(p, h, "m1_function", s->m2);
    if (*s->ignore) pad_write(p, h, "ignore_mask", s->ignore);
    if (*s->calibration) pad_write(p, h, "calibration", s->calibration);
}

/* ---- one writer ---------------------------------------------------------------------------------------------
 * LineageOS's AynParts (hardware/ayn packages/AynParts) writes the same nodes: from its settings pages
 * (NodeListPreference: gamepad_layout, gamepad_trigger_mode, gamepad_digital_trigger_threshold, gamepad_mappable_0/1,
 * gamepad_ignore_mask), from its calibration wizard (CalibrationPersistence), and at every boot from its
 * BootCompletedReceiver (LOCKED_BOOT_COMPLETED), which writes back what it keeps in its own preferences
 * (/data/user_de/0/org.lineageos.settings.ayn/shared_prefs/org.lineageos.settings.ayn_preferences.xml: each key and
 * "<key>:node", and joystick_calibration). That restore races hypnos-hwd's start. So hypnos-hwd answers any other
 * write: a setting it keeps is written back (it stays the one writer; ThorMenu is where the owner changes them),
 * except the calibration, which AynParts' wizard is the tool for: a new valid calibration is taken in and kept.
 * Settings hypnos-hwd never set are left to whoever sets them. */
static const struct { const char *attr; size_t off, size; } KEPT[] = {
    {"layout", offsetof(struct parity_state, layout), sizeof ((struct parity_state *)0)->layout},
    {"triggers", offsetof(struct parity_state, triggers), sizeof ((struct parity_state *)0)->triggers},
    {"m0_function", offsetof(struct parity_state, m1), sizeof ((struct parity_state *)0)->m1},
    {"m1_function", offsetof(struct parity_state, m2), sizeof ((struct parity_state *)0)->m2},
    {"ignore_mask", offsetof(struct parity_state, ignore), sizeof ((struct parity_state *)0)->ignore},
};

int parity_reconcile(struct parity *p, struct hwd *h)
{
    char path[HWD_PATH + 128], now[192], want[16];
    int changed = 0, taken = 0;
    for (size_t i = 0; i < sizeof KEPT / sizeof KEPT[0]; i++) {
        const char *kept = (const char *)&p->st + KEPT[i].off;
        if (!*kept || pad_node(p, h, KEPT[i].attr, path, sizeof path) || hwd_read_line(path, now, sizeof now))
            continue;
        if (!same_value(now, kept) && !pad_write(p, h, KEPT[i].attr, kept))
            changed++;
    }
    if (p->st.threshold >= 0 && !pad_node(p, h, "digital_trigger_threshold", path, sizeof path) &&
        !hwd_read_line(path, now, sizeof now) && atoi(now) != p->st.threshold) {
        snprintf(want, sizeof want, "%d", p->st.threshold);
        if (!pad_write(p, h, "digital_trigger_threshold", want))
            changed++;
    }
    if (!pad_node(p, h, "calibration", path, sizeof path) && !hwd_read_line(path, now, sizeof now) &&
        valid_calibration(now) && strcmp(now, p->st.calibration)) {
        copy(p->st.calibration, sizeof p->st.calibration, now);   /* AynParts' wizard ran: its result is kept */
        taken = 1;
    }
    if (taken)
        parity_save(p);
    return changed + taken;
}

static void watch_start(struct parity *p, struct hwd *h)
{
    static const char *attrs[] = {"layout", "triggers", "digital_trigger_threshold", "m0_function", "m1_function",
                                  "ignore_mask", "calibration", NULL};
    char path[HWD_PATH + 128];
    int n = 0;
    if (p->watch_fd < 0)
        p->watch_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (p->watch_fd < 0)
        return;
    for (int i = 0; attrs[i]; i++)
        if (!pad_node(p, h, attrs[i], path, sizeof path) &&
            inotify_add_watch(p->watch_fd, path, IN_MODIFY | IN_CLOSE_WRITE) >= 0)
            n++;
    if (!n) {
        close(p->watch_fd);
        p->watch_fd = -1;
    }
}

void parity_watch_read(struct parity *p, struct hwd *h)
{
    char b[4096];
    while (read(p->watch_fd, b, sizeof b) > 0) {}
    /* (its own writes come back here too: they match what is kept, so nothing is written again) */
    if (parity_reconcile(p, h) > 0)
        hwd_log("the pad's settings were changed by another writer: kept ones put back");
}

static void pad_get(struct parity *p, struct hwd *h, char *out, size_t n)
{
    static const char *attrs[][2] = {{"layout", "layout"}, {"triggers", "triggers"},
                                     {"digital_trigger_threshold", "threshold"}, {"m0_function", "m1"},
                                     {"m1_function", "m2"}, {"ignore_mask", "ignore"},
                                     {"firmware_version", "firmware"}, {NULL, NULL}};
    char path[HWD_PATH + 128], v[192];
    size_t l;
    out[0] = 0;
    for (int i = 0; attrs[i][0]; i++)
        if (!pad_node(p, h, attrs[i][0], path, sizeof path) && !hwd_read_line(path, v, sizeof v) && *v &&
            !strchr(v, ' ')) {
            l = strlen(out);
            snprintf(out + l, n - l, "%s%s=%s", l ? " " : "", attrs[i][1], v);
        }
    l = strlen(out);
    snprintf(out + l, n - l, "%sremap=%s", l ? " " : "", p->ui_pad_fd >= 0 ? "on" : *p->st.remap ? "waiting" : "off");
}

/* ---- touch ------------------------------------------------------------------------------------------------ */

static const char *screen_name(int which)
{
    return which ? "bottom" : "top";
}

/* off: the digitiser grabbed (only this daemon gets its events, and reads none); on: let go */
static int touch_set(struct parity *p, struct hwd *h, int which, int on)
{
    char path[HWD_PATH + 300];
    int fd;
    if (on) {
        if (p->touch_fd[which] >= 0) {
            ioctl(p->touch_fd[which], EVIOCGRAB, 0);
            close(p->touch_fd[which]);
            p->touch_fd[which] = -1;
        }
        return 0;
    }
    if (p->touch_fd[which] >= 0)
        return 0;
    fd = input_open_by_name(h, which ? p->cfg.touch_bottom : p->cfg.touch_top, path, sizeof path);
    if (fd < 0)
        return -2;
    if (ioctl(fd, EVIOCGRAB, 1) < 0 && errno != ENOTTY) {   /* ENOTTY: a test's plain file, taken as grabbed */
        close(fd);
        return -3;
    }
    p->touch_fd[which] = fd;
    return 0;
}

static void touch_get(struct parity *p, struct hwd *h, char *out, size_t n)
{
    char path[HWD_PATH + 300];
    size_t l;
    out[0] = 0;
    for (int w = 0; w < 2; w++) {
        const char *st = "on";
        if (p->touch_fd[w] >= 0)
            st = "off";
        else {
            int fd = input_open_by_name(h, w ? p->cfg.touch_bottom : p->cfg.touch_top, path, sizeof path);
            if (fd < 0)
                st = "none";
            else
                close(fd);
        }
        l = strlen(out);
        snprintf(out + l, n - l, "%s%s=%s", w ? " " : "", screen_name(w), st);
    }
}

/* ---- bypass ("direct power supply") ------------------------------------------------------------------------ */

static int bypass_node(struct parity *p, struct hwd *h, char *out, size_t n)
{
    char rel[HWD_PATH + 32];
    snprintf(rel, sizeof rel, "%s/charging_enabled", p->cfg.battery_class);
    sysp(h, out, n, rel);
    return exists(out) ? 0 : -1;
}

static long battery_pct(struct parity *p, struct hwd *h)
{
    char path[HWD_PATH + 32], rel[HWD_PATH + 16];
    long v = -1;
    snprintf(rel, sizeof rel, "%s/capacity", p->cfg.battery_psy);
    sysp(h, path, sizeof path, rel);
    hwd_read_long(path, &v);
    return v;
}

/* what the node should say now: charging (1) unless bypass is on and the battery is above the floor */
static int bypass_apply(struct parity *p, struct hwd *h)
{
    char node[HWD_PATH + 32];
    long pct = battery_pct(p, h), cur = -1;
    if (bypass_node(p, h, node, sizeof node))
        return -2;
    if (p->st.bypass) {
        /* a level that can't be read is treated as under the floor: the battery charges until one can be read and
         * is back at bypass_resume_pct (charging off with nothing watching the floor could drain it) */
        if (pct < p->cfg.bypass_floor_pct)
            p->bypass_held = 1;
        else if (pct >= p->cfg.bypass_resume_pct)
            p->bypass_held = 0;
    } else
        p->bypass_held = 0;
    {
        int want = (p->st.bypass && !p->bypass_held) ? 0 : 1;
        hwd_read_long(node, &cur);
        if (cur == want)
            return 0;
        return hwd_write_long(node, want) ? -3 : 0;
    }
}

/* ---- the interface ---------------------------------------------------------------------------------------- */

void parity_init(struct parity *p, struct hwd *h, const char *conf)
{
    memset(p, 0, sizeof *p);
    p->pad_fd = p->ui_pad_fd = p->ui_mouse_fd = -1;
    p->touch_fd[0] = p->touch_fd[1] = -1;
    p->watch_fd = -1;
    config_defaults(&p->cfg);
    if (conf)
        config_load(&p->cfg, conf);
    state_defaults(&p->st);
    snprintf(p->state_file, sizeof p->state_file, "%s.parity", h->cfg.state_file);
    state_load(p);
    state_check(&p->st);
}

void parity_apply(struct parity *p, struct hwd *h)
{
    pad_apply(p, h);
    if (p->st.bypass)
        bypass_apply(p, h);
    if (*p->st.remap)
        pad_remap_start(p, h);
    watch_start(p, h);
    p->started_ms = -1;   /* parity_tick's first call sets it */
}

void parity_stop(struct parity *p)
{
    if (p->watch_fd >= 0) {
        close(p->watch_fd);
        p->watch_fd = -1;
    }
    for (int w = 0; w < 2; w++)
        if (p->touch_fd[w] >= 0) {
            ioctl(p->touch_fd[w], EVIOCGRAB, 0);
            close(p->touch_fd[w]);
            p->touch_fd[w] = -1;
        }
    pad_remap_stop(p);
}

void parity_caps(struct parity *p, struct hwd *h, char *out, size_t n)
{
    char path[HWD_PATH + 128];
    out[0] = 0;
    if (!pad_node(p, h, "layout", path, sizeof path))
        strncat(out, "pad ", n - strlen(out) - 1);
    if (!pad_node(p, h, "m0_function", path, sizeof path))
        strncat(out, "pad_m1 ", n - strlen(out) - 1);
    if (!pad_node(p, h, "m1_function", path, sizeof path))
        strncat(out, "pad_m2 ", n - strlen(out) - 1);
    for (int w = 0; w < 2; w++) {
        int fd = p->touch_fd[w] >= 0 ? p->touch_fd[w]
                                       : input_open_by_name(h, w ? p->cfg.touch_bottom : p->cfg.touch_top, path,
                                                            sizeof path);
        if (fd >= 0) {
            strncat(out, w ? "touch_bottom " : "touch_top ", n - strlen(out) - 1);
            if (fd != p->touch_fd[w])
                close(fd);
        }
    }
    if (!bypass_node(p, h, path, sizeof path))
        strncat(out, "bypass ", n - strlen(out) - 1);
    strncat(out, "remap", n - strlen(out) - 1);
}

static int eq(const char *a, const char *b)
{
    return a && !strcasecmp(a, b);
}

static int which_screen(const char *s)
{
    return eq(s, "top") ? 0 : eq(s, "bottom") ? 1 : -1;
}

/* the reply for a result: 0 OK, -1 badarg, -2 unsupported, -3 failed, -4 refused */
static void result(char *out, size_t n, int r, const char *what)
{
    if (!r)
        snprintf(out, n, "OK");
    else
        snprintf(out, n, "ERR %s %s", r == -1 ? "badarg" : r == -2 ? "unsupported" : r == -4 ? "refused" : "failed",
                 what);
}

/* "PAD REMAP SET <words>": the rest of the raw line after the third word */
static const char *rest_after(const char *raw, int words)
{
    const char *q = raw;
    for (int i = 0; i < words; i++) {
        while (*q == ' ' || *q == '\t')
            q++;
        while (*q && *q != ' ' && *q != '\t')
            q++;
    }
    while (*q == ' ' || *q == '\t')
        q++;
    return q;
}

static int pad_command(struct parity *p, struct hwd *h, int argc, char **argv, const char *raw, char *out, size_t n)
{
    const char *a1 = argv[1], *a2 = argc > 2 ? argv[2] : NULL;
    char v[32];
    int r;
    if (!a1 || eq(a1, "GET")) {
        char buf[1024];
        pad_get(p, h, buf, sizeof buf);
        snprintf(out, n, "OK %s", buf);
        return 1;
    }
    if (eq(a1, "REMAP")) {
        struct padmap_cfg c;
        char fmt[700];
        if (!a2) {
            padmap_cfg_defaults(&c);
            padmap_cfg_parse(&c, p->st.remap);
            padmap_cfg_format(&c, fmt, sizeof fmt);
            snprintf(out, n, "OK %s active=%d mouse=%d %s", *p->st.remap ? "on" : "off", p->ui_pad_fd >= 0,
                     p->ui_pad_fd >= 0 && p->map.mouse, fmt);
        } else if (eq(a2, "SET")) {
            const char *spec = rest_after(raw, 3);
            char merged[sizeof p->st.remap];
            padmap_cfg_defaults(&c);
            if (padmap_cfg_parse(&c, p->st.remap) || padmap_cfg_parse(&c, spec)) {
                snprintf(out, n, "ERR badarg remap");
                return 1;
            }
            padmap_cfg_format(&c, merged, sizeof merged);
            pad_remap_stop(p);
            if (padmap_cfg_is_identity(&c))
                p->st.remap[0] = 0;
            else
                copy(p->st.remap, sizeof p->st.remap, merged);
            parity_save(p);
            if (*p->st.remap && pad_remap_start(p, h))
                snprintf(out, n, "OK waiting");   /* kept; the layer starts when the pad and uinput are there */
            else
                snprintf(out, n, "OK");
        } else if (eq(a2, "OFF") || eq(a2, "RESET")) {
            pad_remap_stop(p);
            p->st.remap[0] = 0;
            parity_save(p);
            snprintf(out, n, "OK");
        } else
            snprintf(out, n, "ERR badarg remap");
        return 1;
    }
    if (eq(a1, "MOUSE")) {
        if (p->ui_pad_fd < 0 || !p->map.cfg.mouse_enabled)
            snprintf(out, n, "ERR unsupported mouse");
        else if (!a2)
            snprintf(out, n, "OK %s", p->map.mouse ? "on" : "off");
        else if (eq(a2, "ON") || eq(a2, "OFF")) {
            p->map.mouse = eq(a2, "ON");
            p->map.mouse_dx = p->map.mouse_dy = 0;
            snprintf(out, n, "OK");
        } else
            snprintf(out, n, "ERR badarg mouse");
        return 1;
    }
    if (!a2) {
        snprintf(out, n, "ERR badarg pad");
        return 1;
    }
    if (eq(a1, "LAYOUT")) {
        if (strcmp(a2, "xbox") && strcmp(a2, "nintendo"))
            r = -1;
        else if (!(r = pad_write(p, h, "layout", a2)))
            copy(p->st.layout, sizeof p->st.layout, a2);
    } else if (eq(a1, "TRIGGERS")) {
        if (strcmp(a2, "both") && strcmp(a2, "analog") && strcmp(a2, "digital"))
            r = -1;
        else if (!(r = pad_write(p, h, "triggers", a2)))
            copy(p->st.triggers, sizeof p->st.triggers, a2);
    } else if (eq(a1, "THRESHOLD")) {
        int t = threshold_value(a2);
        snprintf(v, sizeof v, "%d", t);
        if (t < 0)
            r = -1;
        else if (!(r = pad_write(p, h, "digital_trigger_threshold", v)))
            p->st.threshold = t;
    } else if (eq(a1, "M1") || eq(a1, "M2")) {
        int m2 = eq(a1, "M2");
        if (!valid_function(a2))
            r = -1;
        else if (!(r = pad_write(p, h, m2 ? "m1_function" : "m0_function", a2)))
            copy(m2 ? p->st.m2 : p->st.m1, sizeof p->st.m1, a2);
    } else if (eq(a1, "IGNORE")) {
        if (ignore_mask(a2, v, sizeof v))
            r = -1;
        else if (!(r = pad_write(p, h, "ignore_mask", v)))
            copy(p->st.ignore, sizeof p->st.ignore, v);
    } else if (eq(a1, "CALIBRATION")) {
        if (!valid_calibration(a2))
            r = -1;
        else if (!(r = pad_write(p, h, "calibration", a2)))
            copy(p->st.calibration, sizeof p->st.calibration, a2);
    } else {
        snprintf(out, n, "ERR badarg pad");
        return 1;
    }
    if (!r)
        parity_save(p);
    result(out, n, r, "pad");
    return 1;
}

int parity_command(struct parity *p, struct hwd *h, int argc, char **argv, const char *raw, char *out, size_t n)
{
    const char *cmd = argv[0], *a1 = argc > 1 ? argv[1] : NULL, *a2 = argc > 2 ? argv[2] : NULL;
    int r, w;
    if (eq(cmd, "PAD"))
        return pad_command(p, h, argc, argv, raw, out, n);
    if (eq(cmd, "TOUCH")) {
        if (!a1 || eq(a1, "GET")) {
            char buf[128];
            touch_get(p, h, buf, sizeof buf);
            snprintf(out, n, "OK %s", buf);
        } else if (eq(a1, "RESTORE")) {
            touch_set(p, h, 0, 1);   /* the kill switch: both given back */
            touch_set(p, h, 1, 1);
            snprintf(out, n, "OK");
        } else if ((w = which_screen(a1)) < 0 || !(eq(a2, "ON") || eq(a2, "OFF")))
            snprintf(out, n, "ERR badarg touch");
        else
            result(out, n, touch_set(p, h, w, eq(a2, "ON")), "touch");
        return 1;
    }
    if (eq(cmd, "BYPASS")) {
        char node[HWD_PATH + 32];
        if (bypass_node(p, h, node, sizeof node))
            snprintf(out, n, "ERR unsupported bypass");
        else if (!a1 || eq(a1, "GET")) {
            long cur = -1;
            hwd_read_long(node, &cur);
            snprintf(out, n, "OK %s held=%d charging_enabled=%ld battery=%ld floor=%d", p->st.bypass ? "on" : "off",
                     p->bypass_held, cur, battery_pct(p, h), p->cfg.bypass_floor_pct);
        } else if (eq(a1, "ON") || eq(a1, "OFF")) {
            p->st.bypass = eq(a1, "ON");
            r = bypass_apply(p, h);
            parity_save(p);
            result(out, n, r, "bypass");
        } else
            snprintf(out, n, "ERR badarg bypass");
        return 1;
    }
    return 0;
}

/* the reassert_ms'th point after start, or -1 past the last */
static long long reassert_at(const struct parity *p, int k)
{
    char buf[sizeof p->cfg.reassert_ms], *save = NULL;
    int i = 0;
    copy(buf, sizeof buf, p->cfg.reassert_ms);
    for (char *t = strtok_r(buf, " ,", &save); t; t = strtok_r(NULL, " ,", &save), i++)
        if (i == k)
            return atol(t);
    return -1;
}

int parity_tick(struct parity *p, struct hwd *h, long long now_ms)
{
    int wait = 60000;
    long long at;
    if (p->started_ms < 0)
        p->started_ms = now_ms;
    /* for the first minutes the pad's kept settings and the lights are checked and put back at set times: AynParts'
     * boot restore (above) may come after this start, and the sysfs inotify may not fire (unverified on a Thor) */
    while ((at = reassert_at(p, p->reassert_done)) >= 0 && now_ms - p->started_ms >= at) {
        parity_reconcile(p, h);
        if (h->nrings)
            hwd_leds_apply(h);
        p->reassert_done++;
    }
    if (at >= 0 && p->started_ms + at - now_ms < wait)
        wait = (int)(p->started_ms + at - now_ms);
    if (p->st.bypass && now_ms >= p->next_bypass) {
        bypass_apply(p, h);
        p->next_bypass = now_ms + 30000;
    }
    /* a remap waiting for its pad (not there yet at boot, or it went away): tried again every 5 s */
    if (*p->st.remap && p->ui_pad_fd < 0 && now_ms >= p->next_remap) {
        pad_remap_start(p, h);
        p->next_remap = now_ms + 5000;
    }
    if (p->st.bypass && p->next_bypass - now_ms < wait)
        wait = (int)(p->next_bypass - now_ms);
    if (*p->st.remap && p->ui_pad_fd < 0 && p->next_remap - now_ms < wait)
        wait = (int)(p->next_remap - now_ms);
    return wait < 0 ? 0 : wait;
}
