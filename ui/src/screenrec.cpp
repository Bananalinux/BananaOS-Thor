// banana-ui: screenrec.h
#include "screenrec.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <mutex>
#include <thread>
#include <unistd.h>
#include <vector>

namespace banana
{
	namespace screenrec
	{
		namespace
		{
			std::mutex m;
			std::vector<uint32_t> pic;	// the latest frame, half size, the screens side by side
			int W = 0, H = 0;
			bool have = false, started = false;
			const char* path() { const char* p = getenv("BANANA_RECORD"); return p && *p ? p : nullptr; }
			void writer()
			{
				std::vector<uint32_t> out;
				int fd = -1;
				auto next = std::chrono::steady_clock::now();
				for (;;)
				{
					next += std::chrono::microseconds(33333);
					std::this_thread::sleep_until(next);
					{
						std::lock_guard<std::mutex> l(m);
						if (!have) continue;
						out = pic;
					}
					if (fd < 0)
					{
						fd = ::open(path(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);	// (no reader yet: tried again next time)
						if (fd < 0) continue;
						fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
					}
					const char* p = (const char*)out.data();
					size_t left = out.size() * 4;
					while (left > 0)
					{
						ssize_t n = ::write(fd, p, left);
						if (n <= 0) { ::close(fd); fd = -1; break; }	// (the reader went: wait for another)
						p += n; left -= (size_t)n;
					}
					if (fd < 0) next = std::chrono::steady_clock::now();
				}
			}
		}

		bool active() { return path() != nullptr; }

		void frame(const uint32_t* top, int tw, int th, const uint32_t* bot, int bw, int bh)
		{
			if (!top || !bot || tw <= 0 || bw <= 0) return;
			const int w = (tw + bw) / 2 & ~1, h = std::max(th, bh) / 2 & ~1;
			std::lock_guard<std::mutex> l(m);
			if (!started)
			{
				signal(SIGPIPE, SIG_IGN);
				std::thread(writer).detach();
				started = true;
				fprintf(stderr, "banana-ui: screenrec: %d x %d to %s\n", w, h, path());
			}
			if (w != W || h != H) { W = w; H = h; pic.assign((size_t)W * H, 0); }
			// (every other pixel of every other row: enough for a demo, ~1 ms)
			for (int y = 0; y < H; y++)
			{
				uint32_t* d = &pic[(size_t)y * W];
				if (y * 2 < th) { const uint32_t* s = top + (size_t)(y * 2) * tw; for (int x = 0; x < tw / 2; x++) d[x] = s[x * 2]; }
				if (y * 2 < bh) { const uint32_t* s = bot + (size_t)(y * 2) * bw; for (int x = 0; x < bw / 2 && tw / 2 + x < W; x++) d[tw / 2 + x] = s[x * 2]; }
			}
			have = true;
		}
	}
}
