// Settings > System > Notices (the AYN Thor): the list of what tools posted with notify (notices.h), newest first,
// the selected one in full on the top screen; X twice clears the list. Drawn as Credits is.
#include "settings.h"
#include "settings_draw.h"
#include "notices.h"
#include <algorithm>
#include <cmath>
#include <ctime>

namespace banana
{
	using rnds::Color;

	void Settings::openNotices()
	{
		ntRows.clear();
		for (const notices::Notice& n : notices::list(data)) ntRows.push_back({ n.time, n.icon, n.title, n.text });
		ntSel = 0; ntTop = 0; ntAsk = false;
		mOpen = true; wizard = false; inGroups = false; armed = -1;
		page = NOTICES;
		if (log) log("notices open: " + std::to_string(ntRows.size()));
	}

	Settings::Result Settings::pressNotices(Key k)
	{
		const int n = (int)ntRows.size(), VIS = 8;
		if (k == Key::B) { if (ntAsk) { ntAsk = false; return MOVED; } page = LIST; return MOVED; }
		if (k == Key::START) { page = LIST; mOpen = false; return CLOSED; }
		if (k == Key::X && n)
		{
			// (twice: the first asks, as an ACTION row does)
			if (!ntAsk) { ntAsk = true; return MOVED; }
			notices::clear(data);
			ntRows.clear(); ntSel = 0; ntTop = 0; ntAsk = false;
			if (log) log("notices cleared");
			return MOVED;
		}
		ntAsk = false;
		if (!n) return NONE;
		int to = ntSel;
		if (k == Key::UP) to = std::max(0, ntSel - 1);
		else if (k == Key::DOWN) to = std::min(n - 1, ntSel + 1);
		else if (k == Key::L || k == Key::LEFT) to = std::max(0, ntSel - (VIS - 1));
		else if (k == Key::R || k == Key::RIGHT) to = std::min(n - 1, ntSel + (VIS - 1));
		else return NONE;
		if (to == ntSel) return NONE;
		ntSel = to;
		if (ntSel < ntTop) ntTop = ntSel;
		if (ntSel >= ntTop + VIS) ntTop = ntSel - VIS + 1;
		return MOVED;
	}

	// "14:05", or "3 Jan 14:05" for another day than today
	static std::string when(long long t)
	{
		time_t tt = (time_t)t, now = time(nullptr);
		if (const char* e = getenv("BANANA_NOW")) now = (time_t)atoll(e);
		struct tm a, b;
		localtime_r(&tt, &a); localtime_r(&now, &b);
		char buf[32];
		strftime(buf, sizeof buf, a.tm_yday == b.tm_yday && a.tm_year == b.tm_year ? "%H:%M" : "%e %b %H:%M", &a);
		std::string s = buf;
		return s[0] == ' ' ? s.substr(1) : s;
	}

	void Settings::renderNotices()
	{
		SPal p = pal(light);
		const int VIS = 8;
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon("phone", 50, 56, 3);
		text("Notices", true, 17, 170, 62, p.muted, true, 1.4f);
		if (ntRows.empty())
		{
			text("Nothing yet", true, 30, 170, 88, p.ink);
			wrapped("What the handheld and its tools say (a download done, a device paired, the battery) is kept here.", 22, 50, 210, 540, 4, p.muted);
		}
		else
		{
			const NtRow& r = ntRows[ntSel];
			text(fit(when(r.time), true, 22, 420), true, 22, 170, 92, p.accent);
			text(fit(r.title, true, 30, 540), true, 30, 50, 210, p.ink);
			wrapped(r.text, 22, 50, 260, 540, 5, p.muted);
		}
		be->endScreen();

		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		for (int i = 0; i < VIS && ntTop + i < (int)ntRows.size(); i++)
		{
			int v = ntTop + i;
			float y = 80 + i * 41;
			bool on = v == ntSel;
			box(on ? "pick" : "slot", on, 18, y, 604, 37);
			Color c = on ? p.onPick : p.ink;
			std::string w = when(ntRows[v].time);
			float tw = text(w, false, 17, 0, 0, c, false, 0, true);
			text(fit(ntRows[v].title, true, 18, 560 - tw - 24), true, 18, 34, y + 9, c);
			text(w, false, 17, 606 - tw, y + 10, on ? p.onPick : p.muted);
		}
		box("bubble", false, 18, 14, 604, 54);
		text("Notices", true, 22, 38, 28, p.ink);
		std::string count = std::to_string(ntRows.size());
		float cw = text(count, true, 17, 0, 0, p.muted, false, 0, true);
		text(count, true, 17, 602 - cw, 31, p.muted);
		float bw = faceWidth("B", "Back");
		face("B", "Back", 18, bw);
		if (!ntRows.empty())
		{
			std::string l = ntAsk ? "Clear: X again" : "Clear all";
			float xw = faceWidth("X", l);
			face("X", l, 622 - xw, xw);
		}
		be->endScreen();
	}

	// (the tests' rowkey verb, main.cpp: a row of the page open selected by its key, as the pad would reach it)
	bool Settings::selectKey(const std::string& key)
	{
		for (size_t i = 0; i < items.size(); i++)
			if (items[i].key == key && groupOf((int)i) == groupOf(sel))
			{
				sel = (int)i;
				top = std::max(groupStart(groupOf(sel)), sel - listRows() + 1);
				return true;
			}
		return false;
	}

	// a notice on the top screen: banner()'s pill in the notices' blue, the glyph notify was given (the theme's
	// ui/<glyph>-32.png) in its square, dark on the blue; the "!" sign when there is none or the theme hasn't it
	void Settings::noticeBanner(const std::string& title, const std::string& body, const std::string& glyphName)
	{
		const bool has = !glyphName.empty() && hasGlyph(glyphName, 32);
		banner(title, body, has ? 0 : 3, 0x4a9bff);
		if (has) glyphAt(glyphName, 32, 24, 20, 32, Color::hex(0x12181f));
	}

	// the game panel's look for notices (its loop, settings_gamepanel.cpp, calls these): once a second the notices
	// posted with --game are taken when settings.conf notices_game = on (and Do not disturb is off), kept in the list,
	// and the newest shown 4 s at the top of the panel; the others wait for the menu. True when the panel must redraw
	bool Settings::gameNoticeCheck(double t)
	{
		bool redraw = gnUntil > 0 && t >= gnUntil;
		if (redraw) gnUntil = 0;
		if (t - gnLooked < 1000) return redraw;
		gnLooked = t;
		if (getConfValue(data + "/settings.conf", "notices_game", "off") != "on") return redraw;
		std::vector<notices::Notice> n = notices::take(true);
		if (n.empty()) return redraw;
		notices::append(data, n);
		if (getConfValue(data + "/settings.conf", "notices_dnd", "off") == "on") return redraw;
		gnTitle = n.back().title; gnText = n.back().text; gnIcon = n.back().icon;
		gnUntil = t + 4000;
		if (log) log("game notice: " + gnTitle);
		return true;
	}

	void Settings::gameNoticeDraw()
	{
		if (!(gnUntil > 0 && now < gnUntil)) return;
		// the panel's own band at its foot (over the hint line, under the tiles): the material panel moves text near
		// a screen's top, so not banner()'s place; the same look, the glyph in the square
		const Color lightText = Color::hex(0xf1ede2), acc = Color::hex(0x4a9bff);
		const float y0 = 436;
		box("osd", false, 8, y0, 624, 64);
		be->fill(std::round(X(16)), std::round(X(y0 + 8)), std::round(X(48)), std::round(X(48)), acc);
		if (!gnIcon.empty() && hasGlyph(gnIcon, 32)) glyphAt(gnIcon, 32, 24, y0 + 16, 32, Color::hex(0x12181f));
		text(fit(gnTitle, true, 17, 540), true, 17, 78, y0 + 10, acc);
		if (!gnText.empty()) text(fit(gnText, false, 18, 540), false, 18, 78, y0 + 34, lightText);
	}
}
