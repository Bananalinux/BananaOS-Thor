// banana-bootsplash: the BananaOS boot animation while ROCKNIX starts on the AYN Thor, before the menu (sideload). The
// kernel's framebuffer console (fbdev emulation: the bottom panel, 1080x1240, the console turned clockwise, fbcon
// rotate=1) is drawn on directly: no mode set and no DRM master, so the panels are left exactly as the kernel lit
// them, and sway takes over as it always does. The OLED boot's bunch and word (Splash::drawEarly) on true black,
// turned as the console is. Ends on SIGTERM (systemd stops it as sway starts: Conflicts=sway.service) or after
// --timeout ms.
// The top panel shows the same framebuffer (the kernel's fbdev lights every panel with it: the banana, cut and turned,
// at full backlight), so with --dark <backlight dir> that panel's backlight is held at 0 from before the first frame
// until this ends (ROCKNIX's autostart sets its level again meanwhile, ~7 s into the boot), and the level it would have
// had is left in --dark-mark (thousandths, as usr/libexec/banana/backlight keeps levels; /run/banana/boot-dark-0): the
// menu's "backlight restore" lights the panel again from it when sway and the menu are up.
//   banana-bootsplash [--fb /dev/fb0] [--root <banana share dir>] [--timeout ms] [--dark <dir>] [--dark-mark <file>]
//   banana-bootsplash --dark <dir> [--dark-mark <file>] --dark-once   one darkening pass, nothing drawn (tests)
//   banana-bootsplash --test <out.raw> <ms>   one frame at <ms> into a 1080x1240 XRGB file, as the panel's memory
//                                             would hold it (tests)
#include "splash.h"
#include "fonts.h"
#include "../rnds/RndsRaster.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "../third_party/stb_image.h"
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <linux/fb.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

// the pictures (the bunch): PNG, RGBA
static rnds::Bitmap decodePng(const std::string& path)
{
	rnds::Bitmap b;
	int w, h, n;
	if (unsigned char* p = stbi_load(path.c_str(), &w, &h, &n, 4))
	{
		b.w = w; b.h = h;
		b.px.assign(p, p + (size_t)w * h * 4);
		stbi_image_free(p);
	}
	return b;
}

static volatile sig_atomic_t stopNow = 0;
static void onSignal(int) { stopNow = 1; }
static double nowMs() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }

// the landscape picture (lw x lh) into the portrait panel's memory turned clockwise, as fbcon's rotate=1 draws:
// picture (x, y) -> memory (lh - 1 - y, x). Each 0xffRRGGBB to the memory's pixel layout (its channels' offsets)
static void turnInto(const uint32_t* src, int lw, int lh, uint8_t* mem, int stride, int fw, int fh, const fb_var_screeninfo& v)
{
	const bool xrgb = v.bits_per_pixel == 32 && v.red.offset == 16 && v.green.offset == 8 && v.blue.offset == 0;
	for (int fy = 0; fy < fh && fy < lw; fy++)
	{
		uint32_t* row = (uint32_t*)(mem + (size_t)fy * stride);
		const int x = fy;
		for (int fx = 0; fx < fw && fx < lh; fx++)
		{
			uint32_t p = src[(size_t)(lh - 1 - fx) * lw + x];
			if (!xrgb) p = ((p >> 16 & 255) << v.red.offset) | ((p >> 8 & 255) << v.green.offset) | ((p & 255) << v.blue.offset);
			row[fx] = p;
		}
	}
}

static long readLong(const std::string& path)
{
	long v = -1;
	if (FILE* f = fopen(path.c_str(), "r")) { if (fscanf(f, "%ld", &v) != 1) v = -1; fclose(f); }
	return v;
}
static bool writeText(const std::string& path, const std::string& text)
{
	FILE* f = fopen(path.c_str(), "w");
	if (!f) return false;
	const bool ok = fputs(text.c_str(), f) >= 0;
	return fclose(f) == 0 && ok;
}

// the top panel dark: a level someone (the kernel, ROCKNIX's autostart) gave its backlight is kept in the mark, in
// thousandths of the maximum (the last one given wins), and the backlight put back to 0. The mark first, then the 0: a
// stop in between can't lose the level
static void keepDark(const std::string& dir, const std::string& mark)
{
	const long c = readLong(dir + "/brightness"), m = readLong(dir + "/max_brightness");
	if (c <= 0 || m <= 0) return;
	long th = (c * 1000 + m / 2) / m;
	if (th < 1) th = 1;
	if (th > 1000) th = 1000;
	const size_t slash = mark.rfind('/');
	if (slash != std::string::npos && slash > 0) mkdir(mark.substr(0, slash).c_str(), 0755);
	if (writeText(mark + ".new", std::to_string(th) + "\n") && rename((mark + ".new").c_str(), mark.c_str()) == 0)
		writeText(dir + "/brightness", "0\n");
}

int main(int argc, char** argv)
{
	std::string fbPath = "/dev/fb0", root = "/storage/.banana/root/usr/share/banana", testOut;
	std::string darkDir, darkMark = "/run/banana/boot-dark-0";
	bool darkOnce = false;
	double timeout = 40000, testAt = -1;
	for (int i = 1; i < argc; i++)
	{
		std::string a = argv[i];
		if (a == "--fb" && i + 1 < argc) fbPath = argv[++i];
		else if (a == "--root" && i + 1 < argc) root = argv[++i];
		else if (a == "--timeout" && i + 1 < argc) timeout = atof(argv[++i]);
		else if (a == "--test" && i + 2 < argc) { testOut = argv[++i]; testAt = atof(argv[++i]); }
		else if (a == "--dark" && i + 1 < argc) darkDir = argv[++i];
		else if (a == "--dark-mark" && i + 1 < argc) darkMark = argv[++i];
		else if (a == "--dark-once") darkOnce = true;
		else { fprintf(stderr, "usage: banana-bootsplash [--fb dev] [--root dir] [--timeout ms] [--dark dir] [--dark-mark file] | --test out.raw ms | --dark dir --dark-once\n"); return 2; }
	}
	// (before anything else: the top panel shows the framebuffer as soon as the first frame is in it)
	if (!darkDir.empty()) keepDark(darkDir, darkMark);
	if (darkOnce) return 0;
	const int LW = 1240, LH = 1080;	// the bottom screen, as it is seen (landscape)
	rnds::setDecoder(decodePng);
	banana::Splash sp;
	if (!sp.load("", root + "/banana/banana-48.png", "dark", LW, LH, banana::fonts::rnds(root + "/rnds", banana::fonts::LOGO)))
	{
		fprintf(stderr, "banana-bootsplash: no pictures in %s\n", root.c_str());
		return 1;
	}
	std::vector<uint32_t> pic((size_t)LW * LH);
	if (!testOut.empty())
	{
		fb_var_screeninfo v{};
		v.bits_per_pixel = 32; v.red.offset = 16; v.green.offset = 8; v.blue.offset = 0;
		std::vector<uint8_t> mem((size_t)LH * 4 * LW);
		sp.drawEarly(pic.data(), testAt);
		turnInto(pic.data(), LW, LH, mem.data(), LH * 4, LH, LW, v);
		FILE* f = fopen(testOut.c_str(), "wb");
		if (!f || fwrite(mem.data(), 1, mem.size(), f) != mem.size()) return 1;
		fclose(f);
		return 0;
	}

	int fd = open(fbPath.c_str(), O_RDWR | O_CLOEXEC);
	if (fd < 0) { perror("banana-bootsplash: fb"); return 1; }
	fb_var_screeninfo v{};
	fb_fix_screeninfo fx{};
	if (ioctl(fd, FBIOGET_VSCREENINFO, &v) < 0 || ioctl(fd, FBIOGET_FSCREENINFO, &fx) < 0 || v.bits_per_pixel != 32)
	{
		fprintf(stderr, "banana-bootsplash: %s isn't a 32-bit framebuffer\n", fbPath.c_str());
		return 1;
	}
	// (only the panel the size this is made for: the Thor's bottom, portrait)
	if ((int)v.xres != LH || (int)v.yres != LW)
	{
		fprintf(stderr, "banana-bootsplash: framebuffer %ux%u, not the Thor's bottom panel (1080x1240): nothing drawn\n", v.xres, v.yres);
		return 0;
	}
	const size_t len = fx.smem_len;
	uint8_t* mem = (uint8_t*)mmap(nullptr, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (mem == MAP_FAILED) { perror("banana-bootsplash: mmap"); return 1; }
	uint8_t* shown = mem + (size_t)v.yoffset * fx.line_length + (size_t)v.xoffset * 4;
	if ((size_t)(shown - mem) + (size_t)v.yres * fx.line_length > len) shown = mem;
	signal(SIGTERM, onSignal);
	signal(SIGINT, onSignal);
	const double t0 = nowMs();
	while (!stopNow)
	{
		const double t = nowMs() - t0;
		if (t > timeout) break;
		sp.drawEarly(pic.data(), t);
		turnInto(pic.data(), LW, LH, shown, (int)fx.line_length, (int)v.xres, (int)v.yres, v);
		// (between frames the top's backlight looked at every 4 ms: a level ROCKNIX's autostart gives it is taken back
		// within a frame of the panel's, not a flash of the banana there)
		if (darkDir.empty()) usleep(33000);
		else for (int i = 0; i < 8 && !stopNow; i++) { keepDark(darkDir, darkMark); usleep(4000); }
	}
	// (the last frame stays: sway's first picture replaces it)
	munmap(mem, len);
	close(fd);
	return 0;
}
