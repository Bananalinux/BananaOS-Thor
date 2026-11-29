// screenrec-test: screenrec.cpp's pure parts, the half-size composition of the two screens (as a screenshot lays them
// out) and RGB to YUV 4:2:0. Prints "screenrec-test: all passed".
#include "screenrec.h"
#include <cstdio>
#include <vector>

using namespace banana;
static int failed = 0;
static void check(bool ok, const char* what) { if (!ok) { printf("FAIL: %s\n", what); failed++; } }

int main()
{
	// the Thor's shapes, small: the top 40x20 red, the bottom 24x20 blue, a gap of 2 rows; half size 20 x 20
	std::vector<uint32_t> top(40 * 20, 0xffff0000u), bot(24 * 20, 0xff0000ffu), out(20 * 21, 0);
	ScreenRec::halfCompose(top.data(), 40, 20, bot.data(), 24, 20, 2, 20, 21, out.data());
	check(out[0] == 0xffff0000u && out[9 * 20 + 19] == 0xffff0000u, "the top half red");
	check(out[10 * 20 + 10] == 0xff000000u, "the gap black");
	check(out[15 * 20 + 10] == 0xff0000ffu, "the bottom centred, blue in the middle");
	check(out[15 * 20 + 1] == 0xff000000u && out[15 * 20 + 18] == 0xff000000u, "black beside the narrower bottom");
	// YUV: white, black, red
	std::vector<uint32_t> px(4 * 2, 0xffffffffu);
	px[2] = px[3] = px[6] = px[7] = 0xff000000u;
	std::vector<uint8_t> yuv(4 * 2 * 3 / 2);
	ScreenRec::toYuv420(px.data(), 4, 2, yuv.data());
	check(yuv[0] == 235 && yuv[2] == 16, "white 235, black 16 (limited range)");
	check(yuv[8] == 128 && yuv[10] == 128 && yuv[9] == 128 && yuv[11] == 128, "grey has no colour");
	std::vector<uint32_t> red(2 * 2, 0xffff0000u);
	std::vector<uint8_t> yr(2 * 2 * 3 / 2);
	ScreenRec::toYuv420(red.data(), 2, 2, yr.data());
	check(yr[0] == 82 && yr[4] < 128 && yr[5] > 200, "red: Y 82, U low, V high");
	if (!failed) printf("screenrec-test: all passed\n");
	return failed ? 1 : 0;
}
