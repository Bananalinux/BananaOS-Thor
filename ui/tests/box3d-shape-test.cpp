// box3d-shape-test: each case is the real one's shape and has its features: its measures against the retail packaging's
// (the research notes in the commit: replacement-case makers' and collectors' measures), its plastic's colour, its
// spine's layout (the system's band where the real ones have it, its ground); a game's region (its file name's
// No-Intro / Redump tags) picks its edition's case. argv[1]: a font file (the spine's print).
#include "box3d.h"
#include <cmath>
#include <cstdio>
#include <string>
using namespace banana;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL box3d-shape: " __VA_ARGS__); fprintf(stderr, "\n"); fails++; } } while (0)

static void region(const char* name, const char* want)
{
	const std::string got = boxRegionOf(name);
	CHECK(got == want, "region of \"%s\" is \"%s\", want \"%s\"", name, got.c_str(), want);
}
static void shapeFor(const char* sys, float aspect, const char* reg, const char* want)
{
	const std::string got = boxShapeFor(sys, aspect, reg);
	CHECK(got == want, "%s's box (cover %.2f, region \"%s\") is \"%s\", want \"%s\"", sys, aspect, reg, got.c_str(), want);
}

// ---- pictures ---------------------------------------------------------------------------------------------------------
struct Px { int r, g, b; };
static Px at(const rnds::Bitmap& b, int x, int y)
{
	x = std::max(0, std::min(b.w - 1, x)); y = std::max(0, std::min(b.h - 1, y));
	const uint8_t* p = &b.px[((size_t)y * b.w + x) * 4];
	return { p[0], p[1], p[2] };
}
static float lum(Px p) { return (0.3f * p.r + 0.59f * p.g + 0.11f * p.b) / 255; }
// the box's rows (opaque), top to bottom, and a row's first opaque pixel from the left
static void rowsOf(const rnds::Bitmap& b, int& y0, int& y1)
{
	y0 = y1 = -1;
	for (int y = 0; y < b.h; y++)
		for (int x = 0; x < b.w; x++)
			if (b.px[((size_t)y * b.w + x) * 4 + 3] > 128) { if (y0 < 0) y0 = y; y1 = y; break; }
}
static int leftEdge(const rnds::Bitmap& b, int y)
{
	for (int x = 0; x < b.w; x++) if (b.px[((size_t)y * b.w + x) * 4 + 3] > 200) return x;
	return -1;
}
// a cover: its left 14 % white (a DS cover's logo strip), the rest blue, a red patch in its middle (its strong colour)
static rnds::Bitmap cover(int w, int h)
{
	rnds::Bitmap a;
	a.w = w; a.h = h; a.px.resize((size_t)w * h * 4);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
		{
			uint8_t* p = &a.px[((size_t)y * w + x) * 4];
			const bool patch = std::abs(x - w / 2) < w / 8 && std::abs(y - h / 2) < h / 8;
			uint32_t c = x < w * 14 / 100 ? 0xf6f6f6 : patch ? 0xd02828 : 0x2850c8;
			p[0] = c >> 16; p[1] = (c >> 8) & 255; p[2] = c & 255; p[3] = 255;
		}
	return a;
}
// the spine seen turned 64 degrees: its colour at a share of its height (from the box's top row), a few px in
static Px spineAt(const rnds::Bitmap& b, float share)
{
	int y0, y1;
	rowsOf(b, y0, y1);
	const int y = y0 + (int)((y1 - y0) * share), x = leftEdge(b, y);
	return at(b, x + 5, y);
}
// the case's front seen as in the menu (22 degrees): its border above the cover, in its top's middle
static Px borderTop(const rnds::Bitmap& b)
{
	int y0, y1;
	rowsOf(b, y0, y1);
	const int x = b.w * 3 / 5;
	int top = y0;
	while (top < b.h && b.px[((size_t)top * b.w + x) * 4 + 3] < 200) top++;
	return at(b, x, top + 4);
}

int main(int argc, char** argv)
{
	const std::string font = argc > 1 ? argv[1] : "";
	// ---- regions from file names ------------------------------------------------------------------------------------
	region("/storage/roms/nds/Mario Kart DS (USA, Australia) (En,Fr,De,Es,It).nds", "na");
	region("New Super Mario Bros. (Europe) (En,Fr,De,Es,It).nds", "eu");
	region("Game & Watch Collection 2 (Japan) (Club Nintendo).nds", "jp");
	region("Hamtaro - Ham-Ham Games (Japan, USA) (En,Ja).gba", "jp");		// (the first one named)
	region("007 - NightFire (USA, Europe) (En,Fr,De).gba", "na");
	region("Pokemon Black Version (DSi Enhanced).nds", "");				// (no region named)
	region("Tetris (World) (Rev 1).gb", "");
	region("Super Mario World (U) [!].smc", "na");						// (GoodTools' letters)
	region("Super Mario World (E).smc", "eu");
	region("Super Mario World (J).smc", "jp");
	region("Die Siedler (Germany).nds", "eu");
	region("Pocket Monsters - Ruby (Japan).gba", "jp");
	region("Some Game (Brazil).md", "na");
	region("Some Game (Australia).n64", "eu");
	region("Some Game (Korea).nds", "");
	region("Uncharted (USA) (En,Fr)/disc.iso", "");						// (a folder's tag isn't the file's)
	region("(USA) Folder/Plain.nds", "");

	// ---- the edition picked: the region named, else the system's own, else (a cardboard box) the cover's shape --------
	shapeFor("nds", 1.11f, "", "ds");
	shapeFor("nds", 1.11f, "na", "ds");
	shapeFor("nds", 1.11f, "eu", "ds@eu");		// (the clear European case)
	shapeFor("nds", 1.11f, "jp", "ds@jp");
	shapeFor("gamecube", 0.72f, "eu", "gc@eu");	// (its band at the spine's top, not its foot)
	shapeFor("sfc", 0.56f, "", "card-snes@jp");	// (a Super Famicom: a Japanese box)
	shapeFor("snes", 0.56f, "", "card-snes");	// (a tall cover with no region named: still the system's box, the cover fitted)
	shapeFor("snes", 1.43f, "", "card-snes");
	shapeFor("snes", 1.43f, "eu", "card-snes");	// (Europe's box is America's shape)
	shapeFor("n64", 0.7f, "", "card-n64");
	shapeFor("n64", 0.7f, "jp", "card-n64@jp");
	shapeFor("gba", 1.0f, "", "card-gba");
	shapeFor("gba", 1.53f, "", "card-gba");		// (a wide cover with no region: the system's box)
	shapeFor("gba", 1.53f, "jp", "card-gba@jp");		// (a Japanese GBA box is landscape)
	shapeFor("gb", 0.8f, "", "card-gb");
	shapeFor("gb", 0.8f, "jp", "card-gb@jp");			// (a Japanese Game Boy box portrait)
	shapeFor("famicom", 1.58f, "", "card-nes@jp");
	shapeFor("gba", 1.12f, "jp", "card-gba@jp");		// (a Japanese game: its edition's box whatever the cover's shape)
	shapeFor("snes", 0.62f, "jp", "card-snes@jp");
	shapeFor("nds", 1.11f, "", "ds");
	shapeFor("psx", 1.0f, "", "psx");
	shapeFor("c64", 1.0f, "", "");				// (no case known: the theme's flat cover)

	// ---- measures: each case as big as the real one (mm, 1.5 mm either way; a cardboard box: its depth for its height) --
	struct Size { const char* shape; float W, H, D; };
	const Size SIZES[] = {
		{ "ds", 135, 122, 15 }, { "ds@eu", 135, 122, 20 }, { "ds@jp", 135, 122, 15 }, { "3ds", 135, 122, 12 },
		{ "ps2", 135, 190, 14 }, { "gc", 135, 190, 14 }, { "wii", 135, 190, 14 }, { "wiiu", 135, 190, 14 },
		{ "switch", 105, 170, 10 }, { "xbox", 135, 190, 14 }, { "x360", 135, 190, 14 },
		{ "psx", 142, 125, 10.4f },
	};
	for (const Size& z : SIZES)
	{
		BoxPlace p;
		const bool ok = placeBox(z.shape, 1000, 1000, BoxPose{}, 600, 616, p);
		CHECK(ok, "%s: not placed", z.shape);
		if (!ok) continue;
		CHECK(std::fabs(p.W - z.W) <= 1.5f && std::fabs(p.H - z.H) <= 1.5f && std::fabs(p.D - z.D) <= 1.5f,
			"%s is %.1f x %.1f x %.1f mm, the real one %.1f x %.1f x %.1f", z.shape, p.W, p.H, p.D, z.W, z.H, z.D);
	}

	// a cardboard box: as tall and as deep as the real one when its cover is the usual shape (America's / Europe's square
	// GBA box, Japan's landscape one, the portrait NES box, the landscape SNES and N64 boxes, Japan's portrait ones)
	struct Card { const char* shape; int aw, ah; float H, D; };
	const Card CARDS[] = {
		{ "card-gba", 1000, 1000, 127, 24 }, { "card-gba@jp", 1530, 1000, 90, 24 }, { "card-gb@jp", 795, 1000, 122, 21 },
		{ "card-nes", 705, 1000, 180, 24 }, { "card-snes", 1420, 1000, 128, 33 }, { "card-snes@jp", 555, 1000, 193, 32 },
		{ "card-n64", 1410, 1000, 129, 36 }, { "card-n64@jp", 728, 1000, 191, 31 },
	};
	for (const Card& c : CARDS)
	{
		BoxPlace p;
		if (!placeBox(c.shape, c.aw, c.ah, BoxPose{}, 600, 616, p)) { CHECK(false, "%s: not placed", c.shape); continue; }
		CHECK(std::fabs(p.H - c.H) <= 1.5f && std::fabs(p.D - c.D) <= 1.5f && std::fabs(p.W - c.H * c.aw / c.ah) <= 1.5f,
			"%s is %.1f x %.1f x %.1f mm, the real one %.1f x %.1f x %.1f", c.shape, p.W, p.H, p.D, c.H * c.aw / c.ah, c.H, c.D);
	}

	// ---- features: the plastic, the spine's band and ground --------------------------------------------------------
	if (font.empty()) { fprintf(stderr, "box3d-shape: no font given: the features' checks skipped\n"); return fails ? 1 : 0; }
	const rnds::Bitmap art = cover(500, 450), tall = cover(500, 700);
	const BoxPrint pr{ "Some Title", font };
	BoxPose side;
	side.yaw = 64;	// (the spine wide in the picture)
	auto turned = [&](const char* shape, const rnds::Bitmap& a) { return renderBox(shape, a, side, 600, 616, nullptr, &pr); };
	auto menu = [&](const char* shape, const rnds::Bitmap& a) { return renderBox(shape, a, BoxPose{}, 600, 616, nullptr, &pr); };
	auto blue = [](Px p) { return p.b > p.r + 50 && p.b > p.g + 30; };
	auto white = [](Px p) { return lum(p) > 0.7f && std::abs(p.r - p.b) < 30; };
	auto black = [](Px p) { return lum(p) < 0.16f; };
	{
		// an American DS case: charcoal plastic; its spine a white band with the system's name at the top, then the art's
		// own colour (the cover's left strip is the white logo strip, not the spine's colour)
		const rnds::Bitmap t = turned("ds", art), m = menu("ds", art);
		const Px band = spineAt(t, 0.1f), body = spineAt(t, 0.65f), border = borderTop(m);
		CHECK(white(band), "ds: the spine's top isn't the white band (%d,%d,%d)", band.r, band.g, band.b);
		CHECK(blue(body), "ds: the spine below the band isn't the art's blue (%d,%d,%d)", body.r, body.g, body.b);
		CHECK(lum(border) < 0.35f && lum(border) > 0.04f, "ds: the case isn't charcoal plastic (%d,%d,%d)", border.r, border.g, border.b);
	}
	{
		// a European DS case: clear plastic, an all-white spine
		const rnds::Bitmap t = turned("ds@eu", art), m = menu("ds@eu", art);
		const Px body = spineAt(t, 0.65f), border = borderTop(m);
		CHECK(white(body), "ds@eu: the spine isn't white (%d,%d,%d)", body.r, body.g, body.b);
		CHECK(lum(border) > 0.6f, "ds@eu: the case isn't clear (light) plastic (%d,%d,%d)", border.r, border.g, border.b);
	}
	{
		// a Wii case: white plastic, a white spine
		const rnds::Bitmap t = turned("wii", tall), m = menu("wii", tall);
		const Px body = spineAt(t, 0.6f), border = borderTop(m);
		CHECK(white(body), "wii: the spine isn't white (%d,%d,%d)", body.r, body.g, body.b);
		CHECK(lum(border) > 0.6f && std::abs(border.r - border.b) < 20, "wii: the case isn't white plastic (%d,%d,%d)", border.r, border.g, border.b);
	}
	{
		// PlayStation 2: Europe's spine a black block with the system's name at its top; America's the name printed on the
		// spine's own ground (here the cover's white edge)
		const rnds::Bitmap eu = turned("ps2@eu", tall), na = turned("ps2", tall);
		const Px band = spineAt(eu, 0.06f), naTop = spineAt(na, 0.06f);
		CHECK(black(band), "ps2@eu: the spine's top isn't the black band (%d,%d,%d)", band.r, band.g, band.b);
		CHECK(!black(naTop), "ps2: an American spine has no black band (%d,%d,%d)", naTop.r, naTop.g, naTop.b);
	}
	{
		// GameCube: the black band at the American spine's foot, at the European one's top
		const rnds::Bitmap na = turned("gc", tall), eu = turned("gc@eu", tall);
		const Px naTop = spineAt(na, 0.06f), naFoot = spineAt(na, 0.93f), euTop = spineAt(eu, 0.06f);
		CHECK(!black(naTop) && black(naFoot), "gc: the band isn't at the foot (top %d,%d,%d foot %d,%d,%d)", naTop.r, naTop.g, naTop.b, naFoot.r, naFoot.g, naFoot.b);
		CHECK(black(euTop), "gc@eu: the band isn't at the top (%d,%d,%d)", euTop.r, euTop.g, euTop.b);
	}
	{
		// Switch: a clear case, a red spine
		const rnds::Bitmap t = turned("switch", tall), m = menu("switch", tall);
		const Px body = spineAt(t, 0.6f), border = borderTop(m);
		CHECK(body.r > 150 && body.g < 70 && body.b < 70, "switch: the spine isn't red (%d,%d,%d)", body.r, body.g, body.b);
		CHECK(lum(border) > 0.6f, "switch: the case isn't clear (light) plastic (%d,%d,%d)", border.r, border.g, border.b);
	}
	{
		// a PlayStation jewel case: the black tray seen through the clear lid's hinge strip, left of the booklet
		const rnds::Bitmap m = menu("psx", art);
		int y0, y1;
		rowsOf(m, y0, y1);
		// (its ribs' mean over a patch 10 to 16 mm in from the left)
		const int y = (y0 + y1) / 2, x = leftEdge(m, y);
		float l = 0;
		int n = 0;
		for (int dy = -8; dy <= 8; dy++)
			for (int dx = 40; dx <= 60; dx++) { l += lum(at(m, x + dx, y + dy)); n++; }
		CHECK(l / n < 0.16f, "psx: the hinge strip isn't the black tray (mean %.2f)", l / n);
	}

	if (!fails) printf("box3d-shape: ok\n");
	return fails ? 1 : 0;
}
