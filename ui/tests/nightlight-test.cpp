// nightlight-test: nightlight.cpp's tint as a display's colour matrix (DRM's CTM, S31.32 sign-magnitude), the
// game's route for Night light and the colour filter. Prints "nightlight-test: all passed".
#include "nightlight.h"
#include <cstdio>

using namespace banana;
static int failed = 0;
static void check(bool ok, const char* what) { if (!ok) { printf("FAIL: %s\n", what); failed++; } }

int main()
{
	const uint64_t ONE = 1ULL << 32, NEG = 1ULL << 63;
	uint64_t m[9];
	ctmOf(NightTint(), m);
	check(m[0] == ONE && m[4] == ONE && m[8] == ONE && m[1] == 0 && m[3] == 0, "no tint: the identity");
	NightTint warm; warm.g = 215; warm.b = 154;
	ctmOf(warm, m);
	check(m[0] == ONE && m[4] == (uint64_t)(215.0 / 256 * ONE + 0.5) && m[8] == (uint64_t)(154.0 / 256 * ONE + 0.5) && m[2] == 0, "warm: green and blue down on the diagonal");
	// the green-weak correction has negative entries: their sign bit set, the magnitude kept
	NightTint d = NightLight::filterOf("deutan");
	ctmOf(d, m);
	bool neg = false, pos = true;
	for (int i = 0; i < 9; i++) { if (d.m[i] < 0) neg = neg || (m[i] & NEG); if (d.m[i] > 0) pos = pos && !(m[i] & NEG); }
	check(neg && pos, "negative entries signed, positive not");
	// the warmth multiplies the filter's rows
	NightTint g = NightLight::filterOf("grey"); g.b = 128;
	ctmOf(g, m);
	check(m[6] == (uint64_t)(0.5 * g.m[6] / 256.0 * ONE + 0.5), "the warmth times the filter's row");
	if (!failed) printf("nightlight-test: all passed\n");
	return failed ? 1 : 0;
}
