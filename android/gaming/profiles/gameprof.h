/*
 * Per-game performance profiles for hypnos-hwd (docs/gaming-lineage/gaming.md, "Per-game profiles").
 *
 * A profile is keyed by an Android package name and says what the Thor's hardware should do while that package is
 * in the foreground: the clock profile (PERF), the GPU's raised clock (GPUBOOST), the fan profile, the stick lights'
 * system colour; plus two keys hypnos-hwd only stores and reports, for the Thor menu to apply in the framework
 * (frame rate, Do Not Disturb). When the package leaves the foreground, what the owner had set before (the
 * "baseline") comes back, after a short delay so that a quick trip to the menu and back costs nothing.
 *
 * Who says what is in the foreground: the Thor menu (ThorMenu, a privileged app) listens to the framework's task
 * changes and sends "PROFILE FOREGROUND <pkg> [<pkg>...]" (event-driven, no polling). A fallback poller of the
 * top-app cpuset (topapp.c) exists for bring-up and is off unless poll_ms is set.
 *
 * This file and gameprof.c know nothing of hypnos-hwd's internals: the hardware is reached through struct gp_ops,
 * so the logic is tested on a PC (tests/gameprof-test.c). gameprof_hwd.c is the glue to hypnos-hwd.
 */
#ifndef HYPNOS_GAMEPROF_H
#define HYPNOS_GAMEPROF_H

#include <stddef.h>

#define GP_MAX_PROFILES 256
#define GP_PKG 128            /* Android package names are at most 127 bytes here (longer ones are refused) */
#define GP_MAX_FG 8           /* packages in one FOREGROUND report (both screens, plus spares) */
#define GP_PATH 512

/* a key left unset in a profile leaves that piece of hardware as the baseline has it */
struct gp_profile {
    char pkg[GP_PKG];
    char perf[16];            /* balanced | performance | superdrastic | powersave, "" unset */
    int gpuboost;             /* 1 on, 0 off, -1 unset */
    char fan[16];             /* stock | quiet | moderate | aggressive | max, "" unset */
    char system[32];          /* systems.conf id for the stick lights' colour (LEDS SYSTEM), "" unset */
    int fps;                  /* client key: preferred refresh rate (30-144), 0 unset */
    int dnd;                  /* client key: Do Not Disturb while playing, 1 on, 0 off, -1 unset */
};

/* what hypnos-hwd has now (read before a profile is applied, to be put back after) */
struct gp_hw {
    char perf[16];
    int gpuboost;
    char fan[16];
    char system[32];
};

struct gp_ops {
    void *ctx;
    /* each returns 0, or nonzero when the hardware refused (logged, never fatal) */
    int (*perf)(void *ctx, const char *profile);
    int (*gpuboost)(void *ctx, int on);
    int (*fan)(void *ctx, const char *mode);
    int (*leds_system)(void *ctx, const char *system);
    void (*current)(void *ctx, struct gp_hw *now);
    /* an "EVENT ..." line for subscribed clients (without the newline) */
    void (*event)(void *ctx, const char *line);
};

struct gameprof {
    struct gp_profile p[GP_MAX_PROFILES];
    int n;
    char sys_file[GP_PATH];   /* shipped defaults, read only: /system_ext/etc/hypnos/game-profiles.conf */
    char user_file[GP_PATH];  /* the owner's, written: /data/misc/hypnos/game-profiles.conf */
    int poll_ms;              /* the fallback poller's period; 0: off (the default) */
    int restore_delay_ms;     /* how long after a game leaves the foreground the baseline returns (1500) */

    /* running */
    char fg[GP_MAX_FG][GP_PKG];
    int nfg;
    char active[GP_PKG];      /* the package whose profile is applied, "" none */
    int have_baseline;
    struct gp_hw baseline;    /* the owner's settings, put back when the game leaves (see "applied") */
    struct gp_profile applied; /* the keys of the profile applied now (pkg "" none). A key it leaves unset is the
                                * owner's to change while the game plays (PERF SET, FAN MODE, ... from the menu):
                                * the baseline takes the hardware's value for such keys before it is put back or
                                * kept across boots, so that change lasts. A key the profile sets is the game's: a
                                * global change to it lasts only while the game plays (edit the profile instead) */
    long long restore_at;     /* when to put the baseline back (ms, the caller's clock), 0 none pending */
};

/* setup: defaults, then the files (the owner's file, once it exists, holds the whole list) */
void gp_init(struct gameprof *g, const char *sys_file, const char *user_file);
int gp_load(struct gameprof *g);
int gp_save(const struct gameprof *g);
/* parse one file's text into g (used by gp_load; public for the tests) */
int gp_parse(struct gameprof *g, const char *text);

/* the list */
struct gp_profile *gp_find(struct gameprof *g, const char *pkg);
int gp_set(struct gameprof *g, const char *pkg, const char *key, const char *val);  /* 0, or -1 bad value */
int gp_clear(struct gameprof *g, const char *pkg);                                 /* 0, or -1 none */
void gp_format(const struct gp_profile *p, char *out, size_t n);                    /* "perf=.. fan=.." */
int gp_valid_pkg(const char *pkg);

/* the foreground: the packages now resumed (top screen first). Applies, or schedules the baseline's return */
void gp_foreground(struct gameprof *g, const struct gp_ops *ops, char *const *pkgs, int n, long long now_ms);
/* timers: call when now_ms reaches the returned deadline; returns the next deadline, or -1 for none */
long long gp_tick(struct gameprof *g, const struct gp_ops *ops, long long now_ms);
long long gp_deadline(const struct gameprof *g);
/* what to keep across boots while a profile is applied: `view` holds the hardware's settings now; the keys the
 * applied profile sets are replaced by the baseline's (the owner's), never kept as the game's */
void gp_persistent_view(const struct gameprof *g, struct gp_hw *view);
/* a setting that comes with a game session, not from the owner's menu (hypnos-hwd's GAME START <system> <perf> and
 * GAME END): it must not override the profile of the game in front, nor be lost under it. key is "perf" or
 * "system". If the applied profile sets that key, val becomes the baseline's (what comes back when the game leaves)
 * and 1 is returned: the caller writes nothing. Else 0: the caller applies val to the hardware as usual (a key the
 * profile leaves unset is absorbed into the baseline when the game leaves). */
int gp_session_set(struct gameprof *g, const char *key, const char *val);

/* "PROFILE ..." requests (argv[0] is "PROFILE"). Writes the reply's payload (without "OK ") into out.
 * Returns 0 for OK, -1 badarg, -3 failed (the file could not be written) */
int gp_command(struct gameprof *g, const struct gp_ops *ops, int argc, char **argv, char *out, size_t n,
               long long now_ms);

/* topapp.c, the fallback: the packages in <dev_root>/cpuset/top-app, named by <proc_root>/<pid>/cmdline.
 * Returns how many (at most max), or -1 when the cpuset can't be read */
int gp_topapp_read(const char *dev_root, const char *proc_root, char pkgs[][GP_PKG], int max);

#endif
