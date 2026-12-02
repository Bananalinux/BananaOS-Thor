#pragma once
// banana-ui: when the menu at rest gives the heap's free memory back to the system (malloc_trim, main.cpp). Free memory
// that a trim can't make smaller - chunks whose pages are already given back, which glibc still counts as free - used to
// be trimmed again, and logged, every 10 s for good: 22 MB "given back" 8640 times a day in banana-ui.log on the card
// (docs/THOR-QOL-PERF-2026-12.md Q3). Now a trim comes again only when that much more has been freed since the last one.
#include <cstddef>

namespace banana
{
	struct HeapRest
	{
		static constexpr size_t AT_LEAST = (size_t)16 << 20;	// (free in the arenas before a trim is worth it)
		static constexpr size_t MORE = (size_t)8 << 20;			// (and freed since the last trim)
		size_t kept = 0;	// (free memory the last trim left, or less: what was reused since)
		// a look at the heap's free memory: true when a trim is due now
		bool due(size_t freeNow)
		{
			if (freeNow < kept) kept = freeNow;	// (reused since: what is freed from here on counts)
			return freeNow >= AT_LEAST && freeNow >= kept + MORE;
		}
		// a trim done (here or for a game): the free memory it left
		void trimmed(size_t freeAfter) { kept = freeAfter; }
	};
}
