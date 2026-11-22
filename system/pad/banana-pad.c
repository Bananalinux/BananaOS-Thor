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
 *   banana-pad mouse          the stick as a mouse while it runs (the browser and PC games: game.d/41-mouse starts and
 *                             stops it): the right stick moves a pointer of its own (uinput), R2 clicks, L2 right-clicks,
 *                             the left stick's up and down scroll. The pad isn't taken: the game still sees it.
 *                             (BANANA_PAD_IN / BANANA_PAD_OUT: a file of the pad's events read instead of the pad, and
 *                             the pointer's events written to a file instead of uinput, for BANANA_PAD_TICKS ticks)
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
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <linux/uinput.h>
#include <poll.h>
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
struct mouse
{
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

/* one tick of 10 ms: the pointer's move (at most 15 px), the wheel's steps (at most 10 a second), the clicks that changed;
 * the events into out (at most 8), their count */
static int mouse_tick(struct mouse *m, struct input_event *out)
{
	int n = 0;
	m->fx += 15 * mouse_axis(m, ABS_RX);
	m->fy += 15 * mouse_axis(m, ABS_RY);
	m->fw -= 0.1 * mouse_axis(m, ABS_Y);	/* (the stick up scrolls up: the wheel's positive) */
	const int dx = (int)m->fx, dy = (int)m->fy, dw = (int)m->fw;
	m->fx -= dx; m->fy -= dy; m->fw -= dw;
#define EMIT(t, c, val) do { memset(&out[n], 0, sizeof out[n]); out[n].type = (t); out[n].code = (c); out[n].value = (val); n++; } while (0)
	if (dx) EMIT(EV_REL, REL_X, dx);
	if (dy) EMIT(EV_REL, REL_Y, dy);
	if (dw) EMIT(EV_REL, REL_WHEEL, dw);
	const int l = mouse_trigger(m, ABS_RZ), r = mouse_trigger(m, ABS_Z);
	if (l != m->left) { EMIT(EV_KEY, BTN_LEFT, l); m->left = l; }
	if (r != m->right) { EMIT(EV_KEY, BTN_RIGHT, r); m->right = r; }
	if (n) EMIT(EV_SYN, SYN_REPORT, 0);
#undef EMIT
	return n;
}

/* the pad: the first event device with a right stick (BANANA_PAD_DEV's directory) */
static int mouse_pad(struct mouse *m)
{
	const char *dir = getenv("BANANA_PAD_DEV");
	if (!dir || !*dir) dir = "/dev/input";
	DIR *d = opendir(dir);
	if (!d) return -1;
	int found = -1;
	struct dirent *e;
	while (found < 0 && (e = readdir(d)))
	{
		if (strncmp(e->d_name, "event", 5)) continue;
		char node[512];
		snprintf(node, sizeof node, "%s/%s", dir, e->d_name);
		int fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0) continue;
		struct input_absinfo ai;
		if (ioctl(fd, EVIOCGABS(ABS_RX), &ai) == 0 && ai.maximum > ai.minimum)
		{
			for (int a = 0; a <= ABS_RZ; a++)
				if (ioctl(fd, EVIOCGABS(a), &ai) == 0) { m->v[a] = ai.value; m->lo[a] = ai.minimum; m->hi[a] = ai.maximum; }
			found = fd;
		}
		else close(fd);
	}
	closedir(d);
	return found;
}

static int mouse_uinput(void)
{
	int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) return -1;
	ioctl(fd, UI_SET_EVBIT, EV_KEY); ioctl(fd, UI_SET_KEYBIT, BTN_LEFT); ioctl(fd, UI_SET_KEYBIT, BTN_RIGHT);
	ioctl(fd, UI_SET_EVBIT, EV_REL); ioctl(fd, UI_SET_RELBIT, REL_X); ioctl(fd, UI_SET_RELBIT, REL_Y); ioctl(fd, UI_SET_RELBIT, REL_WHEEL);
	struct uinput_setup us;
	memset(&us, 0, sizeof us);
	us.id.bustype = BUS_VIRTUAL;
	snprintf(us.name, sizeof us.name, "banana-pad mouse");
	if (ioctl(fd, UI_DEV_SETUP, &us) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) { close(fd); return -1; }
	return fd;
}

static int mouse(void)
{
	struct mouse m;
	memset(&m, 0, sizeof m);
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
	out = outp && *outp ? open(outp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644) : mouse_uinput();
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
				if (ev[i].type == EV_ABS && ev[i].code <= ABS_RZ) m.v[ev[i].code] = ev[i].value;
			if (ticks >= 0) break;	/* (the tests: a read of up to 64 events a tick) */
		}
		if (ticks < 0)
		{
			clock_gettime(CLOCK_MONOTONIC, &now);
			if (now.tv_sec * 1000.0 + now.tv_nsec / 1e6 < next) continue;
			next += 10;
		}
		struct input_event o[8];
		const int n = mouse_tick(&m, o);
		if (n && write(out, o, n * sizeof o[0]) < 0) break;
		tick++;
	}
	if (!(outp && *outp)) ioctl(out, UI_DEV_DESTROY);
	close(out);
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
	if (argc == 2 && !strcmp(argv[1], "mouse")) return mouse();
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
	fprintf(stderr, "usage: banana-pad apply|plan [conf] | calc <rest_lo> <rest_hi> <lo> <hi> | gain <0-65535> | buzz <ms> | mouse\n");
	return 2;
}
