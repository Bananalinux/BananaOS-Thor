// banana-ui: the Achievements page - a game's whole RetroAchievements list (the game page's Achievements row; the Thor's
// home: a tap on the achievements). Read-only, and nothing of its own on the network: ra_browse identifies the game and
// asks the server on its worker (the same answer the Thor's top screen shows its badges from), and fetches a badge only
// when its row is on screen. Top panel: the game, its progress, the achievement picked in full (badge, title, when it
// was unlocked, its points, its whole description); bottom panel: the list in the settings' rows, five at a time.
// (Ported from feat/achievements-list's page, f685b202, onto ra_browse's data.)
#include "settings.h"
#include "settings_draw.h"
#include "lang.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

using rnds::Color;

namespace banana
{
	namespace
	{
		// a translated line with its {name} placeholders filled in
		std::string fill(std::string t, const std::vector<std::pair<std::string, std::string>>& v)
		{
			for (auto& kv : v)
				if (size_t at = t.find(kv.first); at != std::string::npos) t.replace(at, kv.first.size(), kv.second);
			return t;
		}
		const float ACH_Y = 82, ACH_PITCH = 64, ACH_H = 56;	// the page's rows (the settings list's)
		const char* const SEP = "  \xc2\xb7  ";
		// an unlocked one's badge until its picture is there: a star in the accent colour (a locked one: the lock)
		const char* const STAR[9] = { "....#....", "...###...", "...###...", "#########", ".#######.", "..#####..", "..##.##..", ".##...##.", "##.....##" };

		std::string points(int n) { return n == 1 ? lang::tr("1 point") : fill(lang::tr("{n} points"), { { "{n}", std::to_string(n) } }); }
		// the server's "YYYY-MM-DD hh:mm:ss": the day (numbers read the same in every language)
		std::string day(const std::string& d) { return d.substr(0, 10); }
		std::string dayOf(long long t)
		{
			if (t <= 0) return "";
			time_t tt = (time_t)t;
			struct tm a;
			if (!localtime_r(&tt, &a)) return "";
			char b[16];
			strftime(b, sizeof b, "%Y-%m-%d", &a);
			return b;
		}
		std::string counts(const RaList& l)
		{
			return fill(lang::tr("{n} of {m} unlocked"), { { "{n}", std::to_string(l.earned) }, { "{m}", std::to_string(l.items.size()) } }) + SEP +
				fill(lang::tr("{n} / {m} points"), { { "{n}", std::to_string(l.pointsEarned) }, { "{m}", std::to_string(l.points) } });
		}
		std::string status(const RaItem& a)
		{
			if (!a.earned) return lang::tr("Locked");
			return fill(lang::tr("Unlocked {date}"), { { "{date}", day(a.date) } }) + SEP + lang::tr(a.hardcore ? "Hardcore" : "Softcore");
		}
		std::string stateText(const RaList& l)
		{
			switch (l.state)
			{
			case RaGame::WORKING: return lang::tr("Looking the game up on RetroAchievements...");
			case RaGame::NO_SET:
				return l.offline ? lang::tr("No connection to RetroAchievements, and no list kept for this game yet. Check Wi-Fi and open the page again.")
								 : lang::tr("RetroAchievements has no achievements for this game, or doesn't know this version of it.");
			default: return lang::tr("No RetroAchievements account with a Web API key on this handheld.");
			}
		}
	}

	void Settings::openAchievements()
	{
		achSel = achTop = 0;
		achGen = 0;
		achWaiting = true;
		achTex.clear();
		message.clear();
		if (!pgPath.empty()) ra::lookup(pgPath, pgSystem);	// (asked now, before the first frame)
		page = ACHIEVEMENTS;
		if (log) log("achievements: " + pgSystem + " " + pgPath);
	}

	std::string Settings::achState() const
	{
		if (!mOpen || page != ACHIEVEMENTS) return "closed";
		const RaList l = ra::list(pgPath, pgSystem);
		const char* st = l.state == RaGame::OK ? "ok" : l.state == RaGame::WORKING ? "working" : l.state == RaGame::NO_SET ? (l.offline ? "offline" : "noset") : "none";
		char b[96];
		snprintf(b, sizeof b, "%s %zu %d %d %d", st, l.items.size(), l.earned, achSel, achTop);
		return b;
	}

	std::string Settings::achRows() const
	{
		if (!mOpen || page != ACHIEVEMENTS) return "";
		const RaList l = ra::list(pgPath, pgSystem);
		std::string o;
		for (int r = achTop; r < (int)l.items.size() && r < achTop + achVisible(); r++) o += (o.empty() ? "" : "|") + l.items[r].title + (l.items[r].earned ? "*" : "");
		return o;
	}

	void Settings::achPlaceholder(const SPal& p, bool earned, float x, float y, float size)
	{
		box("bubble", false, x, y, size, size);
		if (!earned) { lock(x + size / 2 - 6, y + size / 2 - 9, p.muted); return; }
		const int k = std::max(1, (int)std::lround(size / 16 * s));
		const float w = 9.0f * k / s;
		sprite(STAR, 9, x + (size - w) / 2, y + (size - w) / 2, k, [&](char) { return p.accent; });
	}

	// a badge's texture: the locked one the server's _lock picture (grey); null while it is still to come (asked for here)
	rnds::TexPtr Settings::achBadge(const std::string& name, bool earned)
	{
		bool coming = false;
		const std::string file = ra::badge(name, earned, &coming);
		if (file.empty()) { achWaiting |= coming; return nullptr; }
		auto it = achTex.find(file);
		if (it != achTex.end()) return it->second;
		if (achTex.size() > 48) achTex.clear();	// (a long list scrolled through: only what is on screen kept)
		rnds::Bitmap b = rnds::decodeFile(file);
		rnds::TexPtr t = b.empty() ? nullptr : be->upload(b, true);
		achTex[file] = t;
		return t;
	}

	// a row: the badge, the title and one line of the description, the points and the day it was unlocked (or Locked) on
	// the right. Drawn as the settings' rows are: "pick" for the one picked, "slot" for the rest; a locked one's words muted
	void Settings::achRow(const SPal& p, const RaItem& it, float y, bool on)
	{
		AsNamed named(*this);	// (the server's words as they are; the page's own were translated as they were made)
		box(on ? "pick" : "slot", on, 18, y, 604, ACH_H);
		const bool got = it.earned;
		const Color ink = on ? p.onPick : got ? p.ink : p.muted, sub = on ? p.onPick : p.muted, mark = on ? p.onPickAccent : p.accent;
		const float bs = 44, by = y + (ACH_H - bs) / 2;
		if (rnds::TexPtr badge = achBadge(it.badge, got))
			be->draw(badge, std::round(X(28)), std::round(X(by)), std::round(X(bs)), std::round(X(bs)), Color(1, 1, 1, got ? 1.0f : 0.85f));
		else achPlaceholder(p, got, 28, by, bs);
		const float tx = 28 + bs + 12;
		const std::string pts = points(it.points);
		const float pw = text(pts, true, 17, 0, 0, mark, false, 0, true);
		text(pts, true, 17, 606 - pw, y + 7, got ? mark : sub);
		const std::string st = got ? day(it.date) : lang::tr("Locked");
		const float sw = text(st, false, 14, 0, 0, sub, false, 0, true);
		text(st, false, 14, 606 - sw, y + ACH_H - 24, sub);
		text(fit(it.title, true, 19, 606 - pw - 14 - tx), true, 19, tx, y + 6, ink);
		if (!it.desc.empty())
		{
			std::string d = it.desc;
			std::replace(d.begin(), d.end(), '\n', ' ');
			std::replace(d.begin(), d.end(), '\t', ' ');
			text(fit(d, false, 14, 606 - sw - 14 - tx), false, 14, tx, y + 31, sub);
		}
	}

	std::vector<Settings::Chip> Settings::achChips(int n)
	{
		std::vector<Chip> cs = { { Key::B, "B", "Back" } };
		if (n > achVisible()) cs.push_back({ Key::R, "L / R", "Page", true });
		return cs;
	}

	int Settings::achVisible() const
	{
		if (!material() || !shift.lay || shift.u1 <= 0) return ROWS;
		// (the room: from the first row down to where the quick menu's rows end too, 16 design px over the hints)
		const float bottom = (968 + 14 - 16) * shift.u1;
		return std::max(ROWS, (int)std::floor((bottom - ACH_Y + (ACH_PITCH - ACH_H)) / ACH_PITCH + 1e-3f));
	}

	Settings::Result Settings::pressAch(Key k)
	{
		const int n = (int)ra::list(pgPath, pgSystem).items.size();
		const int ROWS = achVisible();
		auto keep = [&] { if (achSel < achTop) achTop = achSel; if (achSel >= achTop + ROWS) achTop = achSel - ROWS + 1; };
		switch (k)
		{
		case Key::UP: case Key::DOWN:
			if (n < 2) return NONE;
			achSel = (achSel + (k == Key::UP ? n - 1 : 1)) % n;
			keep();
			return MOVED;
		case Key::L: case Key::R: case Key::LEFT: case Key::RIGHT:
		{
			// a page: the picked row as far on, the rows with it (the last page ends on the list's last row)
			if (n < 2) return NONE;
			const int d = k == Key::L || k == Key::LEFT ? -ROWS : ROWS;
			const int to = std::max(0, std::min(n - 1, achSel + d));
			if (to == achSel) return NONE;
			achSel = to;
			achTop = std::max(0, std::min(std::max(0, n - ROWS), achTop + d));
			keep();
			return MOVED;
		}
		case Key::B: case Key::START:
			achTex.clear();
			page = GAME;
			return MOVED;
		default: return NONE;	// (A: nothing to open, the top panel has the whole achievement)
		}
	}

	Settings::Result Settings::touchAch(float cx, float cy)
	{
		const int n = (int)ra::list(pgPath, pgSystem).items.size();
		const int ROWS = achVisible();
		if (downY >= 418 && downY <= 466)
		{
			// the chips: Back, and Page (the next page of rows; from the last page, back to the first)
			if (hitChip(downX, downY) != Key::R) return pressAch(Key::B);	// (Settings::touch takes a tap on a drawn chip first, E3)
			if (achSel >= n - 1) { achSel = achTop = 0; return MOVED; }
			return pressAch(Key::R);
		}
		// (on a screen laid out on its shape the rows go on under canvas y 414, where a touch is otherwise kept: the
		// touch's own y there)
		const float upFree = shift.freeY >= 0 ? shift.freeY / s : -1;
		const float py = downFree >= 0 ? downFree : downY;	// (where the press was)
		if (upFree >= 0) cy = upFree;
		if (py < ACH_Y || py >= ACH_Y + ROWS * ACH_PITCH || !n) return NONE;
		(void)cx;
		// a drag scrolls (a row each 64 px); a tap picks the row
		const float dy = py - cy;
		if (std::fabs(dy) > 32)
		{
			const int rows = (int)std::lround(dy / ACH_PITCH);
			achTop = std::max(0, std::min(std::max(0, n - ROWS), achTop + rows));
			achSel = std::max(achTop, std::min(achTop + ROWS - 1, std::min(n - 1, achSel)));
			return MOVED;
		}
		const int r = achTop + (int)((py - ACH_Y) / ACH_PITCH);
		if (r >= n || py - ACH_Y - (r - achTop) * ACH_PITCH > ACH_H || r == achSel) return NONE;
		achSel = r;
		return MOVED;
	}

	void Settings::renderAch()
	{
		SPal p = pal(light);
		achGen = ra::generation();	// (before reading: what lands after is drawn next time)
		const RaList l = ra::list(pgPath, pgSystem);
		const int n = (int)l.items.size();
		const bool ready = l.state == RaGame::OK && n;
		const int ROWS = achVisible();
		achWaiting = l.state == RaGame::WORKING;	// (and a badge still to come: achBadge)
		if (achSel >= n) achSel = std::max(0, n - 1);
		achTop = std::max(0, std::min(achTop, std::max(0, n - ROWS)));

		// ---- top: the game, its progress, the achievement picked in full
		be->beginScreen(0);
		{
		AsNamed named(*this);	// (each line below was translated as it was made, or is the server's / the game's)
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon(pgNds ? "nds" : "gamepad", 50, HEAD_ICON_Y, 3);
		std::string head = lang::tr("Achievements");
		// (an answer kept from before: when, so an old one reads as old - the worker asks again every 10 minutes)
		if (ready && l.savedAt > 0 && time(nullptr) - l.savedAt > 3600)
			head += SEP + fill(lang::tr("as of {date}"), { { "{date}", dayOf(l.savedAt) } });
		textFit(head, true, 17, 170, HEAD_SECTION_Y, 420, p.muted, false);
		textFit(pgTitle, true, 30, 170, HEAD_LABEL_Y, 420, p.ink, true);
		if (!ready)
		{
			textFit(l.state == RaGame::WORKING ? lang::tr("Loading...") : lang::tr("No list"), true, 22, 170, HEAD_VALUE_Y, 420, p.accent, false);
			helpText(stateText(l), HELP_TOP, HELP_BOTTOM, p.muted);
		}
		else
		{
			textFit(counts(l), true, 20, 170, HEAD_VALUE_Y, 420, p.accent, false);
			meter(50, 146, 540, l.points ? (double)l.pointsEarned / l.points : (double)l.earned / n);
			const RaItem& it = l.items[achSel];
			const float y0 = 178;
			if (rnds::TexPtr tex = achBadge(it.badge, it.earned))
				be->draw(tex, std::round(X(50)), std::round(X(y0)), std::round(X(64)), std::round(X(64)), Color(1, 1, 1, 1));
			else achPlaceholder(p, it.earned, 50, y0, 64);
			textFit(it.title, true, 22, 132, y0 + 2, 458, p.ink, true);
			textFit(status(it), true, 17, 132, y0 + 34, 458, it.earned ? p.accent : p.muted, false);
			text(points(it.points), false, 15, 132, y0 + 58, p.muted);
			helpText(it.desc.empty() ? lang::tr("No description.") : it.desc, y0 + 92, HELP_BOTTOM, p.ink);
		}
		}
		be->endScreen();

		// ---- bottom: the list
		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		box("bubble", false, 18, 14, 604, 54);
		{
		AsNamed named(*this);
		text(lang::tr("Achievements"), true, 22, 38, 28, p.ink);
		if (ready)
		{
			const std::string pos = std::to_string(achSel + 1) + " / " + std::to_string(n);
			const float w = text(pos, true, 17, 0, 0, p.muted, false, 0, true);
			text(pos, true, 17, 602 - w, 31, p.muted);
			for (int r = achTop; r < n && r < achTop + ROWS; r++) achRow(p, l.items[r], ACH_Y + (r - achTop) * ACH_PITCH, r == achSel);
			// where the rows are in the list: a thin bar at the right edge, when there are more than fit
			if (n > ROWS)
			{
				const float ty = ACH_Y, th = ROWS * ACH_PITCH - (ACH_PITCH - ACH_H);
				const float kh = std::max(16.0f, th * ROWS / n), ky = ty + (th - kh) * achTop / std::max(1, n - ROWS);
				be->fill(X(628), X(ty), X(4), X(th), p.line);
				be->fill(X(628), X(ky), X(4), X(kh), p.accent);
			}
		}
		else
		{
			box("slot", false, 18, ACH_Y, 604, 200);
			wrapped(stateText(l), 18, 40, ACH_Y + 22, 560, 6, p.muted);
		}
		}
		drawChips(achChips(ready ? n : 0));	// (the menu's own words: translated as drawn)
		be->endScreen();
	}
}
