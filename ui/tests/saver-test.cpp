// saver-test: saver.h, what a press or touch does while the screensaver is up, in the menu and over a held game.
// Prints "saver-test: all passed".
#include "saver.h"
#include <cstdio>

using namespace banana;
static int failed = 0;
static void check(bool ok, const char* what) { if (!ok) { printf("FAIL: %s\n", what); failed++; } }

int main()
{
	SaverInput r = saverInput(false, true, false, false);
	check(!r.wake && !r.swallow, "no saver: the press goes on");
	r = saverInput(true, true, false, false);
	check(r.wake && r.swallow, "the menu's saver: a press wakes it and goes no further");
	r = saverInput(true, true, false, true);
	check(r.wake && r.swallow, "over a held game: a press wakes it and goes no further");
	r = saverInput(true, true, true, true);
	check(r.wake && !r.swallow, "over a held game: Home wakes it and brings the game back");
	r = saverInput(true, true, true, false);
	check(r.wake && r.swallow, "in the menu: Home wakes it only");
	r = saverInput(true, false, false, true);
	check(!r.wake && r.swallow, "a release while it is up: nothing, kept");
	if (!failed) printf("saver-test: all passed\n");
	return failed ? 1 : 0;
}
