#pragma once
// banana-ui: which cores a thread runs on, on a chip with fast and slow ones (the AYN Thor's: three Cortex-A510 at
// 2.0 GHz, five big ones at 2.8-3.0 GHz). The frame's threads (the menu's own and the pool that shares its drawing) on
// the fast cores; the picture workers (decoding covers, ray-marching 3D boxes: tens of ms each) on the slow ones, where
// they never take a core from a frame. Scrolling the bottom shelf dropped a frame or three a second at 60 while the
// boxes of the games passed were being made on the same cores (the owner's Thor, 2026-11-23).
// A chip whose cores are all alike (the RG DS's four A55): nothing pinned. BANANA_PIN=0: nothing pinned.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sched.h>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

namespace banana
{
	namespace cores
	{
		struct Split { std::vector<int> fast, slow; };
		// the cores by their top clock: "slow" those under 80 % of the fastest's; empty when they're all alike
		inline const Split& split()
		{
			static const Split s = []
			{
				Split r;
				if (const char* e = getenv("BANANA_PIN")) if (*e == '0') return r;
				const char* sys = getenv("BANANA_SYS");
				std::vector<std::pair<int, long>> f;
				for (int c = 0; c < 64; c++)
				{
					const std::string p = std::string(sys && *sys ? sys : "/sys") + "/devices/system/cpu/cpu" + std::to_string(c) + "/cpufreq/cpuinfo_max_freq";
					FILE* fp = fopen(p.c_str(), "r");
					if (!fp) { if (c > 0 && f.empty()) break; continue; }
					long khz = 0;
					if (fscanf(fp, "%ld", &khz) != 1) khz = 0;
					fclose(fp);
					if (khz > 0) f.push_back({ c, khz });
				}
				long top = 0;
				for (auto& x : f) top = std::max(top, x.second);
				for (auto& x : f) (x.second * 10 < top * 8 ? r.slow : r.fast).push_back(x.first);
				if (r.slow.empty() || r.fast.empty()) { r.slow.clear(); r.fast.clear(); }
				return r;
			}();
			return s;
		}
		inline void pin(const std::vector<int>& set)
		{
			if (set.empty()) return;
			cpu_set_t m;
			CPU_ZERO(&m);
			for (int c : set) CPU_SET(c, &m);
			sched_setaffinity(0, sizeof m, &m);	// (0: this thread)
		}
		// the frame's threads: the fast cores
		inline void frameThread() { pin(split().fast); }
		// a picture worker: the slow cores
		inline void workerThread() { pin(split().slow); }
		// how many threads share a frame: the fast cores' count where the chip has both kinds, else 0 (as before)
		inline int frameThreads() { return (int)split().fast.size(); }
	}
}
