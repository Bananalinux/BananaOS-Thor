// Settings > System > Date & time (the AYN Thor, BananaOS's own image): the date and the time set with the pad, for a
// handheld with no network to take them from. Left and right pick the field, up and down change it, A sets the clock
// through usr/libexec/banana/datetime (date -s, then the clock chip), B goes back unchanged. Drawn as Credits is.
#include "settings.h"
#include "settings_draw.h"
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	using rnds::Color;

	static int daysIn(int y, int m)
	{
		static const int D[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : D[(m - 1) % 12];
	}

	void Settings::openDateTime()
	{
		time_t now = time(nullptr);
		if (const char* e = getenv("BANANA_NOW")) now = (time_t)atoll(e);
		struct tm t;
		localtime_r(&now, &t);
		dtF[0] = std::max(2024, t.tm_year + 1900); dtF[1] = t.tm_mon + 1; dtF[2] = t.tm_mday; dtF[3] = t.tm_hour; dtF[4] = t.tm_min;
		dtSel = 0; dtDone.clear();
		mOpen = true; wizard = false; inGroups = false; armed = -1;
		page = DATETIME;
	}

	std::string Settings::dateTimeValue() const
	{
		char b[32];
		snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d", dtF[0], dtF[1], dtF[2], dtF[3], dtF[4]);
		return b;
	}

	Settings::Result Settings::pressDateTime(Key k)
	{
		if (k == Key::B) { page = LIST; return MOVED; }
		if (k == Key::START) { page = LIST; mOpen = false; return CLOSED; }
		if (k == Key::LEFT) { dtSel = (dtSel + 4) % 5; return MOVED; }
		if (k == Key::RIGHT) { dtSel = (dtSel + 1) % 5; return MOVED; }
		if (k == Key::UP || k == Key::DOWN)
		{
			const int d = k == Key::UP ? 1 : -1;
			static const int LO[] = { 2024, 1, 1, 0, 0 }, HI[] = { 2099, 12, 31, 23, 59 };
			int hi = dtSel == 2 ? daysIn(dtF[0], dtF[1]) : HI[dtSel];
			int& v = dtF[dtSel];
			v += d;
			if (v > hi) v = LO[dtSel];
			if (v < LO[dtSel]) v = hi;
			dtF[2] = std::min(dtF[2], daysIn(dtF[0], dtF[1]));	// (31 March to February: its last day)
			dtDone.clear();
			return MOVED;
		}
		if (k == Key::A)
		{
			const char* lx = getenv("BANANA_LIBEXEC");
			const std::string tool = std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/datetime";
			const std::string v = dateTimeValue();
			// (in the background, twice forked as Settings' spawn: no child left for the menu to wait for)
			pid_t p = fork();
			if (p == 0)
			{
				if (fork() == 0) { setsid(); execl(tool.c_str(), tool.c_str(), "set", v.c_str(), (char*)nullptr); _exit(127); }
				_exit(0);
			}
			if (p > 0)
			{
				waitpid(p, nullptr, 0);
				// (the menu's own value written too: the automatic setting off, or the network would put it back)
				setConfValue(data + "/settings.conf", "time_auto", "off");
				dtDone = "Set to " + v + ". The automatic time is off now.";
				if (log) log("datetime set " + v);
			}
			else dtDone = "The clock couldn't be set.";
			return CHANGED;
		}
		return NONE;
	}

	void Settings::renderDateTime()
	{
		SPal p = pal(light);
		static const char* NAMES[] = { "Year", "Month", "Day", "Hour", "Minute" };
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon("gear", 50, 56, 3);
		text("Date & time", true, 17, 170, 62, p.muted, true, 1.4f);
		text(dateTimeValue(), true, 30, 170, 88, p.ink);
		wrapped(dtDone.empty() ? "Up and down change the selected part, left and right pick another. A sets the clock; the automatic time from the network is switched off then."
			: dtDone, 22, 50, 210, 540, 5, dtDone.empty() ? p.muted : p.accent);
		be->endScreen();

		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		box("bubble", false, 18, 14, 604, 54);
		text("Date & time", true, 22, 38, 28, p.ink);
		for (int i = 0; i < 5; i++)
		{
			float x = 18 + i * 122, y = 170;
			bool on = i == dtSel;
			box(on ? "pick" : "slot", on, x, y, 112, 90);
			Color c = on ? p.onPick : p.ink;
			std::string v = std::to_string(dtF[i]);
			if (i > 0 && v.size() < 2) v = "0" + v;
			float w = text(v, true, 30, 0, 0, c, false, 0, true);
			text(v, true, 30, x + (112 - w) / 2, y + 16, c);
			float nw = text(NAMES[i], false, 15, 0, 0, c, false, 0, true);
			text(NAMES[i], false, 15, x + (112 - nw) / 2, y + 60, on ? p.onPick : p.muted);
		}
		float bw = faceWidth("B", "Back");
		face("B", "Back", 18, bw);
		float aw = faceWidth("A", "Set");
		face("A", "Set", 622 - aw, aw);
		be->endScreen();
	}
}
