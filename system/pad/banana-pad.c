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
	fprintf(stderr, "usage: banana-pad apply|plan [conf] | calc <rest_lo> <rest_hi> <lo> <hi> | gain <0-65535> | buzz <ms>\n");
	return 2;
}
