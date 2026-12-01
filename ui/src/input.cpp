#include "input.h"
#include "panelfit.h"
#include <algorithm>
#include <cstdlib>
#include <climits>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace banana
{
	int stickStep(int dir, int v, int half)
	{
		if (dir == 0 && std::abs(v) * 2 > half) return v < 0 ? -1 : 1;
		if (dir != 0 && (std::abs(v) * 3 < half || (v < 0) != (dir < 0))) return std::abs(v) * 2 > half ? (v < 0 ? -1 : 1) : 0;
		return dir;
	}

	static bool testBit(const unsigned long* bits, int n)
	{
		return (bits[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long)))) & 1;
	}

	// the face buttons by where they sit: A is the right one (the RG DS's, Nintendo's), unless BANANA_CONFIRM=south (a
	// pad labelled the other way: Settings > Other systems' Confirm button, or the handheld's start script), where A is
	// the bottom one and X and Y swap with it. Read at every press: a change in Settings counts at once
	static bool southConfirm()
	{
		const char* e = getenv("BANANA_CONFIRM");
		return e && !strcmp(e, "south");
	}

	// the Home button's codes (inputHomeCode): a key the menu has no other use for still read, as OTHER
	static int homeExtra[4] = { 0, 0, 0, 0 };
	void inputHomeCode(int code)
	{
		for (int& h : homeExtra)
		{
			if (h == code) return;
			if (!h) { h = code; return; }
		}
	}

	static Key mapKey(int code)
	{
		if (southConfirm())
			switch (code)
			{
			case BTN_SOUTH: return Key::A;
			case BTN_EAST: return Key::B;
			case BTN_WEST: return Key::X;
			case BTN_NORTH: return Key::Y;
			default: break;
			}
		switch (code)
		{
		case BTN_DPAD_LEFT: case KEY_LEFT: return Key::LEFT;
		case BTN_DPAD_RIGHT: case KEY_RIGHT: return Key::RIGHT;
		case BTN_DPAD_UP: case KEY_UP: return Key::UP;
		case BTN_DPAD_DOWN: case KEY_DOWN: return Key::DOWN;
		case BTN_EAST: case KEY_ENTER: return Key::A;		// the RG DS's A is east (Nintendo layout)
		case BTN_SOUTH: case KEY_BACKSPACE: case KEY_ESC: return Key::B;
		case BTN_NORTH: case KEY_X: return Key::X;
		case BTN_WEST: case KEY_Y: return Key::Y;
		case BTN_TL: case BTN_TL2: case KEY_PAGEUP: return Key::L;
		case BTN_TR: case BTN_TR2: case KEY_PAGEDOWN: return Key::R;
		case BTN_START: case KEY_S: return Key::START;
		case BTN_SELECT: case KEY_TAB: return Key::SELECT;
		case BTN_MODE: case KEY_F1: return Key::MENU;
		case BTN_Z: case BTN_THUMBL: case BTN_THUMBR: return Key::OTHER;
		case BTN_BACK: return Key::OTHER;	// (the AYN Thor's pad's spare key: the Home button if hw.conf's HW_HOME_KEY says so)
		default:
			for (int h : homeExtra) if (h && h == code) return Key::OTHER;
			return Key::NONE;
		}
	}

	Key inputKey(int code) { return mapKey(code); }

	char keyText(int code, bool shift)
	{
		// (the rows of a US keyboard by key code, unshifted and shifted)
		static const char* const ROW1 = "1234567890-=", *ROW1S = "!@#$%^&*()_+";
		static const char* const ROW2 = "qwertyuiop[]", *ROW2S = "QWERTYUIOP{}";
		static const char* const ROW3 = "asdfghjkl;'`", *ROW3S = "ASDFGHJKL:\"~";
		static const char* const ROW4 = "\\zxcvbnm,./", *ROW4S = "|ZXCVBNM<>?";
		if (code >= KEY_1 && code <= KEY_EQUAL) return (shift ? ROW1S : ROW1)[code - KEY_1];
		if (code >= KEY_Q && code <= KEY_RIGHTBRACE) return (shift ? ROW2S : ROW2)[code - KEY_Q];
		if (code >= KEY_A && code <= KEY_GRAVE) return (shift ? ROW3S : ROW3)[code - KEY_A];
		if (code >= KEY_BACKSLASH && code <= KEY_SLASH) return (shift ? ROW4S : ROW4)[code - KEY_BACKSLASH];
		if (code == KEY_SPACE) return ' ';
		return 0;
	}

	static std::vector<std::pair<int, std::string>> padList;	// (eventN's number, the pad's name)
	std::vector<std::string> inputPads()
	{
		std::vector<std::string> r;
		if (const char* e = getenv("BANANA_PADS"))
		{
			std::string l = e;
			for (size_t a = 0; a < l.size(); ) { size_t b = l.find(',', a); if (b == std::string::npos) b = l.size(); if (b > a) r.push_back(l.substr(a, b - a)); a = b + 1; }
			return r;
		}
		auto v = padList;
		std::sort(v.begin(), v.end());
		for (auto& p : v) r.push_back(p.second);
		return r;
	}
	static bool ticksOn = false;
	static unsigned tickCount = 0;
	static int tickFd = -2, tickId = -1;	// (-2: not looked for yet)
	void inputTicksOn(bool on) { ticksOn = on; }
	unsigned inputTicks() { return tickCount; }
	void inputTick()
	{
		if (!ticksOn) return;
		tickCount++;
		if (tickFd == -2)
		{
			// the motor: the first event device with a periodic effect, its 12 ms tick uploaded once
			tickFd = -1;
			const char* dir = getenv("BANANA_PAD_DEV");
			std::string base = dir && *dir ? dir : "/dev/input";
			if (DIR* d = opendir(base.c_str()))
			{
				while (dirent* e = readdir(d))
				{
					if (strncmp(e->d_name, "event", 5)) continue;
					int fd = ::open((base + "/" + e->d_name).c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
					if (fd < 0) continue;
					unsigned long ff[FF_MAX / (8 * sizeof(long)) + 1] = {};
					ff_effect fx = {};
					fx.type = FF_PERIODIC; fx.id = -1;
					fx.u.periodic.waveform = FF_SINE; fx.u.periodic.period = 10; fx.u.periodic.magnitude = 0x5000;
					fx.replay.length = 12;
					if (ioctl(fd, EVIOCGBIT(EV_FF, sizeof ff), ff) >= 0 && testBit(ff, FF_PERIODIC) && ioctl(fd, EVIOCSFF, &fx) == 0)
					{ tickFd = fd; tickId = fx.id; break; }
					::close(fd);
				}
				closedir(d);
			}
		}
		if (tickFd < 0) return;
		input_event ev = {};
		ev.type = EV_FF; ev.code = (unsigned short)tickId; ev.value = 1;
		if (::write(tickFd, &ev, sizeof ev) < 0) { ::close(tickFd); tickFd = -2; }	// (the pad went: looked for again next time)
	}

	PadView& inputPad() { static PadView v; return v; }
	static Input* live = nullptr;	// (the one open now: inputRawAxes reaches its devices)
	static bool rawOn = false;
	void inputRawAxes(bool on) { rawOn = on; if (live) live->rawAxes(on); }

	// what the kernel sends a pad's descriptor: buttons, the d-pad hat and the left stick, and the right stick and the
	// triggers too while rawOn (EVIOCSMASK; an old kernel without it sends everything, as before)
	static void maskAxes(int fd, bool stick)
	{
		unsigned long want[ABS_MAX / (8 * sizeof(long)) + 1] = {};
		auto set = [&](int c) { want[c / (8 * sizeof(long))] |= 1ul << (c % (8 * sizeof(long))); };
		set(ABS_HAT0X); set(ABS_HAT0Y);
		if (stick) { set(ABS_X); set(ABS_Y); }
		if (stick && rawOn) { set(ABS_Z); set(ABS_RX); set(ABS_RY); set(ABS_RZ); }
		input_mask am = { EV_ABS, sizeof want, (uint64_t)(uintptr_t)want };
		ioctl(fd, EVIOCSMASK, &am);
	}

	void Input::rawAxes(bool on)
	{
		rawOn = on;
		for (auto& d : devs) if (!d.touch && d.node.compare(0, 11, "/dev/input/") == 0) maskAxes(d.fd, d.stick);
	}

	// the device's path in sysfs (to tell the bottom panel's touchscreen from the top one)
	static std::string sysPath(const char* node)
	{
		char link[512], real[PATH_MAX];
		snprintf(link, sizeof link, "/sys/class/input/%s/device", node);
		if (!realpath(link, real)) return "";
		return real;
	}

	void Input::open(const std::string& bottomTouch, int panelW, int panelH)
	{
		close();
		padList.clear();
		pw = panelW; ph = panelH;
		watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
		if (watch >= 0) inotify_add_watch(watch, "/dev/input", IN_CREATE | IN_DELETE | IN_ATTRIB);
		// (tests only: BANANA_INPUT_FIFO, a named pipe of struct input_event as an evdev device sends them, read as one
		// more device with buttons; where there is no /dev/uinput to make a real one. Never grabbed)
		if (const char* fifo = getenv("BANANA_INPUT_FIFO"))
		{
			const int fd = ::open(fifo, O_RDWR | O_NONBLOCK | O_CLOEXEC);
			if (fd >= 0)
			{
				Dev dv; dv.fd = fd; dv.node = fifo; dv.shared = true;
				// (BANANA_INPUT_FIFO_TOUCH: a type-B touchscreen instead, its range the panel's: input-test's two thumbs;
				// "<maxX>x<maxY>": a real one's range, the AYN Thor's bottom 1239x1079 - the headless evtouch)
				if (const char* ft = getenv("BANANA_INPUT_FIFO_TOUCH"))
				{
					dv.touch = dv.mt = true; dv.maxX = pw - 1; dv.maxY = ph - 1;
					int mx = 0, my = 0;
					if (sscanf(ft, "%dx%d", &mx, &my) == 2 && mx > 0 && my > 0) { dv.maxX = mx; dv.maxY = my; }
				}
				devs.push_back(dv);
			}
		}
		DIR* d = opendir("/dev/input");
		if (!d) return;
		while (dirent* e = readdir(d))
		{
			if (strncmp(e->d_name, "event", 5)) continue;
			std::string path = std::string("/dev/input/") + e->d_name;
			int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
			if (fd < 0) continue;
			// devices another program merges into one of its own (ROCKNIX's InputPlumber: the AYN Thor's RSInput pad and
			// AYN key as a virtual DualSense): BANANA_INPUT_IGNORE's comma-separated parts of their names or phys paths,
			// so a press isn't read twice
			if (const char* ign = getenv("BANANA_INPUT_IGNORE"))
			{
				char nm[256] = "", ph[256] = "";
				ioctl(fd, EVIOCGNAME(sizeof nm - 1), nm);
				ioctl(fd, EVIOCGPHYS(sizeof ph - 1), ph);
				bool skip = false;
				std::string list = ign;
				for (size_t a = 0; a <= list.size() && !skip; )
				{
					size_t b = list.find(',', a);
					if (b == std::string::npos) b = list.size();
					std::string part = list.substr(a, b - a);
					if (!part.empty() && (strstr(nm, part.c_str()) || strstr(ph, part.c_str()))) skip = true;
					a = b + 1;
				}
				if (skip) { ::close(fd); continue; }
			}
			unsigned long keys[KEY_MAX / (8 * sizeof(long)) + 1] = {}, abs[ABS_MAX / (8 * sizeof(long)) + 1] = {};
			ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
			ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs);
			Dev dv;
			dv.fd = fd;
			dv.node = path;
			dv.keyboard = testBit(keys, KEY_A) && testBit(keys, KEY_Z);
			{
				unsigned long sw[SW_MAX / (8 * sizeof(long)) + 1] = {};
				ioctl(fd, EVIOCGBIT(EV_SW, sizeof sw), sw);
				for (unsigned long w : sw) if (w) dv.shared = true;
				if (testBit(keys, KEY_POWER) || testBit(keys, KEY_VOLUMEUP) || testBit(keys, KEY_VOLUMEDOWN)) dv.shared = true;
			}
			// a touchscreen (multitouch, or single-touch with BTN_TOUCH), or an absolute pointer (QEMU's tablet, a
			// graphics tablet: BTN_LEFT on ABS_X/Y, and not a pad's stick)
			bool mt = testBit(abs, ABS_MT_POSITION_X) && testBit(abs, ABS_MT_POSITION_Y);
			bool st = !mt && testBit(abs, ABS_X) && testBit(abs, ABS_Y) && (testBit(keys, BTN_TOUCH) || (testBit(keys, BTN_LEFT) && !testBit(keys, BTN_SOUTH)));
			if (mt || st)
			{
				dv.touch = true;
				dv.pointer = st && !testBit(keys, BTN_TOUCH);
				input_absinfo ax = {}, ay = {};
				ioctl(fd, EVIOCGABS(mt ? ABS_MT_POSITION_X : ABS_X), &ax);
				ioctl(fd, EVIOCGABS(mt ? ABS_MT_POSITION_Y : ABS_Y), &ay);
				dv.minX = ax.minimum; dv.maxX = ax.maximum; dv.minY = ay.minimum; dv.maxY = ay.maximum;
				// type B (slots): the slot the next events are about, and each slot's last position (CORE-05)
				dv.mt = mt && testBit(abs, ABS_MT_SLOT);
				if (dv.mt)
				{
					input_absinfo si = {};
					if (ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &si) == 0) dv.slot = si.value;
					struct { uint32_t code; int32_t v[16]; } q;
					q.code = ABS_MT_POSITION_X;
					if (ioctl(fd, EVIOCGMTSLOTS(sizeof q), &q) == 0) for (int k = 0; k < 16; k++) dv.sx[k] = q.v[k];
					q.code = ABS_MT_POSITION_Y;
					if (ioctl(fd, EVIOCGMTSLOTS(sizeof q), &q) == 0) for (int k = 0; k < 16; k++) dv.sy[k] = q.v[k];
				}
				// where the finger last was: a touch at the same spot again sends no position (the kernel drops a value
				// that didn't change), and the devices are opened again after every game. ABS_X/Y hold it (a multitouch
				// screen's pointer emulation); the ABS_MT_POSITION axes read 0 here (the kernel keeps them per slot)
				input_absinfo px = {}, py = {};
				if (testBit(abs, ABS_X) && testBit(abs, ABS_Y) && ioctl(fd, EVIOCGABS(ABS_X), &px) == 0 && ioctl(fd, EVIOCGABS(ABS_Y), &py) == 0)
				{ dv.x = px.value; dv.y = py.value; }
				else { dv.x = ax.value; dv.y = ay.value; }
				// the bottom panel's: bottomTouch is part of its sysfs path ("fe5e0000.i2c", the RG DS's) or of its name
				// (the AYN Thor's are named by their device tree labels, "top_touchscreen" and "bottom_touchscreen")
				char tn[256] = "";
				ioctl(fd, EVIOCGNAME(sizeof tn - 1), tn);
				dv.screen = sysPath(e->d_name).find(bottomTouch) != std::string::npos || (!bottomTouch.empty() && strstr(tn, bottomTouch.c_str())) ? 1 : 0;
			}
			else
			{
				bool any = testBit(abs, ABS_HAT0X);
				for (int k = KEY_ESC; k < KEY_MAX && !any; k++)
					if (testBit(keys, k) && mapKey(k) != Key::NONE) any = true;	// (OTHER too: the back button, BTN_Z, is alone on its own adc-keys device; the menu ignores OTHER)
				if (!any) { ::close(fd); continue; }
				if (testBit(keys, BTN_SOUTH))	// (a pad: Settings > System > Pads lists it)
				{
					char pn[256] = "";
					ioctl(fd, EVIOCGNAME(sizeof pn - 1), pn);
					padList.push_back({ atoi(e->d_name + 5), pn });
				}
				// a pad's left stick: moves the cursor as the d-pad does (its range from the driver)
				if (testBit(abs, ABS_X) && testBit(abs, ABS_Y))
					for (int a = 0; a < 2; a++)
					{
						input_absinfo ai = {};
						if (ioctl(fd, EVIOCGABS(a ? ABS_Y : ABS_X), &ai) != 0 || ai.maximum - ai.minimum < 16) continue;
						dv.stick = true;
						dv.stickMid[a] = (ai.minimum + ai.maximum) / 2;
						dv.stickHalf[a] = std::max(1, (ai.maximum - ai.minimum) / 2);
					}
				// only what read() looks at reaches us: the buttons, the d-pad hat and the left stick. The RG DS Plus's
				// right stick (ABS_RX/RY) jitters at rest, ~110 events a second, each a wake of the idle menu for
				// nothing; the kernel drops a report left empty, so no wake (no EVIOCSMASK, an old kernel: all, as before)
				unsigned long types = (1ul << EV_SYN) | (1ul << EV_KEY) | (1ul << EV_ABS);
				input_mask tm = { 0, sizeof types, (uint64_t)(uintptr_t)&types };
				ioctl(fd, EVIOCSMASK, &tm);
				maskAxes(fd, dv.stick);
				// (the first pad with sticks: its axes' ranges for the test page)
				PadView& pv = inputPad();
				if (dv.stick && !pv.has[PadView::LX])
					for (int a = 0; a < PadView::AXES; a++)
					{
						input_absinfo ai = {};
						pv.has[a] = testBit(abs, a) && ioctl(fd, EVIOCGABS(a), &ai) == 0 && ai.maximum > ai.minimum;
						if (pv.has[a]) { pv.lo[a] = ai.minimum; pv.hi[a] = ai.maximum; pv.axis[a] = ai.value; }
					}
			}
			devs.push_back(dv);
		}
		closedir(d);
		if (grabbed) grab(true);
		live = this;
	}

	bool absPushed(int axis, bool rightStick, int lo, int hi, int value)
	{
		if (hi <= lo) return false;
		// (a trigger rests at its lowest value, a stick and the d-pad in the middle; pushed: over half way out)
		const bool trigger = (axis == ABS_Z || axis == ABS_RZ) && rightStick && lo >= 0;
		const long range = (long)hi - lo;
		const long out = trigger ? 2 * ((long)value - lo) : labs(2L * value - lo - hi);
		return 2 * out > range;
	}

	// nothing held on a device: no key down (a finger on a touchscreen is BTN_TOUCH), no stick, trigger or d-pad pushed.
	// Asked on an open of its own: EVIOCGKEY drops the key events still queued for the descriptor it is asked on (the
	// kernel's evdev_handle_get_val), and on the one the menu reads those are presses not handled yet
	static bool atRest(const std::string& node, bool touch)
	{
		int fd = ::open(node.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0) return true;	// (gone: the grab fails, and the rescan drops it)
		bool rest = true;
		unsigned long keys[KEY_MAX / (8 * sizeof(long)) + 1] = {};
		if (ioctl(fd, EVIOCGKEY(sizeof keys), keys) >= 0)
		{
			for (unsigned long w : keys) if (w) rest = false;
			unsigned long abs[ABS_MAX / (8 * sizeof(long)) + 1] = {};
			if (rest && !touch) ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs);
			const bool rightStick = testBit(abs, ABS_RX) && testBit(abs, ABS_RY);
			static const int axes[] = { ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ, ABS_HAT0X, ABS_HAT0Y };
			for (int a : axes)
			{
				input_absinfo ai = {};
				if (!rest || !testBit(abs, a) || ioctl(fd, EVIOCGABS(a), &ai) != 0) continue;
				if (absPushed(a, rightStick, ai.minimum, ai.maximum, ai.value)) rest = false;
			}
		}
		::close(fd);
		return rest;
	}

	void Input::grab(bool on)
	{
		grabbed = on;
		for (auto& d : devs)
		{
			if (d.shared || d.ours == on) continue;
			// (a device another program has grabbed already says EBUSY: left, it sends the menu nothing either)
			if (!on) { ioctl(d.fd, EVIOCGRAB, 0); d.ours = false; }
			else if (atRest(d.node, d.touch)) d.ours = ioctl(d.fd, EVIOCGRAB, 1) == 0;
		}
	}

	void Input::close()
	{
		for (auto& d : devs) ::close(d.fd);
		devs.clear();
		if (live == this) live = nullptr;
		if (watch >= 0) ::close(watch);
		watch = -1;
	}

	int Input::fds(int* out, int max) const
	{
		int n = 0;
		for (auto& d : devs) if (n < max) out[n++] = d.fd;
		if (watch >= 0 && n < max) out[n++] = watch;
		return n;
	}

	bool Input::hasTouch(int screen) const
	{
		for (auto& d : devs) if (d.touch && d.screen == screen) return true;
		return false;
	}

	void Input::read(int fd, const std::function<void(const InputEvent&)>& sink)
	{
		if (fd == watch)
		{
			char buf[4096];
			while (::read(fd, buf, sizeof buf) > 0) {}
			rescan = true;
			return;
		}
		Dev* dv = nullptr;
		for (auto& d : devs) if (d.fd == fd) dv = &d;
		if (!dv) return;
		// a device that went away: its next read fails, and the rescan drops it
		input_event ev[64];
		ssize_t n;
		while ((n = ::read(fd, ev, sizeof ev)) > 0)
		{
			// the events' times (CLOCK_REALTIME, evdev's default) on the menu's clock (CLOCK_MONOTONIC)
			timespec rt, mt;
			clock_gettime(CLOCK_REALTIME, &rt);
			clock_gettime(CLOCK_MONOTONIC, &mt);
			double off = (mt.tv_sec - rt.tv_sec) * 1000.0 + (mt.tv_nsec - rt.tv_nsec) / 1e6;
			auto sink1 = [&](InputEvent& o, const input_event& e) { o.t = e.input_event_sec * 1000.0 + e.input_event_usec / 1000.0 + off; sink(o); };
			for (int i = 0; i < n / (int)sizeof(input_event); i++)
			{
				const input_event& e = ev[i];
				if (dv->touch)
				{
					// type B: only the first finger down is followed; a second one's moves and its lift change nothing, and
					// the touch ends when the first one's TRACKING_ID goes to -1 (CORE-05). ABS_X/Y (the kernel's pointer
					// emulation) and BTN_TOUCH (down while any finger is) are left to the slots
					if (dv->mt && e.type == EV_ABS)
					{
						const bool inSlot = dv->slot >= 0 && dv->slot < 16;
						if (e.code == ABS_MT_SLOT) { dv->slot = e.value; continue; }
						if (e.code == ABS_MT_TRACKING_ID)
						{
							if (e.value >= 0 && dv->primary < 0)
							{
								dv->primary = dv->slot; dv->down = true;
								if (inSlot) { dv->x = dv->sx[dv->slot]; dv->y = dv->sy[dv->slot]; dv->moved = true; }
							}
							else if (e.value < 0 && dv->slot == dv->primary) { dv->primary = -1; dv->down = false; }
							continue;
						}
						if (e.code == ABS_MT_POSITION_X || e.code == ABS_MT_POSITION_Y)
						{
							const bool isX = e.code == ABS_MT_POSITION_X;
							if (inSlot) (isX ? dv->sx : dv->sy)[dv->slot] = e.value;
							if (dv->slot == dv->primary) { (isX ? dv->x : dv->y) = e.value; dv->moved = true; }
							continue;
						}
						if (e.code == ABS_X || e.code == ABS_Y) continue;
					}
					if (dv->mt && e.type == EV_KEY && e.code == BTN_TOUCH) continue;
					if (e.type == EV_ABS && (e.code == ABS_MT_POSITION_X || e.code == ABS_X)) { dv->x = e.value; dv->moved = true; }
					else if (e.type == EV_ABS && (e.code == ABS_MT_POSITION_Y || e.code == ABS_Y)) { dv->y = e.value; dv->moved = true; }
					else if (e.type == EV_ABS && e.code == ABS_MT_TRACKING_ID && e.value < 0) dv->down = false;
					else if (e.type == EV_KEY && (e.code == BTN_TOUCH || (dv->pointer && e.code == BTN_LEFT))) dv->down = e.value != 0;
					else if (e.type == EV_SYN && e.code == SYN_REPORT)
					{
						if (dv->screen >= 0 && dv->screen < 2)	// (the test page's dot: where the finger is on its panel)
						{
							PadView& pv = inputPad();
							pv.touch[dv->screen].down = dv->down;
							float fx = dv->maxX > dv->minX ? (float)(dv->x - dv->minX) / (dv->maxX - dv->minX) : 0;
							float fy = dv->maxY > dv->minY ? (float)(dv->y - dv->minY) / (dv->maxY - dv->minY) : 0;
							if (touchTurn[dv->screen] > 0) outputTouch(touchTurn[dv->screen], fx, fy);
							pv.touch[dv->screen].x = fx; pv.touch[dv->screen].y = fy;
							pv.serial++;
						}
						InputEvent o;
						o.screen = dv->screen;
						float sx = dv->maxX > dv->minX ? (float)pw / (dv->maxX - dv->minX + 1) : 1;
						float sy = dv->maxY > dv->minY ? (float)ph / (dv->maxY - dv->minY + 1) : 1;
						o.x = (dv->x - dv->minX) * sx; o.y = (dv->y - dv->minY) * sy;
						if (touchToCanvas && dv->screen >= 0 && dv->screen < 2)
						{
							// the touchscreen spans the panel; the panel shows the canvas fitted (panelfit.h)
							bool wide = dv->maxX - dv->minX > dv->maxY - dv->minY;
							bool in = touchToCanvas(dv->screen, o.x / pw, o.y / ph, wide, o.x, o.y);
							if (dv->down && !dv->wasDown) dv->outside = !in;
							if (dv->outside)
							{
								// a touch that began in the bars round the picture: none of it is the menu's
								if (!dv->down) dv->outside = false;
								dv->wasDown = dv->down;
								dv->moved = false;
								continue;
							}
							if (in) { dv->lastX = o.x; dv->lastY = o.y; }
							else
							{
								// dragged out into the bars: it stays at its last place inside, and is let go there
								o.x = dv->lastX; o.y = dv->lastY;
								if (dv->down) { dv->moved = false; continue; }
							}
						}
						if (dv->down && !dv->wasDown) { o.type = InputEvent::TOUCH_DOWN; sink1(o, e); }
						else if (dv->down && dv->moved) { o.type = InputEvent::TOUCH_MOVE; sink1(o, e); }
						else if (!dv->down && dv->wasDown) { o.type = InputEvent::TOUCH_UP; sink1(o, e); }
						dv->wasDown = dv->down;
						dv->moved = false;
					}
					continue;
				}
				if (e.type == EV_KEY && e.code < 0x300 && e.value != 2) { inputPad().key[e.code] = e.value != 0; inputPad().serial++; }
				if (e.type == EV_ABS && dv->stick && PadView::slot(e.code) >= 0) { inputPad().axis[PadView::slot(e.code)] = e.value; inputPad().serial++; }
				if (e.type == EV_KEY && dv->keyboard && (e.code == KEY_LEFTSHIFT || e.code == KEY_RIGHTSHIFT)) dv->shift = e.value != 0;
				if (e.type == EV_KEY && (e.value != 2 || (dv->keyboard && e.code == KEY_BACKSPACE)))
				{
					// (a keyboard's key also says what it types: the menu's text fields take it; a held Backspace repeats)
					const char ch = dv->keyboard && e.value ? keyText(e.code, dv->shift) : 0;
					Key k = mapKey(e.code);
					if (k == Key::NONE && !ch && !(dv->keyboard && e.code == KEY_BACKSPACE)) continue;
					InputEvent o;
					o.type = e.value ? InputEvent::PRESS : InputEvent::RELEASE;
					o.key = e.value == 2 ? Key::NONE : k;	// (a repeat is the text field's only)
					o.code = e.code;
					o.ch = ch;
					sink1(o, e);
				}
				else if (e.type == EV_ABS && dv->stick && (e.code == ABS_X || e.code == ABS_Y))
				{
					// past half way out the direction is pressed, back under a third it is let go (a deadzone round the
					// centre, and no flicker at the edge); the main loop's repeat makes a held stick scroll as a held d-pad
					int a = e.code == ABS_Y, dir = stickStep(dv->stickDir[a], e.value - dv->stickMid[a], dv->stickHalf[a]);
					if (dir == dv->stickDir[a]) continue;
					Key neg = a ? Key::UP : Key::LEFT, pos = a ? Key::DOWN : Key::RIGHT;
					if (dv->stickDir[a] != 0) { InputEvent o; o.type = InputEvent::RELEASE; o.key = dv->stickDir[a] < 0 ? neg : pos; sink1(o, e); }
					if (dir != 0) { InputEvent o; o.type = InputEvent::PRESS; o.key = dir < 0 ? neg : pos; sink1(o, e); }
					dv->stickDir[a] = dir;
				}
				else if (e.type == EV_ABS && (e.code == ABS_HAT0X || e.code == ABS_HAT0Y))
				{
					int& last = e.code == ABS_HAT0X ? dv->hatX : dv->hatY;
					Key neg = e.code == ABS_HAT0X ? Key::LEFT : Key::UP, pos = e.code == ABS_HAT0X ? Key::RIGHT : Key::DOWN;
					if (last != 0) { InputEvent o; o.type = InputEvent::RELEASE; o.key = last < 0 ? neg : pos; sink1(o, e); }
					if (e.value != 0) { InputEvent o; o.type = InputEvent::PRESS; o.key = e.value < 0 ? neg : pos; sink1(o, e); }
					last = e.value;
				}
			}
		}
		// (a grab that waited for this device to be let go)
		if (grabbed) grab(true);
	}
}
