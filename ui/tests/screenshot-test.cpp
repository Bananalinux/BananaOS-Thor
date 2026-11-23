// screenshot-test <dir>: screenshot.cpp's pure parts. Two screens in one picture from synthetic buffers as a game's
// panels hold them (the Thor's panels are portrait and mounted turned: each rotation), the file's name and folder.
// Prints "screenshot-test: all passed" when everything held.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image_write.h"
#include "screenshot.h"
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

using namespace banana;

static int failed = 0;
static void check(bool ok, const char* what) { if (!ok) { printf("FAIL: %s\n", what); failed++; } }

// an upright picture of uw x uh whose every pixel says where it is (x in the high bits, y in the low), turned
// clockwise by rot as a panel mounted so holds it
static std::vector<uint32_t> panel(int uw, int uh, int rot, int& w, int& h)
{
	w = rot == 90 || rot == 270 ? uh : uw;
	h = rot == 90 || rot == 270 ? uw : uh;
	std::vector<uint32_t> b((size_t)w * h);
	for (int uy = 0; uy < uh; uy++)
		for (int ux = 0; ux < uw; ux++)
		{
			int bx = ux, by = uy;	// where the upright (ux, uy) lands, turning clockwise by hand
			if (rot == 90) { bx = uh - 1 - uy; by = ux; }
			if (rot == 180) { bx = uw - 1 - ux; by = uh - 1 - uy; }
			if (rot == 270) { bx = uy; by = uw - 1 - ux; }
			b[(size_t)by * w + bx] = (uint32_t)(ux << 12 | uy);
		}
	return b;
}

int main(int argc, char** argv)
{
	const std::string dir = argc > 1 ? argv[1] : "/tmp";
	// a hand-made one first: a 3x2 upright picture turned 90 degrees clockwise is a 2x3 buffer whose top row is the
	// picture's left column read bottom to top
	{
		const uint32_t buf[6] = { 4, 1, 5, 2, 6, 3 };	// rows of 2: (4 1) (5 2) (6 3); upright rows (1 2 3) (4 5 6)
		ShotSrc t; t.px = buf; t.w = 2; t.h = 3; t.stride = 2; t.rot = 90;
		int W, H;
		auto o = composeShot(t, ShotSrc(), 0, W, H);
		check(W == 3 && H == 2, "a turned buffer's upright size");
		bool same = W == 3 && H == 2;
		for (int i = 0; same && i < 6; i++) same = (o[i] & 0xffffff) == (uint32_t)(i + 1);
		check(same, "a 90-degree buffer read upright");
	}
	for (int rt : { 0, 90, 180, 270 })
		for (int rb : { 0, 90, 180, 270 })
		{
			// the Thor's shapes, small: the top 192x108 (1920x1080), the bottom 124x108 (1240x1080)
			int tw, th, bw, bh;
			auto top = panel(192, 108, rt, tw, th), bot = panel(124, 108, rb, bw, bh);
			ShotSrc a; a.px = top.data(); a.w = tw; a.h = th; a.stride = tw; a.rot = rt;
			ShotSrc b; b.px = bot.data(); b.w = bw; b.h = bh; b.stride = bw; b.rot = rb;
			int W, H;
			auto o = composeShot(a, b, 6, W, H);
			char what[96];
			snprintf(what, sizeof what, "the size (top %d, bottom %d)", rt, rb);
			check(W == 192 && H == 108 + 6 + 108, what);
			if (W != 192 || H != 222) continue;
			bool ok = true;
			for (int y = 0; y < 108; y++) for (int x = 0; x < 192; x++) ok = ok && o[(size_t)y * W + x] == (0xff000000u | (uint32_t)(x << 12 | y));
			snprintf(what, sizeof what, "the top screen upright (turned %d)", rt);
			check(ok, what);
			ok = true;
			for (int y = 108; y < 114; y++) for (int x = 0; x < 192; x++) ok = ok && o[(size_t)y * W + x] == 0xff000000u;
			check(ok, "black between the screens");
			ok = true;
			for (int y = 0; y < 108; y++)
				for (int x = 0; x < 192; x++)
				{
					const uint32_t v = o[(size_t)(114 + y) * W + x];
					const bool in = x >= 34 && x < 34 + 124;
					ok = ok && v == (in ? 0xff000000u | (uint32_t)((x - 34) << 12 | y) : 0xff000000u);
				}
			snprintf(what, sizeof what, "the bottom screen upright and centred (turned %d)", rb);
			check(ok, what);
		}
	// one screen only (a game that left the other dark and unreadable): the picture is that screen's
	{
		int tw, th;
		auto top = panel(40, 30, 0, tw, th);
		ShotSrc a; a.px = top.data(); a.w = tw; a.h = th; a.stride = tw;
		int W, H;
		composeShot(a, ShotSrc(), 10, W, H);
		check(W == 40 && H == 30, "one screen: no gap, its size");
	}
	// the file: per system and game, the extension off, the time, a second one in the same second numbered
	const time_t t = 1767225600;	// 2026-01-01 00:00:00 UTC
	setenv("TZ", "UTC", 1);
	tzset();
	const std::string p1 = shotPath(dir, "nds", "/data/roms/nds/Banana Kart DS.nds", t);
	check(p1 == dir + "/screenshots/nds/Banana Kart DS-20260101-000000.png", ("the path: " + p1).c_str());
	struct stat st;
	check(stat((dir + "/screenshots/nds").c_str(), &st) == 0 && S_ISDIR(st.st_mode), "the system's folder made");
	std::vector<uint32_t> px(4 * 3, 0xff20c040u);
	check(writeShot(p1, px, 4, 3) && access(p1.c_str(), R_OK) == 0, "the PNG written");
	check(access((p1 + ".part").c_str(), F_OK) != 0, "no .part left");
	const std::string p2 = shotPath(dir, "nds", "Banana Kart DS.nds", t);
	check(p2 == dir + "/screenshots/nds/Banana Kart DS-20260101-000000-2.png", ("a second in the same second: " + p2).c_str());
	const std::string p3 = shotPath(dir, "nds", "", t);
	check(p3 == dir + "/screenshots/menu-20260101-000000.png", ("the menu's: " + p3).c_str());
	const std::string p4 = shotPath(dir, "../x", "../../.secret", t);
	check(p4.find("/screenshots/") != std::string::npos && p4.find("..") == std::string::npos, ("no way out of the folder: " + p4).c_str());
	if (!failed) printf("screenshot-test: all passed\n");
	return failed ? 1 : 0;
}
