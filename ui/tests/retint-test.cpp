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
	if (!failed) printf("retint-test: all passed\n");
	return failed ? 1 : 0;
}
