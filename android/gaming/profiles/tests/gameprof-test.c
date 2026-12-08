/*
 * Host tests for the per-game profiles (gameprof.c, topapp.c). Run by tests/run-tests.sh.
 * The hardware is a fake that records every write, so the tests check what the daemon would write, and when.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "../gameprof.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; fprintf(stderr, "%s:%d: FAIL %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_STR(a, b) do { checks++; if (strcmp((a), (b))) { fails++; fprintf(stderr, "%s:%d: FAIL \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b)); } } while (0)

/* ---- a fake Thor ---- */
static struct gp_hw HWNOW;
static char LOG[4096];      /* every write, "perf:performance;fan:max;..." */
static char LASTEVENT[512];
static int NEVENTS;

static void logw(const char *what, const char *v)
{
    size_t o = strlen(LOG);
    snprintf(LOG + o, sizeof LOG - o, "%s:%s;", what, v);
}
static int f_perf(void *c, const char *p) { (void)c; snprintf(HWNOW.perf, sizeof HWNOW.perf, "%s", p); logw("perf", p); return 0; }
static int f_gpu(void *c, int on) { (void)c; HWNOW.gpuboost = on; logw("gpuboost", on ? "on" : "off"); return 0; }
static int f_fan(void *c, const char *m) { (void)c; snprintf(HWNOW.fan, sizeof HWNOW.fan, "%s", m); logw("fan", m); return 0; }
static int f_leds(void *c, const char *s) { (void)c; snprintf(HWNOW.system, sizeof HWNOW.system, "%s", s); logw("system", s); return 0; }
static void f_cur(void *c, struct gp_hw *now) { (void)c; *now = HWNOW; }
static void f_ev(void *c, const char *l) { (void)c; snprintf(LASTEVENT, sizeof LASTEVENT, "%s", l); NEVENTS++; }
static const struct gp_ops OPS = {NULL, f_perf, f_gpu, f_fan, f_leds, f_cur, f_ev};

static void reset_hw(void)
{
    memset(&HWNOW, 0, sizeof HWNOW);
    strcpy(HWNOW.perf, "balanced");
    HWNOW.gpuboost = 0;
    strcpy(HWNOW.fan, "quiet");
    strcpy(HWNOW.system, "nes");
    LOG[0] = 0;
    LASTEVENT[0] = 0;
    NEVENTS = 0;
}

static char TMP[256];

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}

static int cmd(struct gameprof *g, const char *line, char *out, size_t n, long long now)
{
    char buf[512], *argv[16];
    int argc = 0;
    snprintf(buf, sizeof buf, "%s", line);
    for (char *t = strtok(buf, " "); t && argc < 16; t = strtok(NULL, " "))
        argv[argc++] = t;
    return gp_command(g, &OPS, argc, argv, out, n, now);
}

static const char *SYS =
    "# shipped\n"
    "[@settings]\n"
    "restore_delay_ms = 1500\n"
    "\n"
    "[com.armsx2]\n"
    "perf = performance\n"
    "gpuboost = on\n"
    "fan = aggressive\n"
    "system = ps2\n"
    "\n"
    "[org.ppsspp.ppsspp]\n"
    "perf = powersave\n"
    "\n"
    "[bad package!]\n"
    "perf = performance\n"
    "[com.example.broken]\n"
    "perf = turbo\n"
    "fan = max\n"
    "nonsense line\n";

static void test_parse(void)
{
    struct gameprof g;
    char path[300], body[256];
    snprintf(path, sizeof path, "%s/sys.conf", TMP);
    write_file(path, SYS);
    gp_init(&g, path, "");
    int bad = gp_load(&g);
    CHECK(bad == 4);   /* the bad section header, its key (no section), "perf = turbo", the line without '=' */
    CHECK(g.n == 3);
    CHECK(g.restore_delay_ms == 1500);
    CHECK(g.poll_ms == 0);
    struct gp_profile *p = gp_find(&g, "com.armsx2");
    CHECK(p != NULL);
    gp_format(p, body, sizeof body);
    CHECK_STR(body, "perf=performance gpuboost=on fan=aggressive system=ps2");
    p = gp_find(&g, "com.example.broken");
    CHECK(p && !p->perf[0] && !strcmp(p->fan, "max"));   /* the good key of a section is kept */
    CHECK(gp_find(&g, "bad package!") == NULL);

    /* poll_ms is never a busy loop */
    gp_init(&g, "", "");
    gp_parse(&g, "[@settings]\npoll_ms = 5\n");
    CHECK(g.poll_ms == 250);
    gp_parse(&g, "[@settings]\npoll_ms = 0\n");
    CHECK(g.poll_ms == 0);
}

static void test_validation(void)
{
    struct gameprof g;
    gp_init(&g, "", "");
    CHECK(gp_set(&g, "com.a.b", "perf", "balanced") == 0);
    CHECK(gp_set(&g, "com.a.b", "perf", "ui") == -1);            /* not one of the menu's four */
    CHECK(gp_set(&g, "com.a.b", "perf", "steady") == -1);
    CHECK(gp_set(&g, "com.a.b", "perf", "superdrastic") == 0);
    CHECK(gp_set(&g, "com.a.b", "fan", "manual") == -1);         /* a fixed speed is not a profile */
    CHECK(gp_set(&g, "com.a.b", "fan", "off") == -1);
    CHECK(gp_set(&g, "com.a.b", "gpuboost", "maybe") == -1);
    CHECK(gp_set(&g, "com.a.b", "fps", "200") == -1);
    CHECK(gp_set(&g, "com.a.b", "fps", "120") == 0);
    CHECK(gp_set(&g, "com.a.b", "dnd", "on") == 0);
    CHECK(gp_set(&g, "com.a.b", "system", "a b") == -1);
    CHECK(gp_set(&g, "com.a.b", "colour", "red") == -1);
    CHECK(gp_set(&g, "com a", "perf", "balanced") == -1);
    CHECK(gp_set(&g, "../etc", "perf", "balanced") == -1);
    CHECK(gp_set(&g, "@settings", "perf", "balanced") == -1);
    char longpkg[200];
    memset(longpkg, 'a', sizeof longpkg - 1);
    longpkg[sizeof longpkg - 1] = 0;
    CHECK(gp_set(&g, longpkg, "perf", "balanced") == -1);
    CHECK(g.n == 1);
    /* taking out every key takes out the profile */
    CHECK(gp_set(&g, "com.a.b", "perf", "default") == 0);
    CHECK(gp_set(&g, "com.a.b", "fps", "default") == 0);
    CHECK(gp_set(&g, "com.a.b", "dnd", "default") == 0);
    CHECK(g.n == 0);
    /* the list is bounded */
    for (int i = 0; i < GP_MAX_PROFILES + 5; i++) {
        char pkg[64];
        snprintf(pkg, sizeof pkg, "com.game.n%d", i);
        gp_set(&g, pkg, "perf", "balanced");
    }
    CHECK(g.n == GP_MAX_PROFILES);
}

static void test_foreground(void)
{
    struct gameprof g;
    char path[300], *fg[3];
    snprintf(path, sizeof path, "%s/sys.conf", TMP);
    write_file(path, SYS);
    gp_init(&g, path, "");
    gp_load(&g);
    reset_hw();

    /* the frontend alone: nothing happens */
    fg[0] = "rip.moth.cocoonshell";
    gp_foreground(&g, &OPS, fg, 1, 0);
    CHECK_STR(LOG, "");
    CHECK(NEVENTS == 0);

    /* a game on the top screen, the frontend on the bottom one: the game's profile, at once */
    fg[0] = "com.armsx2";
    fg[1] = "rip.moth.cocoonshell";
    gp_foreground(&g, &OPS, fg, 2, 1000);
    CHECK_STR(LOG, "perf:performance;gpuboost:on;fan:aggressive;system:ps2;");
    CHECK_STR(g.active, "com.armsx2");
    CHECK_STR(LASTEVENT, "EVENT profile com.armsx2 perf=performance gpuboost=on fan=aggressive system=ps2");
    CHECK(gp_deadline(&g) == -1);

    /* the menu over the game and back again (the game leaves the resumed set for a moment): no write at all */
    LOG[0] = 0;
    NEVENTS = 0;
    fg[0] = "org.hypnos.thormenu";
    gp_foreground(&g, &OPS, fg, 1, 2000);
    CHECK(gp_deadline(&g) == 3500);
    CHECK(gp_tick(&g, &OPS, 3000) == 3500);   /* not yet */
    fg[0] = "com.armsx2";
    gp_foreground(&g, &OPS, fg, 1, 3100);
    CHECK(gp_deadline(&g) == -1);
    CHECK_STR(LOG, "");
    CHECK(NEVENTS == 0);

    /* the game ends: after the delay, the owner's settings, as they were */
    fg[0] = "rip.moth.cocoonshell";
    gp_foreground(&g, &OPS, fg, 1, 5000);
    CHECK_STR(LOG, "");
    CHECK(gp_tick(&g, &OPS, 6499) == 6500);
    CHECK(gp_tick(&g, &OPS, 6500) == -1);
    CHECK_STR(LOG, "perf:balanced;gpuboost:off;fan:quiet;system:nes;");
    CHECK_STR(LASTEVENT, "EVENT profile none");
    CHECK(g.active[0] == 0 && !g.have_baseline);

    /* one game straight to another: the second's keys, the first's extra keys back to the baseline */
    reset_hw();
    fg[0] = "com.armsx2";
    gp_foreground(&g, &OPS, fg, 1, 10000);
    LOG[0] = 0;
    fg[0] = "org.ppsspp.ppsspp";
    gp_foreground(&g, &OPS, fg, 1, 11000);
    CHECK_STR(LOG, "perf:powersave;gpuboost:off;fan:quiet;system:nes;");
    CHECK_STR(g.active, "org.ppsspp.ppsspp");
    CHECK_STR(g.baseline.perf, "balanced");   /* the baseline is the owner's, not the first game's */

    /* a game with no profile on top of a profiled one's place: back to the baseline after the delay */
    LOG[0] = 0;
    fg[0] = "com.unknown.game";
    gp_foreground(&g, &OPS, fg, 1, 12000);
    gp_tick(&g, &OPS, 13500);
    CHECK_STR(LOG, "perf:balanced;");
    CHECK(g.active[0] == 0);

    /* restore_delay_ms = 0: at once */
    reset_hw();
    g.restore_delay_ms = 0;
    fg[0] = "org.ppsspp.ppsspp";
    gp_foreground(&g, &OPS, fg, 1, 20000);
    gp_foreground(&g, &OPS, fg, 0, 20001);
    CHECK_STR(LOG, "perf:powersave;perf:balanced;");
    CHECK(g.active[0] == 0);

    /* the baseline is what is kept across boots while a game plays */
    reset_hw();
    g.restore_delay_ms = 1500;
    fg[0] = "com.armsx2";
    gp_foreground(&g, &OPS, fg, 1, 30000);
    struct gp_hw view = HWNOW;
    gp_persistent_view(&g, &view);
    CHECK_STR(view.perf, "balanced");
    CHECK_STR(view.fan, "quiet");
    CHECK(view.gpuboost == 0);
    /* and invalid package names in a report are dropped, not trusted */
    fg[0] = "x/../../etc";
    fg[1] = "com.armsx2";
    LOG[0] = 0;
    gp_foreground(&g, &OPS, fg, 2, 31000);
    CHECK(g.nfg == 1);
    CHECK_STR(LOG, "");
}

/* a global change (the menu's PERF SET, FAN MODE, ...) while a profiled game plays: kept for the keys the profile
 * leaves unset, undone for the keys it sets */
static void test_global_change_during_a_game(void)
{
    struct gameprof g;
    char path[300], *fg[1];
    snprintf(path, sizeof path, "%s/sys.conf", TMP);
    write_file(path, SYS);
    gp_init(&g, path, "");
    gp_load(&g);
    g.restore_delay_ms = 0;
    reset_hw();

    /* org.ppsspp.ppsspp sets perf only */
    fg[0] = "org.ppsspp.ppsspp";
    gp_foreground(&g, &OPS, fg, 1, 1000);
    CHECK_STR(HWNOW.perf, "powersave");
    f_fan(NULL, "max");           /* the owner, from the menu: fan (unset in the profile) and perf (set) */
    f_perf(NULL, "performance");
    f_gpu(NULL, 1);
    /* kept across boots while it plays: the owner's fan and GPU boost as changed, perf as before the game */
    struct gp_hw view = HWNOW;
    gp_persistent_view(&g, &view);
    CHECK_STR(view.fan, "max");
    CHECK(view.gpuboost == 1);
    CHECK_STR(view.perf, "balanced");
    /* the game leaves: fan and GPU boost stay as changed (nothing written for them), perf goes back */
    LOG[0] = 0;
    gp_foreground(&g, &OPS, fg, 0, 2000);
    CHECK_STR(LOG, "perf:balanced;");
    CHECK_STR(HWNOW.fan, "max");
    CHECK(HWNOW.gpuboost == 1);

    /* straight from that game to one that sets the fan: the change made during the first game is the baseline */
    reset_hw();
    gp_foreground(&g, &OPS, fg, 1, 3000);
    f_fan(NULL, "max");
    fg[0] = "com.armsx2";
    gp_foreground(&g, &OPS, fg, 1, 4000);
    CHECK_STR(HWNOW.fan, "aggressive");
    CHECK_STR(g.baseline.fan, "max");
    LOG[0] = 0;
    gp_foreground(&g, &OPS, fg, 0, 5000);
    CHECK_STR(LOG, "perf:balanced;gpuboost:off;fan:max;system:nes;");

    /* a key added to the playing game's profile (PROFILE SET) is the game's from then on; what the owner had for it
     * a moment before (a global change) is what comes back */
    char out[512];
    reset_hw();
    snprintf(path, sizeof path, "%s/user-global.conf", TMP);
    unlink(path);
    snprintf(g.user_file, sizeof g.user_file, "%s", path);
    fg[0] = "org.ppsspp.ppsspp";
    gp_foreground(&g, &OPS, fg, 1, 6000);
    f_fan(NULL, "moderate");
    CHECK(cmd(&g, "PROFILE SET org.ppsspp.ppsspp fan=max", out, sizeof out, 6100) == 0);
    CHECK_STR(HWNOW.fan, "max");
    LOG[0] = 0;
    gp_foreground(&g, &OPS, fg, 0, 7000);
    CHECK_STR(LOG, "perf:balanced;fan:moderate;");
    unlink(path);
}

/* hypnos-hwd's GAME START / GAME END (a game session's perf and lights) around a profiled game, in either order */
static void test_session(void)
{
    struct gameprof g;
    char path[300], *fg[1] = {"com.armsx2"};
    snprintf(path, sizeof path, "%s/sys.conf", TMP);
    write_file(path, SYS);
    gp_init(&g, path, "");
    gp_load(&g);
    reset_hw();
    /* nothing applied: the caller writes it */
    CHECK(gp_session_set(&g, "perf", "steady") == 0);
    f_perf(NULL, "steady");   /* GAME START psx steady, then the game in front */
    gp_foreground(&g, &OPS, fg, 1, 1000);
    CHECK_STR(HWNOW.perf, "performance");
    /* GAME END before the restore delay is over: the profile's perf stays, ui comes back after it */
    LOG[0] = 0;
    CHECK(gp_session_set(&g, "perf", "ui") == 1);
    CHECK(gp_session_set(&g, "system", "psx") == 1);
    CHECK_STR(LOG, "");
    struct gp_hw view = HWNOW;
    gp_persistent_view(&g, &view);
    CHECK_STR(view.perf, "ui");
    gp_foreground(&g, &OPS, fg, 0, 2000);
    gp_tick(&g, &OPS, 2000 + g.restore_delay_ms);
    CHECK_STR(HWNOW.perf, "ui");
    CHECK_STR(HWNOW.system, "psx");
    /* a key the profile leaves unset (ppsspp sets perf only) is the caller's */
    fg[0] = "org.ppsspp.ppsspp";
    gp_foreground(&g, &OPS, fg, 1, 5000);
    CHECK(gp_session_set(&g, "system", "psp") == 0);
    CHECK(gp_session_set(&g, "perf", "balanced") == 1);
    CHECK(gp_session_set(&g, "fan", "max") == 0);
}

static void test_commands(void)
{
    struct gameprof g;
    char sys[300], user[300], out[4096];
    snprintf(sys, sizeof sys, "%s/sys.conf", TMP);
    snprintf(user, sizeof user, "%s/user.conf", TMP);
    write_file(sys, SYS);
    unlink(user);
    gp_init(&g, sys, user);
    gp_load(&g);
    reset_hw();

    CHECK(cmd(&g, "PROFILE", out, sizeof out, 0) == 0);
    CHECK_STR(out, "active=none");
    CHECK(cmd(&g, "PROFILE GET com.armsx2", out, sizeof out, 0) == 0);
    CHECK_STR(out, "pkg=com.armsx2 perf=performance gpuboost=on fan=aggressive system=ps2");
    CHECK(cmd(&g, "PROFILE GET com.none", out, sizeof out, 0) == 0);
    CHECK_STR(out, "pkg=com.none none");
    CHECK(cmd(&g, "PROFILE GET", out, sizeof out, 0) == -1);
    CHECK(cmd(&g, "PROFILE BOGUS", out, sizeof out, 0) == -1);

    /* FOREGROUND, as the menu sends it */
    CHECK(cmd(&g, "PROFILE FOREGROUND com.armsx2 rip.moth.cocoonshell", out, sizeof out, 100) == 0);
    CHECK_STR(out, "active=com.armsx2");
    CHECK(cmd(&g, "PROFILE ACTIVE", out, sizeof out, 100) == 0);
    CHECK_STR(out, "active=com.armsx2 perf=performance gpuboost=on fan=aggressive system=ps2");
    CHECK(cmd(&g, "PROFILE FOREGROUND com.armsx2 bad/name", out, sizeof out, 100) == -1);

    /* SET on the game being played: felt at once, and written to the owner's file */
    LOG[0] = 0;
    CHECK(cmd(&g, "PROFILE SET com.armsx2 perf=superdrastic fps=60", out, sizeof out, 200) == 0);
    CHECK_STR(out, "pkg=com.armsx2 perf=superdrastic gpuboost=on fan=aggressive system=ps2 fps=60");
    CHECK_STR(LOG, "perf:superdrastic;");
    CHECK(access(user, F_OK) == 0);
    /* one bad value: nothing changes */
    LOG[0] = 0;
    CHECK(cmd(&g, "PROFILE SET com.armsx2 perf=balanced fan=warp", out, sizeof out, 300) == -1);
    CHECK_STR(gp_find(&g, "com.armsx2")->perf, "superdrastic");
    CHECK_STR(LOG, "");
    CHECK(cmd(&g, "PROFILE SET com.armsx2 perf", out, sizeof out, 300) == -1);
    CHECK(cmd(&g, "PROFILE SET com.armsx2", out, sizeof out, 300) == -1);
    {   /* a key=value too long to keep whole is refused, not read cut short (fps=600 as fps=60) */
        char line[300];
        snprintf(line, sizeof line, "PROFILE SET com.armsx2 fps=%0*d", 124, 600);   /* 127 bytes kept: ...060 */
        CHECK(cmd(&g, line, out, sizeof out, 300) == -1);
        CHECK(gp_find(&g, "com.armsx2")->fps == 60);
    }

    /* a package already in front gets its first profile: applied at once */
    CHECK(cmd(&g, "PROFILE FOREGROUND com.new.game", out, sizeof out, 400) == 0);
    gp_tick(&g, &OPS, 2000);   /* armsx2's profile ends */
    LOG[0] = 0;
    CHECK(cmd(&g, "PROFILE SET com.new.game gpuboost=on", out, sizeof out, 2100) == 0);
    CHECK_STR(g.active, "com.new.game");
    CHECK_STR(LOG, "gpuboost:on;");
    /* its last key taken out: the baseline, at once */
    LOG[0] = 0;
    CHECK(cmd(&g, "PROFILE SET com.new.game gpuboost=default", out, sizeof out, 2200) == 0);
    CHECK_STR(out, "pkg=com.new.game none");
    CHECK_STR(LOG, "gpuboost:off;");
    CHECK(g.active[0] == 0);

    /* CLEAR the game being played: the baseline at once, no grace period */
    CHECK(cmd(&g, "PROFILE FOREGROUND org.ppsspp.ppsspp", out, sizeof out, 3000) == 0);
    LOG[0] = 0;
    CHECK(cmd(&g, "PROFILE CLEAR org.ppsspp.ppsspp", out, sizeof out, 3100) == 0);
    CHECK_STR(LOG, "perf:balanced;");
    CHECK(g.active[0] == 0);
    CHECK(cmd(&g, "PROFILE CLEAR org.ppsspp.ppsspp", out, sizeof out, 3100) == -1);

    /* the owner's file is the whole list from now on, and reads back the same */
    struct gameprof g2;
    gp_init(&g2, sys, user);
    CHECK(gp_load(&g2) == 4);   /* the shipped file's bad lines only: the owner's file reads back clean */
    CHECK(g2.n == g.n);
    CHECK(gp_find(&g2, "org.ppsspp.ppsspp") == NULL);   /* cleared, and the shipped default doesn't come back */
    CHECK_STR(gp_find(&g2, "com.armsx2")->perf, "superdrastic");
    CHECK(gp_find(&g2, "com.armsx2")->fps == 60);

    /* LIST pages */
    for (int i = 0; i < 200; i++) {
        char line[128];
        snprintf(line, sizeof line, "PROFILE SET com.example.somewhat.long.package.name%03d perf=balanced", i);
        cmd(&g, line, out, sizeof out, 4000);
    }
    char small[300];
    int seen = 0, from = 0, rounds = 0;
    for (;;) {
        char line[64];
        snprintf(line, sizeof line, "PROFILE LIST %d", from);
        CHECK(cmd(&g, line, small, sizeof small, 0) == 0);
        char *next = strstr(small, "next=");
        for (char *t = strtok(small, " "); t; t = strtok(NULL, " "))
            if (strncmp(t, "next=", 5))
                seen++;
        rounds++;
        if (!next || rounds > 500)
            break;
        from = atoi(next + 5);
    }
    CHECK(seen == g.n);
    CHECK(rounds > 1);
    /* a start past the end, or past an int: an empty page, never an index outside the list */
    CHECK(cmd(&g, "PROFILE LIST 2147483648", small, sizeof small, 0) == 0 && !small[0]);
    CHECK(cmd(&g, "PROFILE LIST 99999", small, sizeof small, 0) == 0 && !small[0]);
    CHECK(cmd(&g, "PROFILE LIST -1", small, sizeof small, 0) == -1);

    /* an unwritable file: the request fails, the daemon carries on */
    snprintf(g.user_file, sizeof g.user_file, "%s/no/such/dir/user.conf", TMP);
    CHECK(cmd(&g, "PROFILE SET com.x.y perf=balanced", out, sizeof out, 0) == -3);
    CHECK(gp_find(&g, "com.x.y") == NULL);   /* not kept, so not made either */
    {
        int before = g.n;
        CHECK(cmd(&g, "PROFILE CLEAR com.armsx2", out, sizeof out, 0) == -3);
        CHECK(g.n == before && gp_find(&g, "com.armsx2") != NULL);
    }
}

static void test_topapp(void)
{
    char dev[300], proc[300], p[400], pkgs[GP_MAX_FG][GP_PKG];
    snprintf(dev, sizeof dev, "%s/dev", TMP);
    snprintf(proc, sizeof proc, "%s/proc", TMP);
    CHECK(gp_topapp_read(dev, proc, pkgs, GP_MAX_FG) == -1);   /* no cpuset: -1, not a crash */
    snprintf(p, sizeof p, "%s/cpuset/top-app", dev);
    mkdir(dev, 0755);
    snprintf(p, sizeof p, "%s/cpuset", dev);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/cpuset/top-app", dev);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/cpuset/top-app/cgroup.procs", dev);
    write_file(p, "100\n101\n102\n103\n104\n105\n");
    mkdir(proc, 0755);
    struct { const char *pid, *cmdline; size_t len; } procs[] = {
        {"100", "com.armsx2\0", 11},
        {"101", "com.armsx2:emucore\0", 19},
        {"102", "rip.moth.cocoonshell\0--flag\0", 28},
        {"103", "/system/bin/surfaceflinger\0", 27},   /* not an app */
        /* 104 has already gone */
        /* a name longer than any kept: not read as the package its first 127 bytes would name */
        {"105", "com.example.aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
                "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\0", 162},
    };
    for (unsigned i = 0; i < sizeof procs / sizeof procs[0]; i++) {
        snprintf(p, sizeof p, "%s/%s", proc, procs[i].pid);
        mkdir(p, 0755);
        snprintf(p, sizeof p, "%s/%s/cmdline", proc, procs[i].pid);
        FILE *f = fopen(p, "w");
        fwrite(procs[i].cmdline, 1, procs[i].len, f);
        fclose(f);
    }
    int n = gp_topapp_read(dev, proc, pkgs, GP_MAX_FG);
    CHECK(n == 2);
    CHECK_STR(pkgs[0], "com.armsx2");
    CHECK_STR(pkgs[1], "rip.moth.cocoonshell");
    CHECK(gp_topapp_read(dev, proc, pkgs, 1) == 1);
}

int main(void)
{
    snprintf(TMP, sizeof TMP, "%s", getenv("GP_TMP") ? getenv("GP_TMP") : "/tmp/gameprof-test");
    mkdir(TMP, 0755);
    test_parse();
    test_validation();
    test_foreground();
    test_global_change_during_a_game();
    test_session();
    test_commands();
    test_topapp();
    printf("gameprof: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
