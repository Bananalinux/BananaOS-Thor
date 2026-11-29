// banana-ui: System > Memory (the AYN Thor): what the RAM holds now, what zram has compressed, and the programs that
// hold the most. Android's "Clean memory" has nothing to match here by design: nothing runs that isn't asked for, and
// the kernel takes back what it needs (zram, MGLRU: thor.conf). Read from /proc and /sys (BANANA_PROC, BANANA_SYS in
// the tests) each time the row is looked at.
#include "settings.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <string>
#include <vector>

namespace banana
{
	static std::string memRoot(const char* env, const char* def) { const char* e = getenv(env); return e && *e ? e : def; }

	// "<used> of <total> GB used, <n> GB compressed into <m>"; help: the largest programs
	std::string Settings::memoryLine(std::string* largest)
	{
		const std::string proc = memRoot("BANANA_PROC", "/proc"), sys = memRoot("BANANA_SYS", "/sys");
		long total = 0, avail = 0;
		{
			std::ifstream f(proc + "/meminfo");
			std::string k; long v; std::string unit;
			while (f >> k >> v) { std::getline(f, unit); if (k == "MemTotal:") total = v; else if (k == "MemAvailable:") avail = v; }
		}
		if (total <= 0) return "";
		char out[160];
		int n = snprintf(out, sizeof out, "%.1f of %.1f GB used", (total - avail) / 1048576.0, total / 1048576.0);
		// zram: mm_stat's first two numbers, the data stored and its compressed size (bytes)
		{
			std::ifstream z(sys + "/block/zram0/mm_stat");
			long long orig = 0, compr = 0;
			if (z >> orig >> compr && orig > 0 && n > 0 && n < (int)sizeof out)
				snprintf(out + n, sizeof out - n, ", %.1f GB compressed into %.1f", orig / 1073741824.0, compr / 1073741824.0);
		}
		if (largest)
		{
			std::vector<std::pair<long, std::string>> ps;
			if (DIR* d = opendir(proc.c_str()))
			{
				while (dirent* e = readdir(d))
				{
					if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
					std::ifstream s(proc + "/" + e->d_name + "/status");
					std::string line, name; long rss = 0;
					while (std::getline(s, line))
					{
						if (line.compare(0, 5, "Name:") == 0) { name = line.substr(5); name.erase(0, name.find_first_not_of(" \t")); }
						else if (line.compare(0, 6, "VmRSS:") == 0) rss = atol(line.c_str() + 6);
					}
					if (rss > 0 && !name.empty()) ps.push_back({ rss, name });
				}
				closedir(d);
			}
			std::sort(ps.begin(), ps.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
			std::string h = "The most: ";
			for (size_t i = 0; i < ps.size() && i < 3; i++)
			{
				char t[96];
				snprintf(t, sizeof t, "%s%s %ld MB", i ? ", " : "", ps[i].second.c_str(), ps[i].first / 1024);
				h += t;
			}
			*largest = ps.empty() ? "What the RAM holds now. Nothing to clean: the kernel takes back what it needs." : h + ".";
		}
		return out;
	}
}
