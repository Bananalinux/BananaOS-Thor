#pragma once
// banana-ui: buttons and touch from evdev. Every input device that has buttons or a touchscreen is opened; the
// buttons are mapped to the UI's (Nintendo layout, as the RG DS's joypad driver reports them), and the touchscreen
// on the bottom panel's I2C bus becomes taps and drags on screen 1.
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace banana
{
	enum class Key { NONE, LEFT, RIGHT, UP, DOWN, A, B, X, Y, L, R, START, SELECT, MENU, OTHER };	// (OTHER: back, L3, R3 - the menu's no use; the game panel's by code)

	struct InputEvent
	{
		enum Type { PRESS, RELEASE, TOUCH_DOWN, TOUCH_MOVE, TOUCH_UP } type;
		Key key = Key::NONE;
		int code = 0;			// the evdev code of a button (L2 and L, back: the game panel's Companion button)
		char ch = 0;			// a keyboard's key: the character it types (US layout, Shift held or not), else 0
		int screen = 1;
		float x = 0, y = 0;		// panel px
		double t = 0;			// when the kernel had it: CLOCK_MONOTONIC ms (BANANA_FRAME_STATS's press-to-panel delay)
	};

	// one stick axis as a d-pad direction: dir held now (-1, 0, 1), v the axis from its centre, half its half range.
	// Pressed past half way out, let go back under a third (a deadzone, and no flicker at the edge); flicked straight
	// to the other side, the other direction
	int stickStep(int dir, int v, int half);
	// an axis pushed over half way out, of a device at rest otherwise (before the menu takes it for itself). ABS_Z and
	// ABS_RZ are triggers, resting at their lowest value, only on a pad whose right stick is on ABS_RX/RY (rightStick);
	// without those they are the right stick itself (many pads: 0..255, at rest 128), resting in the middle as the others
	bool absPushed(int axis, bool rightStick, int lo, int hi, int value);
	// a button's evdev code as the menu's key (the face buttons by BANANA_CONFIRM, as a press is read)
	Key inputKey(int code);
	// a keyboard key's character (a USB or Bluetooth keyboard typing in the menu's text fields): the US layout, with
	// Shift or not; 0 for a key that types nothing
	char keyText(int code, bool shift);
	// a key code that is the Home button (hw.conf HW_HOME_KEY): read as Key::OTHER when it is no button of the menu's,
	// so its device is opened and its presses reach the Home button's timing (the AYN key's KEY_F24, gpio-keys)
	void inputHomeCode(int code);
	// hw.conf's HW_HOME_KEY ("316,194": kernel key codes, comma-separated) as codes; the pad's BTN_MODE (316) when it
	// names none. (Inline: Android's build has no input.cpp. None readable was 1 before, KEY_ESC: a keyboard's Esc took
	// the menu over a game)
	inline std::vector<int> parseHomeKeys(const std::string& hk)
	{
		std::vector<int> v;
		for (size_t a = 0; a <= hk.size(); )
		{
			size_t b = hk.find(',', a);
			if (b == std::string::npos) b = hk.size();
			const int c = atoi(hk.substr(a, b - a).c_str());
			if (c > 0 && c < 0x300) v.push_back(c);	// (0x300: KEY_CNT)
			a = b + 1;
		}
		if (v.empty()) v.push_back(316);
		return v;
	}

	// what the pads and touchscreens are doing now, raw (Settings > System > Controls' test page, settings_controls.cpp):
	// the first pad's six axes with their ranges (ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ: the AYN Thor's sticks and
	// analog triggers), every key's state by code, and a finger on each screen as a fraction of its touchscreen
	struct PadView
	{
		enum { LX, LY, L2, RX, RY, R2, AXES };
		int axis[AXES] = {}, lo[AXES] = {}, hi[AXES] = {};
		bool has[AXES] = {};
		bool key[0x300] = {};	// (KEY_CNT)
		struct { bool down = false; float x = 0, y = 0; } touch[2];
		unsigned serial = 0;	// changes with anything above: the page redraws
		// an evdev axis code's slot, -1 for one not shown
		static int slot(int code) { switch (code) { case 0: return LX; case 1: return LY; case 2: return L2; case 3: return RX; case 4: return RY; case 5: return R2; default: return -1; } }
	};
	PadView& inputPad();
	// the right stick and the triggers read too while a page shows them (they are masked off otherwise: a stick that
	// jitters at rest woke the idle menu ~110 times a second, the RG DS Plus's)
	void inputRawAxes(bool on);
	// Settings > System > Menu ticks (off by default): a press in the menu felt as a short tick of the pad's motor (the
	// first device that vibrates, FF_PERIODIC; BANANA_PAD_DEV: another /dev/input). inputTick() plays one while on and
	// counts it (inputTicks() reads the count: the tests', where there is no motor)
	// the pads open now, by name, in the order the kernel registered them (eventN), the handheld's own first as it is
	// there from the boot (Settings > System > Pads; BANANA_PADS: a comma-separated stand-in, the tests')
	std::vector<std::string> inputPads();
	void inputTicksOn(bool on);
	void inputTick();
	unsigned inputTicks();

	// where a Home + button shortcut (Settings > System > Hotkeys) is done: the emulator's command pipe (RetroArch's
	// save, load, fast-forward: its command in *cmd), the menu itself (a screenshot of both screens: stream A's
	// takeScreenshot, as the quick menu's tile; the monitor strip on the game panel: stream B's toggleMonitorStrip),
	// or the home-shortcut tool (the brightness); none for off or nothing
	enum class HomeRoute { NONE, PIPE, MENU, STRIP, TOOL };
	inline HomeRoute homeRoute(const std::string& a, const char** cmd = nullptr)
	{
		const char* c = a == "save" ? "SAVE_STATE\n" : a == "load" ? "LOAD_STATE\n" : a == "ffwd" ? "FAST_FORWARD\n" : nullptr;
		if (cmd) *cmd = c;
		if (a.empty() || a == "off") return HomeRoute::NONE;
		if (c) return HomeRoute::PIPE;
		if (a == "screenshot") return HomeRoute::MENU;
		if (a == "strip") return HomeRoute::STRIP;
		return HomeRoute::TOOL;
	}

	// the Home button with the menu over a frozen game (held): it puts the game back, unless the menu is locked (stream
	// D's Lock: the sequence is asked for first, and Home mustn't be a way round it)
	inline bool homeResumes(bool held, bool homeButton, bool locked) { return held && homeButton && !locked; }

	// the Home button's timing over a game (main.cpp): a tap, pressed and let go with nothing else pressed meanwhile, asks
	// for the quick menu (2); held two seconds alone, the whole menu (1). Another button (or the stick, the d-pad) pressed
	// while Home is down makes it a combination - an emulator's hotkey (Home + Start quits RetroArch on the AYN Thor,
	// Guide + Start Dolphin) - and neither: the game had the presses, the menu keeps out of it
	struct HomeTap
	{
		const std::vector<int>* codes = nullptr;	// (the Home button's key codes)
		double down = 0;	// when Home went down, 0 while it isn't (or since another button joined it)
		int ask = 0;	// 1 the menu (held), 2 the quick menu (a tap)
		int combo = 0;	// the button pressed with Home, by code (an owner's shortcut: Settings > System > Hotkeys)
		void event(const InputEvent& ev, double now)
		{
			if (!codes) return;
			if (std::find(codes->begin(), codes->end(), ev.code) == codes->end())
			{
				if (down > 0 && ev.type == InputEvent::PRESS) { down = 0; combo = ev.code; }
				return;
			}
			if (ev.type == InputEvent::PRESS) down = now;
			else if (ev.type == InputEvent::RELEASE && down > 0) { down = 0; ask = 2; }
		}
		// (held 2 s: the owner's call, 2026-11-14: the Thor menu on one press, and an easy way out of a game)
		void tick(double now) { if (down > 0 && now - down >= 2000) { down = 0; ask = 1; } }
		int take() { int a = ask; ask = 0; return a; }
		int takeCombo() { int c = combo; combo = 0; return c; }
	};

	class Input
	{
	public:
		~Input() { close(); }
		// bottomTouch: a fragment of the bottom touchscreen's device path ("fe5e0000.i2c")
		void open(const std::string& bottomTouch, int panelW, int panelH);
		void close();
		// a device came or went in /dev/input (watched with inotify): open() again to take it
		bool rescanDue() { bool r = rescan; rescan = false; return r; }
		int fds(int* out, int max) const;	// the device and watch fds, up to max: no allocation in the frame loop
		// a touchscreen on that screen (0 top, 1 bottom): the RG DS has one on each, the RG DS Plus only the bottom one
		bool hasTouch(int screen) const;
		// read what is waiting on fd; events go to sink
		void read(int fd, const std::function<void(const InputEvent&)>& sink);
		// panels of another size than the canvas or turned (the AYN Thor, panelfit.h): a touch on screen s, as a
		// fraction of its touchscreen's range and whether that range is wider than tall, to the canvas; false in the
		// bars around the picture. Unset: the touchscreen spans the canvas (the RG DS)
		void mapTouch(std::function<bool(int, float, float, bool, float&, float&)> toCanvas) { touchToCanvas = std::move(toCanvas); }
		// a compositor's turn of screen s's touches (panelfit.h's touchTurn): the Controls test page's dot (PadView) is
		// put where the finger is on the screen, as the menu's touches are
		void turnTouch(int s, int transform) { if (s == 0 || s == 1) touchTurn[s] = transform; }
		// the buttons and touchscreens the menu's alone (EVIOCGRAB) while it is up over a stopped game: the game has the
		// same devices open, and what is pressed in the menu would wait there for it. Not a device with the power or a
		// volume key or a switch (the lid): bananad reads those too, and a grab would take them from it. A device with
		// something held (the Home button itself, a stick pushed) is taken once it is let go: the game must get that
		// release, or the button stays down in it. Kept over a rescan (open() again)
		void grab(bool on);
		void rawAxes(bool on);	// (inputRawAxes, on the devices open now and later)

	private:
		struct Dev
		{
			int fd = -1;
			std::string node;		// its /dev/input path (grab's look at what is held opens it again)
			bool keyboard = false, shift = false;	// a keyboard (it has KEY_A): its keys type, Shift held now
			bool shared = false;	// (bananad's too: never grabbed)
			bool ours = false;		// grabbed now
			bool touch = false, pointer = false;	// pointer: an absolute pointer whose button is BTN_LEFT
			int screen = 1;
			int minX = 0, maxX = 0, minY = 0, maxY = 0;
			int x = 0, y = 0;
			bool down = false, wasDown = false, moved = false;
			// a type-B multitouch screen (ABS_MT_SLOT): the first finger down owns the touch, the others are left alone
			// until it lifts (CORE-05). slot: the slot the kernel's events are about now; primary: the owner's (-1 none);
			// sx/sy: each slot's last position (the kernel sends none that didn't change, per slot: seeded at open)
			bool mt = false;
			int slot = 0, primary = -1;
			int sx[16] = {}, sy[16] = {};
			bool outside = false;	// this touch began in the bars round a fitted picture: none of it is the menu's
			float lastX = 0, lastY = 0;	// (a fitted picture: the touch's last place inside it, in canvas px)
			int hatX = 0, hatY = 0;
			// the left stick as a d-pad (ABS_X/ABS_Y of a pad: the RG DS's retrogame_joypad, -1800..1800 at rest 0):
			// its centre and half range, and which way each axis is held now (-1, 0, 1)
			bool stick = false;
			int stickMid[2] = { 0, 0 }, stickHalf[2] = { 1, 1 }, stickDir[2] = { 0, 0 };
		};
		std::vector<Dev> devs;
		int pw = 640, ph = 480;
		std::function<bool(int, float, float, bool, float&, float&)> touchToCanvas;
		int touchTurn[2] = { 0, 0 };
		int watch = -1;
		bool rescan = false, grabbed = false;
	};
}
