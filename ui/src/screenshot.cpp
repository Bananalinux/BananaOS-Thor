#include "screenshot.h"
#ifndef SCREENSHOT_PURE
#include "kms.h"
#include "soft.h"
#endif
#include "../third_party/stb_image_write.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

namespace banana
{
	std::vector<uint32_t> composeShot(const ShotSrc& top, const ShotSrc& bottom, int gap, int& W, int& H)
	{
		const ShotSrc* s[2] = { &top, &bottom };
		int uw[2], uh[2];
		for (int i = 0; i < 2; i++)
		{
			const bool has = s[i]->px && s[i]->w > 0 && s[i]->h > 0;
			uw[i] = has ? s[i]->uprightW() : 0;
			uh[i] = has ? s[i]->uprightH() : 0;
		}
		W = std::max(uw[0], uw[1]);
		H = uh[0] + uh[1] + (uh[0] && uh[1] ? std::max(0, gap) : 0);
		std::vector<uint32_t> out((size_t)W * H, 0xff000000u);
		int y0 = 0;
		for (int i = 0; i < 2; i++)
		{
			if (!uw[i]) continue;
			const ShotSrc& b = *s[i];
			const int stride = b.stride > 0 ? b.stride : b.w, x0 = (W - uw[i]) / 2;
			for (int uy = 0; uy < uh[i]; uy++)
			{
				uint32_t* d = &out[(size_t)(y0 + uy) * W + x0];
				for (int ux = 0; ux < uw[i]; ux++)
				{
					// the upright picture turned clockwise by rot is the buffer: where its (ux, uy) landed
					int bx = ux, by = uy;
					if (b.rot == 90) { bx = uh[i] - 1 - uy; by = ux; }
					else if (b.rot == 180) { bx = uw[i] - 1 - ux; by = uh[i] - 1 - uy; }
					else if (b.rot == 270) { bx = uy; by = uw[i] - 1 - ux; }
					d[ux] = 0xff000000u | (b.px[(size_t)by * stride + bx] & 0xffffffu);
				}
			}
			y0 += uh[i] + (i == 0 && uh[1] ? std::max(0, gap) : 0);
		}
		return out;
	}

	namespace
	{
		bool mkdirs(const std::string& dir)
		{
			for (size_t i = 1; i <= dir.size(); i++)
				if (i == dir.size() || dir[i] == '/')
					if (mkdir(dir.substr(0, i).c_str(), 0755) != 0 && errno != EEXIST) return false;
			return true;
		}

		// a name safe for a file of its own: no folders in it, nothing hidden
		std::string safeName(std::string s)
		{
			for (auto& c : s) if (c == '/' || c == '\\' || (unsigned char)c < 32) c = '_';
			while (!s.empty() && (s[0] == '.' || s[0] == ' ')) s.erase(0, 1);
			return s;
		}
	}

	std::string shotPath(const std::string& root, const std::string& system, const std::string& rom, time_t t)
	{
		std::string game = rom.substr(rom.find_last_of('/') + 1);
		const size_t dot = game.find_last_of('.');
		if (dot != std::string::npos && dot > 0) game.erase(dot);
		game = safeName(game);
		const std::string sys = game.empty() ? "" : safeName(system);
		const std::string dir = root + "/screenshots" + (sys.empty() ? "" : "/" + sys);
		if (!mkdirs(dir)) return "";
		struct tm tm;
		localtime_r(&t, &tm);
		char stamp[32];
		strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
		const std::string base = dir + "/" + (game.empty() ? "menu" : game) + "-" + stamp;
		std::string path = base + ".png";
		for (int n = 2; access(path.c_str(), F_OK) == 0 && n < 100; n++) path = base + "-" + std::to_string(n) + ".png";
		return path;
	}

	bool writeShot(const std::string& path, const std::vector<uint32_t>& px, int W, int H)
	{
		if (W <= 0 || H <= 0 || px.size() < (size_t)W * H) return false;
		std::vector<uint8_t> rgb((size_t)W * H * 3);
		for (size_t i = 0; i < (size_t)W * H; i++) { rgb[i * 3] = (px[i] >> 16) & 255; rgb[i * 3 + 1] = (px[i] >> 8) & 255; rgb[i * 3 + 2] = px[i] & 255; }
		// (written beside and renamed: Files never lists half a picture)
		const std::string tmp = path + ".part";
		if (!stbi_write_png(tmp.c_str(), W, H, 3, rgb.data(), W * 3)) { unlink(tmp.c_str()); return false; }
		return rename(tmp.c_str(), path.c_str()) == 0;
	}

#ifndef SCREENSHOT_PURE	// (tests/screenshot-test.cpp: the pure parts alone)
	std::string takeScreenshot(Display* disp, SoftBackend& be, bool overGame, const std::string& roms, const std::string& system,
		const std::string& rom, std::string& path)
	{
		path.clear();
		ShotSrc src[2];
		std::vector<uint32_t> grabbed[2];
		for (int s = 0; s < 2; s++)
		{
			std::string why;
			// a game's picture where the game draws (a leased panel, or its window under sway), else the menu's canvas
			int w = 0, h = 0, rot = 0;
			if (overGame && disp && disp->grabScreen(s, grabbed[s], w, h, rot, why)) { src[s].px = grabbed[s].data(); src[s].w = w; src[s].h = h; src[s].stride = w; src[s].rot = rot; continue; }
			if (overGame && disp && !why.empty()) return "This game's picture can't be captured";
			src[s].px = be.pixels(s); src[s].w = be.screenWidth(s); src[s].h = be.screenHeight(s); src[s].stride = src[s].w;
		}
		int W = 0, H = 0;
		// (the gap: about the black between the Thor's two panels, a twentieth of the top screen's height)
		const std::vector<uint32_t> pic = composeShot(src[0], src[1], std::max(src[0].uprightH(), 1) / 20, W, H);
		time_t t = time(nullptr);
		if (const char* n = getenv("BANANA_NOW")) if (*n) t = (time_t)atoll(n);
		std::string root = roms;
		while (root.size() > 1 && root.back() == '/') root.pop_back();
		root = root.find('/') == std::string::npos ? "." : root.substr(0, std::max<size_t>(1, root.find_last_of('/')));
		path = shotPath(root, system, rom, t);
		if (path.empty() || !writeShot(path, pic, W, H)) { path.clear(); return "The screenshot couldn't be saved"; }
		return "Screenshot saved";
	}
#endif
}
