/*
 * banana-pad: the sticks' calibration from Settings > System > Controls, written onto the pad itself, so that every
 * program reading it (RetroArch, SDL's emulators, Wine) gets the same centre and range, not only the menu.
 *
 *   banana-pad apply [conf]   each axis of controls.conf onto the input devices whose name is its "device" line:
 *                             the axis's minimum, maximum and flat (EVIOCSABS). Nothing stays running.
 *   banana-pad plan [conf]    what apply would set, one "<code> <min> <max> <flat>" line per axis (the tests')
 *   banana-pad calc <rest_lo> <rest_hi> <lo> <hi>   one axis's "<min> <max> <flat>"
 *   banana-pad gain <0-65535> the vibration's strength on every device that takes one (EV_FF FF_GAIN: the AYN Thor's
 *                             PMIC haptics, "qcom-hv-haptics", which the pad's rumble plays through)
 *   banana-pad buzz <ms>      a vibration that long on the first device that vibrates (Settings' test)
 *   banana-pad mouse [wasd|arrows]  the stick as a mouse while it runs (the browser and PC games: game.d/42-mouse starts and
 *                             stops it): the right stick moves a pointer of its own (uinput), R2 clicks, L2 right-clicks,
 *                             the left stick's up and down scroll. The pad isn't taken: the game still sees it.
 *                             With a template (a PC game's "keys" line), the pad's buttons are keys as well: wasd (the
 *                             left stick W A S D, A Space, B E, X R, Y F, L Q, R Tab, L3 Shift, R3 Ctrl, Select Esc,
 *                             Start Enter, the d-pad 1 to 4) or arrows (the left stick and the d-pad the arrows, A Enter,
 *                             B Esc, X Space, Y Tab, L Page Up, R Page Down, Select Esc, Start Enter).
 *                             (BANANA_PAD_IN / BANANA_PAD_OUT: a file of the pad's events read instead of the pad, and
 *                             the pointer's events written to a file instead of uinput, for BANANA_PAD_TICKS ticks)
 *   banana-pad remap "<from>=<to> ..."  any button to any other (key codes) while a game runs (game.d/41-remap):
 *                             the pad is held (EVIOCGRAB) and hidden (/dev/null bound over its node, so a game that
 *                             looks for pads finds one), and a pad of the same name and ids (uinput) sends what it sends
 *                             with the buttons changed, so the emulators' profiles still match it. SIGUSR1 lets it go
 *                             (the Home button's menu over the frozen game takes the real pad), SIGUSR2 takes it again,
 *                             SIGTERM puts everything back. (BANANA_PAD_IN / BANANA_PAD_OUT: the pad's events from a
 *                             file, the changed ones to a file, for the tests.) A game's rumble on the uinput pad
 *                             (its effects uploaded, played, erased) goes on to the real pad's, the effects' numbers
 *                             kept apart (BANANA_PAD_FFIN / BANANA_PAD_FFMAP / BANANA_PAD_FFOUT: a game's EV_FF events
 *                             from a file, with uploads as "<game's>=<pad's> ..." numbers, to a file: the tests').
 *
 * controls.conf (BANANA_PAD_CONF, else /data/banana/controls.conf), written by the menu's calibration:
 *   device = AYN Odin2 Gamepad
 *   lx = <rest_lo> <rest_hi> <lo> <hi>     what was measured: the stick let go (its lowest and highest value then),
 *   ly = ...                               then rolled round its edge (its lowest and highest)
 * The kernel has no centre of its own: a centred range says it (min and max the same distance either side of the rest),
 * as far out as the stick reaches on its shorter side, so both sides reach full deflection. The flat (the dead zone,
 * which SDL applies; RetroArch has its own) is the rest's wobble and a twentieth of the range more.
 * The devices: /dev/input/event* (BANANA_PAD_DEV: another directory).
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <linux/uinput.h>
#include <poll.h>
#include <signal.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define AXES 4
static const struct { const char *name; int code; } AXIS[AXES] = { { "lx", ABS_X }, { "ly", ABS_Y }, { "rx", ABS_RX }, { "ry", ABS_RY } };

struct cal { int set, min, max, flat; };

/* one axis from what was measured; 0 when the numbers can't be a stick's */
static int pad_calc(int rest_lo, int rest_hi, int lo, int hi, struct cal *c)
{
	if (rest_lo > rest_hi || lo > rest_lo || hi < rest_hi || hi - lo < 16) return 0;
	const long centre = ((long)rest_lo + rest_hi) / 2;
	long half = centre - lo < hi - centre ? centre - lo : hi - centre;
	if (half < 8) return 0;
	c->set = 1;
	c->min = (int)(centre - half);
	c->max = (int)(centre + half);
	c->flat = (int)((rest_hi - rest_lo + 1) / 2 + half / 20);
	return 1;
}

static void trim(char *s)
{
	char *e = s + strlen(s);
	while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
	char *b = s;
	while (*b == ' ' || *b == '\t') b++;
	memmove(s, b, strlen(b) + 1);
}

/* the conf: its device name and each axis's calibration; -1 when it can't be read */
static int load(const char *path, char *device, size_t dn, struct cal *cal)
{
	FILE *f = fopen(path, "r");
	if (!f) return -1;
	char line[256];
	device[0] = 0;
	memset(cal, 0, sizeof(struct cal) * AXES);
	while (fgets(line, sizeof line, f))
	{
		char *eq = strchr(line, '=');
		if (line[0] == '#' || !eq) continue;
		*eq = 0;
		char *k = line, *v = eq + 1;
		trim(k); trim(v);
		if (!strcmp(k, "device")) { snprintf(device, dn, "%s", v); continue; }
		for (int a = 0; a < AXES; a++)
		{
			int rl, rh, lo, hi;
			if (strcmp(k, AXIS[a].name) || sscanf(v, "%d %d %d %d", &rl, &rh, &lo, &hi) != 4) continue;
			if (!pad_calc(rl, rh, lo, hi, &cal[a])) fprintf(stderr, "banana-pad: %s: not a stick's numbers, left out\n", k);
		}
	}
	fclose(f);
	return 0;
}

static int apply(const char *device, const struct cal *cal)
{
	const char *dir = getenv("BANANA_PAD_DEV");
	if (!dir || !*dir) dir = "/dev/input";
	DIR *d = opendir(dir);
	if (!d) return 1;
	int done = 0;
	struct dirent *e;
	while ((e = readdir(d)))
	{
		if (strncmp(e->d_name, "event", 5)) continue;
		char node[512], name[256] = "";
		snprintf(node, sizeof node, "%s/%s", dir, e->d_name);
		int fd = open(node, O_RDWR | O_CLOEXEC);
		if (fd < 0) fd = open(node, O_RDONLY | O_CLOEXEC);	/* (EVIOCSABS needs no write access) */
		if (fd < 0) continue;
		if (ioctl(fd, EVIOCGNAME(sizeof name - 1), name) < 0 || strcmp(name, device)) { close(fd); continue; }
		int n = 0;
		for (int a = 0; a < AXES; a++)
		{
			struct input_absinfo ai;
			if (!cal[a].set || ioctl(fd, EVIOCGABS(AXIS[a].code), &ai) < 0) continue;
			ai.minimum = cal[a].min;
			ai.maximum = cal[a].max;
			ai.flat = cal[a].flat;
			if (ioctl(fd, EVIOCSABS(AXIS[a].code), &ai) == 0) n++;
		}
		close(fd);
		printf("banana-pad: %s (%s): %d axes\n", node, name, n);
		done += n;
	}
	closedir(d);
	return done ? 0 : 1;
}

static int has_ff(int fd, int what)
{
	unsigned long bits[FF_MAX / (8 * sizeof(long)) + 1] = { 0 };
	if (ioctl(fd, EVIOCGBIT(EV_FF, sizeof bits), bits) < 0) return 0;
	return (bits[what / (8 * sizeof(long))] >> (what % (8 * sizeof(long)))) & 1;
}

/* each event device that has the force-feedback feature asked for, opened for writing; fn on it until it says stop */
static int each_ff(int what, int (*fn)(int fd, const char *node, long arg), long arg)
{
	const char *dir = getenv("BANANA_PAD_DEV");
	if (!dir || !*dir) dir = "/dev/input";
	DIR *d = opendir(dir);
	if (!d) return 1;
	int done = 0;
	struct dirent *e;
	while (!done && (e = readdir(d)))
	{
		if (strncmp(e->d_name, "event", 5)) continue;
		char node[512];
		snprintf(node, sizeof node, "%s/%s", dir, e->d_name);
		int fd = open(node, O_RDWR | O_CLOEXEC);
		if (fd < 0) continue;
		if (has_ff(fd, what)) done = fn(fd, node, arg);
		close(fd);
	}
	closedir(d);
	return done ? 0 : 1;
}

static int set_gain(int fd, const char *node, long gain)
{
	struct input_event ev;
	memset(&ev, 0, sizeof ev);
	ev.type = EV_FF;
	ev.code = FF_GAIN;
	ev.value = (int)gain;
	if (write(fd, &ev, sizeof ev) != (ssize_t)sizeof ev) return 0;
	printf("banana-pad: %s: gain %ld\n", node, gain);
	return 0;	/* (every device that takes one) */
}

static int buzz(int fd, const char *node, long ms)
{
	struct ff_effect fx;
	memset(&fx, 0, sizeof fx);
	fx.type = FF_PERIODIC;	/* (what the Thor's pad offers; its haptics take it as a constant level) */
	fx.id = -1;
	fx.u.periodic.waveform = FF_SINE;
	fx.u.periodic.period = 10;
	fx.u.periodic.magnitude = 0x7fff;
	fx.replay.length = (unsigned short)ms;
	if (ioctl(fd, EVIOCSFF, &fx) < 0) return 0;
	struct input_event ev;
	memset(&ev, 0, sizeof ev);
	ev.type = EV_FF;
	ev.code = (unsigned short)fx.id;
	ev.value = 1;
	int ok = write(fd, &ev, sizeof ev) == (ssize_t)sizeof ev;
	struct timespec t = { ms / 1000, (ms % 1000) * 1000000L };
	nanosleep(&t, NULL);
	ioctl(fd, EVIOCRMFF, fx.id);
	if (ok) printf("banana-pad: %s: %ld ms\n", node, ms);
	return ok;
}

/* ---- the stick as a mouse ---- */
/* the pad's buttons as keys: a template's table, button code -> key code */
struct keymap { int button, key; };
static const struct keymap KEYS_WASD[] = {
	{ BTN_SOUTH, KEY_SPACE }, { BTN_EAST, KEY_E }, { BTN_WEST, KEY_R }, { BTN_NORTH, KEY_F }, { BTN_TL, KEY_Q }, { BTN_TR, KEY_TAB },
	{ BTN_THUMBL, KEY_LEFTSHIFT }, { BTN_THUMBR, KEY_LEFTCTRL }, { BTN_SELECT, KEY_ESC }, { BTN_START, KEY_ENTER },
	{ BTN_DPAD_UP, KEY_1 }, { BTN_DPAD_RIGHT, KEY_2 }, { BTN_DPAD_DOWN, KEY_3 }, { BTN_DPAD_LEFT, KEY_4 }, { 0, 0 } };
static const struct keymap KEYS_ARROWS[] = {
	{ BTN_SOUTH, KEY_ENTER }, { BTN_EAST, KEY_ESC }, { BTN_WEST, KEY_SPACE }, { BTN_NORTH, KEY_TAB }, { BTN_TL, KEY_PAGEUP },
	{ BTN_TR, KEY_PAGEDOWN }, { BTN_SELECT, KEY_ESC }, { BTN_START, KEY_ENTER },
	{ BTN_DPAD_UP, KEY_UP }, { BTN_DPAD_RIGHT, KEY_RIGHT }, { BTN_DPAD_DOWN, KEY_DOWN }, { BTN_DPAD_LEFT, KEY_LEFT }, { 0, 0 } };

struct mouse
{
	const struct keymap *keys;	/* a template's, or none */
	int stickKeys[4];	/* the left stick's keys: up, down, left, right (a template's) */
	int stickDown[4];
	int v[ABS_RZ + 1], lo[ABS_RZ + 1], hi[ABS_RZ + 1];	/* the pad's axes now and their ranges */
	double fx, fy, fw;	/* what is left of a pixel (or a wheel step) between ticks */
	int left, right;	/* the clicks held */
};

/* an axis as -1..1 from its middle, nothing inside a dead zone of a sixth, the rest squared (fine moves near the
 * middle, fast at the edge) */
static double mouse_axis(const struct mouse *m, int a)
{
	if (m->hi[a] <= m->lo[a]) return 0;
	double f = (2.0 * (m->v[a] - m->lo[a]) / (m->hi[a] - m->lo[a])) - 1;
	const double dz = 1.0 / 6;
	if (f > -dz && f < dz) return 0;
	f = f > 0 ? (f - dz) / (1 - dz) : (f + dz) / (1 - dz);
	return f * (f < 0 ? -f : f);
}

/* a trigger pulled over half way */
static int mouse_trigger(const struct mouse *m, int a)
{
	return m->hi[a] > m->lo[a] && 2 * (m->v[a] - m->lo[a]) > m->hi[a] - m->lo[a];
}

/* one tick of 10 ms: the pointer's move (at most 15 px), the wheel's steps (at most 10 a second), the clicks and a template's stick keys that changed;
 * the events into out (at most 10), their count */
static int mouse_tick(struct mouse *m, struct input_event *out)
{
	int n = 0;
	m->fx += 15 * mouse_axis(m, ABS_RX);
	m->fy += 15 * mouse_axis(m, ABS_RY);
	if (!m->keys) m->fw -= 0.1 * mouse_axis(m, ABS_Y);	/* (the stick up scrolls up: the wheel's positive; a template's keys instead) */
	const int dx = (int)m->fx, dy = (int)m->fy, dw = (int)m->fw;
	m->fx -= dx; m->fy -= dy; m->fw -= dw;
#define EMIT(t, c, val) do { memset(&out[n], 0, sizeof out[n]); out[n].type = (t); out[n].code = (c); out[n].value = (val); n++; } while (0)
	if (dx) EMIT(EV_REL, REL_X, dx);
	if (dy) EMIT(EV_REL, REL_Y, dy);
	if (dw) EMIT(EV_REL, REL_WHEEL, dw);
	if (m->keys)
		for (int i = 0; i < 4; i++)
		{
			/* (pushed over half way: held; back under a third: let go) */
			const double f = mouse_axis(m, i < 2 ? ABS_Y : ABS_X) * (i == 0 || i == 2 ? -1 : 1);
			const int down = m->stickDown[i] ? f > 0.1 : f > 0.25;
			if (down != m->stickDown[i]) { EMIT(EV_KEY, m->stickKeys[i], down); m->stickDown[i] = down; }
		}
	const int l = mouse_trigger(m, ABS_RZ), r = mouse_trigger(m, ABS_Z);
	if (l != m->left) { EMIT(EV_KEY, BTN_LEFT, l); m->left = l; }
	if (r != m->right) { EMIT(EV_KEY, BTN_RIGHT, r); m->right = r; }
	if (n) EMIT(EV_SYN, SYN_REPORT, 0);
#undef EMIT
	return n;
}

/* the pad: the first event device with a right stick (BANANA_PAD_DEV's directory) */
/* which pad the stick-as-a-mouse reads, of the devices with a right stick: the remapper's clone when there is one
 * (phys "banana-pad/remap": while a remap runs, the real pad is held by it and sends nothing to anyone else), else the
 * first that nobody holds; -1 for none */
#define REMAP_PHYS "banana-pad/remap"
static int pick_pad(int n, const int *stick, const int *clone, const int *busy)
{
	for (int i = 0; i < n; i++) if (stick[i] && clone[i]) return i;
	for (int i = 0; i < n; i++) if (stick[i] && !busy[i]) return i;
	return -1;
}

/* a remapper running now (game.d/41-remap's pid file, BANANA_RUN: the tests'): its clone is waited for */
static int remap_running(void)
{
	const char *run = getenv("BANANA_RUN");
	char path[512];
	snprintf(path, sizeof path, "%s/pad-remap.pid", run && *run ? run : "/run/banana");
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	int pid = 0;
	if (fscanf(f, "%d", &pid) != 1) pid = 0;
	fclose(f);
	return pid > 0 && kill(pid, 0) == 0;
}

static int mouse_pad(struct mouse *m)
{
	const char *dir = getenv("BANANA_PAD_DEV");
	if (!dir || !*dir) dir = "/dev/input";
	/* (a remapper just started makes its clone in a few milliseconds: up to two seconds for it) */
	for (int tries = 0; tries < 20; tries++)
	{
		DIR *d = opendir(dir);
		if (!d) return -1;
		int fds[32], stick[32], clone[32], busy[32], n = 0;
		struct dirent *e;
		while (n < 32 && (e = readdir(d)))
		{
			if (strncmp(e->d_name, "event", 5)) continue;
			char node[512], phys[64] = "";
			snprintf(node, sizeof node, "%s/%s", dir, e->d_name);
			int fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
			if (fd < 0) continue;
			struct input_absinfo ai;
			/* (a node /dev/null is bound over, the remapper's hidden pad, answers no ioctl: no stick) */
			stick[n] = ioctl(fd, EVIOCGABS(ABS_RX), &ai) == 0 && ai.maximum > ai.minimum;
			ioctl(fd, EVIOCGPHYS(sizeof phys - 1), phys);
			clone[n] = !strcmp(phys, REMAP_PHYS);
			/* (held by another: a grab of ours fails with EBUSY; one that works is let go at once) */
			busy[n] = 0;
			if (stick[n] && !clone[n]) { if (ioctl(fd, EVIOCGRAB, 1) == 0) ioctl(fd, EVIOCGRAB, 0); else busy[n] = errno == EBUSY; }
			fds[n++] = fd;
		}
		closedir(d);
		const int i = pick_pad(n, stick, clone, busy);
		for (int k = 0; k < n; k++) if (k != i) close(fds[k]);
		if (i >= 0 && (clone[i] || !remap_running() || tries == 19))
		{
			for (int a = 0; a <= ABS_RZ; a++)
			{
				struct input_absinfo ai;
				if (ioctl(fds[i], EVIOCGABS(a), &ai) == 0) { m->v[a] = ai.value; m->lo[a] = ai.minimum; m->hi[a] = ai.maximum; }
			}
			return fds[i];
		}
		if (i >= 0) close(fds[i]);
		if (!remap_running()) return -1;
		struct timespec t = { 0, 100000000L };
		nanosleep(&t, NULL);
	}
	return -1;
}

static int mouse_uinput(const struct keymap *keys, const int *stickKeys)
{
	int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) return -1;
	ioctl(fd, UI_SET_EVBIT, EV_KEY); ioctl(fd, UI_SET_KEYBIT, BTN_LEFT); ioctl(fd, UI_SET_KEYBIT, BTN_RIGHT);
	for (int i = 0; keys && keys[i].button; i++) ioctl(fd, UI_SET_KEYBIT, keys[i].key);
	for (int i = 0; keys && i < 4; i++) ioctl(fd, UI_SET_KEYBIT, stickKeys[i]);
	ioctl(fd, UI_SET_EVBIT, EV_REL); ioctl(fd, UI_SET_RELBIT, REL_X); ioctl(fd, UI_SET_RELBIT, REL_Y); ioctl(fd, UI_SET_RELBIT, REL_WHEEL);
	struct uinput_setup us;
	memset(&us, 0, sizeof us);
	us.id.bustype = BUS_VIRTUAL;
	snprintf(us.name, sizeof us.name, "banana-pad mouse");
	if (ioctl(fd, UI_DEV_SETUP, &us) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) { close(fd); return -1; }
	return fd;
}

static int mouse(const char *tpl)
{
	struct mouse m;
	memset(&m, 0, sizeof m);
	if (tpl && !strcmp(tpl, "wasd")) { m.keys = KEYS_WASD; int k[4] = { KEY_W, KEY_S, KEY_A, KEY_D }; memcpy(m.stickKeys, k, sizeof k); }
	else if (tpl && !strcmp(tpl, "arrows")) { m.keys = KEYS_ARROWS; int k[4] = { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT }; memcpy(m.stickKeys, k, sizeof k); }
	else if (tpl && *tpl) { fprintf(stderr, "banana-pad: no template %s (wasd, arrows)\n", tpl); return 2; }
	const char *in = getenv("BANANA_PAD_IN"), *outp = getenv("BANANA_PAD_OUT");
	int pad, out, ticks = -1;
	if (in && *in)
	{
		/* (the tests': the pad's ranges as the Thor's driver gives them, centred sticks, triggers let go) */
		pad = open(in, O_RDONLY | O_CLOEXEC);
		for (int a = 0; a <= ABS_RZ; a++) { m.lo[a] = a == ABS_Z || a == ABS_RZ ? 0 : -1800; m.hi[a] = a == ABS_Z || a == ABS_RZ ? 1023 : 1800; }
		const char *t = getenv("BANANA_PAD_TICKS");
		ticks = t ? atoi(t) : 10;
	}
	else pad = mouse_pad(&m);
	if (pad < 0) { fprintf(stderr, "banana-pad: no pad with a right stick\n"); return 1; }
	out = outp && *outp ? open(outp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644) : mouse_uinput(m.keys, m.stickKeys);
	if (out < 0) { fprintf(stderr, "banana-pad: no uinput\n"); close(pad); return 1; }
	/* a tick every 10 ms whatever the pad sends (a stick held still sends nothing; one that jitters sends a lot) */
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	double next = now.tv_sec * 1000.0 + now.tv_nsec / 1e6;
	for (int tick = 0; ticks < 0 || tick < ticks; )
	{
		if (ticks < 0)
		{
			clock_gettime(CLOCK_MONOTONIC, &now);
			const double t = now.tv_sec * 1000.0 + now.tv_nsec / 1e6;
			struct pollfd p = { pad, POLLIN, 0 };
			if (t < next && poll(&p, 1, (int)(next - t) + 1) > 0 && (p.revents & (POLLERR | POLLHUP))) break;	/* (the pad went) */
		}
		struct input_event ev[64];
		ssize_t r;
		while ((r = read(pad, ev, sizeof ev)) > 0)
		{
			for (int i = 0; i < (int)(r / sizeof ev[0]); i++)
			{
				if (ev[i].type == EV_ABS && ev[i].code <= ABS_RZ) m.v[ev[i].code] = ev[i].value;
				/* (a button of the template's: its key at once, as the button goes) */
				for (int k = 0; m.keys && ev[i].type == EV_KEY && ev[i].value != 2 && m.keys[k].button; k++)
					if (m.keys[k].button == ev[i].code)
					{
						struct input_event o[2];
						memset(o, 0, sizeof o);
						o[0].type = EV_KEY; o[0].code = (unsigned short)m.keys[k].key; o[0].value = ev[i].value;
						o[1].type = EV_SYN; o[1].code = SYN_REPORT;
						if (write(out, o, sizeof o) < 0) {}
					}
			}
			if (ticks >= 0) break;	/* (the tests: a read of up to 64 events a tick) */
		}
		if (ticks < 0)
		{
			clock_gettime(CLOCK_MONOTONIC, &now);
			if (now.tv_sec * 1000.0 + now.tv_nsec / 1e6 < next) continue;
			next += 10;
		}
		struct input_event o[12];
		const int n = mouse_tick(&m, o);
		if (n && write(out, o, n * sizeof o[0]) < 0) break;
		tick++;
	}
	if (!(outp && *outp)) ioctl(out, UI_DEV_DESTROY);
	close(out);
	close(pad);
	return 0;
}

/* ---- any button to any other ---- */
/* "<from>=<to> ..." into a table, the identity elsewhere; the pairs read, -1 for a word that isn't one */
static int remap_parse(const char *spec, unsigned short *map)
{
	for (int i = 0; i < KEY_CNT; i++) map[i] = (unsigned short)i;
	int n = 0;
	const char *p = spec;
	while (p && *p)
	{
		while (*p == ' ' || *p == ',') p++;
		if (!*p) break;
		char *e;
		long a = strtol(p, &e, 10);
		if (e == p || *e != '=') return -1;
		long b = strtol(e + 1, &e, 10);
		if (a <= 0 || a >= KEY_CNT || b <= 0 || b >= KEY_CNT || (*e && *e != ' ' && *e != ',')) return -1;
		map[a] = (unsigned short)b;
		n++;
		p = e;
	}
	return n;
}

/* a game's EV_FF event on the uinput pad as the real pad's: a play or stop of effect N is the pad's own number for
 * it (idmap, from the uploads); the gain and autocentre as they are; 0 for an effect the pad doesn't have */
#define REMAP_FX 64
static int remap_ff(struct input_event *ev, const int *idmap)
{
	if (ev->type != EV_FF) return 0;
	if (ev->code == FF_GAIN || ev->code == FF_AUTOCENTER) return 1;
	if (ev->code >= REMAP_FX || idmap[ev->code] < 0) return 0;
	ev->code = (unsigned short)idmap[ev->code];
	return 1;
}

static volatile sig_atomic_t remap_pause, remap_resume, remap_stop;
static void remap_signal(int sig) { if (sig == SIGUSR1) remap_pause = 1; else if (sig == SIGUSR2) remap_resume = 1; else remap_stop = 1; }

/* the pad's node hidden (/dev/null bound over it) and held, or let go and shown; a touch of the node either way, so a
 * program watching /dev/input (the menu) looks at the pads again */
/* a bind over a pad's node left by a banana-pad that was killed outright (it can't undo it then): undone before a
 * new one looks for the pad, which would otherwise find /dev/null there */
static void remap_unbind_stale(const char *dir)
{
	FILE *f = fopen("/proc/mounts", "r");
	if (!f) return;
	char line[1024], dev[512], at[512];
	const size_t n = strlen(dir);
	while (fgets(line, sizeof line, f))
		if (sscanf(line, "%511s %511s", dev, at) == 2 && !strncmp(at, dir, n) && !strncmp(at + n, "/event", 6))
			umount2(at, MNT_DETACH);
	fclose(f);
}

static int remap_hold(int fd, const char *node, int on)
{
	int grabbed = 0;
	if (on) { if (mount("/dev/null", node, NULL, MS_BIND, NULL) != 0) perror("banana-pad: hiding the pad"); grabbed = ioctl(fd, EVIOCGRAB, 1) == 0; }
	else { ioctl(fd, EVIOCGRAB, 0); umount2(node, MNT_DETACH); }
	utimensat(AT_FDCWD, node, NULL, 0);
	return grabbed;
}

static int remap(const char *spec)
{
	static unsigned short map[KEY_CNT];
	if (remap_parse(spec, map) < 0) { fprintf(stderr, "banana-pad: a mapping is \"<from>=<to> ...\" key codes\n"); return 2; }
	const char *in = getenv("BANANA_PAD_IN"), *outp = getenv("BANANA_PAD_OUT");
	const char *ffin = getenv("BANANA_PAD_FFIN"), *ffout = getenv("BANANA_PAD_FFOUT");
	if (ffin && *ffin && ffout && *ffout)
	{
		/* (the tests: a game's EV_FF events, its uploads given as numbers, to the pad's) */
		int idmap[REMAP_FX];
		for (int k = 0; k < REMAP_FX; k++) idmap[k] = -1;
		const char *m = getenv("BANANA_PAD_FFMAP");
		for (const char *q = m; q && *q; )
		{
			char *e;
			long a = strtol(q, &e, 10);
			if (e == q || *e != '=') break;
			long b = strtol(e + 1, &e, 10);
			if (a >= 0 && a < REMAP_FX) idmap[a] = (int)b;
			q = e;
			while (*q == ' ') q++;
		}
		int i = open(ffin, O_RDONLY | O_CLOEXEC), o = open(ffout, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
		if (i < 0 || o < 0) return 1;
		struct input_event ev;
		while (read(i, &ev, sizeof ev) == (ssize_t)sizeof ev)
			if (remap_ff(&ev, idmap) && write(o, &ev, sizeof ev) < 0) break;
		close(i); close(o);
		return 0;
	}
	if (in && *in && outp && *outp)
	{
		/* (the tests: every event of the file, the buttons changed) */
		int i = open(in, O_RDONLY | O_CLOEXEC), o = open(outp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
		if (i < 0 || o < 0) return 1;
		struct input_event ev;
		while (read(i, &ev, sizeof ev) == (ssize_t)sizeof ev)
		{
			if (ev.type == EV_KEY && ev.code < KEY_CNT) ev.code = map[ev.code];
			if (write(o, &ev, sizeof ev) < 0) break;
		}
		close(i); close(o);
		return 0;
	}
	/* the pad: the event device with a south button that came first (the handheld's own, there from the boot) */
	const char *dir = getenv("BANANA_PAD_DEV");
	if (!dir || !*dir) dir = "/dev/input";
	remap_unbind_stale(dir);
	/* (last to go when memory runs out: killed outright it can't put the pad's node back; the hook and the session
	 * undo that, but a game with its pad hidden until then is worse than another program gone) */
	{ FILE *o = fopen("/proc/self/oom_score_adj", "w"); if (o) { fputs("-900\n", o); fclose(o); } }
	DIR *d = opendir(dir);
	if (!d) return 1;
	int pad = -1, first = -1;
	char node[512] = "";
	struct dirent *e;
	unsigned long keys[KEY_MAX / (8 * sizeof(long)) + 1], abs[ABS_MAX / (8 * sizeof(long)) + 1];
	while ((e = readdir(d)))
	{
		if (strncmp(e->d_name, "event", 5)) continue;
		const int num = atoi(e->d_name + 5);
		if (first >= 0 && num >= first) continue;
		char path[512];
		snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
		int fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);	/* (written to: the game's rumble) */
		if (fd < 0) fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0) continue;
		memset(keys, 0, sizeof keys);
		if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) >= 0 && (keys[BTN_SOUTH / (8 * sizeof(long))] >> (BTN_SOUTH % (8 * sizeof(long))) & 1))
		{
			if (pad >= 0) close(pad);
			pad = fd; first = num;
			snprintf(node, sizeof node, "%s", path);
		}
		else close(fd);
	}
	closedir(d);
	if (pad < 0) { fprintf(stderr, "banana-pad: no pad\n"); return 1; }
	memset(keys, 0, sizeof keys);
	ioctl(pad, EVIOCGBIT(EV_KEY, sizeof keys), keys);
	/* the same pad again through uinput: its name, ids, buttons (the mapping's targets too) and axes */
	struct input_id id;
	char name[UINPUT_MAX_NAME_SIZE] = "";
	ioctl(pad, EVIOCGID, &id);
	ioctl(pad, EVIOCGNAME(sizeof name - 1), name);
	memset(abs, 0, sizeof abs);
	ioctl(pad, EVIOCGBIT(EV_ABS, sizeof abs), abs);
	int u = open("/dev/uinput", O_RDWR | O_NONBLOCK | O_CLOEXEC);	/* (read: the game's rumble requests) */
	if (u < 0) { fprintf(stderr, "banana-pad: no uinput\n"); close(pad); return 1; }
	ioctl(u, UI_SET_EVBIT, EV_KEY);
	ioctl(u, UI_SET_EVBIT, EV_ABS);
	for (int k = 0; k < KEY_CNT; k++)
		if (keys[k / (8 * sizeof(long))] >> (k % (8 * sizeof(long))) & 1) { ioctl(u, UI_SET_KEYBIT, k); ioctl(u, UI_SET_KEYBIT, map[k]); }
	for (int a = 0; a < ABS_CNT; a++)
	{
		if (!(abs[a / (8 * sizeof(long))] >> (a % (8 * sizeof(long))) & 1)) continue;
		struct uinput_abs_setup as;
		memset(&as, 0, sizeof as);
		as.code = (unsigned short)a;
		if (ioctl(pad, EVIOCGABS(a), &as.absinfo) == 0) { ioctl(u, UI_SET_ABSBIT, a); ioctl(u, UI_ABS_SETUP, &as); }
	}
	/* the pad's rumble, as the pad has it: the same effects, as many at once */
	unsigned long ff[FF_MAX / (8 * sizeof(long)) + 1];
	memset(ff, 0, sizeof ff);
	int effects = 0;
	if (ioctl(pad, EVIOCGBIT(EV_FF, sizeof ff), ff) >= 0 && ioctl(pad, EVIOCGEFFECTS, &effects) >= 0 && effects > 0)
	{
		ioctl(u, UI_SET_EVBIT, EV_FF);
		for (int f = 0; f < FF_CNT; f++) if (ff[f / (8 * sizeof(long))] >> (f % (8 * sizeof(long))) & 1) ioctl(u, UI_SET_FFBIT, f);
		if (effects > REMAP_FX) effects = REMAP_FX;
	}
	else effects = 0;
	int idmap[REMAP_FX];
	for (int k = 0; k < REMAP_FX; k++) idmap[k] = -1;
	ioctl(u, UI_SET_PHYS, REMAP_PHYS);	/* (the stick-as-a-mouse knows it by this: mouse_pad) */
	struct uinput_setup us;
	memset(&us, 0, sizeof us);
	us.id = id;
	us.ff_effects_max = (unsigned)effects;
	snprintf(us.name, sizeof us.name, "%s", name);
	if (ioctl(u, UI_DEV_SETUP, &us) < 0 || ioctl(u, UI_DEV_CREATE) < 0) { fprintf(stderr, "banana-pad: uinput refused the pad\n"); close(u); close(pad); return 1; }
	struct sigaction sa;
	memset(&sa, 0, sizeof sa);
	sa.sa_handler = remap_signal;
	sigaction(SIGUSR1, &sa, NULL); sigaction(SIGUSR2, &sa, NULL); sigaction(SIGTERM, &sa, NULL); sigaction(SIGINT, &sa, NULL);
	int held = 1, grabbed = remap_hold(pad, node, 1);
	printf("banana-pad: %s (%s) remapped\n", node, name);
	fflush(stdout);
	while (!remap_stop)
	{
		if (remap_pause) { remap_pause = 0; if (held) { remap_hold(pad, node, 0); held = 0; grabbed = 0; } }
		if (remap_resume) { remap_resume = 0; if (!held) { grabbed = remap_hold(pad, node, 1); held = 1; } }
		/* (the menu may still hold the pad as the game goes on: taken as soon as it lets go) */
		if (held && !grabbed) grabbed = ioctl(pad, EVIOCGRAB, 1) == 0 || errno != EBUSY;	/* (EBUSY: another holds it) */
		struct pollfd p[2] = { { pad, POLLIN, 0 }, { u, POLLIN, 0 } };
		int r = poll(p, 2, 200);
		if (r < 0) continue;	/* (a signal) */
		if (r > 0 && (p[0].revents & (POLLERR | POLLHUP))) break;	/* (the pad went) */
		if (p[1].revents & POLLIN)
		{
			/* the game's rumble: an effect uploaded or erased (answered with the pad's own result), played or stopped */
			struct input_event fe[16];
			ssize_t fn = read(u, fe, sizeof fe);
			for (int i = 0; i < (int)(fn > 0 ? fn / (ssize_t)sizeof fe[0] : 0); i++)
			{
				if (fe[i].type == EV_UINPUT && fe[i].code == UI_FF_UPLOAD)
				{
					struct uinput_ff_upload up;
					memset(&up, 0, sizeof up);
					up.request_id = (unsigned)fe[i].value;
					if (ioctl(u, UI_BEGIN_FF_UPLOAD, &up) < 0) continue;
					const int vid = up.effect.id;
					struct ff_effect fx = up.effect;
					fx.id = vid >= 0 && vid < REMAP_FX ? (short)idmap[vid] : -1;
					up.retval = vid >= 0 && vid < REMAP_FX && ioctl(pad, EVIOCSFF, &fx) == 0 ? 0 : -EINVAL;
					if (up.retval == 0) idmap[vid] = fx.id;
					ioctl(u, UI_END_FF_UPLOAD, &up);
				}
				else if (fe[i].type == EV_UINPUT && fe[i].code == UI_FF_ERASE)
				{
					struct uinput_ff_erase er;
					memset(&er, 0, sizeof er);
					er.request_id = (unsigned)fe[i].value;
					if (ioctl(u, UI_BEGIN_FF_ERASE, &er) < 0) continue;
					if (er.effect_id < REMAP_FX && idmap[er.effect_id] >= 0) { ioctl(pad, EVIOCRMFF, idmap[er.effect_id]); idmap[er.effect_id] = -1; }
					er.retval = 0;
					ioctl(u, UI_END_FF_ERASE, &er);
				}
				else if (remap_ff(&fe[i], idmap) && write(pad, &fe[i], sizeof fe[i]) < 0) {}
			}
		}
		if (!(p[0].revents & POLLIN)) continue;
		struct input_event ev[64];
		ssize_t n = read(pad, ev, sizeof ev);
		if (n <= 0 || !held) continue;	/* (let go: the menu has the real pad) */
		for (int i = 0; i < (int)(n / sizeof ev[0]); i++)
			if (ev[i].type == EV_KEY && ev[i].code < KEY_CNT) ev[i].code = map[ev[i].code];
		if (write(u, ev, (size_t)n) < 0) {}
	}
	if (held) remap_hold(pad, node, 0);
	ioctl(u, UI_DEV_DESTROY);
	close(u);
	close(pad);
	return 0;
}

int main(int argc, char **argv)
{
	const char *conf = getenv("BANANA_PAD_CONF");
	if (!conf || !*conf) conf = "/data/banana/controls.conf";
	if (argc == 6 && !strcmp(argv[1], "calc"))
	{
		struct cal c;
		if (!pad_calc(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), &c)) { fprintf(stderr, "banana-pad: not a stick's numbers\n"); return 1; }
		printf("%d %d %d\n", c.min, c.max, c.flat);
		return 0;
	}
	if (argc == 3 && !strcmp(argv[1], "gain"))
	{
		long g = atol(argv[2]);
		if (g < 0 || g > 65535) { fprintf(stderr, "banana-pad: a gain is 0-65535\n"); return 2; }
		each_ff(FF_GAIN, set_gain, g);
		return 0;
	}
	if (argc == 3 && !strcmp(argv[1], "remap")) return remap(argv[2]);
	if (argc == 3 && !strcmp(argv[1], "pick"))
	{
		/* (the tests: "<flags> ..." a device each, flags s (a right stick), c (the remapper's clone), b (held by
		 * another): the index mouse_pad would read) */
		int st[32], cl[32], bu[32], n = 0;
		for (char *p = strtok(argv[2], " "); p && n < 32; p = strtok(NULL, " "), n++)
		{ st[n] = !!strchr(p, 's'); cl[n] = !!strchr(p, 'c'); bu[n] = !!strchr(p, 'b'); }
		printf("%d\n", pick_pad(n, st, cl, bu));
		return 0;
	}
	if ((argc == 2 || argc == 3) && !strcmp(argv[1], "mouse")) return mouse(argc == 3 ? argv[2] : NULL);
	if (argc == 3 && !strcmp(argv[1], "buzz"))
	{
		long ms = atol(argv[2]);
		if (ms <= 0 || ms > 2000) { fprintf(stderr, "banana-pad: a buzz is 1-2000 ms\n"); return 2; }
		return each_ff(FF_PERIODIC, buzz, ms);
	}
	if (argc >= 2 && (!strcmp(argv[1], "apply") || !strcmp(argv[1], "plan")))
	{
		if (argc >= 3) conf = argv[2];
		char device[200];
		struct cal cal[AXES];
		if (load(conf, device, sizeof device, cal) < 0) return 0;	/* (no calibration: nothing to do) */
		if (!strcmp(argv[1], "plan"))
		{
			printf("device %s\n", device);
			for (int a = 0; a < AXES; a++) if (cal[a].set) printf("%d %d %d %d\n", AXIS[a].code, cal[a].min, cal[a].max, cal[a].flat);
			return 0;
		}
		if (!device[0]) { fprintf(stderr, "banana-pad: %s names no device\n", conf); return 1; }
		return apply(device, cal);
	}
	fprintf(stderr, "usage: banana-pad apply|plan [conf] | calc <rest_lo> <rest_hi> <lo> <hi> | gain <0-65535> | buzz <ms> | mouse [wasd|arrows] | remap \"<from>=<to> ...\"\n");
	return 2;
}
