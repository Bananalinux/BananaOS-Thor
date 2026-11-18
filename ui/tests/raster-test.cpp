// banana-ui tests: rnds' picture fitting (RndsRaster.h). cover() cut its source from one row (or column) before the
// picture when the float sums came out a hair over its size (120x100 into 120x100: the cut's top at row -1), reading
// memory before the pixels - garbage on the top row, and a crash when the pixels had their own mapping (found
// 2026-11-18 with glibc's mmap threshold lowered, on the AYN Thor's 200x180 covers)
#include "../rnds/RndsRaster.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// a picture whose every row is its own grey (row y: y), opaque
static rnds::Bitmap rows(int w, int h)
{
	rnds::Bitmap b;
	b.w = w; b.h = h;
	b.px.resize((size_t)w * h * 4);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) { uint8_t* p = &b.px[((size_t)y * w + x) * 4]; p[0] = p[1] = p[2] = (uint8_t)y; p[3] = 255; }
	return b;
}

int main()
{
	// the same shape at the same size: the picture itself, row for row
	rnds::Bitmap src = rows(120, 100), out = rnds::cover(src, 120, 100);
	CHECK(out.w == 120 && out.h == 100);
	if (out.w == 120 && out.h == 100)
	{
		CHECK(out.px[0] == 0 && out.px[3] == 255);			// the top row is the picture's top row
		CHECK(out.px[((size_t)99 * 120) * 4] == 99);		// and the bottom row its bottom one
	}
	// pictures of other shapes at their own size, and 102x170 at 120x200 (the same shape): the top row is the picture's
	for (int sw = 100; sw <= 130; sw++)
		for (int sh = 90; sh <= 130; sh += 3)
		{
			rnds::Bitmap o = rnds::cover(rows(sw, sh), sw, sh);
			CHECK(!o.empty() && o.px[0] == 0);
		}
	rnds::Bitmap o = rnds::cover(rows(102, 170), 120, 200);
	CHECK(!o.empty() && o.px[0] <= 1);
	if (fails) { fprintf(stderr, "raster-test: %d failed\n", fails); return 1; }
	fprintf(stderr, "raster-test: all checks passed\n");
	return 0;
}
