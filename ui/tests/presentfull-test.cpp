// presentfull.h: a compositor window's present is whole on a new surface and for the presents owed after an expose,
// a size change or the menu's wake from under an app (the AYN Thor's stale Discord frame, 2026-11-19); else the
// frame's changed part only
#include "../src/presentfull.h"
#include <cstdio>

static int fails = 0;
static void check(bool ok, const char* what) { if (!ok) { fprintf(stderr, "FAIL %s\n", what); fails++; } }

int main()
{
	banana::PresentFull f;
	int a = 0, b = 0;
	check(f.take(&a), "the first present (a new surface) is whole");
	check(!f.take(&a), "the same surface: the changed part only");
	check(f.take(&b), "a surface made again (another one): whole");
	check(!f.take(&b), "and then the changed part only");
	f.soon();
	check(f.take(&b) && f.take(&b) && f.take(&b), "after soon(): three whole presents");
	check(!f.take(&b), "after them the changed part only");
	f.soon(3); f.take(&b); f.soon(1);
	check(f.take(&b) && f.take(&b) && !f.take(&b), "soon() never shortens what is owed");
	f.soon(2);
	check(f.take(&a) && f.take(&a) && !f.take(&a), "a new surface meanwhile: counted in the owed ones");
	if (!fails) fprintf(stderr, "presentfull: ok\n");
	return fails ? 1 : 0;
}
