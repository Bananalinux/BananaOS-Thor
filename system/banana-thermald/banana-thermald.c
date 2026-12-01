/* banana-thermald: the fan, the stick lights and the CPU/GPU clock profiles of a handheld that has them (the AYN Thor:
 * Snapdragon 8 Gen 2, SM8550), in one small event-driven daemon instead of the shell loops of usr/libexec/banana/handheld
 * and the writes of banana-perf. docs/review/15-banana-thermald.md has the design and the measurements to make.
 *
 *   - The fan: a curve (quiet, moderate, aggressive: ROCKNIX's SM8550 steps; custom: settings.conf's fan_curve) driven
 *     by the HOTTEST matching thermal zone (the CPU clusters' and the GPU's: a hot X3 or GPU is no longer averaged
 *     away), with hysteresis on the way down, at most one step down per HW_FAN_DOWN_MS, and immediate steps up.
 *     Fail-safe: no zone, or a zone that can't be read or reads nonsense, puts the fan at HW_FAN_SAFE_PWM (never 0);
 *     a zone over HW_FAN_CRIT_C runs it flat out. The temperature is looked at as often as the distance to the next
 *     step needs (HW_FAN_RISE_C_PER_S): every second near a step, every HW_FAN_POLL_MAX_MS when far below it.
 *   - The stick lights (leds-group-multicolor over two HTR3212): off, a fixed colour (the menu's system colour is
 *     one), the battery's colour (re-read on power_supply uevents, with a slow fallback poll, written only when the
 *     colour changes), and breathing (8 levels a half-cycle at HW_LED_BREATHE_MS, each LED written only when its value
 *     changes). Nothing else wakes for the lights: steady lights cost no timer.
 *   - Clock profiles by name (ui, powersave, balanced, steady, performance, superdrastic, or any HW_PERF_<NAME>): each
 *     cpufreq policy (SM8550: policy0 = 3x A510, policy3 = 2x A715 + 2x A710, policy7 = X3) and the GPU's devfreq.
 *   - Sleep: "sleep" turns the lights off and stops the fan; "resume" puts both back. While "asleep" a guard looks at
 *     the zones every HW_SLEEP_GUARD_MS (a real suspend freezes it, so it costs nothing then): a handheld that did not
 *     actually sleep and heats past HW_FAN_SLEEP_GUARD_C gets its fan back.
 *   - Control: a UNIX socket, /run/banana/thermald.sock, one text command per connection, "ok ..." or "err ..." back.
 *     `banana-thermald ctl <command...>` is the client (handheld, the sleep hook and banana-perf use it when the daemon
 *     is installed: their own code only where it isn't, or can't be started; ctl exits 3 for "no daemon", 4 "busy").
 *   - Supervision (-d): a tiny supervisor (oom_score_adj -1000) keeps the lock and the bound socket and forks the
 *     worker (-900); a worker that dies for any reason has the fan put at HW_FAN_SAFE_PWM and is restarted, with its
 *     state, after a backoff. One daemon at a time: $RUN/thermald.lock.
 *
 * Every path comes from the hardware profile (/etc/banana/hw.conf, KEY=value lines), with the Thor's as defaults.
 * Host tests: BANANA_SYS (for /sys), BANANA_RUN, BANANA_DATA, BANANA_HW_CONF, BANANA_THERMALD_SOCK (tests/run.sh).
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <glob.h>
#include <limits.h>
#include <linux/netlink.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#define MAXZ 64
#define MAXLED 16
#define MAXCURVE 16
#define MAXPOL 16

static char SYS[256] = "/sys", RUN[256] = "/run/banana", DATA[256] = "/data/banana", HWCONF[256] = "/etc/banana/hw.conf";
static char SOCK[sizeof(((struct sockaddr_un *)0)->sun_path)];
static char CPUFREQ_DIR[256], DEVFREQ_DIR[256];	/* BANANA_CPUFREQ, BANANA_DEVFREQ: banana-perf's test trees */
static int use_syslog;
static volatile sig_atomic_t stop_sig, hup_sig;
static unsigned long wakeups;
/* supervision (-d): the worker's pipe to its supervisor (its fan's path), -1 when unsupervised; restarts so far */
static int sup_fd = -1, supervised;
static pid_t sup_pid;
static unsigned long restarts;

static void logmsg(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	if (use_syslog) vsyslog(LOG_INFO, fmt, ap);
	else { fputs("banana-thermald: ", stderr); vfprintf(stderr, fmt, ap); fputc('\n', stderr); }
	va_end(ap);
}

static long now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

/* ---- files ---- */

static int read_str(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return -1;
	ssize_t r = read(fd, buf, n - 1);
	close(fd);
	if (r < 0) return -1;
	buf[r] = 0;
	while (r > 0 && (buf[r - 1] == '\n' || buf[r - 1] == ' ' || buf[r - 1] == '\r')) buf[--r] = 0;
	return 0;
}

static int read_long(const char *path, long *v)
{
	char b[64], *e;
	if (read_str(path, b, sizeof b) < 0 || !b[0]) return -1;
	errno = 0;
	*v = strtol(b, &e, 10);
	return errno || e == b ? -1 : 0;
}

static int write_str(const char *path, const char *s)
{
	/* (O_TRUNC: the tests' files are plain files; sysfs ignores it) */
	int fd = open(path, O_WRONLY | O_TRUNC | O_CLOEXEC);
	if (fd < 0) return -1;
	size_t l = strlen(s);
	ssize_t w = write(fd, s, l);
	close(fd);
	return w == (ssize_t)l ? 0 : -1;
}

static int write_fmt(const char *path, const char *fmt, ...)
{
	char b[128];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(b, sizeof b, fmt, ap);
	va_end(ap);
	return write_str(path, b);
}

/* a path under the sysfs root: "class/hwmon" -> "<SYS>/class/hwmon"; an absolute one stays as it is */
static void sysp(char *out, size_t n, const char *rel)
{
	if (rel[0] == '/' && strncmp(rel, "/sys/", 5)) snprintf(out, n, "%s", rel);
	else snprintf(out, n, "%s/%s", SYS, rel[0] == '/' ? rel + 5 : rel);
}

/* ---- the hardware profile (hw.conf) and the menu's settings ---- */

#define MAXKV 160
static struct { char k[48]; char v[384]; } kv[MAXKV];
static int nkv;

static void conf_load(const char *path)
{
	nkv = 0;
	FILE *f = fopen(path, "re");
	if (!f) return;
	char line[1024];
	while (fgets(line, sizeof line, f) && nkv < MAXKV) {
		char *p = line;
		while (isspace((unsigned char)*p)) p++;
		if (!strncmp(p, "export ", 7)) p += 7;
		char *k = p;
		while (isupper((unsigned char)*p) || isdigit((unsigned char)*p) || *p == '_') p++;
		if (p == k || *p != '=' || p - k >= (long)sizeof kv[0].k) continue;
		*p++ = 0;
		char *v = p, *e;
		if (*v == '"' || *v == '\'') {
			char q = *v++;
			e = strchr(v, q);
			if (!e) continue;
		} else {
			e = v;
			while (*e && !isspace((unsigned char)*e) && *e != '#' && *e != ';') e++;
		}
		*e = 0;
		if (strpbrk(v, "$`")) continue;	/* (shell code: not a value this daemon can use) */
		int i;
		for (i = 0; i < nkv && strcmp(kv[i].k, k); i++) ;
		snprintf(kv[i].k, sizeof kv[i].k, "%s", k);
		snprintf(kv[i].v, sizeof kv[i].v, "%s", v);
		if (i == nkv) nkv++;
	}
	fclose(f);
}

/* the key's value; a key set to nothing counts as not set */
static const char *hw(const char *key, const char *def)
{
	for (int i = 0; i < nkv; i++) if (!strcmp(kv[i].k, key)) return kv[i].v[0] ? kv[i].v : def;
	return def;
}

static long hwl(const char *key, long def)
{
	const char *v = hw(key, NULL);
	char *e;
	if (!v) return def;
	long r = strtol(v, &e, 10);
	return e == v ? def : r;
}

/* settings.conf's "key = value" (the last one wins), as handheld's conf() reads it */
static int setting(const char *key, char *out, size_t n)
{
	char path[PATH_MAX], line[512];
	snprintf(path, sizeof path, "%s/settings.conf", DATA);
	FILE *f = fopen(path, "re");
	if (!f) return -1;
	int found = -1;
	size_t kl = strlen(key);
	while (fgets(line, sizeof line, f)) {
		char *p = line;
		while (isspace((unsigned char)*p)) p++;
		if (strncmp(p, key, kl)) continue;
		p += kl;
		while (*p == ' ' || *p == '\t') p++;
		if (*p != '=') continue;
		p++;
		while (*p == ' ' || *p == '\t') p++;
		size_t l = strcspn(p, "\r\n");
		p[l] = 0;
		snprintf(out, n, "%s", p);
		found = 0;
	}
	fclose(f);
	return found;
}

/* ---- the fan ---- */

static struct {
	char pwm[PATH_MAX];
	int present;
	char zone[MAXZ][PATH_MAX];
	char ztype[MAXZ][40];
	int nz;
	char profile[16];
	int ct[MAXCURVE], cv[MAXCURVE], nc;	/* step i: above ct[i] degrees, cv[i] */
	int level;			/* the step in force, -1: below the first */
	int pwm_now;		/* last written, -1: not yet */
	int failsafe;
	int zerr;			/* zones unread on the last look */
	char zerr_zone[40];	/* the last of them, for the log and status */
	long hot;			/* the temperature followed (m°C) */
	char hot_zone[40];
	long last_hot;
	long last_down;		/* when the fan last stepped down */
	long next;			/* next look; -1: none */
	long fast_until;	/* a game just started: look every second until then */
	/* from hw.conf */
	int safe_pwm, crit_c, hyst_mc, down_ms, poll_min, poll_max, rise, src;	/* src: 0 max, 1 blend, 2 mean */
	long sleep_guard_mc, guard_ms;
} fan;

/* ROCKNIX's SM8550 curves (quirks/platforms/SM8550/bin/fancontrol): base, base+5, ... base+25, then the top step */
static const char *builtin_curve(const char *p)
{
	if (!strcmp(p, "quiet")) return "60:51 65:77 70:102 75:119 80:153 85:204 95:255";
	if (!strcmp(p, "aggressive")) return "50:51 55:77 60:102 65:119 70:153 75:204 80:255";
	if (!strcmp(p, "moderate")) return "55:51 60:77 65:102 70:119 75:153 80:204 85:255";
	return NULL;
}

/* "T:pwm T:pwm ..." (or comma-separated), rising temperatures, speeds that don't fall */
static int parse_curve(const char *s, int *t, int *v)
{
	int n = 0;
	char buf[384], *save = NULL;
	snprintf(buf, sizeof buf, "%s", s);
	for (char *tok = strtok_r(buf, " ,\t", &save); tok && n < MAXCURVE; tok = strtok_r(NULL, " ,\t", &save)) {
		int a, b;
		if (sscanf(tok, "%d:%d", &a, &b) != 2 || b < 0 || b > 255 || a < 0 || a > 150) return -1;
		/* (rising temperatures, and speeds that never fall as they rise: "40:255 80:0" would stop the fan when hot) */
		if (n && (a <= t[n - 1] || b < v[n - 1])) return -1;
		t[n] = a; v[n] = b; n++;
	}
	return n;
}

static int fan_profile(const char *p)
{
	char key[64], user[384];
	const char *c = NULL;
	if (!builtin_curve(p) && strcmp(p, "custom")) return -1;
	snprintf(key, sizeof key, "HW_FAN_CURVE_%s", p);
	for (char *q = key + 13; *q; q++) *q = toupper((unsigned char)*q);
	if (!strcmp(p, "custom")) {
		/* the menu's own curve if it keeps one, else the profile's, else moderate's */
		c = setting("fan_curve", user, sizeof user) == 0 ? user : hw(key, builtin_curve("moderate"));
	} else c = hw(key, builtin_curve(p));
	int t[MAXCURVE], v[MAXCURVE], n = parse_curve(c, t, v);
	if (n <= 0) { logmsg("fan curve for %s unreadable (%s): moderate's", p, c); n = parse_curve(builtin_curve("moderate"), t, v); }
	memcpy(fan.ct, t, sizeof t); memcpy(fan.cv, v, sizeof v); fan.nc = n;
	snprintf(fan.profile, sizeof fan.profile, "%s", p);
	fan.level = -1;		/* found again from the temperature at once */
	fan.last_down = 0;
	return 0;
}

/* hwmon<N>: N, for the lowest-numbered of several matches (readdir has no order; "hwmon10" sorts before "hwmon2") */
static int hwmon_no(const char *path)
{
	const char *h = strstr(path, "/hwmon/hwmon");
	return h ? atoi(h + 12) : INT_MAX;
}

/* the device tree's fan: the hwmon's device node is compatible with "pwm-fan" (the list is NUL-separated) */
static int of_pwm_fan(const char *hwmon)
{
	char p[PATH_MAX], c[256];
	snprintf(p, sizeof p, "%s/device/of_node/compatible", hwmon);
	int fd = open(p, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return 0;
	ssize_t r = read(fd, c, sizeof c - 1);
	close(fd);
	if (r <= 0) return 0;
	c[r] = 0;
	for (char *q = c; q < c + r; q += strlen(q) + 1) if (!strcmp(q, "pwm-fan")) return 1;
	return 0;
}

/* the fan's PWM, and only the fan's: HW_FAN_PWM (a path, a glob that must match exactly one file), else the hwmon
 * named HW_FAN_HWMON, else (the key not set) the one the device tree's pwm-fan node made (driver name "pwmfan", or its
 * of_node compatible with "pwm-fan"). Never "any hwmon with a pwm1": on a board without a fan that is a PMIC's or a
 * charger's (docs/review/22 TH-16). Several matches: the lowest-numbered. */
static void fan_find(void)
{
	char path[PATH_MAX];
	const char *conf = hw("HW_FAN_PWM", NULL);
	fan.present = 0;
	if (conf) {
		glob_t g;
		sysp(path, sizeof path, conf);
		int r = glob(path, 0, NULL, &g);
		if (r == 0 && g.gl_pathc == 1) { snprintf(fan.pwm, sizeof fan.pwm, "%s", g.gl_pathv[0]); fan.present = 1; }
		else if (r == 0) logmsg("HW_FAN_PWM=%s matches %zu files: no fan (it must name one)", conf, g.gl_pathc);
		if (r == 0) globfree(&g);
		return;
	}
	const char *want = hw("HW_FAN_HWMON", NULL);
	char best[PATH_MAX] = "";
	snprintf(path, sizeof path, "%s/class/hwmon", SYS);
	DIR *d = opendir(path);
	if (!d) return;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (strncmp(e->d_name, "hwmon", 5) || !isdigit((unsigned char)e->d_name[5])) continue;
		char h[PATH_MAX], p[PATH_MAX], name[64] = "";
		snprintf(h, sizeof h, "%s/class/hwmon/%s", SYS, e->d_name);
		snprintf(p, sizeof p, "%s/pwm1", h);
		if (access(p, F_OK)) continue;
		snprintf(path, sizeof path, "%s/name", h);
		read_str(path, name, sizeof name);
		int ok = want ? !strcmp(name, want) : !strcmp(name, "pwmfan") || of_pwm_fan(h);
		if (ok && (!best[0] || hwmon_no(p) < hwmon_no(best))) snprintf(best, sizeof best, "%s", p);
	}
	closedir(d);
	if (best[0]) { snprintf(fan.pwm, sizeof fan.pwm, "%s", best); fan.present = 1; }
}

static int zone_match(const char *type)
{
	char pats[384], *save = NULL;
	snprintf(pats, sizeof pats, "%s", hw("HW_FAN_ZONES", "cpu* gpuss*"));
	for (char *p = strtok_r(pats, " ,", &save); p; p = strtok_r(NULL, " ,", &save))
		if (!fnmatch(p, type, 0)) return 1;
	return 0;
}

static void zones_scan(void)
{
	char path[PATH_MAX];
	fan.nz = 0;
	snprintf(path, sizeof path, "%s/class/thermal", SYS);
	DIR *d = opendir(path);
	if (!d) return;
	struct dirent *e;
	while ((e = readdir(d)) && fan.nz < MAXZ) {
		if (strncmp(e->d_name, "thermal_zone", 12)) continue;
		char ty[40];
		snprintf(path, sizeof path, "%s/class/thermal/%s/type", SYS, e->d_name);
		if (read_str(path, ty, sizeof ty) < 0 || !zone_match(ty)) continue;
		snprintf(fan.zone[fan.nz], sizeof fan.zone[0], "%s/class/thermal/%s/temp", SYS, e->d_name);
		snprintf(fan.ztype[fan.nz], sizeof fan.ztype[0], "%s", ty);
		fan.nz++;
	}
	closedir(d);
}

/* the temperature to follow (m°C), or -1 when there is none to trust */
static long zones_read(int *errors, char *hot_zone, size_t n)
{
	long max = LONG_MIN, sum = 0;
	int ok = 0;
	*errors = 0;
	for (int i = 0; i < fan.nz; i++) {
		long t;
		/* (an unreadable zone, or one outside -40..150 °C: a broken sensor, not a temperature) */
		if (read_long(fan.zone[i], &t) < 0 || t < -40000 || t > 150000) {
			(*errors)++;
			snprintf(fan.zerr_zone, sizeof fan.zerr_zone, "%s", fan.ztype[i]);
			continue;
		}
		if (t > max) { max = t; snprintf(hot_zone, n, "%s", fan.ztype[i]); }
		sum += t; ok++;
	}
	if (!ok) return -1;
	long mean = sum / ok;
	if (fan.src == 2) return mean;
	if (fan.src == 1) return mean > max - 10000 ? mean : max - 10000;	/* max(mean, hottest - 10) */
	return max;
}

static int curve_level(long mc)
{
	int l = -1;
	for (int i = 0; i < fan.nc; i++) if (mc > fan.ct[i] * 1000L) l = i;
	return l;
}

static void fan_write(int v)
{
	if (v == fan.pwm_now) return;
	static int failing;
	if (write_fmt(fan.pwm, "%d", v) == 0) { fan.pwm_now = v; failing = 0; }
	else { if (!failing++) logmsg("can't write %s: %s", fan.pwm, strerror(errno)); fan.pwm_now = -1; }
}

static int stop_shell_loops(void);
static int asleep;		/* told the handheld sleeps: lights dark, fan stopped */
static int fan_asleep;	/* the fan's part of it (the guard can end it while the lights stay dark) */

static void fan_step(long now)
{
	if (!fan.present) { fan.next = -1; return; }
	/* handheld's own fan or light loop, started while this daemon was slow to answer: stopped, and the fan written
	 * again (fan_write skips a value it thinks is current; the loop may have changed it): one fan writer (TH-06) */
	if (stop_shell_loops()) fan.pwm_now = -1;
	int errors;
	char hz[40] = "";
	if (!fan.nz) zones_scan();
	long t = fan.nz ? zones_read(&errors, hz, sizeof hz) : -1;
	if (!fan.nz) errors = 1;

	if (fan_asleep) {
		/* the guard: a handheld told it sleeps but heating up isn't asleep: the fan comes back (the lights stay off) */
		if (t < 0 || t > fan.sleep_guard_mc) {
			logmsg("asleep but %s at %ld m°C: fan control back", t < 0 ? "no zone" : hz, t);
			fan_asleep = 0;
		} else { fan.next = now + fan.guard_ms; return; }
	}

	int v, wait;
	if (t < 0) {
		if (!fan.failsafe) logmsg("no thermal zone to read (%d matched): fan at %d", fan.nz, fan.safe_pwm);
		fan.failsafe = 1;
		fan.hot = -1; fan.hot_zone[0] = 0;
		fan_write(fan.safe_pwm);
		fan.nz = 0;			/* looked for again next time (zones that appear late: thermal drivers as modules) */
		fan.next = now + fan.poll_max;
		return;
	}
	if (fan.failsafe) logmsg("thermal zones back (%d): fan on its curve", fan.nz);
	fan.failsafe = 0;
	/* (a zone that keeps failing holds the fan at the safe speed: said once, so a noisy fan can be traced to it) */
	if (errors && !fan.zerr) logmsg("%d thermal zone(s) unreadable (%s): fan at %d at least", errors, fan.zerr_zone, fan.safe_pwm);
	fan.zerr = errors;
	fan.hot = t;
	snprintf(fan.hot_zone, sizeof fan.hot_zone, "%s", hz);

	int up = curve_level(t), down = curve_level(t + fan.hyst_mc);
	if (up > fan.level) { fan.level = up; fan.last_down = now; }
	else if (down < fan.level && now - fan.last_down >= fan.down_ms) { fan.level--; fan.last_down = now; }
	v = fan.level < 0 ? 0 : fan.cv[fan.level];
	if (t >= fan.crit_c * 1000L) v = 255;
	if (errors && v < fan.safe_pwm) v = fan.safe_pwm;	/* a zone unread: it may be the hot one */
	fan_write(v);

	/* when to look again: as long as the temperature, rising at HW_FAN_RISE_C_PER_S, takes to reach the next step */
	if (curve_level(t + fan.hyst_mc) < fan.level) {
		long left = fan.down_ms - (now - fan.last_down);
		wait = left < fan.poll_min ? fan.poll_min : left;
	} else {
		long margin = fan.level + 1 < fan.nc ? fan.ct[fan.level + 1] * 1000L - t : 1000000;
		long to_crit = fan.crit_c * 1000L - t;	/* (crit is a step too: 255, whatever the curve's top) */
		if (to_crit > 0 && to_crit < margin) margin = to_crit;
		wait = (int)(margin / (fan.rise > 0 ? fan.rise : 1));	/* m°C / (°C/s) = ms */
	}
	if (fan.last_hot != LONG_MIN && t - fan.last_hot >= 2000) wait = fan.poll_min;	/* climbing fast */
	if (now < fan.fast_until) wait = fan.poll_min;
	if (wait < fan.poll_min) wait = fan.poll_min;
	if (wait > fan.poll_max) wait = fan.poll_max;
	fan.last_hot = t;
	fan.next = now + wait;
}

/* the worker tells its supervisor where the fan is and its safe speed: what the supervisor writes when the worker dies
 * (one line, under PIPE_BUF: atomic) */
static void sup_report(void)
{
	if (sup_fd < 0 || !fan.present) return;
	char b[PATH_MAX + 32];
	int n = snprintf(b, sizeof b, "fan %d %s\n", fan.safe_pwm, fan.pwm);
	if (n > 0 && n < PIPE_BUF && write(sup_fd, b, n) < 0) {}
}

static void fan_setup(void)
{
	fan.safe_pwm = hwl("HW_FAN_SAFE_PWM", 153);
	if (fan.safe_pwm < 51) fan.safe_pwm = 51;	/* never 0, and enough to turn */
	if (fan.safe_pwm > 255) fan.safe_pwm = 255;
	fan.crit_c = hwl("HW_FAN_CRIT_C", 95);
	fan.hyst_mc = hwl("HW_FAN_HYST_C", 3) * 1000;
	fan.down_ms = hwl("HW_FAN_DOWN_MS", 5000);
	fan.poll_min = hwl("HW_FAN_POLL_MIN_MS", 1000);
	fan.poll_max = hwl("HW_FAN_POLL_MAX_MS", 5000);
	if (fan.poll_min < 50) fan.poll_min = 50;
	if (fan.poll_max < fan.poll_min) fan.poll_max = fan.poll_min;
	fan.rise = hwl("HW_FAN_RISE_C_PER_S", 3);
	const char *s = hw("HW_FAN_SOURCE", "max");
	fan.src = !strcmp(s, "blend") ? 1 : !strcmp(s, "mean") ? 2 : 0;
	/* (60 degrees every 10 s: "dark while charging" and a failed suspend are awake for hours with only this guard;
	 * quiet's curve is at 102 by 70. A real suspend freezes the daemon, so a short guard costs nothing: TH-15) */
	fan.sleep_guard_mc = hwl("HW_FAN_SLEEP_GUARD_C", 60) * 1000;
	fan.guard_ms = hwl("HW_SLEEP_GUARD_MS", 10000);
	if (fan.guard_ms < fan.poll_min) fan.guard_ms = fan.poll_min;	/* (0: a busy loop while asleep) */
	fan.pwm_now = -1;
	fan.last_hot = LONG_MIN;
	fan_find();
	if (!fan.present) { fan.next = -1; return; }
	char en[PATH_MAX];
	snprintf(en, sizeof en, "%s_enable", fan.pwm);
	if (!access(en, F_OK)) write_str(en, "1");	/* manual: the PWM is this daemon's */
	sup_report();
	zones_scan();
	logmsg("fan %s, %d thermal zones (%s)", fan.pwm, fan.nz, hw("HW_FAN_ZONES", "cpu* gpuss*"));
	char p[32];
	if (setting("fan", p, sizeof p) < 0 || fan_profile(p) < 0) fan_profile("quiet");
	fan.next = now_ms();
}

/* ---- the stick lights ---- */

enum { L_UNSET, L_OFF, L_RGB, L_BATTERY };
static struct {
	char dir[MAXLED][PATH_MAX];
	int max[MAXLED];
	int bright_now[MAXLED];		/* last written, -1: unknown */
	char int_now[MAXLED][24];
	int n;
	int mode, r, g, b, bright;
	int breathe, phase;
	long next;				/* breathing's next step; -1: none */
	char order[4];
	int step_ms;
	/* battery */
	char bat[PATH_MAX];
	int bat_colour;			/* 0 green, 1 amber, 2 red; -1 unknown */
	long bat_next;
	int bat_poll_ms;
	int uevent;				/* the power_supply events' socket while battery mode is on, else -1 */
} led;	/* (uevent, next and bat_next start at -1: main) */

static void leds_find(void)
{
	char names[512], *save = NULL;
	led.n = 0;
	snprintf(names, sizeof names, "%s", hw("HW_STICK_LEDS", "rgb:l1 rgb:l2 rgb:l3 rgb:l4 rgb:r1 rgb:r2 rgb:r3 rgb:r4"));
	for (char *nm = strtok_r(names, " ,", &save); nm && led.n < MAXLED; nm = strtok_r(NULL, " ,", &save)) {
		char d[PATH_MAX], f[PATH_MAX];
		if (strchr(nm, '/')) sysp(d, sizeof d, nm);
		else snprintf(d, sizeof d, "%s/class/leds/%s", SYS, nm);
		snprintf(f, sizeof f, "%s/brightness", d);
		if (access(f, F_OK)) continue;
		snprintf(led.dir[led.n], sizeof led.dir[0], "%s", d);
		long m;
		snprintf(f, sizeof f, "%s/max_brightness", d);
		led.max[led.n] = read_long(f, &m) == 0 && m > 0 ? (int)m : 255;
		led.bright_now[led.n] = -1;
		led.int_now[led.n][0] = 0;
		led.n++;
	}
	snprintf(led.order, sizeof led.order, "%.3s", hw("HW_LED_ORDER", "bgr"));	/* the Thor's channels: blue, green, red */
	led.step_ms = hwl("HW_LED_BREATHE_MS", 250);
	if (led.step_ms < 50) led.step_ms = 50;
	led.bat_poll_ms = hwl("HW_LED_BATTERY_POLL_MS", 60000);
	if (led.bat_poll_ms < 100) led.bat_poll_ms = 100;	/* (0: a busy loop in battery mode) */
	led.bat_colour = -1;
	/* the battery: HW_BATTERY's power_supply, else the first of type Battery */
	const char *b = hw("HW_BATTERY", NULL);
	led.bat[0] = 0;
	if (b) { snprintf(led.bat, sizeof led.bat, "%s/class/power_supply/%s", SYS, b); return; }
	char p[PATH_MAX];
	snprintf(p, sizeof p, "%s/class/power_supply", SYS);
	DIR *dd = opendir(p);
	if (!dd) return;
	struct dirent *e;
	while ((e = readdir(dd))) {
		char ty[32];
		if (e->d_name[0] == '.') continue;
		snprintf(p, sizeof p, "%s/class/power_supply/%s/type", SYS, e->d_name);
		if (read_str(p, ty, sizeof ty) == 0 && !strcmp(ty, "Battery")) { snprintf(led.bat, sizeof led.bat, "%s/class/power_supply/%s", SYS, e->d_name); break; }
	}
	closedir(dd);
}

static int wbright(int i, int v)
{
	int s = (v * led.max[i] + 127) / 255;
	if (s == led.bright_now[i]) return 0;
	char f[PATH_MAX];
	snprintf(f, sizeof f, "%s/brightness", led.dir[i]);
	if (write_fmt(f, "%d", s) < 0) { led.bright_now[i] = -1; return 0; }
	led.bright_now[i] = s;
	return 1;
}

static unsigned long led_writes;

/* all the LEDs: colour (only where it changed) then brightness (only where it changed) */
static void leds_paint(int r, int g, int b, int bright)
{
	char in[24];
	int c[3];
	for (int k = 0; k < 3; k++) c[k] = led.order[k] == 'r' ? r : led.order[k] == 'g' ? g : b;
	snprintf(in, sizeof in, "%d %d %d", c[0], c[1], c[2]);
	for (int i = 0; i < led.n; i++) {
		if (bright > 0 && strcmp(in, led.int_now[i])) {
			char f[PATH_MAX];
			snprintf(f, sizeof f, "%s/multi_intensity", led.dir[i]);
			if (write_str(f, in) == 0) { snprintf(led.int_now[i], sizeof led.int_now[i], "%s", in); led_writes++; }
			led.bright_now[i] = -1;	/* (a new colour takes effect with the next brightness write) */
		}
		led_writes += wbright(i, bright);
	}
}

/* breathing: 8 levels up, 6 down (a 3.5 s pulse at 250 ms), a share of the brightness set */
static const int breath[] = { 16, 40, 72, 112, 160, 208, 240, 255, 240, 208, 160, 112, 72, 40 };
#define NBREATH (int)(sizeof breath / sizeof breath[0])

static void uevent_open(void)
{
	if (led.uevent >= 0) return;
	int s = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_KOBJECT_UEVENT);
	if (s < 0) return;
	struct sockaddr_nl a = { .nl_family = AF_NETLINK, .nl_groups = 1 };
	if (bind(s, (struct sockaddr *)&a, sizeof a) < 0) { close(s); return; }
	led.uevent = s;
}

static void uevent_close(void)
{
	if (led.uevent >= 0) close(led.uevent);
	led.uevent = -1;
}

static void battery_check(long now)
{
	char p[PATH_MAX], st[32] = "";
	long cap = 100;
	int col;
	snprintf(p, sizeof p, "%s/status", led.bat);
	read_str(p, st, sizeof st);
	snprintf(p, sizeof p, "%s/capacity", led.bat);
	if (read_long(p, &cap) < 0) cap = 100;
	col = !strcmp(st, "Charging") ? 1 : cap < hwl("HW_LED_BATTERY_LOW", 20) ? 2 : 0;
	if (col != led.bat_colour) {
		static const int rgb[3][3] = { { 0, 255, 0 }, { 255, 140, 0 }, { 255, 0, 0 } };
		leds_paint(rgb[col][0], rgb[col][1], rgb[col][2], led.bright);
		led.bat_colour = col;
	}
	led.bat_next = now + led.bat_poll_ms;
}

/* the lights as the mode says (after a mode change, and on resume) */
static void leds_apply(long now)
{
	led.next = -1; led.bat_next = -1;
	if (led.mode != L_BATTERY || asleep) uevent_close();	/* (asleep: no battery events either) */
	if (!led.n || led.mode == L_UNSET) return;
	if (asleep || led.mode == L_OFF) {
		for (int i = 0; i < led.n; i++) led_writes += wbright(i, 0);
		return;
	}
	if (led.mode == L_BATTERY) { led.bat_colour = -1; uevent_open(); battery_check(now); return; }
	if (led.breathe && led.mode == L_RGB) {
		leds_paint(led.r, led.g, led.b, breath[led.phase % NBREATH] * led.bright / 255);
		led.next = now + led.step_ms;
	} else leds_paint(led.r, led.g, led.b, led.bright);
}

static void leds_breathe_step(long now)
{
	led.phase = (led.phase + 1) % NBREATH;
	int v = breath[led.phase] * led.bright / 255;
	for (int i = 0; i < led.n; i++) led_writes += wbright(i, v);
	led.next += led.step_ms;
	if (led.next <= now) led.next = now + led.step_ms;	/* (late: no catching up) */
}

static void uevent_read(long now)
{
	char buf[4096];
	int ps = 0;
	ssize_t r;
	while ((r = recv(led.uevent, buf, sizeof buf - 1, 0)) > 0) {
		buf[r] = 0;
		for (char *p = buf; p < buf + r; p += strlen(p) + 1)
			if (!strcmp(p, "SUBSYSTEM=power_supply")) ps = 1;
	}
	if (ps && led.mode == L_BATTERY && !asleep) battery_check(now);
}

/* ---- clock profiles ---- */

static const char *builtin_perf(const char *name)
{
	/* <policyN|*>=<governor>[:<max % of its top clock>[:<min %>]] and gpu=<devfreq governor>, as banana-perf's
	 * per-cluster profiles, except "performance": the A510s (policy0) keep schedutil with steady's floor instead of
	 * being pinned at their top clock (the emulator's heavy threads run on policy3 and policy7; docs/review/08 PERF-05) */
	static const struct { const char *n, *s; } t[] = {
		{ "ui", "*=schedutil:100 gpu=powersave" },
		{ "powersave", "*=schedutil:71 gpu=simple_ondemand" },
		{ "balanced", "*=schedutil:100 gpu=simple_ondemand" },
		{ "steady", "*=schedutil:100:55 gpu=simple_ondemand" },
		{ "performance", "*=performance policy0=schedutil:100:55 gpu=performance" },
		{ "superdrastic", "*=performance gpu=simple_ondemand" },
	};
	for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) if (!strcmp(t[i].n, name)) return t[i].s;
	return NULL;
}

static char perf_now[32];

static long nearest(const char *dir, int share, long lo, long hi)
{
	char p[PATH_MAX], fs[1024];
	long best = lo, lim = hi / 100 * share;
	snprintf(p, sizeof p, "%s/scaling_available_frequencies", dir);
	if (read_str(p, fs, sizeof fs) < 0) return share >= 100 ? hi : lim;
	for (char *s = fs, *e; *s; s = e) {
		long f = strtol(s, &e, 10);
		if (e == s) break;
		if (f <= lim && f > best) best = f;
	}
	return best;
}

static int cluster(const char *dir, const char *spec)
{
	char gov[32] = "";
	int mx = 100, mn = -1;
	char p[PATH_MAX];
	long lo, hi;
	if (sscanf(spec, "%31[^:]:%d:%d", gov, &mx, &mn) < 1) return -1;
	snprintf(p, sizeof p, "%s/cpuinfo_min_freq", dir);
	if (read_long(p, &lo) < 0) return -1;
	snprintf(p, sizeof p, "%s/cpuinfo_max_freq", dir);
	if (read_long(p, &hi) < 0) return -1;
	long fmax = mx >= 100 ? hi : nearest(dir, mx, lo, hi), fmin = mn > 0 ? nearest(dir, mn, lo, hi) : lo;
	if (fmin > fmax) fmin = fmax;
	/* (the floor down first, so the new ceiling is never under it; then the floor; then the governor) */
	/* (any of them failing is a failure: a ceiling not written leaves the cluster capped at the last profile's) */
	int rc = 0;
	snprintf(p, sizeof p, "%s/scaling_min_freq", dir); rc |= write_fmt(p, "%ld", lo);
	snprintf(p, sizeof p, "%s/scaling_max_freq", dir); rc |= write_fmt(p, "%ld", fmax);
	snprintf(p, sizeof p, "%s/scaling_min_freq", dir); rc |= write_fmt(p, "%ld", fmin);
	snprintf(p, sizeof p, "%s/scaling_governor", dir); rc |= write_str(p, gov);
	return rc ? -1 : 0;
}

static int cmp_pol(const void *a, const void *b)
{
	return atoi(*(const char **)a + 6) - atoi(*(const char **)b + 6);
}

static int perf_apply(const char *name, char *err, size_t en)
{
	char key[64], spec[384], *save = NULL;
	if (strlen(name) > 24 || !*name) { snprintf(err, en, "bad profile"); return -1; }
	snprintf(key, sizeof key, "HW_PERF_%s", name);
	for (char *q = key + 8; *q; q++) *q = toupper((unsigned char)*q);
	const char *s = hw(key, builtin_perf(name));
	if (!s) { snprintf(err, en, "unknown profile %s", name); return -1; }
	snprintf(spec, sizeof spec, "%s", s);

	char *tok[32];
	int nt = 0;
	for (char *t = strtok_r(spec, " \t", &save); t && nt < 32; t = strtok_r(NULL, " \t", &save)) tok[nt++] = t;

	/* the cpufreq policies, in their order */
	char base[PATH_MAX];
	const char *pd = hw("HW_CPUFREQ", "devices/system/cpu/cpufreq");
	if (CPUFREQ_DIR[0]) snprintf(base, sizeof base, "%s", CPUFREQ_DIR);
	else sysp(base, sizeof base, pd);
	DIR *d = opendir(base);
	char *pol[MAXPOL];
	int np = 0, fails = 0;
	if (d) {
		struct dirent *e;
		while ((e = readdir(d)) && np < MAXPOL)
			if (!strncmp(e->d_name, "policy", 6) && isdigit((unsigned char)e->d_name[6])) pol[np++] = strdup(e->d_name);
		closedir(d);
	}
	qsort(pol, np, sizeof pol[0], cmp_pol);
	for (int i = 0; i < np; i++) {
		const char *use = NULL;
		size_t l = strlen(pol[i]);
		for (int k = 0; k < nt; k++) {
			if (!strncmp(tok[k], pol[i], l) && tok[k][l] == '=') { use = tok[k] + l + 1; break; }
			if (!strncmp(tok[k], "*=", 2) && !use) use = tok[k] + 2;
		}
		char dir[PATH_MAX];
		snprintf(dir, sizeof dir, "%s/%s", base, pol[i]);
		if (use && cluster(dir, use) < 0) fails++;
		free(pol[i]);
	}
	for (int k = 0; k < nt; k++) if (!strncmp(tok[k], "gpu=", 4)) {
		char g[PATH_MAX];
		const char *gd = hw("HW_GPU_DEVFREQ", "3d00000.gpu");
		if (strchr(gd, '/')) { sysp(g, sizeof g, gd); strncat(g, "/governor", sizeof g - strlen(g) - 1); }
		else if (DEVFREQ_DIR[0]) snprintf(g, sizeof g, "%s/%s/governor", DEVFREQ_DIR, gd);
		else snprintf(g, sizeof g, "%s/class/devfreq/%s/governor", SYS, gd);
		if (!access(g, F_OK)) write_str(g, tok[k] + 4);
	}
	/* (what run-rocknix tells ROCKNIX's runemu.sh, as banana-perf writes it) */
	char rf[PATH_MAX];
	snprintf(rf, sizeof rf, "%s/perf", RUN);
	close(open(rf, O_WRONLY | O_CREAT | O_CLOEXEC, 0644));
	write_str(rf, !strcmp(name, "performance") || !strcmp(name, "superdrastic") ? "performance performance\n" : !strcmp(name, "ui") ? "" : "schedutil auto\n");
	snprintf(perf_now, sizeof perf_now, "%s", name);
	/* a game starting: the fan looks every second for a while (the X3 heats fast); also when a cluster failed */
	if (strcmp(name, "ui")) { fan.fast_until = now_ms() + hwl("HW_FAN_FAST_MS", 30000); if (fan.present && !fan_asleep) fan.next = now_ms(); }
	if (!np) { snprintf(err, en, "no cpufreq policy"); return -1; }
	if (fails) { snprintf(err, en, "%d policies not set", fails); return -1; }
	return 0;
}

/* ---- sleep ---- */

static void do_sleep(void)
{
	asleep = fan_asleep = 1;
	leds_apply(now_ms());		/* dark, no breathing, no battery events */
	if (fan.present) { fan_write(0); fan.level = -1; fan.next = now_ms() + fan.guard_ms; }
}

static void do_resume(void)
{
	if (!asleep && !fan_asleep) return;
	asleep = fan_asleep = 0;
	long now = now_ms();
	for (int i = 0; i < led.n; i++) { led.bright_now[i] = -1; led.int_now[i][0] = 0; }	/* (the chips may have reset) */
	leds_apply(now);
	if (fan.present) { fan.pwm_now = -1; fan.last_hot = LONG_MIN; fan.next = now; }
}

/* ---- what a restarted worker puts back (the supervisor restarts it with the state of the one that died) ---- */

static void state_save(void)
{
	char p[PATH_MAX], t[PATH_MAX + 8], b[256];
	snprintf(p, sizeof p, "%s/thermald.state", RUN);
	snprintf(t, sizeof t, "%s.new", p);
	int n = snprintf(b, sizeof b, "fan %s\nleds %d %d %d %d %d %d\nasleep %d %d\nperf %s\n", fan.profile[0] ? fan.profile : "-",
		led.mode, led.r, led.g, led.b, led.bright, led.breathe, asleep, fan_asleep, perf_now[0] ? perf_now : "-");
	int fd = open(t, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (fd < 0) return;
	int ok = n > 0 && write(fd, b, n) == n;
	close(fd);
	if (ok) rename(t, p); else unlink(t);
}

static void state_load(long now)
{
	char p[PATH_MAX], line[128], w[32];
	snprintf(p, sizeof p, "%s/thermald.state", RUN);
	FILE *f = fopen(p, "re");
	if (!f) return;
	int m, r, g, b, br, bre, sl = 0, fsl = 0;
	while (fgets(line, sizeof line, f)) {
		if (sscanf(line, "fan %31s", w) == 1) { if (fan.present && strcmp(w, "-")) fan_profile(w); }
		else if (sscanf(line, "leds %d %d %d %d %d %d", &m, &r, &g, &b, &br, &bre) == 6) {
			if (led.n && m >= L_UNSET && m <= L_BATTERY && r >= 0 && r < 256 && g >= 0 && g < 256 && b >= 0 && b < 256 && br >= 0 && br < 256) {
				led.mode = m; led.r = r; led.g = g; led.b = b; led.bright = br; led.breathe = !!bre; led.phase = 0;
			}
		} else if (sscanf(line, "asleep %d %d", &sl, &fsl) == 2) {}
		else if (sscanf(line, "perf %31s", w) == 1) { if (strcmp(w, "-")) snprintf(perf_now, sizeof perf_now, "%s", w); }
	}
	fclose(f);
	if (sl) {
		do_sleep();
		if (!fsl && fan.present) { fan_asleep = 0; fan.next = now; }	/* (the guard had given the fan back) */
	} else leds_apply(now);
	logmsg("state put back: fan %s, leds %d%s", fan.profile, led.mode, sl ? ", asleep" : "");
}

/* ---- control ---- */

static int color_arg(const char *s)
{
	char *e;
	long v = strtol(s, &e, 10);
	return e == s || *e || v < 0 || v > 255 ? -1 : (int)v;
}

static void command(char *line, char *out, size_t n)
{
	char *w[8], *save = NULL;
	int nw = 0;
	stop_shell_loops();	/* (a board with no fan has no looks to do it in) */
	for (char *t = strtok_r(line, " \t\r\n", &save); t && nw < 8; t = strtok_r(NULL, " \t\r\n", &save)) w[nw++] = t;
	long now = now_ms();
	if (!nw) { snprintf(out, n, "err empty\n"); return; }
	if (!strcmp(w[0], "fan") && nw == 2) {
		if (!fan.present) fan_setup();	/* (a fan whose driver probed after this daemon started) */
		if (!fan.present) { snprintf(out, n, "err no fan\n"); return; }
		if (fan_profile(w[1]) < 0) { snprintf(out, n, "err fan quiet|moderate|aggressive|custom\n"); return; }
		do_resume();
		fan.next = now;
		snprintf(out, n, "ok\n");
	} else if (!strcmp(w[0], "leds") && nw >= 2) {
		if (!led.n) leds_find();	/* (LEDs whose driver probed after this daemon started) */
		if (!led.n) { snprintf(out, n, "err no leds\n"); return; }
		do_resume();
		if (!strcmp(w[1], "off")) { led.mode = L_OFF; led.breathe = 0; }
		else if (!strcmp(w[1], "battery") && nw == 3 && color_arg(w[2]) >= 0) { led.mode = L_BATTERY; led.breathe = 0; led.bright = color_arg(w[2]); }
		else if (!strcmp(w[1], "rgb") && nw == 6 && color_arg(w[2]) >= 0 && color_arg(w[3]) >= 0 && color_arg(w[4]) >= 0 && color_arg(w[5]) >= 0) {
			led.mode = L_RGB; led.r = color_arg(w[2]); led.g = color_arg(w[3]); led.b = color_arg(w[4]); led.bright = color_arg(w[5]);
		} else { snprintf(out, n, "err leds off | battery <0-255> | rgb <r> <g> <b> <0-255>\n"); return; }
		leds_apply(now);
		snprintf(out, n, "ok\n");
	} else if (!strcmp(w[0], "effect") && nw == 2) {
		if (!led.n) leds_find();
		if (!led.n) { snprintf(out, n, "err no leds\n"); return; }
		if (!strcmp(w[1], "breathe")) { if (!led.breathe) { led.breathe = 1; led.phase = 0; } }	/* (only a colour breathes) */
		else if (!strcmp(w[1], "none")) led.breathe = 0;
		else { snprintf(out, n, "err effect none|breathe\n"); return; }
		leds_apply(now);
		snprintf(out, n, "ok\n");
	} else if (!strcmp(w[0], "perf") && nw == 2) {
		char err[96];
		if (perf_apply(w[1], err, sizeof err) < 0) snprintf(out, n, "err %s\n", err);
		else snprintf(out, n, "ok\n");
	} else if (!strcmp(w[0], "sleep") && nw == 1) {
		do_sleep();
		snprintf(out, n, "ok\n");
	} else if (!strcmp(w[0], "resume") && nw == 1) {
		do_resume();
		snprintf(out, n, "ok\n");
	} else if (!strcmp(w[0], "status") && nw == 1) {
		static const char *mode[] = { "unset", "off", "rgb", "battery" };
		snprintf(out, n,
			"ok\nfan=%s\nfan_profile=%s\nfan_pwm=%d\nfan_level=%d\nfan_failsafe=%d\nfan_zones=%d\nfan_zone_errors=%d\nfan_hot_mc=%ld\nfan_hot_zone=%s\n"
			"fan_next_ms=%ld\nfan_asleep=%d\nfan_guard_c=%ld\nfan_guard_ms=%ld\nleds=%d\nleds_mode=%s\nleds_effect=%s\nleds_writes=%lu\n"
			"battery_events=%d\nperf=%s\nasleep=%d\nwakeups=%lu\npid=%d\nsupervisor=%d\nrestarts=%lu\n",
			fan.present ? fan.pwm : "", fan.profile, fan.pwm_now, fan.level, fan.failsafe, fan.nz, fan.zerr, fan.hot, fan.hot_zone,
			fan.next < 0 ? -1 : fan.next - now, fan_asleep, fan.sleep_guard_mc / 1000, fan.guard_ms, led.n, mode[led.mode],
			led.breathe ? "breathe" : "none", led_writes, led.uevent >= 0, perf_now, asleep, wakeups, (int)getpid(),
			supervised && getppid() == sup_pid ? (int)sup_pid : 0, restarts);
	} else snprintf(out, n, "err fan <profile> | leds ... | effect none|breathe | perf <profile> | sleep | resume | status\n");
}

static void client_serve(int ls)
{
	int c = accept4(ls, NULL, NULL, SOCK_CLOEXEC);
	if (c < 0) return;
	char buf[256], out[8192];
	size_t got = 0;
	long until = now_ms() + 500;	/* a client that says nothing doesn't hold the daemon */
	while (got < sizeof buf - 1) {
		struct pollfd p = { c, POLLIN, 0 };
		long left = until - now_ms();
		if (left <= 0 || poll(&p, 1, (int)left) <= 0) break;
		ssize_t r = read(c, buf + got, sizeof buf - 1 - got);
		if (r <= 0) break;
		got += r;
		if (memchr(buf, '\n', got)) break;
	}
	buf[got] = 0;
	command(buf, out, sizeof out);
	if (!strncmp(out, "ok", 2) && strncmp(buf, "status", 6)) state_save();
	if (write(c, out, strlen(out)) < 0) {}
	close(c);
}


/* exit 0: ok; 1: the daemon refused (err ...); 3: no daemon (no socket, or nothing listening on it: the caller may do
 * the work itself); 4: a daemon is there but didn't answer in time (busy or stuck, its backlog full, or its supervisor
 * between two workers: the command waits in the socket for the next one). On 4 the caller must NOT start its own loops
 * beside it: two fan writers (docs/review/22 TH-06) */
static int ctl(int argc, char **argv)
{
	char line[256] = "";
	for (int i = 0; i < argc; i++) {
		if (strlen(line) + strlen(argv[i]) + 2 >= sizeof line) return 2;
		if (i) strcat(line, " ");
		strcat(line, argv[i]);
	}
	strcat(line, "\n");
	int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (s < 0) { perror("socket"); return 3; }
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	snprintf(a.sun_path, sizeof a.sun_path, "%s", SOCK);
	/* (a daemon that is alive but stuck, its backlog full: a blocking connect() waited forever, and handheld, the
	 * sleep hook and banana-perf with it: TH-01. Bounded, it is "busy" (4)) */
	struct timeval tv = { 2, 0 };
	setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	if (connect(s, (struct sockaddr *)&a, sizeof a) < 0) {
		int e = errno;
		close(s);
		if (e == EAGAIN || e == EWOULDBLOCK || e == ETIMEDOUT || e == EINTR) { fprintf(stderr, "banana-thermald: busy (%s)\n", SOCK); return 4; }
		fprintf(stderr, "banana-thermald: not running (%s)\n", SOCK);
		return 3;
	}
	if (write(s, line, strlen(line)) < 0) { close(s); fputs("banana-thermald: busy (no answer)\n", stderr); return 4; }
	shutdown(s, SHUT_WR);
	char buf[8192];
	size_t got = 0;
	long until = now_ms() + 3000;
	while (got < sizeof buf - 1) {
		struct pollfd p = { s, POLLIN, 0 };
		long left = until - now_ms();
		if (left <= 0 || poll(&p, 1, (int)left) <= 0) break;
		ssize_t r = read(s, buf + got, sizeof buf - 1 - got);
		if (r <= 0) break;
		got += r;
	}
	buf[got] = 0;
	close(s);
	if (!got) { fputs("banana-thermald: busy (no answer)\n", stderr); return 4; }
	if (strncmp(buf, "ok", 2)) { fputs(buf, stderr); return 1; }
	char *rest = strchr(buf, '\n');
	if (rest && rest[1]) fputs(rest + 1, stdout);
	return 0;
}

/* ---- one daemon: a lock under $RUN, taken before the socket is touched (TH-13) ----
 * An open-file-description lock: inherited across fork, so the supervisor and its worker hold it together and it is
 * released only when both are gone; F_OFD_GETLK can look at it without taking it ("running", the scripts).
 * The file holds "<supervisor or daemon pid> <worker pid or 0>", for the shell loops' fork-free check. */
static int lockfd = -1;

static int lock_take(void)
{
	char p[PATH_MAX];
	snprintf(p, sizeof p, "%s/thermald.lock", RUN);
	int fd = open(p, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
	if (fd < 0) return -2;
	struct flock l = { .l_type = F_WRLCK, .l_whence = SEEK_SET };
	if (fcntl(fd, F_OFD_SETLK, &l) < 0) { close(fd); return -1; }
	return fd;
}

static int lock_held(void)
{
	char p[PATH_MAX];
	snprintf(p, sizeof p, "%s/thermald.lock", RUN);
	int fd = open(p, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return 0;
	struct flock l = { .l_type = F_WRLCK, .l_whence = SEEK_SET };
	int r = fcntl(fd, F_OFD_GETLK, &l);
	close(fd);
	return r == 0 && l.l_type != F_UNLCK;
}

static void lock_note(pid_t a, pid_t b)
{
	char t[48];
	int n = snprintf(t, sizeof t, "%d %d\n", (int)a, (int)b);
	if (lockfd < 0) return;
	if (ftruncate(lockfd, 0) < 0 || pwrite(lockfd, t, n, 0) < 0) {}
}

/* ---- the shell loops this daemon replaces, if they are running ---- */

/* how many it stopped */
static int stop_shell_loops(void)
{
	static const char *pf[] = { "fan.pid", "leds-effect.pid", "leds-battery.pid" };
	int n = 0;
	for (size_t i = 0; i < sizeof pf / sizeof pf[0]; i++) {
		char p[PATH_MAX], cmd[512];
		long pid;
		snprintf(p, sizeof p, "%s/%s", RUN, pf[i]);
		if (read_long(p, &pid) < 0 || pid <= 1) continue;
		/* (only handheld's own subshell: a stale pid may have been reused) */
		char c[64];
		snprintf(c, sizeof c, "/proc/%ld/cmdline", pid);
		int fd = open(c, O_RDONLY | O_CLOEXEC);
		ssize_t r = fd >= 0 ? read(fd, cmd, sizeof cmd - 1) : -1;
		if (fd >= 0) close(fd);
		if (r > 0) {
			cmd[r] = 0;
			for (ssize_t k = 0; k < r; k++) if (!cmd[k]) cmd[k] = ' ';
			if (strstr(cmd, "handheld")) { kill((pid_t)pid, SIGTERM); logmsg("stopped handheld's %s loop (%ld)", pf[i], pid); n++; }
		}
		unlink(p);
	}
	return n;
}

/* a crash (SIGSEGV, SIGABRT, ...): the fan at its safe speed before dying, never left where it was (0 when cool);
 * open/write/close are async-signal-safe. (SIGKILL can't be caught: the supervisor does it then, TH-02) */
static char fatal_pwm[8];
static void on_fatal(int s)
{
	if (fan.present && fatal_pwm[0]) {
		int fd = open(fan.pwm, O_WRONLY | O_CLOEXEC);
		if (fd >= 0) { if (write(fd, fatal_pwm, strlen(fatal_pwm)) < 0) {} close(fd); }
	}
	signal(s, SIG_DFL);
	raise(s);
}

static volatile sig_atomic_t chld_sig;
static void on_sig(int s)
{
	if (s == SIGHUP) hup_sig = 1;
	else if (s == SIGCHLD) chld_sig = 1;
	else stop_sig = 1;
}

/* ---- the worker: the daemon proper ---- */

static int worker(int ls, int readyw)
{
	if (supervised) {
		conf_load(HWCONF);		/* (a restart reads hw.conf afresh) */
		if (use_syslog) { closelog(); openlog("banana-thermald", LOG_PID, LOG_DAEMON); }
	}
	/* never the OOM killer's choice (its supervisor is -1000, and puts the fan at its safe speed if it is chosen) */
	write_str("/proc/self/oom_score_adj", "-900");

	struct sigaction sa = { .sa_handler = on_sig };
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
	signal(SIGCHLD, SIG_DFL);
	signal(SIGPIPE, SIG_IGN);
	struct sigaction fa = { .sa_handler = on_fatal, .sa_flags = SA_RESETHAND };
	static const int fatal[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
	for (size_t i = 0; i < sizeof fatal / sizeof fatal[0]; i++) sigaction(fatal[i], &fa, NULL);
	/* (SIGTERM/SIGHUP only inside ppoll(): one arriving just before it no longer waits out its timeout, or forever
	 * with no fan) */
	sigset_t block, unblocked;
	sigemptyset(&block); sigaddset(&block, SIGTERM); sigaddset(&block, SIGINT); sigaddset(&block, SIGHUP);
	sigprocmask(SIG_BLOCK, &block, &unblocked);
	sigdelset(&unblocked, SIGCHLD);

	led.uevent = -1; led.next = -1; led.bat_next = -1;
	stop_shell_loops();
	fan_setup();
	leds_find();
	state_load(now_ms());	/* (a restarted worker: the lights, the fan's profile and the sleep as they were) */
	logmsg("%d stick LEDs; ready on %s%s", led.n, SOCK, supervised ? " (supervised)" : "");
	if (readyw >= 0) { if (write(readyw, "r", 1) < 0) {} close(readyw); }

	while (!stop_sig) {
		long now = now_ms();
		if (hup_sig) {
			hup_sig = 0;
			conf_load(HWCONF);
			char p[16];
			snprintf(p, sizeof p, "%s", fan.profile);
			fan_setup();
			if (p[0]) fan_profile(p);
			int m = led.mode, r = led.r, g = led.g, b = led.b, br = led.bright, bre = led.breathe;
			uevent_close();
			leds_find();
			led.mode = m; led.r = r; led.g = g; led.b = b; led.bright = br; led.breathe = bre;
			leds_apply(now);
		}
		if (fan.next >= 0 && now >= fan.next) fan_step(now);
		if (!asleep && led.next >= 0 && now >= led.next) leds_breathe_step(now);
		if (!asleep && led.mode == L_BATTERY && led.bat_next >= 0 && now >= led.bat_next) battery_check(now);

		long next = -1;
		if (fan.next >= 0) next = fan.next;
		if (!asleep && led.next >= 0 && (next < 0 || led.next < next)) next = led.next;
		if (!asleep && led.mode == L_BATTERY && led.bat_next >= 0 && (next < 0 || led.bat_next < next)) next = led.bat_next;
		long timeout = next < 0 ? -1 : next - now > 0 ? next - now : 0;
		struct timespec ts = { timeout / 1000, timeout % 1000 * 1000000 };

		snprintf(fatal_pwm, sizeof fatal_pwm, "%d", fan.safe_pwm);
		struct pollfd pf[2] = { { ls, POLLIN, 0 }, { led.uevent, POLLIN, 0 } };
		int r = ppoll(pf, led.uevent >= 0 ? 2 : 1, timeout < 0 ? NULL : &ts, &unblocked);
		wakeups++;
		if (r <= 0) continue;
		if (pf[0].revents & POLLIN) client_serve(ls);
		if (led.uevent >= 0 && (pf[1].revents & POLLIN)) uevent_read(now_ms());
	}
	/* going away: the fan at its safe speed (never left at 0 with nothing to drive it); the socket gone, unless a
	 * supervisor keeps it for the next worker */
	if (fan.present) { fan.pwm_now = -1; fan_write(fan.safe_pwm); }
	if (!supervised || getppid() != sup_pid) unlink(SOCK);	/* (its supervisor gone: nobody else will) */
	logmsg("stopped");
	return 0;
}

/* ---- the supervisor (-d): tiny, no allocation in its loop ----
 * It holds the bound socket and the lock, forks the worker, and when the worker dies for any reason (SIGKILL, the OOM
 * killer, a crash, an exit) puts the fan at its safe speed, then forks a new worker after a backoff (250 ms, doubling
 * to 30 s; back to 250 ms after a worker that lived 30 s). The socket stays bound throughout: a client in between
 * waits in its backlog and is answered by the next worker, never "no daemon", so no shell loop starts beside it.
 * Only one process writes the fan at a time: the supervisor writes it only once the worker is reaped, before the
 * next is forked. SIGTERM: the worker stopped (SIGKILL after 3 s), the fan at its safe speed, the socket removed. */

#define RESTART_MIN 250
#define RESTART_MAX 30000

static char sup_pwm[PATH_MAX], sup_safe[8];

static void slog(const char *fmt, ...)
{
	char m[320], b[400];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(m, sizeof m, fmt, ap);
	va_end(ap);
	if (!use_syslog) {
		int n = snprintf(b, sizeof b, "banana-thermald: %s\n", m);
		if (n > 0 && write(2, b, n < (int)sizeof b ? n : (int)sizeof b - 1) < 0) {}
		return;
	}
	/* (straight to syslogd's socket: glibc's syslog() allocates) */
	int n = snprintf(b, sizeof b, "<%d>banana-thermald[%d]: %s", LOG_DAEMON | LOG_NOTICE, (int)getpid(), m);
	int s = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (s < 0) return;
	struct sockaddr_un a = { .sun_family = AF_UNIX, .sun_path = "/dev/log" };
	if (sendto(s, b, n < (int)sizeof b ? n : (int)sizeof b - 1, MSG_DONTWAIT, (struct sockaddr *)&a, sizeof a) < 0) {}
	close(s);
}

static void sup_fan_safe(void)
{
	if (!sup_pwm[0]) return;
	int fd = open(sup_pwm, O_WRONLY | O_TRUNC | O_CLOEXEC);
	if (fd < 0) { slog("can't open %s: %s", sup_pwm, strerror(errno)); return; }
	if (write(fd, sup_safe, strlen(sup_safe)) < 0) slog("can't write %s: %s", sup_pwm, strerror(errno));
	close(fd);
}

/* "fan <safe pwm> <path>" lines from the worker */
static void sup_read(int fd, char *ib, size_t cap, size_t *il)
{
	ssize_t k;
	while ((k = read(fd, ib + *il, cap - 1 - *il)) > 0) {
		*il += k;
		char *nl;
		while ((nl = memchr(ib, '\n', *il))) {
			*nl = 0;
			char *e;
			long v = strncmp(ib, "fan ", 4) ? -1 : strtol(ib + 4, &e, 10);
			if (v >= 51 && v <= 255 && *e == ' ' && e[1] == '/') {
				snprintf(sup_safe, sizeof sup_safe, "%ld", v);
				snprintf(sup_pwm, sizeof sup_pwm, "%s", e + 1);
			}
			size_t used = nl + 1 - ib;
			memmove(ib, nl + 1, *il - used);
			*il -= used;
		}
		if (*il >= cap - 1) *il = 0;	/* (a line too long: dropped) */
	}
}

static int supervise(int ls, int readyw)
{
	write_str("/proc/self/oom_score_adj", "-1000");
	/* the fan as the worker will find it, for a worker that dies before it says so itself */
	fan.safe_pwm = hwl("HW_FAN_SAFE_PWM", 153);
	if (fan.safe_pwm < 51) fan.safe_pwm = 51;
	if (fan.safe_pwm > 255) fan.safe_pwm = 255;
	snprintf(sup_safe, sizeof sup_safe, "%d", fan.safe_pwm);
	fan_find();
	if (fan.present) snprintf(sup_pwm, sizeof sup_pwm, "%s", fan.pwm);
	int info[2];
	if (pipe2(info, O_CLOEXEC | O_NONBLOCK) < 0) info[0] = info[1] = -1;

	struct sigaction sa = { .sa_handler = on_sig, .sa_flags = SA_NOCLDSTOP };
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
	sigaction(SIGCHLD, &sa, NULL);
	signal(SIGPIPE, SIG_IGN);
	sigset_t block, unblocked;
	sigemptyset(&block); sigaddset(&block, SIGTERM); sigaddset(&block, SIGINT); sigaddset(&block, SIGHUP); sigaddset(&block, SIGCHLD);
	sigprocmask(SIG_BLOCK, &block, &unblocked);

	static char ib[PATH_MAX + 64];
	size_t il = 0;
	pid_t w = -1;
	long started = 0, again = now_ms(), backoff = RESTART_MIN;
	lock_note(getpid(), 0);
	slog("supervisor up (%s), fan %s", SOCK, sup_pwm[0] ? sup_pwm : "none");
	for (;;) {
		long now = now_ms();
		int st;
		pid_t r;
		chld_sig = 0;
		while ((r = waitpid(-1, &st, WNOHANG)) > 0) {
			if (r != w) continue;
			w = -1;
			if (info[0] >= 0) sup_read(info[0], ib, sizeof ib, &il);	/* (a fan it found just before dying) */
			sup_fan_safe();
			lock_note(getpid(), 0);
			if (now - started >= 30000) backoff = RESTART_MIN;
			again = now + backoff;
			if (WIFSIGNALED(st)) slog("worker %d killed by signal %d: fan at %s, again in %ld ms", (int)r, WTERMSIG(st), sup_safe, backoff);
			else slog("worker %d exited (%d): fan at %s, again in %ld ms", (int)r, WEXITSTATUS(st), sup_safe, backoff);
			backoff = backoff * 2 > RESTART_MAX ? RESTART_MAX : backoff * 2;
			restarts++;
		}
		if (stop_sig) break;
		if (hup_sig) { hup_sig = 0; if (w > 0) kill(w, SIGHUP); }
		if (w < 0 && now >= again) {
			w = fork();
			if (w == 0) {
				if (info[0] >= 0) close(info[0]);
				sup_fd = info[1]; supervised = 1; sup_pid = getppid();
				sigprocmask(SIG_SETMASK, &unblocked, NULL);
				_exit(worker(ls, readyw));
			}
			if (w < 0) { again = now + backoff; slog("can't fork: %s", strerror(errno)); }
			else { started = now; lock_note(getpid(), w); }
			if (readyw >= 0) { close(readyw); readyw = -1; }	/* (-d's caller waits for the first worker only) */
		}
		long timeout = w < 0 ? (again > now ? again - now : 0) : -1;
		struct timespec ts = { timeout / 1000, timeout % 1000 * 1000000 };
		struct pollfd pf = { info[0], POLLIN, 0 };
		int n = ppoll(&pf, info[0] >= 0 ? 1 : 0, timeout < 0 ? NULL : &ts, &unblocked);
		if (n > 0 && (pf.revents & POLLIN)) sup_read(info[0], ib, sizeof ib, &il);
	}
	if (w > 0) {
		kill(w, SIGTERM);
		long until = now_ms() + 3000;
		int killed = 0;
		for (;;) {
			pid_t r = waitpid(w, NULL, WNOHANG);
			if (r == w || (r < 0 && errno != EINTR)) break;
			if (now_ms() >= until) {
				if (killed) break;
				slog("worker %d didn't stop: killed", (int)w);
				kill(w, SIGKILL); killed = 1; until = now_ms() + 1000;
			}
			struct timespec t = { 0, 20000000 };
			nanosleep(&t, NULL);
		}
	}
	sup_fan_safe();
	unlink(SOCK);
	slog("stopped");
	return 0;
}

/* ---- a clock profile with no daemon running (banana-perf: the same table, the daemon's, whether it runs or not) ---- */

static int perf_once(const char *name)
{
	if (lock_held()) { char *a[2] = { "perf", (char *)name }; return ctl(2, a); }
	conf_load(HWCONF);
	mkdir(RUN, 0755);
	char err[96];
	if (perf_apply(name, err, sizeof err) < 0) { fprintf(stderr, "banana-thermald: %s\n", err); return 1; }
	return 0;
}

static void envdir(char *dst, size_t n, const char *env)
{
	const char *v = getenv(env);
	if (v && *v) snprintf(dst, n, "%s", v);
}

static int usage(void)
{
	fputs("usage: banana-thermald [-d]            the daemon (-d: supervised, in the background, once it is up)\n"
		"       banana-thermald ctl <command>      fan quiet|moderate|aggressive|custom\n"
		"                                          leds off | leds battery <0-255> | leds rgb <r> <g> <b> <0-255>\n"
		"                                          effect none|breathe | perf <profile> | sleep | resume | status\n"
		"       banana-thermald running            exit 0 when a daemon (or its supervisor) holds the lock\n"
		"       banana-thermald perf <profile>     the clock profile now, with no daemon (through it if one runs)\n", stderr);
	return 2;
}

int main(int argc, char **argv)
{
	envdir(SYS, sizeof SYS, "BANANA_SYS");
	envdir(RUN, sizeof RUN, "BANANA_RUN");
	envdir(DATA, sizeof DATA, "BANANA_DATA");
	envdir(HWCONF, sizeof HWCONF, "BANANA_HW_CONF");
	envdir(CPUFREQ_DIR, sizeof CPUFREQ_DIR, "BANANA_CPUFREQ");
	envdir(DEVFREQ_DIR, sizeof DEVFREQ_DIR, "BANANA_DEVFREQ");
	snprintf(SOCK, sizeof SOCK, "%s/thermald.sock", RUN);
	envdir(SOCK, sizeof SOCK, "BANANA_THERMALD_SOCK");

	if (argc >= 2 && !strcmp(argv[1], "ctl")) return argc > 2 ? ctl(argc - 2, argv + 2) : usage();
	if (argc == 2 && !strcmp(argv[1], "running")) return lock_held() ? 0 : 1;
	if (argc == 3 && !strcmp(argv[1], "perf")) return perf_once(argv[2]);
	int bg = argc == 2 && !strcmp(argv[1], "-d");
	if (argc >= 2 && !bg) return usage();

	conf_load(HWCONF);
	mkdir(RUN, 0755);

	/* the lock first: two starts at once can't both get past it (TH-13) */
	lockfd = lock_take();
	if (lockfd == -1) { fprintf(stderr, "banana-thermald: already running (%s/thermald.lock)\n", RUN); return 1; }
	if (lockfd < 0) { fprintf(stderr, "banana-thermald: %s/thermald.lock: %s\n", RUN, strerror(errno)); return 1; }

	/* then the socket: once it is there (and -d's caller has returned) the scripts talk to this daemon, never to
	 * their own loops as well */
	int ls = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	snprintf(a.sun_path, sizeof a.sun_path, "%s", SOCK);
	if (ls < 0) { perror("socket"); return 1; }
	/* (one that answers, or whose backlog is full (EAGAIN): a daemon from before the lock) */
	if (connect(ls, (struct sockaddr *)&a, sizeof a) == 0 || errno == EAGAIN) { fprintf(stderr, "banana-thermald: already running\n"); return 1; }
	unlink(SOCK);
	mode_t um = umask(077);
	if (bind(ls, (struct sockaddr *)&a, sizeof a) < 0 || listen(ls, 8) < 0) { perror(SOCK); return 1; }
	umask(um);

	if (!bg) { lock_note(getpid(), 0); return worker(ls, -1); }

	int rp[2];
	if (pipe2(rp, O_CLOEXEC) < 0) rp[0] = rp[1] = -1;
	pid_t p = fork();
	if (p < 0) { perror("fork"); return 1; }
	if (p > 0) {
		/* -d returns once the first worker is up (its fan set, its state back), or after HW_THERMALD_READY_MS
		 * (1 s, at most 5) whatever happens: the socket is bound already, so a client that comes sooner waits in its
		 * backlog. The boot can't hang here */
		if (rp[1] >= 0) close(rp[1]);
		long ms = hwl("HW_THERMALD_READY_MS", 1000);
		if (ms < 0) ms = 0;
		if (ms > 5000) ms = 5000;
		long until = now_ms() + ms;
		while (rp[0] >= 0) {
			long left = until - now_ms();
			if (left <= 0) break;
			struct pollfd q = { rp[0], POLLIN, 0 };
			if (poll(&q, 1, (int)left) < 0 && errno == EINTR) continue;
			break;	/* (a byte: up; EOF: the worker died first, its supervisor carries on) */
		}
		_exit(0);
	}
	if (rp[0] >= 0) close(rp[0]);
	setsid();
	const char *lf = getenv("BANANA_THERMALD_LOG");	/* (the tests: the log in a file rather than syslog) */
	int nul = open("/dev/null", O_RDWR | O_CLOEXEC);
	int lg = lf && *lf ? open(lf, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644) : -1;
	if (nul >= 0) { dup2(nul, 0); dup2(lg >= 0 ? lg : nul, 1); dup2(lg >= 0 ? lg : nul, 2); close(nul); }
	if (lg >= 0) close(lg);
	else { openlog("banana-thermald", LOG_PID, LOG_DAEMON); use_syslog = 1; }
	return supervise(ls, rp[1]);
}
