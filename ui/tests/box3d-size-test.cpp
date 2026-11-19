// box3d-size-test: one system's boxes all the same height on screen whatever their covers' shapes (a GBA list mixes
// square US covers with tall Japanese ones; a box fitted to each cover's own shape grew and shrank while scrolling).
// A box too wide for the frame at that height still fits it.
#include "box3d.h"
#include <cmath>
#include <cstdio>
using namespace banana;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL box3d-size: " __VA_ARGS__); fprintf(stderr, "\n"); fails++; } } while (0)
static float heightPx(const char* shape, int aw, int ah, int W, int H, BoxPlace& p)
{
	BoxPose pose;
	if (!placeBox(shape, aw, ah, pose, W, H, p)) return -1;
	return p.H * p.scale;
}
int main()
{
	const int W = 600, H = 616;
	for (const char* shape : { "card-gb", "card-snes", "card-nes", "card-n64" })
	{
		BoxPlace a, b, c;
		float sq = heightPx(shape, 1000, 1000, W, H, a);		// a US GBA cover
		float tall = heightPx(shape, 720, 1000, W, H, b);	// a Japanese one
		float wide = heightPx(shape, 1080, 1000, W, H, c);	// a little wider
		CHECK(std::fabs(sq - tall) <= 2 && std::fabs(sq - wide) <= 2, "%s heights differ: square %.1f tall %.1f wide %.1f", shape, sq, tall, wide);
		// a very wide cover still fits the frame
		rnds::Bitmap art;
		art.w = 400; art.h = 200; art.px.assign((size_t)400 * 200 * 4, 200);
		rnds::Bitmap out = renderBox(shape, art, BoxPose{}, W, H);
		CHECK(!out.empty() && out.w <= W && out.h <= H, "%s a 2:1 cover does not fit: %dx%d", shape, out.w, out.h);
	}
	// a case (a DS keep case) the same size whatever its cover
	BoxPlace e, f;
	float ds1 = heightPx("ds", 1000, 900, W, H, e), ds2 = heightPx("ds", 1000, 1000, W, H, f);
	CHECK(std::fabs(ds1 - ds2) <= 1, "ds case heights differ: %.1f %.1f", ds1, ds2);
	if (!fails) printf("box3d-size: ok\n");
	return fails ? 1 : 0;
}
