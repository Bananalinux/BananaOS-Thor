#include "refresh.h"
#include <cstdlib>
#include <fstream>

namespace banana
{
	int pickRefresh(const std::vector<ModeRate>& modes, int w, int h, int want)
	{
		if (want <= 0) return -1;
		int best = -1;
		for (int i = 0; i < (int)modes.size(); i++)
		{
			if (modes[i].w != w || modes[i].h != h) continue;
			if (best < 0 || std::abs(modes[i].hz - want) < std::abs(modes[best].hz - want)) best = i;
		}
		return best;
	}

	int chooseRefresh(const std::vector<ModeRate>& modes, int autoAt, int w, int h, int want)
	{
		if (want > 0) return pickRefresh(modes, w, h, want);
		return autoAt >= 0 && autoAt < (int)modes.size() && modes[autoAt].w == w && modes[autoAt].h == h ? autoAt : -1;
	}

	int refreshWanted(const std::string& dataDir)
	{
		const char* d = getenv("BANANA_DATA");
		std::ifstream f((dataDir.empty() ? std::string(d && *d ? d : "/data/banana") : dataDir) + "/settings.conf");
		std::string l;
		int hz = 0;
		while (std::getline(f, l))
		{
			const size_t eq = l.find('=');
			if (eq == std::string::npos || l[0] == '#') continue;
			std::string k = l.substr(0, eq);
			while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
			if (k == "refresh_top") hz = atoi(l.c_str() + eq + 1);	// (auto: 0; the last line wins)
		}
		{ const char* r = getenv("BANANA_RUN"); std::ifstream a(std::string(r && *r ? r : "/run/banana") + "/refresh-ask"); int ask = 0; if (a >> ask && ask > 0) hz = ask; }	// (stream B: the battery saver's 60 Hz while it is on, over refresh_top)
		return hz;
	}

	bool gamesOnMonitor(const std::string& dataDir)
	{
		const char* d = getenv("BANANA_DATA");
		std::ifstream f((dataDir.empty() ? std::string(d && *d ? d : "/data/banana") : dataDir) + "/settings.conf");
		std::string l;
		bool on = false;
		while (std::getline(f, l))
		{
			const size_t eq = l.find('=');
			if (eq == std::string::npos || l[0] == '#') continue;
			std::string k = l.substr(0, eq), v = l.substr(eq + 1);
			while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
			v.erase(0, v.find_first_not_of(" \t"));
			v.erase(v.find_last_not_of(" \t\r") + 1);
			if (k == "games_on_monitor") on = v == "on";
		}
		return on;
	}
}
