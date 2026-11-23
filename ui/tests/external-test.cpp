// external-test: the external display's picture (kms.cpp's openExternal/presentRaw): the top screen's 1920x1080
// canvas fitted into a monitor's mode by PanelFit as the panels' are, black bars round it. The DRM side (the
// DisplayPort connector, its CRTC) can't be tried here. Prints "external-test: all passed".
#include "panelfit.h"
#include <cstdio>
#include <vector>

using namespace banana;
static int failed = 0;
static void check(bool ok, const char* what) { if (!ok) { printf("FAIL: %s\n", what); failed++; } }

static void tryMode(int mw, int mh, int wantW, int wantH, int wantX, int wantY, const char* what)
{
	const int cw = 1920, ch = 1080;
	std::vector<uint32_t> canvas((size_t)cw * ch, 0xff20c040u);
	std::vector<uint32_t> out((size_t)mw * mh, 0);
	PanelFit f;
	f.set(cw, ch, mw, mh, 0);
	Damage d; d.x0 = 0; d.y0 = 0; d.x1 = cw; d.y1 = ch;
	f.blit(canvas.data(), (uint8_t*)out.data(), (uint32_t)mw * 4, d);
	char w[160];
	snprintf(w, sizeof w, "%s: the picture at %dx%d+%d+%d (got %dx%d+%d+%d)", what, wantW, wantH, wantX, wantY, f.dw, f.dh, f.ox, f.oy);
	check(f.dw == wantW && f.dh == wantH && f.ox == wantX && f.oy == wantY, w);
	snprintf(w, sizeof w, "%s: its middle is the top screen's", what);
	check((out[(size_t)(mh / 2) * mw + mw / 2] & 0xffffff) == 0x20c040, w);
	if (wantY > 0) { snprintf(w, sizeof w, "%s: the bar above it black", what); check((out[(size_t)(wantY / 2) * mw + mw / 2] & 0xffffff) == 0, w); }
}

int main()
{
	tryMode(1920, 1080, 1920, 1080, 0, 0, "a 1080p TV");
	tryMode(3840, 2160, 3840, 2160, 0, 0, "a 4K TV");
	tryMode(1280, 1024, 1280, 720, 0, 152, "a 5:4 monitor");
	if (!failed) printf("external-test: all passed\n");
	return failed ? 1 : 0;
}
