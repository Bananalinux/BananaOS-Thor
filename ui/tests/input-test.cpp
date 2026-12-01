// the left stick as a d-pad (input.cpp's stickStep), on the RG DS joypad's range: -1800..1800, at rest 0
#include "input.h"
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/input-event-codes.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
using banana::stickStep;
using banana::inputKey;
using banana::absPushed;
using banana::Key;
using banana::InputEvent;
static int fails;
static void expect(int got, int want, const char* what) { if (got != want) { fprintf(stderr, "FAIL %s: %d, not %d\n", what, got, want); fails++; } }
// CORE-05: two thumbs on a type-B touchscreen (a FIFO of evdev events through the real Input::read). Only the first
// contact is followed: the second's moves and its lift change nothing, and the touch ends when the first one lifts
static std::vector<banana::InputEvent> feed(const std::vector<input_event>& evs)
{
	std::vector<banana::InputEvent> got;
	char dir[] = "/tmp/input-test-XXXXXX";
	if (!mkdtemp(dir)) return got;
	std::string fifo = std::string(dir) + "/touch";
	mkfifo(fifo.c_str(), 0600);
	setenv("BANANA_INPUT_FIFO", fifo.c_str(), 1);
	setenv("BANANA_INPUT_FIFO_TOUCH", "1", 1);
	{
		banana::Input in;
		in.open("", 1024, 1024);
		int w = open(fifo.c_str(), O_WRONLY | O_NONBLOCK);
		for (const input_event& e : evs) (void)!write(w, &e, sizeof e);
		int fds[8], n = in.fds(fds, 8);
		for (int i = 0; i < n; i++) in.read(fds[i], [&](const banana::InputEvent& e) { got.push_back(e); });
		close(w);
	}
	unlink(fifo.c_str());
	rmdir(dir);
	unsetenv("BANANA_INPUT_FIFO");
	unsetenv("BANANA_INPUT_FIFO_TOUCH");
	return got;
}
static void multitouch()
{
	std::vector<input_event> q;
	auto ev = [&](int t, int c, int v) { input_event e = {}; e.type = t; e.code = c; e.value = v; q.push_back(e); };
	auto syn = [&] { ev(EV_SYN, SYN_REPORT, 0); };
	// the first thumb down at 100,100 (with the kernel's pointer emulation: ABS_X/Y, BTN_TOUCH)
	ev(EV_ABS, ABS_MT_SLOT, 0); ev(EV_ABS, ABS_MT_TRACKING_ID, 1); ev(EV_ABS, ABS_MT_POSITION_X, 100); ev(EV_ABS, ABS_MT_POSITION_Y, 100);
	ev(EV_KEY, BTN_TOUCH, 1); ev(EV_ABS, ABS_X, 100); ev(EV_ABS, ABS_Y, 100); syn();
	// a second thumb down at 500,500, moves, and lifts first
	ev(EV_ABS, ABS_MT_SLOT, 1); ev(EV_ABS, ABS_MT_TRACKING_ID, 2); ev(EV_ABS, ABS_MT_POSITION_X, 500); ev(EV_ABS, ABS_MT_POSITION_Y, 500); syn();
	ev(EV_ABS, ABS_MT_POSITION_X, 520); syn();
	ev(EV_ABS, ABS_MT_TRACKING_ID, -1); syn();
	// the first one moves on, then lifts
	ev(EV_ABS, ABS_MT_SLOT, 0); ev(EV_ABS, ABS_MT_POSITION_X, 120); ev(EV_ABS, ABS_X, 120); syn();
	ev(EV_ABS, ABS_MT_TRACKING_ID, -1); ev(EV_KEY, BTN_TOUCH, 0); syn();
	std::vector<banana::InputEvent> got = feed(q);
	expect((int)got.size(), 3, "multitouch: a down, one move, an up");
	if (got.size() == 3)
	{
		expect(got[0].type, banana::InputEvent::TOUCH_DOWN, "multitouch: first a down");
		expect((int)got[0].x, 100, "multitouch: down at x 100");
		expect(got[1].type, banana::InputEvent::TOUCH_MOVE, "multitouch: then a move");
		expect((int)got[1].x, 120, "multitouch: moved to x 120 (not the second thumb's 500 or 520)");
		expect(got[2].type, banana::InputEvent::TOUCH_UP, "multitouch: an up only when the first thumb lifts");
	}
	// the first thumb lifts while the second is down: the touch ends there (no jump to the second), and the second's
	// moves and lift send nothing; then a new touch in slot 1 at the place slot 1 last had (the kernel sends no
	// position for it): down at slot 1's point, not the first thumb's
	q.clear();
	ev(EV_ABS, ABS_MT_SLOT, 0); ev(EV_ABS, ABS_MT_TRACKING_ID, 5); ev(EV_ABS, ABS_MT_POSITION_X, 200); ev(EV_ABS, ABS_MT_POSITION_Y, 300); ev(EV_KEY, BTN_TOUCH, 1); syn();
	ev(EV_ABS, ABS_MT_SLOT, 1); ev(EV_ABS, ABS_MT_TRACKING_ID, 6); ev(EV_ABS, ABS_MT_POSITION_X, 700); ev(EV_ABS, ABS_MT_POSITION_Y, 600); syn();
	ev(EV_ABS, ABS_MT_SLOT, 0); ev(EV_ABS, ABS_MT_TRACKING_ID, -1); syn();
	ev(EV_ABS, ABS_MT_SLOT, 1); ev(EV_ABS, ABS_MT_POSITION_X, 710); syn();
	ev(EV_ABS, ABS_MT_TRACKING_ID, -1); ev(EV_KEY, BTN_TOUCH, 0); syn();
	ev(EV_ABS, ABS_MT_TRACKING_ID, 7); ev(EV_KEY, BTN_TOUCH, 1); syn();
	ev(EV_ABS, ABS_MT_TRACKING_ID, -1); ev(EV_KEY, BTN_TOUCH, 0); syn();
	got = feed(q);
	expect((int)got.size(), 4, "multitouch: the first thumb's down and up, then the retouch's");
	if (got.size() == 4)
	{
		expect(got[0].type, banana::InputEvent::TOUCH_DOWN, "multitouch: down");
		expect(got[1].type, banana::InputEvent::TOUCH_UP, "multitouch: up when the first thumb lifts, the second still down");
		expect((int)got[1].x, 200, "multitouch: let go where the first thumb was (no jump to 700)");
		expect(got[2].type, banana::InputEvent::TOUCH_DOWN, "multitouch: the retouch's down");
		expect((int)got[2].x, 710, "multitouch: the retouch at slot 1's own last x");
		expect((int)got[2].y, 600, "multitouch: the retouch at slot 1's own last y");
		expect(got[3].type, banana::InputEvent::TOUCH_UP, "multitouch: the retouch's up");
	}
}
int main()
{
	multitouch();
	const int H = 1800;
	expect(stickStep(0, 0, H), 0, "at rest");
	expect(stickStep(0, 300, H), 0, "inside the deadzone");
	expect(stickStep(0, 899, H), 0, "just under half way");
	expect(stickStep(0, 1000, H), 1, "past half way: right/down");
	expect(stickStep(0, -1000, H), -1, "past half way: left/up");
	expect(stickStep(1, 700, H), 1, "coming back, over a third: still held");
	expect(stickStep(1, 500, H), 0, "under a third: let go");
	expect(stickStep(1, -1500, H), -1, "flicked to the other side");
	expect(stickStep(-1, -200, H), 0, "back to the middle");
	// what counts as held before the menu takes a pad for itself: sticks and the d-pad from the middle, triggers from
	// their lowest value; Z/RZ are triggers only beside a right stick on RX/RY
	expect(absPushed(ABS_X, true, -1800, 1800, 0), 0, "left stick centred");
	expect(absPushed(ABS_X, true, -1800, 1800, -1000), 1, "left stick pushed");
	expect(absPushed(ABS_X, false, 0, 255, 128), 0, "0..255 left stick centred");
	expect(absPushed(ABS_Z, true, 0, 255, 0), 0, "trigger let go");
	expect(absPushed(ABS_Z, true, 0, 255, 200), 1, "trigger pulled");
	expect(absPushed(ABS_RZ, true, 0, 1023, 300), 1, "trigger over half way");
	expect(absPushed(ABS_Z, false, 0, 255, 128), 0, "right stick on Z centred");
	expect(absPushed(ABS_RZ, false, 0, 255, 127), 0, "right stick on RZ centred");
	expect(absPushed(ABS_Z, false, 0, 255, 255), 1, "right stick on Z pushed");
	expect(absPushed(ABS_RZ, false, 0, 255, 0), 1, "right stick on RZ pushed the other way");
	expect(absPushed(ABS_Z, true, -32768, 32767, 0), 0, "Z from below zero: centred");
	expect(absPushed(ABS_HAT0X, true, -1, 1, 0), 0, "d-pad let go");
	expect(absPushed(ABS_HAT0X, true, -1, 1, -1), 1, "d-pad held");
	expect(absPushed(ABS_RX, true, 0, 0, 0), 0, "an axis without a range");
	// the face buttons: A the right one (the RG DS's), or with BANANA_CONFIRM=south the bottom one (a pad labelled the other
	// way: the AYN Thor's under ROCKNIX's InputPlumber, a DualSense)
	unsetenv("BANANA_CONFIRM");
	expect((int)inputKey(BTN_EAST), (int)Key::A, "east is A");
	expect((int)inputKey(BTN_SOUTH), (int)Key::B, "south is B");
	expect((int)inputKey(BTN_NORTH), (int)Key::X, "north is X");
	setenv("BANANA_CONFIRM", "south", 1);
	expect((int)inputKey(BTN_SOUTH), (int)Key::A, "south confirm: south is A");
	expect((int)inputKey(BTN_EAST), (int)Key::B, "south confirm: east is B");
	expect((int)inputKey(BTN_WEST), (int)Key::X, "south confirm: west is X");
	expect((int)inputKey(BTN_NORTH), (int)Key::Y, "south confirm: north is Y");
	expect((int)inputKey(BTN_START), (int)Key::START, "south confirm: Start as it was");
	unsetenv("BANANA_CONFIRM");
	// hw.conf's HW_HOME_KEY: the codes in order; nothing readable is the pad's BTN_MODE (not 1, a keyboard's Esc)
	{
		auto v = banana::parseHomeKeys("316,102,194");
		expect((int)v.size(), 3, "three Home codes");
		if (v.size() == 3) { expect(v[0], BTN_MODE, "first BTN_MODE"); expect(v[1], KEY_HOME, "then KEY_HOME"); expect(v[2], KEY_F24, "then KEY_F24"); }
		v = banana::parseHomeKeys("");
		expect(v.size() == 1 ? v[0] : -1, BTN_MODE, "an empty HW_HOME_KEY: BTN_MODE");
		v = banana::parseHomeKeys("BTN_MODE");
		expect(v.size() == 1 ? v[0] : -1, BTN_MODE, "a name, not a code: BTN_MODE");
		v = banana::parseHomeKeys("316, 194 ,99999");
		expect((int)v.size(), 2, "spaces read, an out-of-range code left out");
	}
	// the AYN Thor's AYN key (KEY_F24, alone on gpio-keys-ayn): no button of the menu's, read only once hw.conf names it
	// as a Home key, so its device is opened
	expect((int)inputKey(KEY_F24), (int)Key::NONE, "KEY_F24 before it is a Home key");
	banana::inputHomeCode(KEY_F24);
	expect((int)inputKey(KEY_F24), (int)Key::OTHER, "KEY_F24 as a Home key");
	expect((int)inputKey(BTN_MODE), (int)Key::MENU, "BTN_MODE as before");
	// the Home button over a game (HomeTap): a tap the quick menu, held 2 s the menu, with another button neither
	{
		std::vector<int> hk = { BTN_MODE, KEY_F24 };
		auto ev = [](InputEvent::Type t, int code) { InputEvent e; e.type = t; e.code = code; return e; };
		banana::HomeTap h; h.codes = &hk;
		h.event(ev(InputEvent::PRESS, KEY_F24), 1000); h.tick(1200); h.event(ev(InputEvent::RELEASE, KEY_F24), 1300); h.tick(1300);
		expect(h.take(), 2, "a tap: the quick menu");
		expect(h.take(), 0, "asked once");
		h.event(ev(InputEvent::PRESS, BTN_MODE), 5000); h.tick(6999);
		expect(h.take(), 0, "held under 2 s: nothing yet");
		h.tick(7000); h.event(ev(InputEvent::RELEASE, BTN_MODE), 7100);
		expect(h.take(), 1, "held 2 s: the menu, and its release no tap");
		h.event(ev(InputEvent::PRESS, BTN_MODE), 9000); h.event(ev(InputEvent::PRESS, BTN_START), 9100);
		h.event(ev(InputEvent::RELEASE, BTN_START), 9200); h.event(ev(InputEvent::RELEASE, BTN_MODE), 9300);
		expect(h.take(), 0, "Home + Start (RetroArch's quit): no quick menu");
		expect(h.takeCombo(), BTN_START, "... a combination with Start");
		expect(h.takeCombo(), 0, "taken once");
		h.event(ev(InputEvent::PRESS, BTN_MODE), 10000); h.event(ev(InputEvent::PRESS, BTN_TR), 10100); h.tick(13000);
		h.event(ev(InputEvent::RELEASE, BTN_MODE), 13100);
		expect(h.take(), 0, "Home held with R (a hotkey held): no menu");
		h.event(ev(InputEvent::RELEASE, BTN_START), 14000); h.event(ev(InputEvent::PRESS, BTN_MODE), 14100);
		h.event(ev(InputEvent::TOUCH_DOWN, 0), 14150); h.event(ev(InputEvent::RELEASE, BTN_MODE), 14200);
		expect(h.take(), 2, "another button's release or a touch before: still a tap");
		expect(h.takeCombo(), BTN_TR, "(R's combination from before, kept until taken)");
		h.event(ev(InputEvent::PRESS, BTN_DPAD_UP), 15000);
		expect(h.takeCombo(), 0, "a button alone: no combination");
	}
	// a keyboard's keys as text (the US layout): letters, Shift, digits and their symbols, punctuation, space; nothing
	// for a key that types nothing
	{
		std::string t;
		for (int c : { KEY_H, KEY_E, KEY_L, KEY_L, KEY_O, KEY_SPACE, KEY_1, KEY_MINUS, KEY_SEMICOLON, KEY_APOSTROPHE, KEY_GRAVE, KEY_BACKSLASH, KEY_COMMA, KEY_DOT, KEY_SLASH, KEY_RIGHTBRACE }) t += banana::keyText(c, false);
		expect(t == "hello 1-;'`\\,./]", true, "keyText: unshifted");
		t.clear();
		for (int c : { KEY_A, KEY_Z, KEY_2, KEY_0, KEY_EQUAL, KEY_SEMICOLON, KEY_APOSTROPHE, KEY_BACKSLASH, KEY_SLASH, KEY_LEFTBRACE }) t += banana::keyText(c, true);
		expect(t == "AZ@)+:\"|?{", true, "keyText: with Shift");
		expect(banana::keyText(KEY_ENTER, false), 0, "Enter types nothing");
		expect(banana::keyText(KEY_LEFTSHIFT, true), 0, "Shift types nothing");
		expect(banana::keyText(BTN_SOUTH, false), 0, "a pad's button types nothing");
	}
	// Menu ticks: none while off, counted while on (no motor here: BANANA_PAD_DEV an empty folder)
	setenv("BANANA_PAD_DEV", "/nonexistent", 1);
	banana::inputTick();
	expect((int)banana::inputTicks(), 0, "ticks off: none");
	banana::inputTicksOn(true); banana::inputTick(); banana::inputTick();
	expect((int)banana::inputTicks(), 2, "ticks on: each press");
	banana::inputTicksOn(false); banana::inputTick();
	expect((int)banana::inputTicks(), 2, "off again");
	unsetenv("BANANA_PAD_DEV");
	// Home over a held game puts it back, but never past the lock (stream D's finding)
	expect(banana::homeResumes(true, true, false), true, "held, Home: back into the game");
	expect(banana::homeResumes(true, true, true), false, "held and locked: Home doesn't go round the lock");
	expect(banana::homeResumes(false, true, false), false, "not held: nothing to go back to");
	expect(banana::homeResumes(true, false, false), false, "another button: not Home");
	// Home + a button's shortcut: where each is done (the screenshot is the menu's own, not a tool's)
	{
		const char* c = nullptr;
		expect((int)banana::homeRoute("screenshot"), (int)banana::HomeRoute::MENU, "screenshot: the menu takes it");
		expect((int)banana::homeRoute("save", &c), (int)banana::HomeRoute::PIPE, "save: RetroArch's pipe");
		expect(c && std::string(c) == "SAVE_STATE\n", true, "save: SAVE_STATE");
		expect((int)banana::homeRoute("brighter"), (int)banana::HomeRoute::TOOL, "brighter: home-shortcut");
		expect((int)banana::homeRoute("off"), (int)banana::HomeRoute::NONE, "off: nothing");
		expect((int)banana::homeRoute("strip"), (int)banana::HomeRoute::STRIP, "strip: the menu's monitor strip");
	}
	if (!fails) fprintf(stderr, "input-test: all passed\n");
	return fails ? 1 : 0;
}
