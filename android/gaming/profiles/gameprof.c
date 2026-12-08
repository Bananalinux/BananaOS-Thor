/*
 * Per-game performance profiles: the list, its file, and what happens when the foreground changes (gameprof.h).
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "gameprof.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* the clock profiles the Thor menu offers (agreed with the menu and the perf backend); hypnos-hwd itself also
 * knows ui and steady, which a per-game profile does not use */
static const char *const PERFS[] = {"balanced", "performance", "superdrastic", "powersave", NULL};
/* the fan profiles that are a profile, not a fixed speed (manual and off stay the owner's own choice) */
static const char *const FANS[] = {"stock", "quiet", "moderate", "aggressive", "max", NULL};

static int in_list(const char *const *list, const char *v)
{
    for (; *list; list++)
        if (!strcmp(*list, v))
            return 1;
    return 0;
}

static void copy(char *dst, size_t n, const char *src)
{
    snprintf(dst, n, "%s", src ? src : "");
}

int gp_valid_pkg(const char *pkg)
{
    size_t len = pkg ? strlen(pkg) : 0;
    if (!len || len >= GP_PKG || pkg[0] == '.' || pkg[0] == '@')
        return 0;
    for (const char *c = pkg; *c; c++)
        if (!isalnum((unsigned char)*c) && *c != '_' && *c != '.')
            return 0;
    return 1;
}

static int valid_system(const char *s)
{
    size_t len = strlen(s);
    if (!len || len >= sizeof ((struct gp_profile *)0)->system)
        return 0;
    for (; *s; s++)
        if (!isalnum((unsigned char)*s) && *s != '_' && *s != '-' && *s != '.')
            return 0;
    return 1;
}

static int parse_onoff(const char *v)
{
    if (!strcasecmp(v, "on") || !strcmp(v, "1") || !strcasecmp(v, "true"))
        return 1;
    if (!strcasecmp(v, "off") || !strcmp(v, "0") || !strcasecmp(v, "false"))
        return 0;
    return -2;
}

static void profile_blank(struct gp_profile *p, const char *pkg)
{
    memset(p, 0, sizeof *p);
    copy(p->pkg, sizeof p->pkg, pkg);
    p->gpuboost = -1;
    p->dnd = -1;
}

static int profile_empty(const struct gp_profile *p)
{
    return !p->perf[0] && p->gpuboost < 0 && !p->fan[0] && !p->system[0] && !p->fps && p->dnd < 0;
}

/* one key into a profile; "default" (or "unset", or empty) takes the key out. 0, or -1 for a bad key or value */
static int profile_key(struct gp_profile *p, const char *key, const char *val)
{
    int unset = !val[0] || !strcasecmp(val, "default") || !strcasecmp(val, "unset");
    if (!strcasecmp(key, "perf")) {
        if (unset)
            p->perf[0] = 0;
        else if (in_list(PERFS, val))
            copy(p->perf, sizeof p->perf, val);
        else
            return -1;
    } else if (!strcasecmp(key, "gpuboost")) {
        int b = unset ? -1 : parse_onoff(val);
        if (b == -2)
            return -1;
        p->gpuboost = b;
    } else if (!strcasecmp(key, "fan")) {
        if (unset)
            p->fan[0] = 0;
        else if (in_list(FANS, val))
            copy(p->fan, sizeof p->fan, val);
        else
            return -1;
    } else if (!strcasecmp(key, "system")) {
        if (unset)
            p->system[0] = 0;
        else if (valid_system(val))
            copy(p->system, sizeof p->system, val);
        else
            return -1;
    } else if (!strcasecmp(key, "fps")) {
        char *end;
        long v = unset ? 0 : strtol(val, &end, 10);
        if (!unset && (*end || v < 30 || v > 144))
            return -1;
        p->fps = (int)v;
    } else if (!strcasecmp(key, "dnd")) {
        int b = unset ? -1 : parse_onoff(val);
        if (b == -2)
            return -1;
        p->dnd = b;
    } else
        return -1;
    return 0;
}

void gp_format(const struct gp_profile *p, char *out, size_t n)
{
    size_t o = 0;
    out[0] = 0;
#define ADD(...) do { if (o < n) { int w = snprintf(out + o, n - o, __VA_ARGS__); if (w > 0) o += (size_t)w; } } while (0)
    if (p->perf[0])
        ADD("%sperf=%s", o ? " " : "", p->perf);
    if (p->gpuboost >= 0)
        ADD("%sgpuboost=%s", o ? " " : "", p->gpuboost ? "on" : "off");
    if (p->fan[0])
        ADD("%sfan=%s", o ? " " : "", p->fan);
    if (p->system[0])
        ADD("%ssystem=%s", o ? " " : "", p->system);
    if (p->fps)
        ADD("%sfps=%d", o ? " " : "", p->fps);
    if (p->dnd >= 0)
        ADD("%sdnd=%s", o ? " " : "", p->dnd ? "on" : "off");
#undef ADD
}

/* ---- the list ---------------------------------------------------------------------------------------------- */

struct gp_profile *gp_find(struct gameprof *g, const char *pkg)
{
    for (int i = 0; i < g->n; i++)
        if (!strcmp(g->p[i].pkg, pkg))
            return &g->p[i];
    return NULL;
}

static struct gp_profile *find_or_add(struct gameprof *g, const char *pkg)
{
    struct gp_profile *p = gp_find(g, pkg);
    if (p)
        return p;
    if (g->n >= GP_MAX_PROFILES || !gp_valid_pkg(pkg))
        return NULL;
    p = &g->p[g->n++];
    profile_blank(p, pkg);
    return p;
}

int gp_set(struct gameprof *g, const char *pkg, const char *key, const char *val)
{
    struct gp_profile trial, *p;
    if (!gp_valid_pkg(pkg))
        return -1;
    p = gp_find(g, pkg);
    if (p)
        trial = *p;
    else
        profile_blank(&trial, pkg);
    if (profile_key(&trial, key, val))
        return -1;
    if (profile_empty(&trial))
        return p ? gp_clear(g, pkg), 0 : 0;
    if (!(p = find_or_add(g, pkg)))
        return -1;
    *p = trial;
    return 0;
}

int gp_clear(struct gameprof *g, const char *pkg)
{
    struct gp_profile *p = gp_find(g, pkg);
    if (!p)
        return -1;
    int i = (int)(p - g->p);
    memmove(&g->p[i], &g->p[i + 1], (size_t)(g->n - i - 1) * sizeof g->p[0]);
    g->n--;
    return 0;
}

/* ---- the file ---------------------------------------------------------------------------------------------- */

void gp_init(struct gameprof *g, const char *sys_file, const char *user_file)
{
    memset(g, 0, sizeof *g);
    copy(g->sys_file, sizeof g->sys_file, sys_file);
    copy(g->user_file, sizeof g->user_file, user_file);
    g->poll_ms = 0;
    g->restore_delay_ms = 1500;
}

static char *trim(char *s)
{
    while (isspace((unsigned char)*s))
        s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

/*
 * The format (game-profiles.conf):
 *   # a comment
 *   [@settings]            hypnos-hwd's own: poll_ms, restore_delay_ms
 *   [<package>]            one section per package
 *   perf = performance     key = value, as PROFILE SET takes them
 * A bad line is skipped (and counted in the return value), never fatal: a hand-edited file can't stop the daemon.
 */
int gp_parse(struct gameprof *g, const char *text)
{
    char line[512], section[GP_PKG] = "";
    int bad = 0;
    const char *s = text;
    while (*s) {
        size_t len = strcspn(s, "\n");
        if (len >= sizeof line) {
            bad++;
            s += len + (s[len] == '\n');
            continue;
        }
        memcpy(line, s, len);
        line[len] = 0;
        s += len + (s[len] == '\n');
        char *l = trim(line);
        if (!*l || *l == '#' || *l == ';')
            continue;
        if (*l == '[') {
            char *e = strchr(l, ']');
            if (!e) {
                bad++;
                section[0] = 0;
                continue;
            }
            *e = 0;
            l = trim(l + 1);
            if (!strcmp(l, "@settings") || gp_valid_pkg(l))
                copy(section, sizeof section, l);
            else {
                bad++;
                section[0] = 0;
            }
            continue;
        }
        char *eq = strchr(l, '=');
        if (!eq || !section[0]) {
            bad++;
            continue;
        }
        *eq = 0;
        char *key = trim(l), *val = trim(eq + 1);
        if (!strcmp(section, "@settings")) {
            char *end;
            long v = strtol(val, &end, 10);
            if (*end || v < 0 || v > 600000)
                bad++;
            else if (!strcmp(key, "poll_ms"))
                g->poll_ms = v && v < 250 ? 250 : (int)v;   /* never a busy loop */
            else if (!strcmp(key, "restore_delay_ms"))
                g->restore_delay_ms = (int)v;
            else
                bad++;
            continue;
        }
        if (gp_set(g, section, key, val))
            bad++;
    }
    return bad;
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "re");
    if (!f)
        return NULL;
    size_t cap = 4096, n = 0;
    char *b = malloc(cap);
    while (b) {
        size_t r = fread(b + n, 1, cap - n - 1, f);
        n += r;
        if (n < cap - 1)
            break;
        if (cap >= (1u << 20)) {   /* a profiles file is a few KB; refuse anything absurd */
            free(b);
            b = NULL;
            break;
        }
        char *nb = realloc(b, cap *= 2);
        if (!nb) {
            free(b);
            b = NULL;
        } else
            b = nb;
    }
    fclose(f);
    if (b)
        b[n] = 0;
    return b;
}

int gp_load(struct gameprof *g)
{
    /* the shipped file always gives the settings; the owner's file, once written, gives the whole list */
    char *sys = slurp(g->sys_file), *user = g->user_file[0] ? slurp(g->user_file) : NULL;
    int bad = 0;
    g->n = 0;
    if (sys)
        bad += gp_parse(g, sys);
    if (user) {
        g->n = 0;
        bad += gp_parse(g, user);
    }
    free(sys);
    free(user);
    return bad;
}

int gp_save(const struct gameprof *g)
{
    char tmp[GP_PATH + 8], body[256];
    if (!g->user_file[0])
        return -1;
    snprintf(tmp, sizeof tmp, "%s.new", g->user_file);
    FILE *f = fopen(tmp, "we");
    if (!f)
        return -1;
    fprintf(f, "# Per-game profiles, written by hypnos-hwd (PROFILE SET/CLEAR). Format: "
               "docs/gaming-lineage/gaming.md\n");
    fprintf(f, "[@settings]\npoll_ms = %d\nrestore_delay_ms = %d\n", g->poll_ms, g->restore_delay_ms);
    for (int i = 0; i < g->n; i++) {
        const struct gp_profile *p = &g->p[i];
        fprintf(f, "\n[%s]\n", p->pkg);
        gp_format(p, body, sizeof body);
        for (char *k = strtok(body, " "); k; k = strtok(NULL, " ")) {
            char *eq = strchr(k, '=');
            if (eq) {
                *eq = 0;
                fprintf(f, "%s = %s\n", k, eq + 1);
            }
        }
    }
    int bad = ferror(f);
    if (fflush(f) || fsync(fileno(f)))
        bad = 1;
    if (fclose(f) || bad || rename(tmp, g->user_file)) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

/* ---- the foreground ---------------------------------------------------------------------------------------- */

static void emit(const struct gp_ops *ops, const char *line)
{
    if (ops && ops->event)
        ops->event(ops->ctx, line);
}

/* make the hardware what `want` says, writing only what differs from what it is now */
static void apply_hw(const struct gp_ops *ops, const struct gp_hw *want)
{
    struct gp_hw now;
    memset(&now, 0, sizeof now);
    now.gpuboost = -1;
    ops->current(ops->ctx, &now);
    if (want->perf[0] && strcmp(want->perf, now.perf))
        ops->perf(ops->ctx, want->perf);
    if (want->gpuboost >= 0 && want->gpuboost != now.gpuboost)
        ops->gpuboost(ops->ctx, want->gpuboost);
    if (want->fan[0] && strcmp(want->fan, now.fan))
        ops->fan(ops->ctx, want->fan);
    if (want->system[0] && strcmp(want->system, now.system))
        ops->leds_system(ops->ctx, want->system);
}

/* the keys the applied profile leaves unset are the owner's even while the game plays: whatever the hardware has
 * for them now (a global change made meanwhile, or still the baseline) becomes the baseline */
static void absorb(struct gameprof *g, const struct gp_ops *ops)
{
    const struct gp_profile *a = &g->applied;
    struct gp_hw now;
    if (!g->have_baseline || !a->pkg[0])
        return;
    memset(&now, 0, sizeof now);
    now.gpuboost = -1;
    ops->current(ops->ctx, &now);
    if (!a->perf[0] && now.perf[0])
        copy(g->baseline.perf, sizeof g->baseline.perf, now.perf);
    if (a->gpuboost < 0 && now.gpuboost >= 0)
        g->baseline.gpuboost = now.gpuboost;
    if (!a->fan[0] && now.fan[0])
        copy(g->baseline.fan, sizeof g->baseline.fan, now.fan);
    if (!a->system[0] && now.system[0])
        copy(g->baseline.system, sizeof g->baseline.system, now.system);
}

static void apply_profile(struct gameprof *g, const struct gp_ops *ops, const struct gp_profile *p)
{
    struct gp_hw want;
    char line[GP_PKG + 300], body[256];
    absorb(g, ops);                    /* straight from another game: keep what the owner changed during it */
    want = g->baseline;                /* what the profile leaves unset stays as the owner has it */
    if (p->perf[0])
        copy(want.perf, sizeof want.perf, p->perf);
    if (p->gpuboost >= 0)
        want.gpuboost = p->gpuboost;
    if (p->fan[0])
        copy(want.fan, sizeof want.fan, p->fan);
    if (p->system[0])
        copy(want.system, sizeof want.system, p->system);
    apply_hw(ops, &want);
    g->applied = *p;
    copy(g->active, sizeof g->active, p->pkg);
    g->restore_at = 0;
    gp_format(p, body, sizeof body);
    snprintf(line, sizeof line, "EVENT profile %s%s%s", p->pkg, body[0] ? " " : "", body);
    emit(ops, line);
}

static void restore(struct gameprof *g, const struct gp_ops *ops)
{
    absorb(g, ops);
    if (g->have_baseline)
        apply_hw(ops, &g->baseline);
    g->active[0] = 0;
    g->applied.pkg[0] = 0;
    g->have_baseline = 0;
    g->restore_at = 0;
    emit(ops, "EVENT profile none");
}

static const struct gp_profile *choose(struct gameprof *g)
{
    for (int i = 0; i < g->nfg; i++) {
        const struct gp_profile *p = gp_find(g, g->fg[i]);
        if (p)
            return p;
    }
    return NULL;
}

/* the decision, from g->fg and the list as they are now */
static void reconsider(struct gameprof *g, const struct gp_ops *ops, long long now_ms)
{
    const struct gp_profile *p = choose(g);
    if (p) {
        if (!g->have_baseline) {
            memset(&g->baseline, 0, sizeof g->baseline);
            g->baseline.gpuboost = -1;
            ops->current(ops->ctx, &g->baseline);
            g->have_baseline = 1;
        }
        apply_profile(g, ops, p);   /* (writes nothing when it is already applied) */
        return;
    }
    if (g->active[0] && !g->restore_at) {
        if (g->restore_delay_ms <= 0)
            restore(g, ops);
        else
            g->restore_at = now_ms + g->restore_delay_ms;
    }
}

void gp_foreground(struct gameprof *g, const struct gp_ops *ops, char *const *pkgs, int n, long long now_ms)
{
    g->nfg = 0;
    for (int i = 0; i < n && g->nfg < GP_MAX_FG; i++)
        if (gp_valid_pkg(pkgs[i]))
            copy(g->fg[g->nfg++], GP_PKG, pkgs[i]);
    /* the same game still (or again) in front, nothing to do: a trip to the menu and back writes nothing */
    const struct gp_profile *p = choose(g);
    if (p && !strcmp(p->pkg, g->active)) {
        g->restore_at = 0;
        return;
    }
    reconsider(g, ops, now_ms);
}

long long gp_deadline(const struct gameprof *g)
{
    return g->restore_at ? g->restore_at : -1;
}

long long gp_tick(struct gameprof *g, const struct gp_ops *ops, long long now_ms)
{
    if (g->restore_at && now_ms >= g->restore_at)
        restore(g, ops);
    return gp_deadline(g);
}

void gp_persistent_view(const struct gameprof *g, struct gp_hw *view)
{
    const struct gp_profile *a = &g->applied;
    if (!g->have_baseline || !a->pkg[0])
        return;
    if (a->perf[0])
        copy(view->perf, sizeof view->perf, g->baseline.perf);
    if (a->gpuboost >= 0)
        view->gpuboost = g->baseline.gpuboost;
    if (a->fan[0])
        copy(view->fan, sizeof view->fan, g->baseline.fan);
    if (a->system[0])
        copy(view->system, sizeof view->system, g->baseline.system);
}

int gp_session_set(struct gameprof *g, const char *key, const char *val)
{
    const struct gp_profile *a = &g->applied;
    if (!g->have_baseline || !a->pkg[0] || !val)
        return 0;
    if (!strcmp(key, "perf") && a->perf[0]) {
        copy(g->baseline.perf, sizeof g->baseline.perf, val);
        return 1;
    }
    if (!strcmp(key, "system") && a->system[0]) {
        copy(g->baseline.system, sizeof g->baseline.system, val);
        return 1;
    }
    return 0;
}

/* ---- PROFILE requests -------------------------------------------------------------------------------------- */

static int eq(const char *a, const char *b)
{
    return a && !strcasecmp(a, b);
}

int gp_command(struct gameprof *g, const struct gp_ops *ops, int argc, char **argv, char *out, size_t n,
               long long now_ms)
{
    const char *sub = argc > 1 ? argv[1] : NULL, *pkg = argc > 2 ? argv[2] : NULL;
    char body[256];
    out[0] = 0;

    if (eq(sub, "FOREGROUND") || eq(sub, "FG")) {
        for (int i = 2; i < argc; i++)
            if (!gp_valid_pkg(argv[i]))
                return -1;
        gp_foreground(g, ops, argv + 2, argc - 2, now_ms);
        snprintf(out, n, "active=%s", g->active[0] ? g->active : "none");
        return 0;
    }
    if (!sub || eq(sub, "ACTIVE")) {
        const struct gp_profile *p = g->active[0] ? gp_find(g, g->active) : NULL;
        body[0] = 0;
        if (p)
            gp_format(p, body, sizeof body);
        snprintf(out, n, "active=%s%s%s", g->active[0] ? g->active : "none", body[0] ? " " : "", body);
        return 0;
    }
    if (eq(sub, "GET")) {
        if (!gp_valid_pkg(pkg))
            return -1;
        const struct gp_profile *p = gp_find(g, pkg);
        if (p) {
            gp_format(p, body, sizeof body);
            snprintf(out, n, "pkg=%s %s", pkg, body);
        } else
            snprintf(out, n, "pkg=%s none", pkg);
        return 0;
    }
    if (eq(sub, "SET")) {
        /* every key=value is checked before any is kept: one bad value changes nothing */
        if (!gp_valid_pkg(pkg) || argc < 4)
            return -1;
        struct gameprof *trial = malloc(sizeof *trial);
        if (!trial)
            return -3;
        *trial = *g;
        for (int i = 3; i < argc; i++) {
            char kv[128], *e;
            /* (one that doesn't fit is refused: cut short, "fps=0...0600" would read as fps=60) */
            if (strlen(argv[i]) >= sizeof kv || (copy(kv, sizeof kv, argv[i]), !(e = strchr(kv, '='))) ||
                (*e = 0, gp_set(trial, pkg, kv, e + 1))) {
                free(trial);
                return -1;
            }
        }
        /* written first: a change that could not be kept is not made either ("ERR failed" means nothing changed) */
        if (gp_save(trial)) {
            free(trial);
            return -3;
        }
        memcpy(g->p, trial->p, sizeof g->p);
        g->n = trial->n;
        free(trial);
        /* the game being played now: the change is felt at once */
        if (!strcmp(pkg, g->active)) {
            if (choose(g)) {
                g->active[0] = 0;   /* apply again although it is "the same" package */
                reconsider(g, ops, now_ms);
            } else
                restore(g, ops);    /* its last key was taken out */
        } else {
            const struct gp_profile *c = choose(g);
            if (c && strcmp(c->pkg, g->active))
                reconsider(g, ops, now_ms);   /* a package already in front got its first profile */
        }
        const struct gp_profile *p = gp_find(g, pkg);
        if (p)
            gp_format(p, body, sizeof body);
        snprintf(out, n, "pkg=%s %s", pkg, p ? body : "none");
        return 0;
    }
    if (eq(sub, "CLEAR")) {
        if (!gp_valid_pkg(pkg) || !gp_find(g, pkg))
            return -1;
        {   /* as SET: kept first, then made */
            struct gameprof *trial = malloc(sizeof *trial);
            if (!trial)
                return -3;
            *trial = *g;
            gp_clear(trial, pkg);
            if (gp_save(trial)) {
                free(trial);
                return -3;
            }
            free(trial);
        }
        gp_clear(g, pkg);
        if (!strcmp(pkg, g->active)) {
            const struct gp_profile *next = choose(g);
            if (next)
                reconsider(g, ops, now_ms);
            else
                restore(g, ops);   /* cleared on purpose: no grace period */
        }
        return 0;
    }
    if (eq(sub, "LIST")) {
        /* as many packages as fit; "next=<i>" when there are more (PROFILE LIST <i> for the rest) */
        int from = 0;
        if (pkg) {
            char *end;
            long v = strtol(pkg, &end, 10);
            if (*end || end == pkg || v < 0)
                return -1;
            from = v > g->n ? g->n : (int)v;   /* (cast unclamped, 2147483648 became a negative index) */
        }
        size_t o = 0;
        int i;
        for (i = from; i < g->n; i++) {
            size_t need = strlen(g->p[i].pkg) + 1;
            if (o + need + 16 >= n)
                break;
            o += (size_t)snprintf(out + o, n - o, "%s%s", o ? " " : "", g->p[i].pkg);
        }
        if (i < g->n)
            snprintf(out + o, n - o, "%snext=%d", o ? " " : "", i);
        return 0;
    }
    return -1;
}
