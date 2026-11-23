// retint-test: Display::retintGame (kms.cpp), Night light following the clock while a game runs: a changed tint is
// taken, the same one again is nothing, and with no panel leased the change is the menu's own screen's (drawn again).
// The leased side (the CRTC's colour matrix) needs a display: not here. Prints "retint-test: all passed".
#include "kms.h"
#include <cstdio>

using namespace banana;
static int failed = 0;
static void check(bool ok, const char* what) { if (!ok) { printf("FAIL: %s\n", what); failed++; } }

int main()
{
	Display d;
	NightTint t[2];
	check(!d.retintGame(t), "no tint, none before: nothing to draw again");
	t[0].g = 215; t[0].b = 154;
	check(d.retintGame(t), "the top screen warmer: the menu's own screen drawn again");
	check(d.tintOf(0) == t[0] && d.tintOf(1).none(), "the top's tint taken, the bottom's left");
	check(!d.retintGame(t), "the same again: nothing");
	t[0] = NightTint();
	check(d.retintGame(t) && d.tintOf(0).none(), "the clock past the end: the tint gone");
	// the quick sheet over a game whose CRTC has the tint as its colour matrix: the software pass leaves it untinted
	// (it was tinted twice), and tints it where the CRTC hasn't
	NightTint w; w.g = 215; w.b = 154;
	check(Display::softTint(w, true).none(), "the CRTC's matrix on: no tint in software");
	check(Display::softTint(w, false) == w, "no matrix: the tint in software");
	check(!d.ctmOn[0] && !d.ctmOn[1], "no display: no matrix set");
	// a game lent the monitor (Games on the monitor when docked): its screenshot and its colour matrix follow it to the
	// monitor's CRTC; the bottom screen's, and the top's when not lent, stay the panels'
	check(Display::crtcFor(0, true, 77, 11) == 77, "the top's game on the monitor: the monitor's CRTC");
	check(Display::crtcFor(0, false, 77, 11) == 11, "not lent: the top panel's");
	check(Display::crtcFor(1, true, 77, 22) == 22, "the bottom screen: always its panel's");
	check(Display::crtcFor(0, true, 0, 11) == 11, "no monitor: the panel's");
	check(!d.extGame, "no display: no game on the monitor");
	// (the monitor's colour matrix taken off at open and close: without a display nothing to take off, and no crash)
	check(!d.ctmOff(77), "no display: no matrix taken off");
	if (!failed) printf("retint-test: all passed\n");
	return failed ? 1 : 0;
}
