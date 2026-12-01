// the menu at rest giving the heap's free memory back (heaprest.h): once for memory a trim can't shrink, again only when
// more is freed, never for little
#include "heaprest.h"
#include <cstdio>
using banana::HeapRest;
static int fails = 0;
static void check(bool ok, const char* what) { if (!ok) { fprintf(stderr, "FAIL heaprest: %s\n", what); fails++; } }
int main()
{
	const size_t MB = 1 << 20;
	HeapRest h;
	check(!h.due(10 * MB), "a trim for 10 MB free");
	check(h.due(30 * MB), "no trim for 30 MB free");
	h.trimmed(22 * MB);	// (22 MB that stays free after the trim: pages already given back)
	int again = 0;
	for (int i = 0; i < 100; i++) if (h.due(22 * MB)) again++;	// (a look every 10 s, ~17 minutes)
	check(again == 0, "the same 22 MB trimmed again and again");
	check(!h.due(25 * MB), "a trim for 3 MB more freed");
	check(h.due(31 * MB), "no trim for 9 MB more freed");
	h.trimmed(22 * MB);
	check(!h.due(12 * MB), "a trim under 16 MB free");	// (reused: kept follows down to 12)
	check(h.due(20 * MB), "no trim for 8 MB freed after memory was reused");
	if (!fails) fprintf(stderr, "heaprest: all passed\n");
	return fails ? 1 : 0;
}
