// the left stick as a d-pad (input.cpp's stickStep), on the RG DS joypad's range: -1800..1800, at rest 0
#include "input.h"
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <linux/input.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
using banana::stickStep;
using banana::inputKey;
using banana::absPushed;
using banana::Key;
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
	if (!fails) fprintf(stderr, "input-test: all passed\n");
	return fails ? 1 : 0;
}
