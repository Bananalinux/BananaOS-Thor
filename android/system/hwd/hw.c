/*
 * hypnos-hwd's hardware layer: what BananaOS's Linux tools did with sysfs (usr/libexec/banana/handheld, sysstat,
 * usr/bin/banana-perf), in one process. Every write checks its file first; a node the kernel doesn't have is skipped,
 * so the same binary runs on the mainline kernel (ROCKNIX's device tree) and on a Qualcomm vendor kernel, where the
 * names differ (hwd.conf overrides each one; PROTOCOL.md lists them).
 */
#include "hw.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <stdarg.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

/* ---- helpers ---------------------------------------------------------------------------------------------- */

/* (init's stdio_to_kmsg is no use for this: /dev/kmsg_debug exists only on debuggable builds, and a core domain
 * needs a policy rule to keep the descriptor across exec, so on a user build stderr is /dev/null) */
void hwd_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
#ifdef __ANDROID__
    __android_log_vprint(ANDROID_LOG_INFO, "hypnos-hwd", fmt, ap);
#else
    fputs("hypnos-hwd: ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
#endif
    va_end(ap);
}

void hwd_join(char *out, size_t n, const char *root, const char *rel)
{
    while (*rel == '/')
        rel++;
    snprintf(out, n, "%s/%s", root, rel);
}

int hwd_read_line(const char *path, char *buf, size_t n)
{
    FILE *f = fopen(path, "re");
    if (!f)
        return -1;
    if (!fgets(buf, (int)n, f)) {
        fclose(f);
        return -1;
    }
    fclose(f);
    buf[strcspn(buf, "\r\n")] = 0;
    return 0;
}

int hwd_read_long(const char *path, long *v)
{
    char b[64];
    char *end;
    long r;
    if (hwd_read_line(path, b, sizeof b))
        return -1;
    errno = 0;
    r = strtol(b, &end, 10);
    if (errno || end == b)
        return -1;   /* *v as it was: callers start it at their "unknown" (-1), never a half-parsed 0 */
    *v = r;
    return 0;
}

int hwd_write_str(const char *path, const char *s)
{
    FILE *f;
    int r;
    if (access(path, F_OK))
        return -1;
    f = fopen(path, "we");
    if (!f)
        return -1;
    r = fputs(s, f) < 0 ? -1 : 0;
    if (fputc('\n', f) == EOF)
        r = -1;
    if (fclose(f))
        r = -1;
    return r;
}

int hwd_write_long(const char *path, long v)
{
    char b[32];
    snprintf(b, sizeof b, "%ld", v);
    return hwd_write_str(path, b);
}

static int exists(const char *path)
{
    return access(path, F_OK) == 0;
}

static void sysp(const struct hwd *h, char *out, size_t n, const char *rel)
{
    hwd_join(out, n, h->cfg.sys, rel);
}

static int clamp(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static void copy(char *dst, size_t n, const char *src)
{
    snprintf(dst, n, "%s", src);
}

/* a word in a space separated list (scaling_available_governors) */
static int has_word(const char *list, const char *word)
{
    size_t l = strlen(word);
    const char *p = list;
    if (!l)
        return 0;
    while ((p = strstr(p, word))) {
        if ((p == list || isspace((unsigned char)p[-1])) && (!p[l] || isspace((unsigned char)p[l])))
            return 1;
        p += l;
    }
    return 0;
}

/* entries of <dir> whose names match <pattern>, sorted, as full paths */
static int list_dir(const char *dir, const char *pattern, char out[][HWD_PATH], int max)
{
    struct dirent **ents;
    int n = scandir(dir, &ents, NULL, alphasort), k = 0;
    if (n < 0)
        return 0;
    for (int i = 0; i < n; i++) {
        if (k < max && ents[i]->d_name[0] != '.' && !fnmatch(pattern, ents[i]->d_name, 0))
            snprintf(out[k++], HWD_PATH, "%s/%s", dir, ents[i]->d_name);
        free(ents[i]);
    }
    free(ents);
    return k;
}

static int is_trips(const struct hwd *h);
static int is_pwm(const struct hwd *h);

/* ---- configuration ---------------------------------------------------------------------------------------- */

void hwd_config_defaults(struct hwd_config *c)
{
    const char *e;
    memset(c, 0, sizeof *c);
    copy(c->sys, sizeof c->sys, (e = getenv("HYPNOS_SYS")) && *e ? e : "/sys");
    copy(c->proc, sizeof c->proc, (e = getenv("HYPNOS_PROC")) && *e ? e : "/proc");
    copy(c->dev, sizeof c->dev, (e = getenv("HYPNOS_DEV")) && *e ? e : "/dev");
    copy(c->state_file, sizeof c->state_file,
         (e = getenv("HYPNOS_HWD_STATE")) && *e ? e : "/data/misc/hypnos/hwd.state");
    copy(c->led_order, sizeof c->led_order, "auto");
    copy(c->fan_backend, sizeof c->fan_backend, "auto");
    /* the AYN button under the bottom screen: KEY_F24 on gpio-keys (thor-aynkey measured it on LineageOS) */
    copy(c->home_keys, sizeof c->home_keys, "194");
    copy(c->home_devices, sizeof c->home_devices, "gpio-keys");
    c->home_hold_ms = 3000;
    c->fan_interval_ms = 3000;
    c->gpu_boost_hz = 1000000000L;
    c->gpu_stock_hz = 680000000L;
}

/* hwd.conf: "key = value" lines, '#' comments */
int hwd_config_load(struct hwd_config *c, const char *file)
{
    char line[600];
    FILE *f = fopen(file, "re");
    if (!f)
        return -1;
    while (fgets(line, sizeof line, f)) {
        char *k = line, *v, *eq, *end;
        line[strcspn(line, "\r\n")] = 0;
        while (isspace((unsigned char)*k))
            k++;
        if (!*k || *k == '#' || !(eq = strchr(k, '=')))
            continue;
        *eq = 0;
        v = eq + 1;
        for (end = eq - 1; end >= k && isspace((unsigned char)*end); end--)
            *end = 0;
        while (isspace((unsigned char)*v))
            v++;
        for (end = v + strlen(v) - 1; end >= v && isspace((unsigned char)*end); end--)
            *end = 0;
#define STR(name) else if (!strcmp(k, #name)) copy(c->name, sizeof c->name, v)
#define NUM(name) else if (!strcmp(k, #name)) c->name = atol(v)
        if (0) {}
        STR(fan_pwm); STR(backlight_top); STR(backlight_bottom); STR(gpu_devfreq); STR(led_nodes); STR(led_order); STR(fan_backend);
        STR(home_keys); STR(home_devices); STR(state_file); STR(cpu_floor_khz);
        NUM(home_hold_ms); NUM(fan_interval_ms); NUM(gpu_boost_hz); NUM(gpu_stock_hz);
#undef STR
#undef NUM
    }
    fclose(f);
    if (c->home_hold_ms < 100)
        c->home_hold_ms = 3000;
    if (c->fan_interval_ms < 100)
        c->fan_interval_ms = 3000;
    if (strcmp(c->led_order, "rgb") && strcmp(c->led_order, "bgr"))
        copy(c->led_order, sizeof c->led_order, "auto");
    return 0;
}

/* ---- probing ---------------------------------------------------------------------------------------------- */

/* the trip points bound to the pwm-fan cooling device (thor-fanctl's discover(): zone/cdevN/type == pwm-fan, its
 * trip in cdevN_trip_point), found by type, never by number: cooling_device numbering moves between boots */
static void probe_trips(struct hwd *h)
{
    char dir[HWD_PATH], z[256][HWD_PATH], c[32][HWD_PATH], p[HWD_PATH + 64], type[64], ztype[32];
    long tp, v;
    int nz;
    h->ntrips = 0;
    h->fan_cdev[0] = 0;
    sysp(h, dir, sizeof dir, "class/thermal");
    nz = list_dir(dir, "cooling_device*", z, 256);
    for (int i = 0; i < nz; i++) {
        snprintf(p, sizeof p, "%s/type", z[i]);
        if (!hwd_read_line(p, type, sizeof type) && !strcmp(type, "pwm-fan")) {
            copy(h->fan_cdev, sizeof h->fan_cdev, z[i]);
            break;
        }
    }
    nz = list_dir(dir, "thermal_zone*", z, 256);
    for (int i = 0; i < nz && h->ntrips < HWD_MAX_TRIPS; i++) {
        int nc;
        snprintf(p, sizeof p, "%s/type", z[i]);
        if (hwd_read_line(p, ztype, sizeof ztype))
            continue;
        nc = list_dir(z[i], "cdev*", c, 32);
        for (int k = 0; k < nc && h->ntrips < HWD_MAX_TRIPS; k++) {
            size_t l = strlen(c[k]);
            if ((l > 11 && !strcmp(c[k] + l - 11, "_trip_point")) || (l > 7 && !strcmp(c[k] + l - 7, "_weight")))
                continue;
            snprintf(p, sizeof p, "%s/type", c[k]);
            if (hwd_read_line(p, type, sizeof type) || strcmp(type, "pwm-fan"))
                continue;
            snprintf(p, sizeof p, "%s_trip_point", c[k]);
            if (hwd_read_long(p, &tp) || tp < 0)
                continue;
            snprintf(p, sizeof p, "%s/trip_point_%ld_temp", z[i], tp);
            if (hwd_read_long(p, &v) || access(p, W_OK))
                continue;
            copy(h->trip_path[h->ntrips], HWD_PATH, p);
            copy(h->trip_zone[h->ntrips], sizeof h->trip_zone[0], ztype);
            h->trip_orig[h->ntrips++] = v;
        }
    }
}

/* the trips as the kernel had them at boot: recorded once per boot (the boot id beside them), so a restarted daemon
 * never takes its own moved trips for the originals (thor-fanctl's capture at boot) */
static void trips_originals(struct hwd *h)
{
    char bootid[64] = "", p[HWD_PATH + 16], line[HWD_PATH + 64], path[HWD_PATH];
    FILE *f;
    long v;
    hwd_join(p, sizeof p, h->cfg.proc, "sys/kernel/random/boot_id");
    hwd_read_line(p, bootid, sizeof bootid);
    snprintf(p, sizeof p, "%s.trips", h->cfg.state_file);
    if ((f = fopen(p, "re"))) {
        int same = fgets(line, sizeof line, f) && !strncmp(line, "boot ", 5) &&
                   (line[strcspn(line, "\n")] = 0, !strcmp(line + 5, bootid));
        /* a value no trip has (a damaged file) is not taken: the trip keeps the value read now, which is never above
         * its boot value (only usb-therm's is ever raised). 150 C: past any fan trip a kernel sets; a trip
         * written that high would keep the fan off */
        while (same && fgets(line, sizeof line, f))
            if (sscanf(line, "%511s %ld", path, &v) == 2 && v >= 0 && v <= 150000)
                for (int i = 0; i < h->ntrips; i++)
                    if (!strcmp(h->trip_path[i], path))
                        h->trip_orig[i] = v;
        fclose(f);
        if (same)
            return;
    }
    {   /* atomically: a daemon killed mid-write must not leave a short list that a restart in the same boot takes
         * for the boot values (the missing trips would then take their moved values as the originals) */
        size_t cap = (size_t)h->ntrips * (HWD_PATH + 32) + 128, o;
        char *text = malloc(cap);
        if (!text)
            return;
        o = (size_t)snprintf(text, cap, "boot %s\n", bootid);
        for (int i = 0; i < h->ntrips && o < cap; i++)
            o += (size_t)snprintf(text + o, cap - o, "%s %ld\n", h->trip_path[i], h->trip_orig[i]);
        if (hwd_write_file_atomic(p, text))   /* a restart in this boot would take moved trips for the boot's */
            hwd_log("could not record the boot trips in %s: %s", p, strerror(errno));
        free(text);
    }
}

static void probe_fan(struct hwd *h)
{
    char dir[HWD_PATH], hw[16][HWD_PATH], p[HWD_PATH + 16], name[64];
    int n;
    h->fan_pwm[0] = 0;
    if (h->cfg.fan_pwm[0]) {
        sysp(h, h->fan_pwm, sizeof h->fan_pwm, h->cfg.fan_pwm);
        if (!exists(h->fan_pwm))
            h->fan_pwm[0] = 0;
        return;
    }
    /* the pwm-fan driver's hwmon ("pwmfan"), else the first hwmon with a pwm1 (handheld's has_fan) */
    sysp(h, dir, sizeof dir, "class/hwmon");
    n = list_dir(dir, "hwmon*", hw, 16);
    for (int pass = 0; pass < 2 && !h->fan_pwm[0]; pass++)
        for (int i = 0; i < n; i++) {
            snprintf(p, sizeof p, "%s/name", hw[i]);
            if (pass == 0 && (hwd_read_line(p, name, sizeof name) || strcmp(name, "pwmfan")))
                continue;
            snprintf(p, sizeof p, "%s/pwm1", hw[i]);
            if (exists(p)) {
                copy(h->fan_pwm, sizeof h->fan_pwm, p);
                break;
            }
        }
}

static void probe_zones(struct hwd *h)
{
    char dir[HWD_PATH], z[HWD_MAX_ZONES * 2][HWD_PATH], p[HWD_PATH + 16], type[64];
    int n;
    sysp(h, dir, sizeof dir, "class/thermal");
    n = list_dir(dir, "thermal_zone*", z, HWD_MAX_ZONES * 2);
    h->nzones = 0;
    for (int i = 0; i < n && h->nzones < HWD_MAX_ZONES; i++) {
        snprintf(p, sizeof p, "%s/type", z[i]);
        if (hwd_read_line(p, type, sizeof type))
            continue;
        /* ROCKNIX's fancontrol: cpu* and gpuss* (mainline: cpu0-top-thermal, gpuss0-thermal; a Qualcomm vendor
         * kernel: cpu-0-0-0, gpuss-0) */
        if (!strncasecmp(type, "cpu", 3) || !strncasecmp(type, "gpu", 3))
            snprintf(h->zones[h->nzones++], HWD_PATH, "%s/temp", z[i]);
    }
}

/* the zones STATS reports (the hottest CPU and GPU one): a type starting with cpu/gpu, or with -cpu/-gpu in it */
static void probe_stat_zones(struct hwd *h)
{
    char dir[HWD_PATH], z[HWD_MAX_STAT_ZONES][HWD_PATH], p[HWD_PATH + 16], type[64];
    int n;
    sysp(h, dir, sizeof dir, "class/thermal");
    n = list_dir(dir, "thermal_zone[0-9]*", z, HWD_MAX_STAT_ZONES);
    h->nstat_zones = 0;
    for (int i = 0; i < n; i++) {
        const char *num = strrchr(z[i], '/') + 1 + strlen("thermal_zone");
        snprintf(p, sizeof p, "%s/type", z[i]);
        if (hwd_read_line(p, type, sizeof type))
            continue;
        if (!strncasecmp(type, "cpu", 3) || strstr(type, "-cpu"))
            h->stat_zone_gpu[h->nstat_zones] = 0;
        else if (!strncasecmp(type, "gpu", 3) || strstr(type, "-gpu"))
            h->stat_zone_gpu[h->nstat_zones] = 1;
        else
            continue;
        h->stat_zone[h->nstat_zones++] = atoi(num);
    }
}

static void probe_gpu(struct hwd *h)
{
    char dir[HWD_PATH], d[16][HWD_PATH];
    int n;
    h->gpu[0] = 0;
    if (h->cfg.gpu_devfreq[0]) {
        sysp(h, h->gpu, sizeof h->gpu, h->cfg.gpu_devfreq);
        return;
    }
    /* AYN's vendor kernel: kgsl's devfreq (its devfreq class name is "3d00000.qcom,kgsl-3d0"; a "*gpu*" match there
     * would find the GPU's bus-bandwidth devfreq, gpubw, instead) */
    sysp(h, dir, sizeof dir, "class/kgsl/kgsl-3d0/devfreq");
    if (exists(dir)) {
        copy(h->gpu, sizeof h->gpu, dir);
        return;
    }
    /* mainline msm: 3d00000.gpu */
    sysp(h, dir, sizeof dir, "class/devfreq");
    n = list_dir(dir, "*.gpu", d, 16);
    if (n)
        copy(h->gpu, sizeof h->gpu, d[0]);
}

static void add_ring(struct hwd *h, const char *name, const char *order)
{
    char p[HWD_PATH], rel[200];
    snprintf(rel, sizeof rel, "class/leds/%s", name);
    sysp(h, p, sizeof p, rel);
    if (!exists(p) || h->nrings >= HWD_LED_RINGS)
        return;
    copy(h->rings[h->nrings], HWD_PATH, p);
    copy(h->ring_order[h->nrings++], 4, strcmp(h->cfg.led_order, "auto") ? h->cfg.led_order : order);
}

/* the stick lights. AYN's vendor kernel (LineageOS): left:stick:0-3 and right:stick:0-3, one per LED, multi_intensity
 * "R G B" (LineageOS's hardware/ayn: AynParts' LightUtils, charger_rgb); where a kernel has only one per side,
 * left:stick / right:stick, and left:strip / right:strip beside them. Mainline with ROCKNIX's device tree: rgb:l1-4
 * and rgb:r1-4 (leds-group-multicolor), whose channels are wired blue, green, red (handheld's rings()) */
static void probe_rings(struct hwd *h)
{
    static const char *ayn_led[] = {"left:stick:0", "left:stick:1", "left:stick:2", "left:stick:3", "right:stick:0",
                                    "right:stick:1", "right:stick:2", "right:stick:3", NULL};
    static const char *ayn_side[] = {"left:stick", "right:stick", NULL};
    static const char *ayn_strip[] = {"left:strip", "right:strip", NULL};
    static const char *mainline[] = {"rgb:l1", "rgb:l2", "rgb:l3", "rgb:l4", "rgb:r1", "rgb:r2", "rgb:r3", "rgb:r4", NULL};
    h->nrings = 0;
    if (h->cfg.led_nodes[0]) {
        char buf[sizeof h->cfg.led_nodes], *save = NULL;
        copy(buf, sizeof buf, h->cfg.led_nodes);
        for (char *t = strtok_r(buf, " ,", &save); t; t = strtok_r(NULL, " ,", &save))
            add_ring(h, t, strncmp(t, "rgb:", 4) ? "rgb" : "bgr");
        return;
    }
    for (int i = 0; ayn_led[i]; i++)
        add_ring(h, ayn_led[i], "rgb");
    if (!h->nrings)
        for (int i = 0; ayn_side[i]; i++)
            add_ring(h, ayn_side[i], "rgb");
    for (int i = 0; ayn_strip[i]; i++)
        add_ring(h, ayn_strip[i], "rgb");
    if (!h->nrings)
        for (int i = 0; mainline[i]; i++)
            add_ring(h, mainline[i], "bgr");
    if (!h->nrings) {   /* handheld's platform path */
        char p[HWD_PATH], rel[200];
        for (int s = 0; s < 2; s++)
            for (int i = 1; i <= 4; i++) {
                snprintf(rel, sizeof rel, "devices/platform/multi-led%c%d/leds/rgb:%c%d", "lr"[s], i, "lr"[s], i);
                sysp(h, p, sizeof p, rel);
                if (exists(p) && h->nrings < HWD_LED_RINGS) {
                    copy(h->rings[h->nrings], HWD_PATH, p);
                    copy(h->ring_order[h->nrings++], 4, "bgr");
                }
            }
    }
}

static char default_cpu_gov[HWD_MAX_POLICIES][32];
static char default_gpu_gov[32];

void hwd_probe(struct hwd *h)
{
    char dir[HWD_PATH], p[HWD_PATH + 32];
    probe_fan(h);
    probe_trips(h);
    if (!strcmp(h->cfg.fan_backend, "auto"))
        copy(h->fan_backend, sizeof h->fan_backend, h->ntrips ? "trips" : h->fan_pwm[0] ? "pwm" : "none");
    else
        copy(h->fan_backend, sizeof h->fan_backend, h->cfg.fan_backend);
    if (!strcmp(h->fan_backend, "trips"))
        trips_originals(h);
    probe_zones(h);
    probe_stat_zones(h);
    probe_gpu(h);
    probe_rings(h);
    sysp(h, dir, sizeof dir, "devices/system/cpu/cpufreq");
    h->npolicies = list_dir(dir, "policy[0-9]*", h->policies, HWD_MAX_POLICIES);
    /* the governors the kernel started with: what a profile falls back to where its own isn't offered (a vendor
     * kernel's "walt" instead of schedutil, kgsl's "msm-adreno-tz" instead of simple_ondemand) */
    for (int i = 0; i < h->npolicies; i++) {
        snprintf(p, sizeof p, "%s/scaling_governor", h->policies[i]);
        if (hwd_read_line(p, default_cpu_gov[i], sizeof default_cpu_gov[i]))
            default_cpu_gov[i][0] = 0;
    }
    if (h->gpu[0]) {
        snprintf(p, sizeof p, "%s/governor", h->gpu);
        if (hwd_read_line(p, default_gpu_gov, sizeof default_gpu_gov))
            default_gpu_gov[0] = 0;
    }
    h->fan_last = -1;
}

void hwd_caps(struct hwd *h, char *out, size_t n)
{
    long v, m;
    out[0] = 0;
    if (is_trips(h))
        strncat(out, "fan fan_trips ", n - strlen(out) - 1);
    else if (is_pwm(h))
        strncat(out, "fan fan_pwm ", n - strlen(out) - 1);
    if (h->nrings)
        strncat(out, "leds ", n - strlen(out) - 1);
    if (h->npolicies)
        strncat(out, "perf ", n - strlen(out) - 1);
    if (hwd_gpu_boost_available(h))
        strncat(out, "gpuboost ", n - strlen(out) - 1);
    if (!hwd_backlight_get(h, "top", &v, &m))
        strncat(out, "backlight_top ", n - strlen(out) - 1);
    if (!hwd_backlight_get(h, "bottom", &v, &m))
        strncat(out, "backlight_bottom ", n - strlen(out) - 1);
    if (h->nzones)
        strncat(out, "temps ", n - strlen(out) - 1);
    if (*out)
        out[strlen(out) - 1] = 0;
}

/* ---- state ------------------------------------------------------------------------------------------------ */

void hwd_state_defaults(struct hwd_state *s)
{
    memset(s, 0, sizeof *s);
    copy(s->fan_mode, sizeof s->fan_mode, "quiet");      /* handheld boot: ${f:-quiet} */
    s->fan_manual_pct = 50;
    copy(s->leds_mode, sizeof s->leds_mode, "system");   /* ${l:-system} */
    s->leds_rgb = 0x8a58ea;                              /* HypnOS violet (branding/hypnos) */
    s->leds_level = 140;                                 /* medium */
    s->leds_screen_level = 255;                          /* until the launcher says otherwise */
    copy(s->leds_effect, sizeof s->leds_effect, "none");
    copy(s->perf, sizeof s->perf, "balanced");
}

int hwd_state_load(struct hwd *h)
{
    char line[200];
    FILE *f = fopen(h->cfg.state_file, "re");
    struct hwd_state *s = &h->st;
    if (!f)
        return -1;
    while (fgets(line, sizeof line, f)) {
        char *v = strchr(line, '=');
        line[strcspn(line, "\r\n")] = 0;
        if (!v)
            continue;
        *v++ = 0;
        if (!strcmp(line, "fan_mode")) copy(s->fan_mode, sizeof s->fan_mode, v);
        else if (!strcmp(line, "fan_manual_pct")) s->fan_manual_pct = clamp(atoi(v), 0, 100);
        else if (!strcmp(line, "leds_mode")) copy(s->leds_mode, sizeof s->leds_mode, v);
        else if (!strcmp(line, "leds_rgb")) s->leds_rgb = (unsigned)strtoul(v, NULL, 16) & 0xffffff;
        else if (!strcmp(line, "leds_level")) s->leds_level = clamp(atoi(v), 0, 255);
        else if (!strcmp(line, "leds_effect")) copy(s->leds_effect, sizeof s->leds_effect, v);
        else if (!strcmp(line, "perf")) copy(s->perf, sizeof s->perf, v);
        else if (!strcmp(line, "gpu_boost")) s->gpu_boost = atoi(v) ? 1 : 0;
        else if (!strcmp(line, "fan_curve")) copy(s->fan_curve, sizeof s->fan_curve, v);
        else if (!strcmp(line, "leds_follow")) s->leds_follow = atoi(v) ? 1 : 0;
    }
    fclose(f);
    /* a value no version of this daemon writes (a damaged or hand-edited file): the default, rather than a mode
     * that every check of the lights then treats as none of the known ones */
    if (strcmp(s->leds_mode, "off") && strcmp(s->leds_mode, "battery") && strcmp(s->leds_mode, "system") &&
        strcmp(s->leds_mode, "color") && strcmp(s->leds_mode, "screen"))
        copy(s->leds_mode, sizeof s->leds_mode, "system");
    if (strcmp(s->leds_effect, "none") && strcmp(s->leds_effect, "breathe"))
        copy(s->leds_effect, sizeof s->leds_effect, "none");
    {   /* a curve FAN CURVE would refuse: none (custom is then moderate), never a fan held at 0 on the pwm backend */
        int tc[8], pc[8];
        if (s->fan_curve[0] && hwd_fan_curve_parse(s->fan_curve, tc, pc, 8) < 0)
            s->fan_curve[0] = 0;
    }
    return 0;
}

/* written to <file>.new, flushed to storage, then renamed over <file>: a power cut leaves the old file or the new
 * one, never an empty one. 0, or -1 with errno */
int hwd_write_file_atomic(const char *file, const char *text)
{
    char tmp[HWD_PATH + 16];
    FILE *f;
    int bad;
    snprintf(tmp, sizeof tmp, "%s.new", file);
    if (!(f = fopen(tmp, "we")))
        return -1;
    bad = fputs(text, f) < 0;
    bad |= fflush(f) != 0;
    bad |= fsync(fileno(f)) != 0;
    bad |= fclose(f) != 0;
    if (bad || rename(tmp, file)) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

int hwd_state_save(const struct hwd *h)
{
    /* what was last written: an unchanged state is not written again ("LEDS SCREEN" comes a few times a second
     * and changes nothing kept; every command that succeeds asks for a save) */
    static char last[1024];
    char text[1024], dir[HWD_PATH];
    const struct hwd_state *s = &h->st;
    char *slash;
    snprintf(text, sizeof text, "fan_mode=%s\nfan_manual_pct=%d\nleds_mode=%s\nleds_rgb=%06x\nleds_level=%d\n"
             "leds_effect=%s\nperf=%s\ngpu_boost=%d\nfan_curve=%s\nleds_follow=%d\n",
             s->fan_mode, s->fan_manual_pct, s->leds_mode, s->leds_rgb, s->leds_level, s->leds_effect, s->perf,
             s->gpu_boost, s->fan_curve, s->leds_follow);
    if (!strcmp(text, last))
        return 0;
    copy(dir, sizeof dir, h->cfg.state_file);
    if ((slash = strrchr(dir, '/'))) {
        *slash = 0;
        mkdir(dir, 0770);
    }
    if (hwd_write_file_atomic(h->cfg.state_file, text))
        return -1;
    copy(last, sizeof last, text);
    return 0;
}

void hwd_apply_all(struct hwd *h)
{
    char fan[16], perf[16];
    /* (copies: hwd_fan_mode and hwd_perf write the name they are given into h->st, and snprintf from a buffer
     * into itself is undefined) */
    copy(fan, sizeof fan, h->st.fan_mode);
    if (hwd_fan_mode(h, fan))
        hwd_fan_mode(h, "quiet");
    hwd_leds_apply(h);
    copy(perf, sizeof perf, h->st.perf);
    if (hwd_perf(h, perf))
        hwd_perf(h, "balanced");   /* a profile the state file names but this daemon doesn't have */
    if (h->st.gpu_boost)
        hwd_gpu_boost(h, 1);
}

/* ---- fan -------------------------------------------------------------------------------------------------- */

int hwd_soc_temp_mc(struct hwd *h)
{
    long s = 0, v;
    int n = 0;
    for (int i = 0; i < h->nzones; i++)
        if (!hwd_read_long(h->zones[i], &v)) {
            s += v;
            n++;
        }
    return n ? (int)(s / n) : 0;
}

static int hottest_mc(struct hwd *h)
{
    long m = 0, v;
    for (int i = 0; i < h->nzones; i++)
        if (!hwd_read_long(h->zones[i], &v) && v > m)
            m = v;
    return (int)m;
}

/* whether any of the fan's zones gives a temperature now */
static int zones_readable(struct hwd *h)
{
    long v;
    for (int i = 0; i < h->nzones; i++)
        if (!hwd_read_long(h->zones[i], &v))
            return 1;
    return 0;
}

/* ROCKNIX's SM8550 curves (handheld's fan_loop): a speed for each step of temperature, the profile moving the steps */
static int fan_curve(const char *mode, int t)
{
    int base = !strcmp(mode, "aggressive") ? 50 : !strcmp(mode, "quiet") ? 60 : 55;
    int top = base == 60 ? 95 : base + 30;
    if (t > top) return 255;
    if (t > base + 25) return 204;
    if (t > base + 20) return 153;
    if (t > base + 15) return 119;
    if (t > base + 10) return 102;
    if (t > base + 5) return 77;
    if (t > base) return 51;
    return 0;
}

static void fan_write(struct hwd *h, int v)
{
    if (!h->fan_pwm[0] || v == h->fan_last)
        return;
    if (!hwd_write_long(h->fan_pwm, v))
        h->fan_last = v;
}

static int is_trips(const struct hwd *h)
{
    return !strcmp(h->fan_backend, "trips");
}

static int is_pwm(const struct hwd *h)
{
    return !strcmp(h->fan_backend, "pwm") && h->fan_pwm[0];
}

/* ---- the custom curve ("FAN CURVE"): 2-8 points "<C>:<%>", temperatures rising (30-100 C), speeds never
 * falling (0-100 %). AYN's stock ROM has the same in its fan settings (Smart, then Edit: temperature-to-speed
 * points). Flat beyond the first and the last point. */
int hwd_fan_curve_parse(const char *spec, int *temp_c, int *pct, int max)
{
    char buf[160], *save = NULL;
    int n = 0;
    if (strlen(spec) >= sizeof buf)   /* (cut short, its last point could still parse, as another number) */
        return -1;
    snprintf(buf, sizeof buf, "%s", spec);
    for (char *t = strtok_r(buf, ",", &save); t; t = strtok_r(NULL, ",", &save)) {
        int a, b;
        char extra;
        if (n >= max || sscanf(t, "%d:%d%c", &a, &b, &extra) != 2 || a < 30 || a > 100 || b < 0 || b > 100)
            return -1;
        if (n && (a <= temp_c[n - 1] || b < pct[n - 1]))
            return -1;
        temp_c[n] = a;
        pct[n++] = b;
    }
    return n >= 2 ? n : -1;
}

/* the curve's speed at t C */
static int curve_pct_at(const char *spec, int t)
{
    int tc[8], pc[8], n = hwd_fan_curve_parse(spec, tc, pc, 8);
    if (n < 2)
        return 0;
    if (t <= tc[0])
        return pc[0];
    for (int i = 1; i < n; i++)
        if (t <= tc[i])
            return pc[i - 1] + (pc[i] - pc[i - 1]) * (t - tc[i - 1]) / (tc[i] - tc[i - 1]);
    return pc[n - 1];
}

/* the lowest temperature (millidegrees) at which the curve reaches pct, or -1 if it never does */
static long curve_temp_for(const char *spec, int pct)
{
    int tc[8], pc[8], n = hwd_fan_curve_parse(spec, tc, pc, 8);
    if (n < 2 || pc[n - 1] < pct)
        return -1;
    if (pc[0] >= pct)
        return tc[0] * 1000L;
    for (int i = 1; i < n; i++)
        if (pc[i] >= pct)
            return tc[i - 1] * 1000L + (long)(tc[i] - tc[i - 1]) * 1000L * (pct - pc[i - 1]) / (pc[i] - pc[i - 1]);
    return -1;
}

/* the "pwm" backend (a kernel where nothing else drives the fan: mainline with ROCKNIX's device tree), every
 * fan_interval_ms */
void hwd_fan_tick(struct hwd *h)
{
    int t, v;
    if (!is_pwm(h))
        return;
    t = hwd_soc_temp_mc(h) / 1000;
    if (h->st.suspended)   /* the screens off: quiet, but the heat check below still holds (Android may still run) */
        v = 0;
    else if (!strcmp(h->st.fan_mode, "max"))
        v = 255;
    else if (!strcmp(h->st.fan_mode, "off"))
        v = 0;
    else if (!strcmp(h->st.fan_mode, "manual"))
        v = h->st.fan_manual_pct * 255 / 100;
    else if (!strcmp(h->st.fan_mode, "custom") && h->st.fan_curve[0])
        v = curve_pct_at(h->st.fan_curve, t) * 255 / 100;
    else
        v = fan_curve(h->st.fan_mode, t);
    /* off, manual and the screens off still give way to heat: on this backend this loop is all that spins the fan.
     * So does a temperature that can't be read (every zone found at start now failing): read as 0 C it would stop
     * the fan */
    if (hottest_mc(h) / 1000 >= 90 || (h->nzones && !zones_readable(h)))
        v = 255;
    fan_write(h, v);
}

/* The "trips" backend (AYN's vendor kernel, LineageOS): the fan is a thermal cooling device that the step_wise
 * governor drives from several zones; a write to pwm1 is undone at its next evaluation. A profile moves the trips
 * bound to the fan instead, as thor-fanctl does (Apache-2.0, github.com/Wingdom/thor-features, thor-fanctl/fanctl's
 * plan_for_mode), with its invariants: a CPU/GPU trip is only ever lowered from its boot value (more cooling, never
 * less) and not under 40 C; usb-therm, whose stock 43 C trip (from Qualcomm's reference design) spins the fan at
 * idle while charging, goes to 60 C and stays within 35-70 C. Every trip is written on each apply, which also makes
 * each zone evaluate again (the zones don't poll: a fan state latched before the change would otherwise stay).
 *   stock       the boot values
 *   quiet       ladder as at boot, usb-therm fixed (fanctl's quiet)
 *   moderate    ladder 5 C sooner (fanctl's balanced)
 *   aggressive  ladder 10 C sooner (fanctl's performance)
 *   max         ladder 30 C sooner, floored at 40 C: the fan runs from 40 C */
static long trip_target(const struct hwd *h, int i, const char *mode, long usb_first_orig, int usb_first)
{
    long orig = h->trip_orig[i], v, off;
    if (!strcmp(mode, "stock"))
        return orig;
    if (!strcmp(h->trip_zone[i], "usb-therm")) {
        if (usb_first)
            v = 60000;
        else {
            long d = orig - usb_first_orig;
            v = 60000 + (d < 2000 ? 2000 : d);
        }
        return v > 70000 ? 70000 : v < 35000 ? 35000 : v;
    }
    off = !strcmp(mode, "moderate") ? -5000 : !strcmp(mode, "aggressive") ? -10000 : !strcmp(mode, "max") ? -30000 : 0;
    v = orig + off;
    if (v < 40000)
        v = 40000;
    if (v > orig)   /* never above the boot value */
        v = orig;
    return v;
}

/* custom on the "trips" backend: a zone's fan trips, in the order of their boot values, stand for the fan's steps
 * up its cooling states; the k-th of n moves to where the curve reaches k/n of full speed. The profiles' invariants
 * hold: never above the boot value, never under 40 C, and a zone's trips keep their order (1 C apart where the
 * boot values allow). So a curve can only bring the fan in sooner than LineageOS's ladder, never later: the
 * kernel's protection stays. A step the curve never reaches keeps its boot value. usb-therm is planned as quiet. */
static void custom_plan(const struct hwd *h, long *target)
{
    int done[HWD_MAX_TRIPS] = {0};
    for (int i = 0; i < h->ntrips; i++) {
        char zone[HWD_PATH], z2[HWD_PATH];
        int idx[HWD_MAX_TRIPS], n = 0;
        long prev = -1;
        if (done[i] || !strcmp(h->trip_zone[i], "usb-therm"))
            continue;
        copy(zone, sizeof zone, h->trip_path[i]);
        *strrchr(zone, '/') = 0;
        for (int j = 0; j < h->ntrips; j++) {
            copy(z2, sizeof z2, h->trip_path[j]);
            *strrchr(z2, '/') = 0;
            if (strcmp(zone, z2))
                continue;
            done[j] = 1;
            idx[n++] = j;
        }
        /* by boot value (insertion sort: a zone has a handful) */
        for (int a = 1; a < n; a++)
            for (int b = a; b > 0 && h->trip_orig[idx[b]] < h->trip_orig[idx[b - 1]]; b--) {
                int t = idx[b];
                idx[b] = idx[b - 1];
                idx[b - 1] = t;
            }
        for (int k = 0, rank = 0; k < n; k++) {
            int j = idx[k], same = 0;
            long orig = h->trip_orig[j], v;
            /* the same trip bound twice (two cooling ranges on one trip) is one step */
            for (int d = 0; d < k; d++)
                if (!strcmp(h->trip_path[idx[d]], h->trip_path[j])) {
                    target[j] = target[idx[d]];
                    same = 1;
                }
            if (same)
                continue;
            rank++;
            v = curve_temp_for(h->st.fan_curve, rank * 100 / n);
            if (v < 0 || v > orig)
                v = orig;
            if (v < 40000)
                v = 40000;
            if (prev >= 0 && v < prev + 1000)
                v = prev + 1000 > orig ? orig : prev + 1000;
            target[j] = prev = v;
        }
    }
}

static int trips_apply(struct hwd *h, const char *mode)
{
    long usb_first_orig = 0, custom[HWD_MAX_TRIPS];
    int usb_seen = 0, bad = 0, is_custom = !strcmp(mode, "custom");
    if (is_custom)
        custom_plan(h, custom);
    for (int i = 0; i < h->ntrips; i++) {
        int first = 0;
        long v, back;
        if (!strcmp(h->trip_zone[i], "usb-therm") && !usb_seen) {
            usb_seen = first = 1;
            usb_first_orig = h->trip_orig[i];
        }
        if (is_custom && strcmp(h->trip_zone[i], "usb-therm"))
            v = custom[i];
        else
            v = trip_target(h, i, is_custom ? "quiet" : mode, usb_first_orig, first);
        /* verified by reading it back, not by the write's status (thor-fanctl) */
        if (hwd_write_long(h->trip_path[i], v) || hwd_read_long(h->trip_path[i], &back) || back != v)
            bad++;
    }
    return bad ? -1 : 0;
}

int hwd_fan_mode(struct hwd *h, const char *mode)
{
    static const char *modes[] = {"quiet", "moderate", "aggressive", "max", "off", "manual", "stock", "custom", NULL};
    /* the stock ROM's names: Smart is its automatic curve (the kernel's ladder: our quiet), Sports full cooling */
    if (!strcmp(mode, "smart"))
        mode = "quiet";
    else if (!strcmp(mode, "sports"))
        mode = "max";
    char en[HWD_PATH + 16];
    int ok = 0;
    for (int i = 0; modes[i]; i++)
        ok |= !strcmp(mode, modes[i]);
    if (!ok)
        return -1;
    /* custom without points is moderate (handheld's "custom" was ROCKNIX's own curve file) */
    if (!strcmp(mode, "custom") && !h->st.fan_curve[0])
        mode = "moderate";
    if (is_trips(h)) {
        /* the kernel keeps the fan: no "off", and no fixed speed */
        if (!strcmp(mode, "off") || !strcmp(mode, "manual"))
            return -2;
        copy(h->st.fan_mode, sizeof h->st.fan_mode, mode);
        return trips_apply(h, mode) ? -3 : 0;
    }
    if (!is_pwm(h))
        return -2;
    if (!strcmp(mode, "stock"))
        mode = "quiet";
    copy(h->st.fan_mode, sizeof h->st.fan_mode, mode);
    snprintf(en, sizeof en, "%s_enable", h->fan_pwm);
    hwd_write_long(en, 1);   /* manual control of the PWM */
    h->fan_last = -1;
    hwd_fan_tick(h);
    return 0;
}

int hwd_fan_curve(struct hwd *h, const char *spec)
{
    int tc[8], pc[8];
    /* one that doesn't fit would be kept cut short: a curve other than the one checked, or none (no fan at all on
     * the pwm backend) */
    if (strlen(spec) >= sizeof h->st.fan_curve || hwd_fan_curve_parse(spec, tc, pc, 8) < 0)
        return -1;
    copy(h->st.fan_curve, sizeof h->st.fan_curve, spec);
    return hwd_fan_mode(h, "custom");
}

int hwd_fan_manual(struct hwd *h, int pct)
{
    if (pct < 0 || pct > 100)
        return -1;
    if (!is_pwm(h))
        return -2;
    h->st.fan_manual_pct = pct;
    return hwd_fan_mode(h, "manual");
}

void hwd_fan_get(struct hwd *h, char *out, size_t n)
{
    char p[HWD_PATH + 16];
    long v = -1, cur = -1, max = -1;
    if (h->fan_pwm[0])
        hwd_read_long(h->fan_pwm, &v);
    if (h->fan_cdev[0]) {
        snprintf(p, sizeof p, "%s/cur_state", h->fan_cdev);
        hwd_read_long(p, &cur);
        snprintf(p, sizeof p, "%s/max_state", h->fan_cdev);
        hwd_read_long(p, &max);
    }
    snprintf(out, n, "mode=%s backend=%s pwm=%ld pct=%ld state=%ld max_state=%ld trips=%d manual_pct=%d soc_c=%d "
                     "curve=%s",
             h->st.fan_mode, h->fan_backend, v, v < 0 ? -1 : v * 100 / 255, cur, max, h->ntrips,
             h->st.fan_manual_pct, hwd_soc_temp_mc(h) / 1000, h->st.fan_curve[0] ? h->st.fan_curve : "-");
}

void hwd_fan_trips(struct hwd *h, char *out, size_t n)
{
    out[0] = 0;
    for (int i = 0; i < h->ntrips; i++) {
        long v = -1;
        size_t l = strlen(out);
        hwd_read_long(h->trip_path[i], &v);
        snprintf(out + l, n - l, "%s%s:%s=%ld/%ld", i ? " " : "", h->trip_zone[i],
                 strrchr(h->trip_path[i], '/') + 1, v, h->trip_orig[i]);
    }
}

/* ---- lights ----------------------------------------------------------------------------------------------- */

static const struct { const char *name; unsigned rgb; } colours[] = {
    {"violet", 0x8a58ea}, {"yellow", 0xffbe00}, {"red", 0xff0000}, {"green", 0x00ff00}, {"blue", 0x0000ff}, {"purple", 0xa000ff},
    {"pink", 0xff3c96}, {"cyan", 0x00dcff}, {"white", 0xffffff}, {"amber", 0xff8c00}, {NULL, 0},
};

int hwd_parse_color(const char *spec, unsigned *rgb)
{
    char *end;
    unsigned long v;
    for (int i = 0; colours[i].name; i++)
        if (!strcasecmp(spec, colours[i].name)) {
            *rgb = colours[i].rgb;
            return 0;
        }
    if (*spec == '#')
        spec++;
    /* exactly six hex digits: strtoul alone would take "-00001", " 1234f" or "0x1234" */
    if (strlen(spec) != 6 || strspn(spec, "0123456789abcdefABCDEF") != 6)
        return -1;
    v = strtoul(spec, &end, 16);
    if (*end)
        return -1;
    *rgb = (unsigned)v;
    return 0;
}

/* each system's colour, the way its maker's machines look (handheld's system_colour) */
const char *hwd_system_colour(const char *s)
{
    static const char *red[] = {"nds", "ndsiware", "3ds", "n3ds", "gb", "gbh", "gbc", "gbch", "gba", "gbah", "snes",
                                "sfc", "nes", "famicom", "fds", "n64", "gamecube", "wii", "wiiu", "switch",
                                "virtualboy", "pokemini", "gameandwatch", NULL};
    static const char *blue[] = {"megadrive", "genesis", "mastersystem", "gamegear", "sega32x", "segacd", "megacd",
                                 "saturn", "dreamcast", "naomi", "atomiswave", "sg-1000", NULL};
    static const char *cyan[] = {"psx", "ps2", "psp", "pspminis", "psvita", "ps3", NULL};
    static const char *purple[] = {"pcengine", "tg16", "pcenginecd", "tg16cd", "supergrafx", "pcfx", NULL};
    static const char *pink[] = {"arcade", "mame", "fbneo", "fbn", "cps1", "cps2", "cps3", "neogeo", "neocd", NULL};
    static const struct { const char **ids; const char *c; } t[] = {
        {red, "red"}, {blue, "blue"}, {cyan, "cyan"}, {purple, "purple"}, {pink, "pink"}};
    for (size_t k = 0; k < sizeof t / sizeof t[0]; k++)
        for (int i = 0; t[k].ids[i]; i++)
            if (!strcmp(s, t[k].ids[i]))
                return t[k].c;
    return "violet";
}

/* rings <brightness> <rgb>: every light, its channels in its own order */
static void rings(struct hwd *h, int level, unsigned rgb)
{
    char p[HWD_PATH + 32], v[32];
    int c[3];
    for (int i = 0; i < h->nrings; i++) {
        for (int k = 0; k < 3; k++) {
            switch (h->ring_order[i][k]) {
            case 'r': c[k] = (rgb >> 16) & 255; break;
            case 'g': c[k] = (rgb >> 8) & 255; break;
            default: c[k] = rgb & 255; break;
            }
        }
        snprintf(v, sizeof v, "%d %d %d", c[0], c[1], c[2]);
        snprintf(p, sizeof p, "%s/multi_intensity", h->rings[i]);
        hwd_write_str(p, v);
        snprintf(p, sizeof p, "%s/brightness", h->rings[i]);
        hwd_write_long(p, level);
    }
}

static void rings_level(struct hwd *h, int level)
{
    char p[HWD_PATH + 32];
    for (int i = 0; i < h->nrings; i++) {
        snprintf(p, sizeof p, "%s/brightness", h->rings[i]);
        hwd_write_long(p, level);
    }
}

/* the battery's colour: green, amber while charging, red under 20 % */
static unsigned battery_colour(struct hwd *h)
{
    char dir[HWD_PATH], b[16][HWD_PATH], p[HWD_PATH + 16], v[32];
    long cap = 100;
    int charging = 0;
    sysp(h, dir, sizeof dir, "class/power_supply");
    int n = list_dir(dir, "*", b, 16);
    for (int i = 0; i < n; i++) {
        snprintf(p, sizeof p, "%s/type", b[i]);
        if (hwd_read_line(p, v, sizeof v) || strcmp(v, "Battery"))
            continue;
        snprintf(p, sizeof p, "%s/capacity", b[i]);
        hwd_read_long(p, &cap);
        snprintf(p, sizeof p, "%s/status", b[i]);
        charging = !hwd_read_line(p, v, sizeof v) && !strcmp(v, "Charging");
        break;
    }
    return charging ? 0xff8c00 : cap < 20 ? 0xff0000 : 0x00ff00;
}

static unsigned current_colour(struct hwd *h)
{
    unsigned rgb = h->st.leds_rgb;
    if (!strcmp(h->st.leds_mode, "battery"))
        return battery_colour(h);
    if (!strcmp(h->st.leds_mode, "system"))
        hwd_parse_color(hwd_system_colour(h->st.leds_system), &rgb);
    if (!strcmp(h->st.leds_mode, "screen"))
        rgb = h->st.leds_screen_rgb;
    return rgb;
}

/* the lights' level, scaled by the screen's brightness while following it (not under 8: lit stays visible). The
 * brightness comes from the launcher (LEDS FOLLOW <0-255>), which has it from the framework: the panels'
 * backlight nodes are the framework's, and hypnos-hwd's SELinux domain doesn't read them. */
static int effective_level(struct hwd *h)
{
    int l = h->st.leds_level;
    if (h->st.leds_follow) {
        l = l * h->st.leds_screen_level / 255;
        if (l < 8 && h->st.leds_level)
            l = 8;
    }
    return l;
}

void hwd_leds_apply(struct hwd *h)
{
    if (!h->nrings)
        return;
    h->breathe_step = 0;
    if (h->st.suspended || !strcmp(h->st.leds_mode, "off"))
        rings(h, 0, 0);
    else
        rings(h, effective_level(h), current_colour(h));
}

int hwd_leds_mode(struct hwd *h, const char *mode)
{
    if (strcmp(mode, "off") && strcmp(mode, "battery") && strcmp(mode, "system") && strcmp(mode, "color") &&
        strcmp(mode, "screen"))
        return -1;
    copy(h->st.leds_mode, sizeof h->st.leds_mode, mode);
    hwd_leds_apply(h);
    return 0;
}

int hwd_leds_color(struct hwd *h, const char *spec)
{
    unsigned rgb;
    if (hwd_parse_color(spec, &rgb))
        return -1;
    h->st.leds_rgb = rgb;
    copy(h->st.leds_mode, sizeof h->st.leds_mode, "color");
    hwd_leds_apply(h);
    return 0;
}

int hwd_leds_level(struct hwd *h, const char *spec)
{
    char *end;
    long v;
    if (!strcmp(spec, "low")) v = 64;
    else if (!strcmp(spec, "medium")) v = 140;
    else if (!strcmp(spec, "high")) v = 255;
    else {
        v = strtol(spec, &end, 10);
        if (*end || end == spec || v < 0 || v > 255)
            return -1;
    }
    h->st.leds_level = (int)v;
    hwd_leds_apply(h);
    return 0;
}

int hwd_leds_effect(struct hwd *h, const char *effect)
{
    if (strcmp(effect, "none") && strcmp(effect, "breathe"))
        return -1;
    copy(h->st.leds_effect, sizeof h->st.leds_effect, effect);
    hwd_leds_apply(h);
    return 0;
}

int hwd_leds_system(struct hwd *h, const char *system)
{
    copy(h->st.leds_system, sizeof h->st.leds_system, system);
    if (!strcmp(h->st.leds_mode, "system"))
        hwd_leds_apply(h);
    return 0;
}

/* a slow pulse of the brightness (handheld's leds-effect breathe): 20 steps of 100 ms */
static const int breathe_steps[] = {8, 16, 32, 48, 64, 96, 128, 160, 192, 224, 255, 224, 192, 160, 128, 96, 64, 48, 32, 16};
#define BREATHE_N ((int)(sizeof breathe_steps / sizeof breathe_steps[0]))

/* "LEDS SCREEN": the launcher samples the screen's colour (it can, the daemon can't) and sends it a few times a
 * second, whatever the mode; it is shown in mode screen only (LEDS MODE screen, PROTOCOL.md). It never switches the
 * mode: it did, so the launcher's next focus move undid the owner's Off, Battery or Game system from the menu, and
 * kept "screen" across boots. The colour itself is never written to the state (no flash wear). */
int hwd_leds_screen(struct hwd *h, const char *spec)
{
    unsigned rgb, before = h->st.leds_screen_rgb;
    if (hwd_parse_color(spec, &rgb))
        return -1;
    h->st.leds_screen_rgb = rgb;
    if (!strcmp(h->st.leds_mode, "screen") && rgb != before && h->nrings && !h->st.suspended) {
        /* (the same colour again, on a still screen: the lights have it.) While breathing, the level the pulse is
         * at, not the full one: new colours come a few times a second and would flash the lights to full */
        int level = effective_level(h);
        if (!strcmp(h->st.leds_effect, "breathe"))
            level = breathe_steps[(h->breathe_step + BREATHE_N - 1) % BREATHE_N] * level / 255;
        rings(h, level, rgb);
    }
    return 0;
}

/* "LEDS FOLLOW off" or "LEDS FOLLOW <0-255>": the screen's brightness now (the launcher sends it when it changes);
 * the lights' level is scaled by it */
int hwd_leds_follow(struct hwd *h, const char *spec)
{
    char *end;
    long v;
    if (!strcmp(spec, "off")) {
        h->st.leds_follow = 0;
    } else {
        v = strtol(spec, &end, 10);
        if (*end || end == spec || v < 0 || v > 255)
            return -1;
        h->st.leds_follow = 1;
        h->st.leds_screen_level = (int)v;
    }
    if (h->nrings && !h->st.suspended && strcmp(h->st.leds_mode, "off")) {
        if (strcmp(h->st.leds_effect, "breathe"))
            rings_level(h, effective_level(h));
    }
    return 0;
}

void hwd_leds_tick_breathe(struct hwd *h)
{
    if (!h->nrings || h->st.suspended || !strcmp(h->st.leds_mode, "off") || !strcmp(h->st.leds_mode, "battery"))
        return;
    rings_level(h, breathe_steps[h->breathe_step] * effective_level(h) / 255);
    h->breathe_step = (h->breathe_step + 1) % BREATHE_N;
}

void hwd_leds_tick_battery(struct hwd *h)
{
    if (h->nrings && !h->st.suspended && !strcmp(h->st.leds_mode, "battery"))
        rings(h, effective_level(h), battery_colour(h));
}

void hwd_leds_get(struct hwd *h, char *out, size_t n)
{
    snprintf(out, n, "mode=%s color=%06x level=%d effect=%s system=%s rings=%d follow=%d", h->st.leds_mode,
             h->st.leds_rgb, h->st.leds_level, h->st.leds_effect, h->st.leds_system[0] ? h->st.leds_system : "-",
             h->nrings, h->st.leds_follow);
}

/* The profiles (docs/gaming-lineage/perf.md, "Performance profiles: SM8550 backend for hypnos-hwd"). On AYN's
 * kernel every cluster stays on the vendor's walt governor, which its input boost, colocation and the perf HAL's
 * boosts are tuned for (Qualcomm's init.kernel.post_boot-kalama_default_3_4_1.sh sets walt on all three); only the
 * limits and floors move, and no profile goes under the vendor's floors (hwd.conf cpu_floor_khz, the same script's
 * 556800 / 537600 / 748800 kHz). Where the kernel has no walt (mainline), schedutil.
 *   profile       policy0 (A510)      policy3 (A715/A710)   policy7 (X3)          GPU                 top-app uclamp.min
 *   ui, balanced  full range          full range            full range            own governor, full  0
 *   powersave     full range          max ~70 %             max ~60 %             max ~70 %           0
 *   steady        floor 55 %          floor 55 %            floor 55 %            full                0
 *   performance   floor hispeed       floor hispeed         floor hispeed         min ~50 %           10
 *   superdrastic  floor hispeed       performance governor  performance governor  performance gov.    20
 * "hispeed" is the cluster's walt/hispeed_freq (the vendor script sets it per SoC revision); 55 % where there is none.
 * Every share is the nearest clock in the cluster's own table at or under it. */
static const char *base_governor(struct hwd *h, int idx)
{
    char p[HWD_PATH + 40], govs[256];
    snprintf(p, sizeof p, "%s/scaling_available_governors", h->policies[idx]);
    if (hwd_read_line(p, govs, sizeof govs))
        govs[0] = 0;
    return has_word(govs, "walt") ? "walt" : "schedutil";
}

/* the nearest clock at or under cap in a table (a space-separated list), never under lo; cap itself without a table */
static long nearest_under(const char *table, long cap, long lo)
{
    char buf[1024], *save = NULL;
    long best = lo;
    if (!*table)
        return cap > lo ? cap : lo;
    copy(buf, sizeof buf, table);
    for (char *t = strtok_r(buf, " ", &save); t; t = strtok_r(NULL, " ", &save)) {
        long f = atol(t);
        if (f <= cap && f > best)
            best = f;
    }
    return best;
}

/* cluster <policy> <governor> <max share %> <min share %, or -1 for hispeed>: written min first to the floor, then
 * max, then min (a new max under the old min would be refused) */
static void cluster(struct hwd *h, int idx, const char *gov, int maxpct, int minpct)
{
    const char *pol = h->policies[idx];
    char p[HWD_PATH + 40], fs[1024], govs[256];
    long lo = 0, hi = 0, mx, mn, hs = 0;
    snprintf(p, sizeof p, "%s/cpuinfo_min_freq", pol);
    hwd_read_long(p, &lo);
    snprintf(p, sizeof p, "%s/cpuinfo_max_freq", pol);
    hwd_read_long(p, &hi);
    if (hi <= 0)
        return;
    snprintf(p, sizeof p, "%s/scaling_available_frequencies", pol);
    if (hwd_read_line(p, fs, sizeof fs))
        fs[0] = 0;
    /* the vendor's floor for this cluster: no profile goes under it */
    {
        char want[16], buf[sizeof h->cfg.cpu_floor_khz], *save = NULL;
        snprintf(want, sizeof want, "%s:", strrchr(pol, '/') + 1);
        copy(buf, sizeof buf, h->cfg.cpu_floor_khz);
        for (char *t = strtok_r(buf, " ,", &save); t; t = strtok_r(NULL, " ,", &save))
            if (!strncmp(t, want, strlen(want))) {
                long f = atol(t + strlen(want));
                if (f > lo && f < hi)
                    lo = f;
            }
    }
    mx = maxpct > 0 && maxpct < 100 ? nearest_under(fs, hi / 100 * maxpct, lo) : hi;
    if (minpct < 0) {
        snprintf(p, sizeof p, "%s/walt/hispeed_freq", pol);
        if (hwd_read_long(p, &hs) || hs <= 0)
            minpct = 55;
    }
    mn = minpct < 0 ? hs : minpct > 0 ? nearest_under(fs, hi / 100 * minpct, lo) : lo;
    if (mn < lo)
        mn = lo;
    if (mn > mx)
        mn = mx;
    snprintf(p, sizeof p, "%s/scaling_min_freq", pol);
    hwd_write_long(p, lo);
    snprintf(p, sizeof p, "%s/scaling_max_freq", pol);
    hwd_write_long(p, mx);
    snprintf(p, sizeof p, "%s/scaling_min_freq", pol);
    hwd_write_long(p, mn);
    snprintf(p, sizeof p, "%s/scaling_available_governors", pol);
    if (hwd_read_line(p, govs, sizeof govs))
        govs[0] = 0;
    /* a governor this kernel doesn't offer: the one it booted with */
    if (!has_word(govs, gov))
        gov = default_cpu_gov[idx];
    if (*gov) {
        snprintf(p, sizeof p, "%s/scaling_governor", pol);
        hwd_write_str(p, gov);
    }
}

static void gpu_governor(struct hwd *h, const char *gov)
{
    char p[HWD_PATH + 32], govs[256];
    if (!h->gpu[0])
        return;
    snprintf(p, sizeof p, "%s/available_governors", h->gpu);
    if (hwd_read_line(p, govs, sizeof govs) || !has_word(govs, gov))
        gov = default_gpu_gov;
    if (*gov) {
        snprintf(p, sizeof p, "%s/governor", h->gpu);
        hwd_write_str(p, gov);
    }
}

/* the GPU's limits: max and min as shares of its top clock (100 / 0: its full range). GPUBOOST's raised top is
 * left alone when it is on. */
static int gpu_limits(struct hwd *h, int maxpct, int minpct)
{
    char p[HWD_PATH + 32], fs[1024], buf[1024], *save = NULL;
    long top = 0, bottom = 0, mx, mn;
    int r;
    if (!h->gpu[0])
        return -1;
    snprintf(p, sizeof p, "%s/available_frequencies", h->gpu);
    if (hwd_read_line(p, fs, sizeof fs))
        return -1;
    copy(buf, sizeof buf, fs);
    for (char *t = strtok_r(buf, " ", &save); t; t = strtok_r(NULL, " ", &save)) {
        long f = atol(t);
        if (f == h->cfg.gpu_boost_hz && !h->st.gpu_boost && f > h->cfg.gpu_stock_hz)
            continue;   /* the boost clock counts only while GPUBOOST is on */
        if (f > top)
            top = f;
        if (!bottom || f < bottom)
            bottom = f;
    }
    if (!top)
        return -1;
    mx = maxpct < 100 ? nearest_under(fs, top / 100 * maxpct, bottom) : top;
    mn = minpct > 0 ? nearest_under(fs, top / 100 * minpct, bottom) : bottom;
    if (mn > mx)
        mn = mx;
    snprintf(p, sizeof p, "%s/min_freq", h->gpu);
    hwd_write_long(p, bottom);
    snprintf(p, sizeof p, "%s/max_freq", h->gpu);
    r = hwd_write_long(p, mx);
    snprintf(p, sizeof p, "%s/min_freq", h->gpu);
    hwd_write_long(p, mn);
    return r ? -1 : 0;
}

/* top-app's cpu.uclamp.min (the cpu cgroup v1 controller Android mounts at /dev/cpuctl), where it exists */
static void uclamp_top_app(struct hwd *h, int pct)
{
    char p[HWD_PATH + 64], v[8];
    hwd_join(p, sizeof p, h->cfg.dev, "cpuctl/top-app/cpu.uclamp.min");
    if (!exists(p))
        return;
    snprintf(v, sizeof v, "%d", pct);
    hwd_write_str(p, v);
}

int hwd_perf_known(const char *mode)
{
    static const char *const known[] = {"ui", "balanced", "powersave", "steady", "performance", "superdrastic", NULL};
    for (int i = 0; known[i]; i++)
        if (!strcmp(mode, known[i]))
            return 1;
    return 0;
}

/* a profile's GPU shares (max and min % of its top clock); -1 for a profile hwd_perf doesn't have */
static int gpu_shares(const char *mode, int *gmax, int *gmin)
{
    *gmax = 100;
    *gmin = 0;
    if (!strcmp(mode, "powersave"))
        *gmax = 70;
    else if (!strcmp(mode, "performance"))
        *gmin = 50;
    return hwd_perf_known(mode) ? 0 : -1;
}

int hwd_perf(struct hwd *h, const char *mode)
{
    int cap3 = 100, cap7 = 100, floor = 0, gmax, gmin, uclamp = 0, maxgov = 0;
    if (gpu_shares(mode, &gmax, &gmin))
        return -1;
    if (!strcmp(mode, "powersave")) { cap3 = 70; cap7 = 60; }
    else if (!strcmp(mode, "steady")) floor = 55;
    else if (!strcmp(mode, "performance")) { floor = -1; uclamp = 10; }
    else if (!strcmp(mode, "superdrastic")) { floor = -1; maxgov = 1; uclamp = 20; }
    for (int i = 0; i < h->npolicies; i++) {
        /* policy0 is the efficient cluster (never capped: capping it slows the UI), the last one the prime core */
        int cap = i == 0 ? 100 : i == h->npolicies - 1 ? cap7 : cap3;
        cluster(h, i, maxgov && i > 0 ? "performance" : base_governor(h, i), cap, floor);
    }
    gpu_governor(h, maxgov ? "performance" : "");
    gpu_limits(h, gmax, gmin);
    uclamp_top_app(h, uclamp);
    copy(h->st.perf, sizeof h->st.perf, mode);
    return 0;
}

int hwd_gpu_boost_available(struct hwd *h)
{
    char p[HWD_PATH + 32], fs[1024], want[32];
    if (!h->gpu[0])
        return 0;
    snprintf(p, sizeof p, "%s/available_frequencies", h->gpu);
    snprintf(want, sizeof want, "%ld", h->cfg.gpu_boost_hz);
    return !hwd_read_line(p, fs, sizeof fs) && has_word(fs, want);
}

/* the boost clock counted in (or out of) the GPU's range, and the clock profile's limits worked out again over it:
 * off under powersave is powersave's cap of the stock range, not the stock top (which undid the cap, a profile's
 * restore after a game with gpuboost=on for one); on under powersave is its share of the raised top */
int hwd_gpu_boost(struct hwd *h, int on)
{
    int gmax, gmin, was = h->st.gpu_boost;
    if (!hwd_gpu_boost_available(h))
        return -1;
    if (gpu_shares(h->st.perf, &gmax, &gmin)) {
        gmax = 100;
        gmin = 0;
    }
    h->st.gpu_boost = on;
    if (gpu_limits(h, gmax, gmin)) {
        h->st.gpu_boost = was;
        return -1;
    }
    return 0;
}

void hwd_perf_get(struct hwd *h, char *out, size_t n)
{
    char p[HWD_PATH + 32], gov[32] = "-";
    long mx = 0, top = 0;
    size_t len;
    snprintf(out, n, "profile=%s gpu_boost=%d", h->st.perf, h->st.gpu_boost);
    for (int i = 0; i < h->npolicies; i++) {
        snprintf(p, sizeof p, "%s/scaling_governor", h->policies[i]);
        if (hwd_read_line(p, gov, sizeof gov))
            copy(gov, sizeof gov, "-");
        /* (a node that can't be read shows 0, not the previous policy's value) */
        snprintf(p, sizeof p, "%s/scaling_max_freq", h->policies[i]);
        if (hwd_read_long(p, &mx))
            mx = 0;
        snprintf(p, sizeof p, "%s/cpuinfo_max_freq", h->policies[i]);
        if (hwd_read_long(p, &top))
            top = 0;
        len = strlen(out);
        snprintf(out + len, n - len, " %s=%s:%ld/%ld", strrchr(h->policies[i], '/') + 1, gov, mx / 1000, top / 1000);
    }
}

/* ---- panels ----------------------------------------------------------------------------------------------- */

/* the panels' backlights: hwd.conf's names, else the mainline names (the DSI panel drivers name their backlight
 * "<host>.<channel>": top on dsi@ae96000, bottom on dsi@ae94000), else a Qualcomm vendor kernel's panelN-backlight */
int hwd_backlight_dir(struct hwd *h, const char *which, char *out, size_t n)
{
    const char *conf = !strcmp(which, "top") ? h->cfg.backlight_top : !strcmp(which, "bottom") ? h->cfg.backlight_bottom : NULL;
    /* (panel0 is the top 6" panel, panel1 the bottom 3.92" one: thor-screenblank confirmed the pairing on hardware) */
    const char *cand_top[] = {"panel0-backlight", "ae96000.dsi.0", NULL};
    const char *cand_bot[] = {"panel1-backlight", "ae94000.dsi.0", NULL};
    const char **cand = !strcmp(which, "top") ? cand_top : cand_bot;
    char rel[200];
    /* "none": not this daemon's (Android: the panels' brightness is the framework's, and their backlight nodes are
     * sysfs_leds, which SELinux keeps from a core domain: android/system/sepolicy/README.md) */
    if (!conf || !strcmp(conf, "none"))
        return -1;
    if (*conf) {
        snprintf(rel, sizeof rel, "class/backlight/%s", conf);
        sysp(h, out, n, rel);
        return exists(out) ? 0 : -1;
    }
    for (int i = 0; cand[i]; i++) {
        snprintf(rel, sizeof rel, "class/backlight/%s", cand[i]);
        sysp(h, out, n, rel);
        if (exists(out))
            return 0;
    }
    return -1;
}

int hwd_backlight_get(struct hwd *h, const char *which, long *val, long *max)
{
    char d[HWD_PATH], p[HWD_PATH + 32];
    if (hwd_backlight_dir(h, which, d, sizeof d))
        return -1;
    snprintf(p, sizeof p, "%s/max_brightness", d);
    if (hwd_read_long(p, max))
        return -1;
    snprintf(p, sizeof p, "%s/brightness", d);
    return hwd_read_long(p, val);
}

int hwd_backlight_set(struct hwd *h, const char *which, long val)
{
    char d[HWD_PATH], p[HWD_PATH + 32];
    long max;
    if (hwd_backlight_dir(h, which, d, sizeof d))
        return -1;
    snprintf(p, sizeof p, "%s/max_brightness", d);
    if (hwd_read_long(p, &max) || val < 0 || val > max)
        return -1;
    snprintf(p, sizeof p, "%s/brightness", d);
    return hwd_write_long(p, val);
}

/* ---- sleep ------------------------------------------------------------------------------------------------ */

/* ROCKNIX turns the SM8550's stick lights off before a sleep (lit, they keep it from sleeping); the fan stops too */
void hwd_suspend(struct hwd *h)
{
    h->st.suspended = 1;
    if (h->nrings)
        rings(h, 0, 0);
    /* (the "trips" backend leaves the fan to the kernel's governor, asleep as awake) */
    if (is_pwm(h)) {
        h->fan_last = -1;
        fan_write(h, 0);
    }
}

void hwd_resume(struct hwd *h)
{
    h->st.suspended = 0;
    hwd_leds_apply(h);
    h->fan_last = -1;
    hwd_fan_tick(h);
}

/* ---- statistics (sysstat's keys) -------------------------------------------------------------------------- */

static void add(char *out, size_t n, const char *fmt, long v)
{
    size_t l = strlen(out);
    snprintf(out + l, n - l, fmt, v);
}

void hwd_stats(struct hwd *h, char *out, size_t n)
{
    char p[HWD_PATH + 48], line[512], dir[HWD_PATH], ent[32][HWD_PATH];
    unsigned long long u, ni, s, i, w, q, sq, st;
    long v, m;
    FILE *f;
    out[0] = 0;

    /* the CPU: busy since the last call (the first says nothing) */
    hwd_join(p, sizeof p, h->cfg.proc, "stat");
    if ((f = fopen(p, "re"))) {
        if (fgets(line, sizeof line, f) &&
            sscanf(line, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &u, &ni, &s, &i, &w, &q, &sq, &st) == 8) {
            unsigned long long tot = u + ni + s + i + w + q + sq + st, idle = i + w;
            if (h->stat_total && tot > h->stat_total) {
                /* iowait may go backwards (proc(5)): an idle that fell, or rose by more than the total, is clamped
                 * rather than wrapped into a busy figure in the billions */
                unsigned long long dt = tot - h->stat_total, di = idle > h->stat_idle ? idle - h->stat_idle : 0;
                if (di > dt)
                    di = dt;
                add(out, n, "cpu=%ld ", (long)((100 * (dt - di) + dt / 2) / dt));
            }
            h->stat_total = tot;
            h->stat_idle = idle;
        }
        fclose(f);
    }
    m = 0;
    for (int k = 0; k < h->npolicies; k++) {
        snprintf(p, sizeof p, "%s/scaling_cur_freq", h->policies[k]);
        if (!hwd_read_long(p, &v) && v > m)
            m = v;
    }
    if (m > 0)
        add(out, n, "cpu_mhz=%ld ", m / 1000);
    /* the hottest zone of each kind (the zones found at start: only theirs are read) */
    {
        long ct = 0, gt = 0;
        char rel[64];
        for (int k = 0; k < h->nstat_zones; k++) {
            snprintf(rel, sizeof rel, "class/thermal/thermal_zone%d/temp", h->stat_zone[k]);
            sysp(h, p, sizeof p, rel);
            if (hwd_read_long(p, &v))
                continue;
            if (h->stat_zone_gpu[k])
                gt = v > gt ? v : gt;
            else
                ct = v > ct ? v : ct;
        }
        if (ct > 0)
            add(out, n, "cpu_c=%ld ", ct / 1000);
        if (gt > 0)
            add(out, n, "gpu_c=%ld ", gt / 1000);
    }
    /* the GPU: its devfreq clock (kgsl's gpuclk on a vendor kernel); busy only where a driver says */
    if (h->gpu[0]) {
        snprintf(p, sizeof p, "%s/cur_freq", h->gpu);
        if (!hwd_read_long(p, &v))
            add(out, n, "gpu_mhz=%ld ", v / 1000000);
    } else {
        sysp(h, p, sizeof p, "class/kgsl/kgsl-3d0/gpuclk");
        if (!hwd_read_long(p, &v))
            add(out, n, "gpu_mhz=%ld ", v / 1000000);
    }
    sysp(h, p, sizeof p, "class/kgsl/kgsl-3d0/gpu_busy_percentage");
    if (!hwd_read_long(p, &v))
        add(out, n, "gpu=%ld ", v);
    else {
        sysp(h, dir, sizeof dir, "class/drm");
        int nc = list_dir(dir, "card[0-9]", ent, 32);
        for (int k = 0; k < nc; k++) {
            snprintf(p, sizeof p, "%s/device/gpu_busy_percent", ent[k]);
            if (!hwd_read_long(p, &v)) {
                add(out, n, "gpu=%ld ", v);
                break;
            }
        }
    }
    /* memory in use: all of it less what could be had at once */
    hwd_join(p, sizeof p, h->cfg.proc, "meminfo");
    if ((f = fopen(p, "re"))) {
        long t = 0, a = -1;
        while (fgets(line, sizeof line, f)) {
            sscanf(line, "MemTotal: %ld kB", &t);
            sscanf(line, "MemAvailable: %ld kB", &a);
        }
        fclose(f);
        if (t > 0 && a >= 0) {
            add(out, n, "mem_used_mb=%ld ", (t - a) / 1024);
            add(out, n, "mem_total_mb=%ld ", t / 1024);
            add(out, n, "mem_pct=%ld ", (t - a) * 100 / t);
        }
    }
    /* the battery: into it positive, out of it negative, whichever sign the driver uses */
    sysp(h, dir, sizeof dir, "class/power_supply");
    {
        int nb = list_dir(dir, "*", ent, 32);
        for (int k = 0; k < nb; k++) {
            char type[32], stt[32] = "";
            long cu, vo, pw, mw;
            int hp, hc;
            snprintf(p, sizeof p, "%s/type", ent[k]);
            if (hwd_read_line(p, type, sizeof type) || strcmp(type, "Battery"))
                continue;
            snprintf(p, sizeof p, "%s/status", ent[k]);
            if (!hwd_read_line(p, stt, sizeof stt) && *stt) {
                /* one word, as every value here: the kernel's "Not charging" (bypass) would split into two */
                char word[32];
                size_t l = strlen(out);
                copy(word, sizeof word, stt);
                for (char *q = word; *q; q++)
                    if (isspace((unsigned char)*q))
                        *q = '_';
                snprintf(out + l, n - l, "power_state=%s ", word);
            }
            snprintf(p, sizeof p, "%s/capacity", ent[k]);
            if (!hwd_read_long(p, &v))
                add(out, n, "battery=%ld ", v);
            snprintf(p, sizeof p, "%s/power_now", ent[k]);
            hp = !hwd_read_long(p, &pw);
            snprintf(p, sizeof p, "%s/current_now", ent[k]);
            hc = !hwd_read_long(p, &cu);
            snprintf(p, sizeof p, "%s/voltage_now", ent[k]);
            hc = hc && !hwd_read_long(p, &vo);
            if (hp)
                mw = pw / 1000;
            else if (hc)
                mw = (cu / 1000) * (vo / 1000) / 1000;
            else
                break;
            if (!strcmp(stt, "Discharging") && mw > 0)
                mw = -mw;
            else if ((!strcmp(stt, "Charging") || !strcmp(stt, "Full")) && mw < 0)
                mw = -mw;
            add(out, n, "power_mw=%ld ", mw);
            break;
        }
    }
    if (h->fan_pwm[0] && !hwd_read_long(h->fan_pwm, &v))
        add(out, n, "fan_pct=%ld ", v * 100 / 255);
    if (*out)
        out[strlen(out) - 1] = 0;
}
