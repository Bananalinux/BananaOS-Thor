/*
 * The per-game profiles inside hypnos-hwd (gameprof_hwd.h): struct gp_ops on hypnos-hwd's own functions (hw.h),
 * the fallback poller's timer, and keeping the owner's settings (never a game's) across boots.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "gameprof_hwd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hw.h"

static struct gameprof G;
static struct hwd *HW;
static void (*BROADCAST)(const char *line);
static long long next_poll;

static int op_perf(void *ctx, const char *profile)
{
    return hwd_perf((struct hwd *)ctx, profile);
}

static int op_gpuboost(void *ctx, int on)
{
    struct hwd *h = ctx;
    return hwd_gpu_boost_available(h) ? hwd_gpu_boost(h, on) : -2;   /* not on this kernel: left as it is */
}

static int op_fan(void *ctx, const char *mode)
{
    return hwd_fan_mode((struct hwd *)ctx, mode);
}

static int op_leds_system(void *ctx, const char *system)
{
    return hwd_leds_system((struct hwd *)ctx, system);
}

static void op_current(void *ctx, struct gp_hw *now)
{
    const struct hwd *h = ctx;
    snprintf(now->perf, sizeof now->perf, "%s", h->st.perf);
    now->gpuboost = h->st.gpu_boost;
    snprintf(now->fan, sizeof now->fan, "%s", h->st.fan_mode);
    snprintf(now->system, sizeof now->system, "%s", h->st.leds_system);
}

static void op_event(void *ctx, const char *line)
{
    (void)ctx;
    if (BROADCAST)
        BROADCAST(line);
}

static struct gp_ops OPS = {
    .perf = op_perf,
    .gpuboost = op_gpuboost,
    .fan = op_fan,
    .leds_system = op_leds_system,
    .current = op_current,
    .event = op_event,
};

void gameprof_hwd_init(struct hwd *h, void (*broadcast)(const char *line))
{
    const char *sys = getenv("HYPNOS_GAMEPROF_SYS"), *user = getenv("HYPNOS_GAMEPROF_USER");
    HW = h;
    BROADCAST = broadcast;
    OPS.ctx = h;
    gp_init(&G, sys ? sys : GAMEPROF_SYS_FILE, user ? user : GAMEPROF_USER_FILE);
    int bad = gp_load(&G);
    if (bad)
        hwd_log("game-profiles: %d line(s) skipped", bad);
    next_poll = 0;
}

int gameprof_hwd_command(int argc, char **argv, char *out, size_t n, long long now_ms)
{
    return gp_command(&G, &OPS, argc, argv, out, n, now_ms);
}

long long gameprof_hwd_deadline(void)
{
    long long d = gp_deadline(&G);
    if (G.poll_ms > 0 && (d < 0 || next_poll < d))
        d = next_poll;
    return d;
}

long long gameprof_hwd_tick(long long now_ms)
{
    if (!HW)
        return -1;
    gp_tick(&G, &OPS, now_ms);
    if (G.poll_ms > 0 && now_ms >= next_poll) {
        /* the fallback: what is in the top-app cpuset now (never while the screens are off: nothing plays) */
        if (!HW->st.suspended) {
            char pkgs[GP_MAX_FG][GP_PKG], *v[GP_MAX_FG];
            int k = gp_topapp_read(HW->cfg.dev, HW->cfg.proc, pkgs, GP_MAX_FG);
            for (int i = 0; i < k; i++)
                v[i] = pkgs[i];
            if (k >= 0)
                gp_foreground(&G, &OPS, v, k, now_ms);
        }
        next_poll = now_ms + G.poll_ms;
    }
    return gameprof_hwd_deadline();
}

int gameprof_hwd_state_save(struct hwd *h)
{
    /* while a game's profile is applied, keep the owner's own settings (the baseline), not the game's */
    struct hwd_state real = h->st;
    struct gp_hw view;
    int r;
    memset(&view, 0, sizeof view);
    op_current(h, &view);
    gp_persistent_view(&G, &view);
    snprintf(h->st.perf, sizeof h->st.perf, "%s", view.perf);
    h->st.gpu_boost = view.gpuboost < 0 ? real.gpu_boost : view.gpuboost;
    snprintf(h->st.fan_mode, sizeof h->st.fan_mode, "%s", view.fan);
    snprintf(h->st.leds_system, sizeof h->st.leds_system, "%s", view.system);
    r = hwd_state_save(h);
    h->st = real;
    return r;
}

void gameprof_hwd_restore_now(void)
{
    if (HW && G.active[0]) {
        G.nfg = 0;
        G.restore_at = 1;   /* due now, whatever the delay */
        gp_tick(&G, &OPS, 1);
    }
}

int gameprof_hwd_session(const char *key, const char *val)
{
    return gp_session_set(&G, key, val);
}

struct gameprof *gameprof_hwd_profiles(void)
{
    return &G;
}
