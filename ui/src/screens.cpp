#include "screens.h"
#include "settings.h"
#include "kms.h"
#include "nightlight.h"
#include "../rnds/RndsRaster.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <dirent.h>
#include <fstream>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	std::string backlightTool()
	{
		const char* lx = getenv("BANANA_LIBEXEC");
		const std::string t = std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/backlight";
		return access(t.c_str(), X_OK) == 0 ? t : "";
	}

	bool backlightRun(const std::string& a1, const std::string& a2, const std::string& a3, const std::string& a4)
	{
		const std::string t = backlightTool();
		if (t.empty()) return false;
		pid_t p = fork();
		if (p == 0)
		{
			execl(t.c_str(), t.c_str(), a1.c_str(), a2.empty() ? nullptr : a2.c_str(), a3.empty() ? nullptr : a3.c_str(), a4.empty() ? nullptr : a4.c_str(), (char*)nullptr);
			_exit(127);
		}
		int st = 0;
		return p > 0 && waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) == 0;
	}

	void applyMenuScreens(const std::string& dataDir)
	{
		const std::string v = getConfValue(dataDir + "/settings.conf", "screens", "both");
		const char* r = getenv("BANANA_RUN");
		const std::string run = r && *r ? r : "/run/banana";
		// (each screen dark when the choice leaves it out, lit again where it was darkened and the choice has it)
		for (int s = 0; s < 2; s++)
		{
			const bool dark = (v == "top" && s == 1) || (v == "bottom" && s == 0);
			if (dark) backlightRun("off", std::to_string(s));
			else if (access((run + "/backlight-off-" + std::to_string(s)).c_str(), F_OK) == 0) backlightRun("on", std::to_string(s));
		}
	}

	bool dpConnected(const std::string& sysRoot)
	{
		const std::string dir = sysRoot + "/class/drm";
		DIR* d = opendir(dir.c_str());
		if (!d) return false;
		bool on = false;
		while (dirent* e = readdir(d))
		{
			const std::string n = e->d_name;
			if (n.compare(0, 4, "card") != 0 || n.find("-DP-") == std::string::npos) continue;
			std::string st;
			std::ifstream(dir + "/" + n + "/status") >> st;
			if (st == "connected") on = true;
		}
		closedir(d);
		return on;
	}

	void applyDocked(bool docked, const std::string& dataDir, const std::string& runDir)
	{
		const std::string mark = runDir + "/docked";
		const bool was = access(mark.c_str(), F_OK) == 0;
		if (docked == was) return;
		const std::string how = getConfValue(dataDir + "/settings.conf", "docked_screens", "on");
		if (docked)
		{
			std::ofstream(mark) << how << "\n";	// (what was done, for its undoing)
			if (how == "dim") backlightRun("push", "docked", "100", "100");
			else if (how == "off") { backlightRun("off", "0"); backlightRun("off", "1"); }
			return;
		}
		std::string did;
		std::ifstream(mark) >> did;
		unlink(mark.c_str());
		if (did == "dim") backlightRun("pop", "docked");
		else if (did == "off") { backlightRun("on", "0"); backlightRun("on", "1"); }
	}

	std::string wallpaperPath[2];

	void loadWallpapers(const std::string& dataDir)
	{
		const char* const K[2] = { "wallpaper_top", "wallpaper_bottom" };
		for (int i = 0; i < 2; i++)
		{
			const std::string v = getConfValue(dataDir + "/settings.conf", K[i], "none");
			const std::string p = dataDir + "/wallpapers/" + v;
			// (a name only: no way out of the folder; a file that went away: none)
			wallpaperPath[i] = v.empty() || v == "none" || v.find('/') != std::string::npos || access(p.c_str(), R_OK) != 0 ? "" : p;
		}
	}

	// the quick menu's row or tile named as quickState names it (screenshot, bottom_screen, refresh, quit, perf, volume,
	// a row's key): selected, for the tests' script (main.cpp's quicktile), whatever other tiles are around it
	bool Settings::quickSelect(const std::string& name)
	{
		for (int r = 0; r < (int)qRows.size(); r++)
		{
			const int q = qRows[r];
			const std::string n = q == -9 || q == -4 ? "screenshot" : q == -7 ? "bottom_screen" : q == -8 ? "refresh" : q == -2 ? "quit" : q == -3 ? "power" : q == -5 ? "running" : q == -6 ? "profile" : q == -10 ? "azscreen" : q == -11 ? "cheats" : q < 0 ? "perf"
				: items[q].key.empty() ? "volume" : items[q].key;
			if (n == name) { qSel = r; return true; }
		}
		return false;
	}

	bool gameNightTick(Display& disp, const std::string& dataDir)
	{
		static NightLight night;
		static double at = -1e9;
		struct timespec ts;
		clock_gettime(CLOCK_MONOTONIC, &ts);
		const double now = ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
		if (now - at < 1000) return false;
		at = now;
		night.load(dataDir + "/settings.conf");
		const time_t t = nightNow();
		const NightTint want[2] = { night.tint(0, t), night.tint(1, t) };
		return disp.retintGame(want);
	}

	bool Settings::isPicture(const std::string& name)
	{
		std::string x = name.size() > 5 ? name.substr(name.size() - 5) : name;
		for (auto& c : x) c = (char)tolower(c);
		return x.size() >= 4 && (x.compare(x.size() - 4, 4, ".png") == 0 || x.compare(x.size() - 4, 4, ".jpg") == 0 || x == ".jpeg");
	}

	bool Settings::previewable(const std::string& path)
	{
		int w = 0, h = 0;
		// (the screenshots are 1920 x 2214; 4096 x 4096 at most, 64 MB decoded)
		if (!rnds::imageSize(path, w, h) || w <= 0 || h <= 0) return false;
		if (w <= 4096 && h <= 4096) return true;
		fprintf(stderr, "banana-ui: files: %s is %dx%d: too large for a preview, not decoded\n", path.c_str(), w, h);
		return false;
	}

	bool Settings::drawPicture(const std::string& path, float x, float y, float w, float h)
	{
		if (path != picPath)
		{
			// (one picture kept: the one under the cursor; read again when the cursor comes to another)
			picPath = path; picTex.reset(); picW = picH = 0;
			// (its size read from the header first: a picture too large for a preview, a crafted one say, is never decoded
			// on the menu's thread; a review found a 12000x9000 PNG would take ~860 MB)
			if (previewable(path)) { rnds::Bitmap b = rnds::decodeFile(path); if (!b.empty()) { picW = b.w; picH = b.h; picTex = be->upload(b, true); } }
		}
		if (!picTex || picW <= 0 || picH <= 0) return false;
		const float k = std::min(w / picW, h / picH);
		const float dw = picW * k, dh = picH * k;
		be->draw(picTex, std::round(X(x + (w - dw) / 2)), std::round(X(y + (h - dh) / 2)), std::round(X(dw)), std::round(X(dh)), rnds::Color(1, 1, 1, 1));
		return true;
	}

	float Settings::sizeFor(const std::string& t, float normal, float width, float height) const
	{
		if (!textLarge || t.empty()) return normal;
		const float big = std::round(normal * 7 / 6);
		rnds::TextStyle st;
		st.font = B ? B : R;
		st.size = big;
		if (!st.font) return normal;
		const int lines = (int)rnds::layoutWrap(rnds::utf8to32(t), st, (int)width, 0).size();
		// (lines one and a half high, the material look's, the larger of the two looks')
		return (lines - 1) * big * 1.5f + big * 1.3f <= height ? big : normal;
	}
}
