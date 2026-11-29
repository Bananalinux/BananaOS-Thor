// box3d-size-test: one system's boxes all the same height on screen whatever their covers' shapes (a GBA list mixes
// square US covers with tall Japanese ones; a box fitted to each cover's own shape grew and shrank while scrolling).
// A box too wide for the frame at that height still fits it.
#include "box3d.h"
#include <cmath>
#include <cstdio>
#include <string>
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
	// (each box's usual cover: a US GBA cover is square, a US NES one portrait, a US SNES / N64 one landscape)
	struct Usual { const char* shape; float aspect; };
	for (const Usual& u : { Usual{ "card-gb", 1.0f }, Usual{ "card-gba", 1.0f }, Usual{ "card-snes", 1.43f }, Usual{ "card-nes", 0.7f }, Usual{ "card-n64", 1.43f },
		Usual{ "card-snes@jp", 0.56f } })
	{
		const char* shape = u.shape;
		BoxPlace a, b, c;
		float sq = heightPx(shape, (int)(1000 * u.aspect), 1000, W, H, a);		// the usual cover
		float tall = heightPx(shape, (int)(720 * u.aspect), 1000, W, H, b);		// a Japanese one, taller
		float wide = heightPx(shape, (int)(1080 * u.aspect), 1000, W, H, c);	// a little wider
		CHECK(std::fabs(sq - tall) <= 2 && std::fabs(sq - wide) <= 2, "%s heights differ: usual %.1f tall %.1f wide %.1f", shape, sq, tall, wide);
		// a very wide cover still fits the frame
		rnds::Bitmap art;
		art.w = 400; art.h = 200; art.px.assign((size_t)400 * 200 * 4, 200);
		rnds::Bitmap out = renderBox(shape, art, BoxPose{}, W, H);
		CHECK(!out.empty() && out.w <= W && out.h <= H, "%s a 2:1 cover does not fit: %dx%d", shape, out.w, out.h);
	}
	// one system's cardboard boxes are one box: the same width and height on screen whatever the cover's shape, the cover
	// fitted onto its front (the owner's Thor, 2026-11-23: a GBA list's boxes changed width with each cover, and a wide
	// cover got the Japanese edition's low box: the box changed size at every step through the list)
	for (const char* shape : { "card-gba", "card-gb", "card-snes", "card-nes", "card-n64", "card-gg" })
	{
		BoxPlace a, b, c;
		heightPx(shape, 1000, 1000, W, H, a); heightPx(shape, 720, 1000, W, H, b); heightPx(shape, 1500, 1000, W, H, c);
		CHECK(std::fabs(a.W * a.scale - b.W * b.scale) <= 1 && std::fabs(a.W * a.scale - c.W * c.scale) <= 1 &&
			std::fabs(a.H * a.scale - b.H * b.scale) <= 1 && std::fabs(a.H * a.scale - c.H * c.scale) <= 1,
			"%s changes size with its cover: %.0fx%.0f, %.0fx%.0f, %.0fx%.0f", shape, a.W * a.scale, a.H * a.scale, b.W * b.scale, b.H * b.scale, c.W * c.scale, c.H * c.scale);
	}
	// and the cover's shape doesn't pick the edition: the game's region does (its file name's), else the system's
	for (float asp : { 0.6f, 1.0f, 1.5f, 2.0f })
	{
		CHECK(boxShapeFor("gba", asp, "") == "card-gba", "gba with a %.1f cover is %s", asp, boxShapeFor("gba", asp, "").c_str());
		CHECK(boxShapeFor("gba", asp, "na") == "card-gba", "gba (na) with a %.1f cover is %s", asp, boxShapeFor("gba", asp, "na").c_str());
		CHECK(boxShapeFor("gba", asp, "jp") == "card-gba@jp", "gba (jp) with a %.1f cover is %s", asp, boxShapeFor("gba", asp, "jp").c_str());
		CHECK(boxShapeFor("snes", asp, "") == "card-snes", "snes with a %.1f cover is %s", asp, boxShapeFor("snes", asp, "").c_str());
	}
	// a system with a case keeps it whatever the cover's shape (a 4:3 screenshot scraped as a DS game's cover)
	for (float asp : { 0.5f, 0.9f, 1.33f, 2.0f })
		for (const char* sys : { "nds", "psx", "ps2", "gamecube", "3ds", "psp" })
		{
			const std::string want = boxShapeFor(sys, 1.0f, ""), got = boxShapeFor(sys, asp, "");
			CHECK(got == want && got != "card", "%s with a %.2f cover is %s, with a square one %s", sys, asp, got.c_str(), want.c_str());
		}
	// a case (a DS keep case) the same size whatever its cover
	BoxPlace e, f;
	float ds1 = heightPx("ds", 1000, 900, W, H, e), ds2 = heightPx("ds", 1000, 1000, W, H, f);
	CHECK(std::fabs(ds1 - ds2) <= 1, "ds case heights differ: %.1f %.1f", ds1, ds2);
	if (!fails) printf("box3d-size: ok\n");
	return fails ? 1 : 0;
}
