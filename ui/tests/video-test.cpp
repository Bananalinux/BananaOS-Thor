// banana-ui: the video background's frames (src/video.cpp) and their hand-over to the software backend
// (SoftBackend::uploadXRGB). tests/video-test <dir>: makes a solid-colour clip there with the ffmpeg program, plays it
// through VideoPlayer at half brightness and checks the frame it gives: its size, opaque, the colour dimmed and in the
// right channels (0xffRRGGBB). Then: a picture handed over as words is the same texture upload() makes of it as RGBA.
// Built with FFmpeg (BANANA_VIDEO); exit 0 when all hold, 77 when there is no ffmpeg program (skipped)
#include "video.h"
#include "soft.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace banana;

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL " __VA_ARGS__); fputc('\n', stderr); fails++; } } while (0)

int main(int argc, char** argv)
{
	const std::string dir = argc > 1 ? argv[1] : "/tmp";
	const std::string clip = dir + "/video-test.mp4";
	// R 0xc0, G 0x80, B 0x40: three different channels, so a swap shows
	const std::string mk = "ffmpeg -loglevel error -y -f lavfi -i color=c=0xc08040:s=64x48:r=30 -t 1 -pix_fmt yuv444p -c:v libx264 -qp 0 '" + clip + "'";
	if (system("command -v ffmpeg >/dev/null 2>&1") != 0) { fprintf(stderr, "video-test: no ffmpeg program, skipped\n"); return 77; }
	if (system(mk.c_str()) != 0) { fprintf(stderr, "FAIL the test clip couldn't be made\n"); return 1; }

	VideoPlayer v;
	CHECK(v.open(clip, 32, 24, 0.5f), "open");
	std::vector<uint32_t> px;
	int w = 0, h = 0;
	uint64_t serial = 0;
	bool got = false;
	for (int i = 0; i < 300 && !got; i++)
	{
		got = v.take(serial, px, w, h);
		if (!got) std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	CHECK(got, "no frame in 3 s");
	if (got)
	{
		CHECK(w == 32 && h == 24 && px.size() == (size_t)w * h, "frame %dx%d, %zu words", w, h, px.size());
		const uint32_t p = px.empty() ? 0 : px[px.size() / 2];
		const int a = p >> 24, r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
		// (half of 0xc0, 0x80, 0x40, give or take the YUV round trip)
		CHECK(a == 255 && std::abs(r - 0x60) <= 3 && std::abs(g - 0x40) <= 3 && std::abs(b - 0x20) <= 3, "pixel 0x%08x, wanted ~0xff604020", p);
		bool opaque = true;
		for (uint32_t q : px) opaque &= (q >> 24) == 255;
		CHECK(opaque, "a pixel isn't opaque");
		// handed over: the next take has nothing new until the next frame, and doesn't hand the same one again
		std::vector<uint32_t> again;
		int w2, h2;
		uint64_t s2 = serial;
		CHECK(!v.take(s2, again, w2, h2) || s2 != serial, "the same frame handed over twice");
	}
	v.close();

	// a 60 fps clip comes at most 30 a second (a dimmed background: half the frames to draw)
	{
		const std::string clip60 = dir + "/video-test-60.mp4";
		const std::string mk60 = "ffmpeg -loglevel error -y -f lavfi -i testsrc=s=64x48:r=60 -t 3 -pix_fmt yuv420p -c:v libx264 '" + clip60 + "'";
		CHECK(system(mk60.c_str()) == 0, "the 60 fps clip couldn't be made");
		VideoPlayer v60;
		CHECK(v60.open(clip60, 32, 24, 1.0f), "open 60");
		std::vector<uint32_t> p2;
		int w2, h2, frames = 0;
		uint64_t sr = 0;
		// (the first frame, then 1.5 s counted)
		for (int i = 0; i < 300 && !v60.take(sr, p2, w2, h2); i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
		auto t0 = std::chrono::steady_clock::now();
		while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(1500))
		{
			if (v60.take(sr, p2, w2, h2)) frames++;
			std::this_thread::sleep_for(std::chrono::milliseconds(3));
		}
		CHECK(frames >= 30 && frames <= 50, "a 60 fps clip gave %d frames in 1.5 s (wanted ~45: 30 a second)", frames);
		v60.close();
	}
	// a clip wider than the box: its middle covers it, the sides cut (not squeezed in). Red, green, blue thirds of 120:
	// the box shows source columns 30..90 - red at its left edge, green over its middle half, blue at its right edge
	{
		const std::string wide = dir + "/video-test-wide.mp4";
		const std::string mk2 = "ffmpeg -loglevel error -y -f lavfi -i color=c=red:s=40x48:r=30 -f lavfi -i color=c=lime:s=40x48:r=30 "
			"-f lavfi -i color=c=blue:s=40x48:r=30 -filter_complex hstack=inputs=3 -t 1 -pix_fmt yuv444p -c:v libx264 -qp 0 '" + wide + "'";
		CHECK(system(mk2.c_str()) == 0, "the wide test clip couldn't be made");
		VideoPlayer vw;
		CHECK(vw.open(wide, 32, 24, 1.0f), "open the wide clip");
		std::vector<uint32_t> f;
		int fw = 0, fh = 0;
		uint64_t sr = 0;
		bool ok = false;
		for (int i = 0; i < 300 && !ok; i++) { ok = vw.take(sr, f, fw, fh); if (!ok) std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
		CHECK(ok && fw == 32 && fh == 24, "no 32x24 frame of the wide clip");
		if (ok && fw == 32 && fh == 24)
		{
			auto at = [&](int x) { const uint32_t p = f[12 * 32 + x]; return std::to_string((p >> 16) & 255) + "," + std::to_string((p >> 8) & 255) + "," + std::to_string(p & 255); };
			auto is = [&](int x, int ch) { const uint32_t p = f[12 * 32 + x]; int c[3] = { (int)(p >> 16) & 255, (int)(p >> 8) & 255, (int)p & 255 }; return c[ch] > 200 && c[(ch + 1) % 3] < 60 && c[(ch + 2) % 3] < 60; };
			CHECK(is(0, 0), "the wide clip's left edge %s, wanted red", at(0).c_str());
			CHECK(is(8, 1) && is(16, 1) && is(23, 1), "the wide clip's middle %s %s %s, wanted green", at(8).c_str(), at(16).c_str(), at(23).c_str());
			CHECK(is(31, 2), "the wide clip's right edge %s, wanted blue", at(31).c_str());
		}
		vw.close();
	}

	// a clip of two screens stacked (a DS game's video: 320x480, its top screen above its bottom one): the top screen
	// alone covers the box, not the middle of the two - half of each was the top screen's background on the owner's
	// Thor, 2026-11-23. The top half red, the bottom half blue: a 4:3 box shows red only
	{
		const std::string clip2 = dir + "/video-test-ds.mp4";
		const std::string mk2 = "ffmpeg -loglevel error -y -f lavfi -i color=c=red:s=64x48:r=30 -f lavfi -i color=c=blue:s=64x48:r=30 "
			"-filter_complex vstack -t 1 -pix_fmt yuv444p -c:v libx264 -qp 0 '" + clip2 + "'";
		CHECK(system(mk2.c_str()) == 0, "the two-screen clip couldn't be made");
		VideoPlayer vd;
		CHECK(vd.open(clip2, 64, 48, 1.0f), "open two-screen");
		std::vector<uint32_t> p3;
		int w3 = 0, h3 = 0;
		uint64_t sr3 = 0;
		bool g3 = false;
		for (int i = 0; i < 300 && !(g3 = vd.take(sr3, p3, w3, h3)); i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
		CHECK(g3 && w3 == 64 && h3 == 48, "two-screen frame %dx%d", w3, h3);
		if (g3)
		{
			int blue = 0;
			for (uint32_t q : p3) if ((q & 255) > 128 && ((q >> 16) & 255) < 128) blue++;
			CHECK(blue == 0, "a two-screen clip shows its bottom screen: %d of %zu pixels blue", blue, p3.size());
		}
		vd.close();
	}

	// uploadXRGB = upload of the same picture as RGBA: pixels, runs, opaque, the solid interior
	SoftBackend be(64, 48);
	const int W = 7, H = 5;
	std::vector<uint32_t> words(W * H);
	rnds::Bitmap bm;
	bm.w = W; bm.h = H; bm.px.resize(W * H * 4);
	for (int i = 0; i < W * H; i++)
	{
		words[i] = 0xff000000u | (uint32_t)(i * 7 % 256) << 16 | (uint32_t)(i * 13 % 256) << 8 | (uint32_t)(i * 29 % 256);
		bm.px[i * 4] = (uint8_t)(i * 7 % 256); bm.px[i * 4 + 1] = (uint8_t)(i * 13 % 256); bm.px[i * 4 + 2] = (uint8_t)(i * 29 % 256); bm.px[i * 4 + 3] = 255;
	}
	auto a = std::static_pointer_cast<SoftTex>(be.upload(bm, false));
	auto b = std::static_pointer_cast<SoftTex>(be.uploadXRGB(std::move(words), W, H));
	CHECK(a->w == b->w && a->h == b->h && a->alpha == b->alpha && a->opaque == b->opaque, "size/kind differ");
	CHECK(a->px == b->px, "pixels differ");
	CHECK(a->runs == b->runs && a->rowAt == b->rowAt, "runs differ");
	CHECK(a->ix0 == b->ix0 && a->iy0 == b->iy0 && a->ix1 == b->ix1 && a->iy1 == b->iy1,
		"interior (%d,%d)-(%d,%d) vs (%d,%d)-(%d,%d)", a->ix0, a->iy0, a->ix1, a->iy1, b->ix0, b->iy0, b->ix1, b->iy1);
	// too few words: an empty texture, not a read past the end
	auto c = be.uploadXRGB(std::vector<uint32_t>(3), W, H);
	CHECK(c && c->w == 0, "short buffer accepted");

	if (fails) return 1;
	fprintf(stderr, "video-test: all checks passed\n");
	return 0;
}
