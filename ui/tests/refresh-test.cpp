// refresh-test <dir>: refresh.cpp's mode choice and settings.conf's refresh_top. Prints "refresh-test: all passed".
#include "refresh.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

using namespace banana;
static int failed = 0;
static void check(bool ok, const char* what) { if (!ok) { printf("FAIL: %s\n", what); failed++; } }

int main(int argc, char** argv)
{
	const std::string dir = argc > 1 ? argv[1] : "/tmp";
	setenv("BANANA_RUN", dir.c_str(), 1);	// (refresh-ask: this folder's, never the machine's /run/banana)
	// the Thor's top panel as its driver lists it (ICNA3520: 1080x1920 at 120 and 60 Hz), and a smaller mode
	const std::vector<ModeRate> top = { { 1080, 1920, 120 }, { 1080, 1920, 60 }, { 720, 1280, 60 } };
	check(pickRefresh(top, 1080, 1920, 60) == 1, "60 Hz: the 60 Hz mode of the panel's size");
	check(pickRefresh(top, 1080, 1920, 120) == 0, "120 Hz: the 120 Hz mode");
	check(pickRefresh(top, 1080, 1920, 90) == 0 || pickRefresh(top, 1080, 1920, 90) == 1, "90: one of the two");
	check(pickRefresh(top, 1080, 1920, 0) == -1, "auto: no choice made");
	check(pickRefresh(top, 1920, 1080, 60) == -1, "no mode of that size: none");
	// the bottom panel (CH13726A: 60 Hz only): 120 asked gives its 60
	const std::vector<ModeRate> bottom = { { 1080, 1240, 60 } };
	check(pickRefresh(bottom, 1080, 1240, 120) == 0, "a panel with 60 only: its 60");
	{ std::ofstream(dir + "/settings.conf") << "theme = x\nrefresh_top = 120\n"; }
	check(refreshWanted(dir) == 120, "refresh_top = 120 read");
	{ std::ofstream(dir + "/settings.conf") << "refresh_top = auto\n"; }
	check(refreshWanted(dir) == 0, "auto: 0");
	{ std::ofstream(dir + "/settings.conf") << "# refresh_top = 60\n"; }
	check(refreshWanted(dir) == 0, "a comment: 0");
	// Games on the monitor when docked: the lease of the top screen's game goes to the monitor only when it is on
	{ std::ofstream(dir + "/settings.conf") << "games_on_monitor = on\n"; }
	check(gamesOnMonitor(dir), "games_on_monitor = on read");
	{ std::ofstream(dir + "/settings.conf") << "games_on_monitor = off\n"; }
	check(!gamesOnMonitor(dir), "off");
	{ std::ofstream(dir + "/settings.conf") << "theme = x\n"; }
	check(!gamesOnMonitor(dir), "none: off");
	// while the menu runs (Display::refreshCheck, once a second): the mode for what is asked now, the battery saver's
	// refresh-ask over refresh_top, and back to the panel's own (autoAt) when nothing is asked
	{ std::ofstream(dir + "/settings.conf") << "refresh_top = 120\n"; }
	setenv("BANANA_RUN", dir.c_str(), 1);
	{ std::ofstream(dir + "/refresh-ask") << "60\n"; }
	check(refreshWanted(dir) == 60, "the saver's refresh-ask over refresh_top");
	check(chooseRefresh(top, 0, 1080, 1920, refreshWanted(dir)) == 1, "the saver on: the 60 Hz mode");
	remove((dir + "/refresh-ask").c_str());
	check(chooseRefresh(top, 1, 1080, 1920, refreshWanted(dir)) == 0, "the saver off: refresh_top's 120 again");
	{ std::ofstream(dir + "/settings.conf") << "refresh_top = auto\n"; }
	check(chooseRefresh(top, 0, 1080, 1920, refreshWanted(dir)) == 0, "auto: the panel's own mode");
	check(chooseRefresh(top, -1, 1080, 1920, 0) == -1, "auto with the panel's own not known: no change");
	if (!failed) printf("refresh-test: all passed\n");
	return failed ? 1 : 0;
}
