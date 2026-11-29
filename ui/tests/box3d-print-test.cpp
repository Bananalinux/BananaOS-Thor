// box3d-print-test: a box's spine is printed as a real one is, not the front's edge smeared round it: one flat ground
// colour (the one most of the cover's spine-side edge is), the game's title along it; and a sway's poses (the same box
// turned a few degrees more or less, at the box's own scale) are the box's size, so the crossfade between them doesn't
// pump. argv[1]: a font file (the title's).
#include "box3d.h"
#include <cmath>
#include <cstdio>
#include <string>
using namespace banana;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL box3d-print: " __VA_ARGS__); fprintf(stderr, "\n"); fails++; } } while (0)

// a cover: green, its left 4 % (the spine side) red, the lowest 30 % of that strip blue (or all of it white)
static rnds::Bitmap cover(int w, int h, bool white)
{
	rnds::Bitmap a;
	a.w = w; a.h = h; a.px.resize((size_t)w * h * 4);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
		{
			uint8_t* p = &a.px[((size_t)y * w + x) * 4];
			uint32_t c = x >= w / 25 ? 0x20b040 : white ? 0xf4f4f4 : y < h * 7 / 10 ? 0xd02020 : 0x2020d0;
			p[0] = c >> 16; p[1] = (c >> 8) & 255; p[2] = c & 255; p[3] = 255;
		}
	return a;
}
static const uint8_t* px(const rnds::Bitmap& b, int x, int y) { return &b.px[((size_t)y * b.w + x) * 4]; }
// the first opaque pixel of a row from the left
static int leftEdge(const rnds::Bitmap& b, int y)
{
	for (int x = 0; x < b.w; x++) if (px(b, x, y)[3] > 200) return x;
	return -1;
}
// the box's opaque rows, top (y0) to bottom (y1)
static void rowsOf(const rnds::Bitmap& b, int& y0, int& y1)
{
	y0 = y1 = -1;
	for (int y = 0; y < b.h; y++)
		for (int x = 0; x < b.w; x++)
			if (px(b, x, y)[3] > 128) { if (y0 < 0) y0 = y; y1 = y; break; }
}

int main(int argc, char** argv)
{
	const std::string font = argc > 1 ? argv[1] : "";
	BoxPose turned;
	turned.yaw = 60;	// (the spine wide in the picture)
	// (a PS2 spine's ground is the cover's spine-side colour, under its black band at the top; a SNES box's end the same)
	for (const char* shape : { "ps2", "card-snes" })
	{
		// the spine one colour top to bottom: the strip's red, also where its lowest part was blue
		rnds::Bitmap out = renderBox(shape, cover(400, 450, false), turned, 600, 616);
		CHECK(!out.empty(), "%s: no picture", shape);
		if (out.empty()) continue;
		for (float at : { 0.3f, 0.85f })
		{
			const int y = (int)(out.h * at), x0 = leftEdge(out, y);
			CHECK(x0 >= 0, "%s: no box at row %d", shape, y);
			if (x0 < 0) continue;
			const uint8_t* p = px(out, x0 + 10, y);
			CHECK(p[0] > p[2] + 40 && p[0] > p[1] + 40, "%s: the spine at %.0f%% of its height isn't the strip's red (%d,%d,%d): the front's edge carried round",
				shape, at * 100, p[0], p[1], p[2]);
		}
	}
	// the title printed along a white spine (a Wii case's): dark letters on it (none without a title)
	if (!font.empty())
	{
		auto dark = [&](const BoxPrint* pr)
		{
			rnds::Bitmap out = renderBox("wii", cover(400, 450, true), turned, 600, 616, nullptr, pr);
			int n = 0;
			for (int y = out.h / 4; y < out.h * 9 / 10; y++)
			{
				const int x0 = leftEdge(out, y);
				for (int x = x0 + 4; x0 >= 0 && x < x0 + 24 && x < out.w; x++) n += px(out, x, y)[0] < 90;
			}
			return n;
		};
		BoxPrint pr{ "WWWWWWWWWWWW", font };
		const int with = dark(&pr), without = dark(nullptr);
		CHECK(with > 200 && without < 20, "the title isn't printed on the spine (dark px with it %d, without %d)", with, without);
	}
	else fprintf(stderr, "box3d-print: no font given: the title's check skipped\n");
	// a sway's poses: the box turned 4 degrees either way at the box's own scale: the box's size (its nearer corner a
	// little closer: 1.5 % at most), its middle about where the box's is (1 %: the poses are drawn by their models' centres)
	for (const char* shape : { "ds", "psx", "card-gb" })
	{
		rnds::Bitmap art = cover(400, 420, false);
		BoxPose p;
		BoxPlace base;
		CHECK(placeBox(shape, art.w, art.h, p, 600, 616, base), "%s: not placed", shape);
		rnds::Bitmap b0 = renderBox(shape, art, p, 600, 616);
		int a0, a1;
		rowsOf(b0, a0, a1);
		for (float d : { -4.0f, 4.0f })
		{
			BoxPose q = p;
			q.yaw += d; q.scale = base.scale;
			BoxPlace at;
			rnds::Bitmap b1 = renderBox(shape, art, q, 4096, 4096, &at);
			int c0, c1;
			rowsOf(b1, c0, c1);
			CHECK(std::fabs(at.scale - base.scale) < 1e-4f, "%s %+g: the pose's scale %.4f isn't the box's %.4f", shape, d, at.scale, base.scale);
			CHECK(std::abs((c1 - c0) - (a1 - a0)) <= 0.015f * (a1 - a0), "%s %+g: the pose is %d px tall, the box %d", shape, d, c1 - c0 + 1, a1 - a0 + 1);
			CHECK(std::fabs((c0 + c1) / 2.0f - at.cy - ((a0 + a1) / 2.0f - base.cy)) <= 0.01f * (a1 - a0), "%s %+g: the pose's middle is off the box's (%.1f vs %.1f)", shape, d, (c0 + c1) / 2.0f - at.cy, (a0 + a1) / 2.0f - base.cy);
			CHECK(b1.w <= 600 + 40 && b1.h <= 616 + 16, "%s %+g: the pose (%dx%d) far bigger than the element", shape, d, b1.w, b1.h);
		}
	}
	if (!fails) printf("box3d-print: ok\n");
	return fails ? 1 : 0;
}
