#pragma once
// An app that handles the Home button itself while it runs (BananaOS' Artemis on the AYN Thor: Home opens its own
// in-stream menu on the bottom screen): it writes <BANANA_RUN>/home-own, "<pid> <name>", and removes it when it ends.
// While that process lives, the menu's game loop leaves Home taps to it (no quick menu, no stopping the game);
// Home + another button (the owner's shortcuts) stay the menu's. A file whose process is gone counts for nothing.
#include <cstdlib>
#include <fstream>
#include <signal.h>
#include <string>

namespace banana
{
	inline bool homeOwnedByApp(std::string* who = nullptr)
	{
		const char* rd = getenv("BANANA_RUN");
		std::ifstream f(std::string(rd && *rd ? rd : "/run/banana") + "/home-own");
		long pid = 0;
		std::string name;
		if (!(f >> pid) || pid <= 1) return false;
		f >> name;
		if (kill((pid_t)pid, 0) != 0) return false;
		if (who) *who = name.empty() ? std::to_string(pid) : name + " (" + std::to_string(pid) + ")";
		return true;
	}
}
