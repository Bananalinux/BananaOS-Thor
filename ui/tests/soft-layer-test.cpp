// banana-ui tests: the software backend's layer over a video (soft.h, Layer): while a video's frames change under draws
// that stay the same, those draws are composed once into a picture and each frame is the draws up to the video, then
// that picture. Checked here against the same lists drawn from scratch by a second backend (the long way):
//  - the layer is used (frames over it counted) and the picture stays within rounding of the long way (each blend
//    rounds to 8 bits: a stack of see-through draws pre-blended differs by at most a step or two of 255)
//  - where only one see-through draw (or none) is over the video, the result is exactly the long way's
//  - a draw over the video that changes, comes or goes is never left out or shown stale (the layer goes with it)
//  - replay (the last frame again with the video's next frame, the menu not laid out again) only once the draws have
//    settled, only with a texture the screen drew, and drawing what the long way draws
#include "soft.h"
#include <cstdio>
#include <cstdlib>

using namespace banana;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const int W = 320, H = 240;

static rnds::TexPtr videoFrame(SoftBackend& be, unsigned seed)
{
	std::vector<uint32_t> px((size_t)W * H);
	srand(seed);
	for (auto& p : px) p = 0xff000000u | ((uint32_t)rand() & 0xffffffu);
	return be.uploadXRGB(std::move(px), W, H);
}

// an RGBA picture: dark at the top fading to clear in the middle, clear, then dark again (the Thor's gradient)
static rnds::Bitmap gradient()
{
	rnds::Bitmap b;
	b.w = W; b.h = H;
	b.px.assign((size_t)W * H * 4, 0);
	for (int y = 0; y < H; y++)
	{
		int a = y < H * 3 / 10 ? 0x66 * (H * 3 / 10 - y) / (H * 3 / 10) : y > H * 7 / 10 ? 0xa6 * (y - H * 7 / 10) / (H * 3 / 10) : 0;
		for (int x = 0; x < W; x++) b.px[((size_t)y * W + x) * 4 + 3] = (uint8_t)a;
	}
	return b;
}

// coverage: a soft-edged block (text-like: solid inside, partial at the edges)
static rnds::Bitmap coverage(int w, int h)
{
	rnds::Bitmap b;
	b.w = w; b.h = h; b.alpha = true;
	b.px.assign((size_t)w * h, 0);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
		{
			int e = std::min(std::min(x, w - 1 - x), std::min(y, h - 1 - y));
			b.px[(size_t)y * w + x] = (uint8_t)std::min(255, e * 60);
		}
	return b;
}

struct Scene
{
	rnds::TexPtr grad, text, shadow;
	float fillX = 20;		// a see-through fill over the video (moves in one check)
	bool extra = false;		// a draw over the video that comes and goes
	bool under = false;		// one straight over the video (before the gradient): goes in the same frame as a new video frame
};

static void draw(SoftBackend& be, const Scene& s, const rnds::TexPtr& video)
{
	be.beginScreen(0);
	be.fill(0, 0, W, H, rnds::Color(0, 0, 0, 1));
	be.draw(video, 0, 0, W, H, rnds::Color(1, 1, 1, 1));
	if (s.under) be.fill(10, 100, 20, 20, rnds::Color(0.9f, 0.1f, 0.1f, 1));
	be.draw(s.grad, 0, 0, W, H, rnds::Color(1, 1, 1, 1));
	be.draw(s.shadow, 40, 50, 120, 120, rnds::Color(0, 0, 0, 0.75f));	// (a shadow: see-through black, over the gradient)
	be.fill(60, 60, 80, 80, rnds::Color(0.8f, 0.6f, 0.1f, 1));			// the cover: solid
	be.fill(s.fillX, 190, 100, 30, rnds::Color(1, 1, 1, 0.3f));			// a see-through plate over the gradient's dark end
	be.draw(s.text, 200, 30, 90, 40, rnds::Color(1, 1, 1, 0.9f));		// text over the gradient
	if (s.extra) be.fill(250, 120, 30, 30, rnds::Color(0.2f, 0.9f, 0.3f, 1));
	be.endScreen();
}

// the frame against the long way's (a new backend: its first frame is drawn whole, draw by draw); max channel step
static int compare(SoftBackend& be, const Scene& s, const rnds::TexPtr& video, int* exactOneLayer = nullptr)
{
	SoftBackend ref(W, H);
	draw(ref, s, video);
	const uint32_t *a = be.pixels(0), *b = ref.pixels(0);
	int worst = 0;
	for (int i = 0; i < W * H; i++)
	{
		int d = 0;
		for (int sh = 0; sh < 24; sh += 8) d = std::max(d, std::abs((int)((a[i] >> sh) & 255) - (int)((b[i] >> sh) & 255)));
		worst = std::max(worst, d);
		// rows 110..120 at x 0..30: the video alone (the gradient is clear there); rows 0..20 at x 0..30: the gradient alone
		int x = i % W, y = i / W;
		if (exactOneLayer && x < 30 && ((y >= 110 && y < 120) || y < 20) && d) (*exactOneLayer)++;
	}
	return worst;
}

int main()
{
	SoftBackend be(W, H);
	Scene s;
	s.grad = be.upload(gradient(), false);
	s.text = be.upload(coverage(90, 40), false);
	s.shadow = be.upload(coverage(120, 120), false);
	// the video playing under it: a new frame each time
	rnds::TexPtr v;
	for (unsigned f = 1; f <= 6; f++) { v = videoFrame(be, f); draw(be, s, v); }
	CHECK(be.layerBuilds == 1);
	CHECK(be.layerFrames >= 3);
	int notExact = 0;
	int worst = compare(be, s, v, &notExact);
	fprintf(stderr, "soft-layer: over the layer, at most %d of 255 from the long way\n", worst);
	CHECK(worst <= 2);
	CHECK(notExact == 0);
	// the plate over the video moves (the video doesn't): drawn where it is now, gone from where it was
	s.fillX = 180;
	draw(be, s, v);
	CHECK(compare(be, s, v) <= 2);
	{
		const uint32_t* p = be.pixels(0);
		SoftBackend ref(W, H);
		draw(ref, s, v);
		const uint32_t* r = ref.pixels(0);
		// where the plate was (x 20..120, under it now only the gradient over the video) and where it is now
		bool same = true;
		for (int y = 190; y < 220; y++) for (int x = 20; x < 280; x++) same &= p[y * W + x] == r[y * W + x];
		CHECK(same);
	}
	// the video goes on under the plate's new place: the layer is made again, with the plate there
	for (unsigned f = 7; f <= 10; f++) { v = videoFrame(be, f); draw(be, s, v); }
	CHECK(be.layerBuilds == 2);
	CHECK(compare(be, s, v) <= 2);
	// a draw comes over the video in the same frame as a new video frame: shown at once, and the old layer not used
	s.extra = true;
	v = videoFrame(be, 11);
	draw(be, s, v);
	CHECK((be.pixels(0)[130 * W + 260] & 0xffffff) == 0x33e64d);
	CHECK(compare(be, s, v) <= 2);
	for (unsigned f = 12; f <= 14; f++) { v = videoFrame(be, f); draw(be, s, v); }
	CHECK(be.layerBuilds == 3);
	CHECK((be.pixels(0)[130 * W + 260] & 0xffffff) == 0x33e64d);
	// and goes again
	s.extra = false;
	v = videoFrame(be, 15);
	draw(be, s, v);
	CHECK(compare(be, s, v) <= 2);
	{
		SoftBackend ref(W, H);
		draw(ref, s, v);
		CHECK(be.pixels(0)[130 * W + 260] == ref.pixels(0)[130 * W + 260]);
	}
	// a draw straight over the video, then gone in the frame a new video frame comes (the list ends the same: the
	// layer that had it in can't stand in)
	s.under = true;
	for (unsigned f = 17; f <= 20; f++) { v = videoFrame(be, f); draw(be, s, v); }
	CHECK((be.pixels(0)[110 * W + 20] & 0xffffff) == 0xe61a1a);
	s.under = false;
	v = videoFrame(be, 21);
	draw(be, s, v);
	CHECK(compare(be, s, v) <= 2);
	CHECK((be.pixels(0)[110 * W + 20] & 0xffffff) != 0xe61a1a);
	// a new screen's draws (invalidate: a game had the panel): no layer of the old ones stands in
	be.invalidate();
	Scene t = s;
	t.fillX = 100;
	v = videoFrame(be, 16);
	draw(be, t, v);
	CHECK(compare(be, t, v) == 0);
	// replay (a video's next frame alone, the menu not laid out again): only once the draws have settled - the
	// frame after a change (here the invalidate above, then a moved plate) can't be drawn again from
	{
		rnds::TexPtr nv = videoFrame(be, 22);
		CHECK(!be.replay(0, v, nv));		// (the frame after invalidate: drawn whole, nothing to compare with)
		v = videoFrame(be, 23);
		draw(be, t, v);					// the same draws but the video's frame: settled
		t.fillX = 120;
		v = videoFrame(be, 24);
		draw(be, t, v);					// the plate moved: not settled
		nv = videoFrame(be, 25);
		CHECK(!be.replay(0, v, nv));
		v = videoFrame(be, 26);
		draw(be, t, v);
		for (unsigned f = 27; f <= 30; f++)
		{
			nv = videoFrame(be, f);
			CHECK(be.replay(0, v, nv));
			v = nv;
			CHECK(compare(be, t, v) <= 2);
		}
		// what the screen didn't draw last can't be swapped in it
		CHECK(!be.replay(0, videoFrame(be, 99), videoFrame(be, 98)));
		CHECK(!be.replay(1, v, videoFrame(be, 97)));
	}
	if (fails) { fprintf(stderr, "soft-layer: %d FAILED\n", fails); return 1; }
	fprintf(stderr, "soft-layer: all passed\n");
	return 0;
}
