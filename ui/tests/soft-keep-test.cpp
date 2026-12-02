// banana-ui tests: the software backend keeps blended rows (SoftTex::vRows) and scaled samples (SoftTex::scaled) on a
// texture drawn at another size, so drawing it again is cheap. Kept on every texture ever scaled, they were most of the
// menu's memory (108 MB of rows on the RG DS Plus' Pixel shelf after 200 games, 2026-11-18). Now they are kept while
// all of them fit in eight screens' worth; over that, those of the textures off the screens longest go - never those
// of a texture on a screen, drawn again or not (an unchanged list draws nothing)
#include "soft.h"
#include <cstdio>

using namespace banana;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static rnds::TexPtr picture(SoftBackend& be, int w, int h)
{
	rnds::Bitmap b;
	b.w = w; b.h = h;
	b.px.resize((size_t)w * h * 4);
	for (size_t i = 0; i < b.px.size(); i += 4) { b.px[i] = (uint8_t)i; b.px[i + 1] = (uint8_t)(i >> 8); b.px[i + 2] = 90; b.px[i + 3] = 255; }
	return be.upload(b, true);	// (smooth: drawn scaled, its rows are blended and kept)
}

// a frame of both screens: the background, then the pictures given at x, scaled to 70 x 50
static void frame(SoftBackend& be, std::initializer_list<rnds::TexPtr> pics, float x)
{
	for (int s = 0; s < 2; s++)
	{
		be.beginScreen(s);
		be.fill(0, 0, 160, 120, rnds::Color(0, 0, 0.5f, 1));
		if (s == 0) for (auto& p : pics) if (p) be.draw(p, x, 20.5f, 70, 50, rnds::Color(1, 1, 1, 1));
		be.endScreen();
	}
}

static bool hasRows(const rnds::TexPtr& t) { return static_cast<SoftTex*>(t.get())->vRows[0].rows > 0; }

int main()
{
	SoftBackend be(160, 120);
	const int64_t budget = 8 * 160 * 120 * 4;
	rnds::TexPtr pic = picture(be, 100, 80);
	// moving sideways a fraction of a pixel each frame: its rows blended once and kept
	for (int i = 0; i < 6; i++) frame(be, { pic }, 10 + i * 0.37f);
	const int64_t rows = texMem.rows.load();
	CHECK(rows > 0 && hasRows(pic));
	// still on the screen, the list unchanged (nothing drawn again): kept
	for (int i = 0; i < 20; i++) frame(be, { pic }, 10 + 5 * 0.37f);
	CHECK(texMem.rows.load() == rows);
	// two others shown a moment and gone: theirs kept too (all of it fits)
	std::vector<rnds::TexPtr> others;
	for (int i = 0; i < 40; i++) others.push_back(picture(be, 100, 80));
	for (int i = 0; i < 2; i++) { frame(be, { pic, others[i] }, 10 + i * 0.37f); frame(be, { pic, others[i] }, 10.2f + i * 0.37f); }
	for (int i = 0; i < 10; i++) frame(be, { pic }, 10 + 5 * 0.37f);
	CHECK(hasRows(others[0]) && hasRows(others[1]));
	// forty of them (the textures themselves still held, as a cache holds them): no more than the budget is kept, the
	// longest gone go first, the one on the screen keeps its rows
	for (int i = 2; i < 40; i++) { frame(be, { pic, others[i] }, 10 + i * 0.37f); frame(be, { pic, others[i] }, 10.2f + i * 0.37f); }
	for (int i = 0; i < 10; i++) frame(be, { pic }, 10 + 5 * 0.37f);
	CHECK(texMem.rows.load() + texMem.samples.load() <= budget);
	CHECK(texMem.rows.load() > budget / 2);
	CHECK(hasRows(pic));
	CHECK(!hasRows(others[0]) && hasRows(others[39]));
	// drawn again at the same size and place (all of the screen drawn again): its samples kept
	be.invalidate(); frame(be, { pic }, 10 + 5 * 0.37f);
	be.invalidate(); frame(be, { pic }, 10 + 5 * 0.37f);
	CHECK(texMem.samples.load() > 0);
	// a texture whose rows went is drawn as before (the same pixels as one never let go of)
	rnds::TexPtr fresh = picture(be, 100, 80);
	be.invalidate();
	frame(be, { others[0] }, 10.37f);
	std::vector<uint32_t> a(be.pixels(0), be.pixels(0) + 160 * 120);
	be.invalidate();
	frame(be, { fresh }, 10.37f);
	std::vector<uint32_t> b(be.pixels(0), be.pixels(0) + 160 * 120);
	CHECK(a == b);
	// a game is starting (letGoKept): every texture's rows and samples go, the one on the screen's too; drawn again,
	// the same pixels
	CHECK(texMem.rows.load() + texMem.samples.load() > 0);
	be.invalidate(); frame(be, { pic }, 10 + 5 * 0.37f);
	std::vector<uint32_t> before(be.pixels(0), be.pixels(0) + 160 * 120);
	be.letGoKept();
	CHECK(texMem.rows.load() == 0 && texMem.samples.load() == 0);
	CHECK(!hasRows(pic));
	be.invalidate(); frame(be, { pic }, 10 + 5 * 0.37f);
	std::vector<uint32_t> after(be.pixels(0), be.pixels(0) + 160 * 120);
	CHECK(before == after);
	if (fails) { fprintf(stderr, "soft-keep-test: %d failed\n", fails); return 1; }
	fprintf(stderr, "soft-keep-test: all checks passed\n");
	return 0;
}
