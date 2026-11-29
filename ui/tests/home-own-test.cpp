// home_own.h: an app's <BANANA_RUN>/home-own counts only while its process lives (system/tests/artemis-test.sh builds
// and runs this)
#include "home_own.h"
#include <cstdio>
#include <fstream>
#include <unistd.h>

static int fails = 0;
static void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL home-own: %s\n", what); fails++; } }

int main(int argc, char** argv)
{
	if (argc < 2) return 2;
	const std::string dir = argv[1];
	setenv("BANANA_RUN", dir.c_str(), 1);
	const std::string f = dir + "/home-own";
	unlink(f.c_str());
	check(!banana::homeOwnedByApp(), "no file, and the Home button was an app's");
	std::ofstream(f) << getpid() << " artemis\n";
	std::string who;
	check(banana::homeOwnedByApp(&who), "a live process's file didn't count");
	check(who == "artemis (" + std::to_string(getpid()) + ")", "the owner's name");
	std::ofstream(f) << "999999999 artemis\n";
	check(!banana::homeOwnedByApp(), "a process that is gone still counted");
	std::ofstream(f) << "1\n";
	check(!banana::homeOwnedByApp(), "pid 1 counted");
	std::ofstream(f) << "artemis\n";
	check(!banana::homeOwnedByApp(), "a file with no pid counted");
	unlink(f.c_str());
	if (!fails) std::printf("home-own: all checks passed\n");
	return fails ? 1 : 0;
}
