#pragma once
// banana-ui: which cores a thread runs on, on a chip with fast and slow ones (the AYN Thor's: three Cortex-A510 at
// 2.0 GHz, five big ones at 2.8-3.0 GHz). The frame's threads (the menu's own and the pool that shares its drawing) on
// the fast cores; the picture workers (decoding covers, ray-marching 3D boxes: tens of ms each) on the slow ones, where
// they never take a core from a frame. Scrolling the bottom shelf dropped a frame or three a second at 60 while the
// boxes of the games passed were being made on the same cores (the owner's Thor, 2026-11-23).
// A chip whose cores are all alike (the RG DS's four A55): nothing pinned. BANANA_PIN=0: nothing pinned.
#include <algorithm>
#include <atomic>
#include <ctime>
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
				// (one fast core - the last, the Thor's fastest - goes to the pictures too: on the slow ones alone the
				// shelf's covers came late; on the fast ones' spare time a frame now and then came a refresh late)
				else if (r.fast.size() > 2) { r.slow.push_back(r.fast.back()); r.fast.pop_back(); }
				return r;
			}();
			return s;
		}
		inline void pin(const std::vector<int>& set)
		{
			if (set.empty()) return;
#ifdef __EMSCRIPTEN__
			return;	// (Theme Studio's browser engine: no cores to pin)
#endif
			cpu_set_t m;
			CPU_ZERO(&m);
			for (int c : set) CPU_SET(c, &m);
			sched_setaffinity(0, sizeof m, &m);	// (0: this thread)
		}
		// the frame's threads: the fast cores
		inline void frameThread() { pin(split().fast); }
		// the selection moving: until when (CLOCK_MONOTONIC ms) the picture workers keep off the frames' cores
		inline std::atomic<int64_t>& movingUntil() { static std::atomic<int64_t> t{ 0 }; return t; }
		inline int64_t monoMs() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
		// (the menu's: the selection moved - a press, a swipe; the workers keep to their own cores for ms after it)
		inline void moved(int ms = 250) { movingUntil() = monoMs() + ms; }
		// a picture worker, before each picture, where the chip has both kinds: while the selection moves, the slow
		// cores and the one fast core the frames leave them (a frame a refresh late otherwise); at rest, every core, so
		// the resting game's 3D box is made on a fast one (on the slow ones it came 600 ms after the step: the owner's
		// Thor, 2026-11-23). Pinned again only when that changes
		inline void workerThread()
		{
			if (split().slow.empty()) return;
			thread_local int was = -1;
			const int now = monoMs() < movingUntil() ? 1 : 0;
			if (now == was) return;
			was = now;
			if (now) pin(split().slow);
			else { std::vector<int> all = split().fast; all.insert(all.end(), split().slow.begin(), split().slow.end()); pin(all); }
		}
		// how many threads share a frame: the fast cores' count where the chip has both kinds, else 0 (as before)
		inline int frameThreads() { return (int)split().fast.size(); }
	}
}
