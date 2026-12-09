/*
 * The glue (gameprof_hwd.c) against stand-ins for hypnos-hwd's hardware functions (hw.h, as android/system/hwd has
 * them): a profile reaches hwd_perf/hwd_gpu_boost/hwd_fan_mode/hwd_leds_system, events reach the broadcast, and the
 * state kept across boots is the owner's, never the game's.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "gameprof_hwd.h"
#include "hw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; fprintf(stderr, "%s:%d: FAIL %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_STR(a, b) do { checks++; if (strcmp((a), (b))) { fails++; fprintf(stderr, "%s:%d: FAIL \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b)); } } while (0)

/* ---- stand-ins for hw.c: they keep the state as hw.c does, and count writes ---- */
static int gpu_available = 1, writes;
static struct hwd_state saved;
static int nsaves;

int hwd_perf(struct hwd *h, const char *p) { snprintf(h->st.perf, sizeof h->st.perf, "%s", p); writes++; return 0; }
int hwd_gpu_boost(struct hwd *h, int on) { h->st.gpu_boost = on; writes++; return 0; }
int hwd_gpu_boost_available(struct hwd *h) { (void)h; return gpu_available; }
int hwd_fan_mode(struct hwd *h, const char *m) { snprintf(h->st.fan_mode, sizeof h->st.fan_mode, "%s", m); writes++; return 0; }
int hwd_leds_system(struct hwd *h, const char *s) { snprintf(h->st.leds_system, sizeof h->st.leds_system, "%s", s); writes++; return 0; }
int hwd_state_save(const struct hwd *h) { saved = h->st; nsaves++; return 0; }
void hwd_log(const char *fmt, ...) { (void)fmt; }

static char last_event[512];
static void bcast(const char *l) { snprintf(last_event, sizeof last_event, "%s", l); }

static int cmd(const char *line, char *out, size_t n, long long now)
{
    char buf[512], *argv[8];
    int argc = 0;
    snprintf(buf, sizeof buf, "%s", line);
    for (char *t = strtok(buf, " "); t && argc < 8; t = strtok(NULL, " "))
        argv[argc++] = t;
    return gameprof_hwd_command(argc, argv, out, n, now);
}

int main(void)
{
    static struct hwd H;
    char tmp[256], sys[300], user[300], out[4096];
    snprintf(tmp, sizeof tmp, "%s", getenv("GP_TMP") ? getenv("GP_TMP") : "/tmp/gameprof-hwd-test");
    mkdir(tmp, 0755);
    snprintf(sys, sizeof sys, "%s/sys.conf", tmp);
    snprintf(user, sizeof user, "%s/user.conf", tmp);
    FILE *f = fopen(sys, "w");
    fputs("[@settings]\nrestore_delay_ms = 1000\n[org.vita3k.emulator]\nperf = performance\ngpuboost = on\n"
          "fan = aggressive\nsystem = psvita\n", f);
    fclose(f);
    setenv("HYPNOS_GAMEPROF_SYS", sys, 1);
    setenv("HYPNOS_GAMEPROF_USER", user, 1);

    strcpy(H.st.perf, "balanced");
    strcpy(H.st.fan_mode, "quiet");
    strcpy(H.st.leds_system, "snes");
    H.st.gpu_boost = 0;
    gameprof_hwd_init(&H, bcast);
    CHECK(gameprof_hwd_profiles()->n == 1);
    CHECK(gameprof_hwd_deadline() == -1);   /* poller off by default, nothing pending */

    CHECK(cmd("PROFILE FOREGROUND org.vita3k.emulator rip.moth.cocoonshell", out, sizeof out, 100) == 0);
    CHECK_STR(H.st.perf, "performance");
    CHECK(H.st.gpu_boost == 1);
    CHECK_STR(H.st.fan_mode, "aggressive");
    CHECK_STR(H.st.leds_system, "psvita");
    CHECK_STR(last_event, "EVENT profile org.vita3k.emulator perf=performance gpuboost=on fan=aggressive system=psvita");

    /* kept across boots: the owner's settings, and H.st itself is left as the game has it */
    CHECK(gameprof_hwd_state_save(&H) == 0);
    CHECK_STR(saved.perf, "balanced");
    CHECK_STR(saved.fan_mode, "quiet");
    CHECK(saved.gpu_boost == 0);
    CHECK_STR(saved.leds_system, "snes");
    CHECK_STR(H.st.perf, "performance");

    /* the game leaves: the deadline is the restore, the tick restores */
    CHECK(cmd("PROFILE FOREGROUND rip.moth.cocoonshell", out, sizeof out, 200) == 0);
    CHECK(gameprof_hwd_deadline() == 1200);
    CHECK(gameprof_hwd_tick(1199) == 1200);
    CHECK_STR(H.st.perf, "performance");
    CHECK(gameprof_hwd_tick(1200) == -1);
    CHECK_STR(H.st.perf, "balanced");
    CHECK(H.st.gpu_boost == 0);
    CHECK_STR(H.st.fan_mode, "quiet");
    CHECK_STR(last_event, "EVENT profile none");
    /* with no game, what is kept is what is there */
    gameprof_hwd_state_save(&H);
    CHECK_STR(saved.perf, "balanced");

    /* a kernel without the raised GPU clock: the rest of the profile still applies */
    gpu_available = 0;
    writes = 0;
    CHECK(cmd("PROFILE FOREGROUND org.vita3k.emulator", out, sizeof out, 2000) == 0);
    CHECK_STR(H.st.perf, "performance");
    CHECK(H.st.gpu_boost == 0);

    /* the daemon stopping puts the owner's settings back at once */
    gameprof_hwd_restore_now();
    CHECK_STR(H.st.perf, "balanced");
    CHECK(gameprof_hwd_profiles()->active[0] == 0);

    /* the fallback poller, from a made-up top-app cpuset */
    char p[400];
    snprintf(H.cfg.dev, sizeof H.cfg.dev, "%s/dev", tmp);
    snprintf(H.cfg.proc, sizeof H.cfg.proc, "%s/proc", tmp);
    snprintf(p, sizeof p, "mkdir -p %s/cpuset/top-app %s/77", H.cfg.dev, H.cfg.proc);
    CHECK(system(p) == 0);
    snprintf(p, sizeof p, "%s/cpuset/top-app/cgroup.procs", H.cfg.dev);
    f = fopen(p, "w");
    fputs("77\n", f);
    fclose(f);
    snprintf(p, sizeof p, "%s/77/cmdline", H.cfg.proc);
    f = fopen(p, "w");
    fwrite("org.vita3k.emulator\0", 1, 20, f);
    fclose(f);
    gameprof_hwd_profiles()->poll_ms = 1000;
    CHECK(gameprof_hwd_tick(5000) == 6000);
    CHECK_STR(gameprof_hwd_profiles()->active, "org.vita3k.emulator");
    /* not while the screens are off */
    H.st.suspended = 1;
    f = fopen(p, "w");
    fwrite("com.other.app\0", 1, 14, f);
    fclose(f);
    gameprof_hwd_tick(6000);
    CHECK_STR(gameprof_hwd_profiles()->active, "org.vita3k.emulator");
    CHECK(gameprof_hwd_profiles()->restore_at == 0);

    printf("gameprof_hwd: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
