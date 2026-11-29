// Settings > System > Storage (the AYN Thor): what fills the card, from usr/libexec/banana/storage's count (made in the
// background and kept in /run/banana/storage.usage: a du over a big card is slow, the menu only reads the result).
// The card's bar on the top screen with the handheld's own storage said for what it is; the kinds on the bottom one,
// largest first, each with its bar; X twice on a cache clears it; A counts again. Drawn as Credits is.
#include "settings.h"
#include "settings_draw.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace banana
{
	using rnds::Color;

	static std::string storageTool()
	{
		const char* lx = getenv("BANANA_LIBEXEC");
		return std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/storage";
	}

	static std::string sizeText(long long kb)
	{
		char b[32];
		if (kb >= 1024 * 1024) snprintf(b, sizeof b, "%.1f GB", kb / 1048576.0);
		else if (kb >= 1024) snprintf(b, sizeof b, "%.0f MB", kb / 1024.0);
		else snprintf(b, sizeof b, "%lld KB", kb);
		return b;
	}

	// the tool's answer (it returns at once: the count itself runs in the background)
	void Settings::readStorage()
	{
		stRows.clear(); stTotal = stFree = stSysTotal = stSysFree = 0; stCounting = false;
		std::string out;
		if (FILE* p = popen((storageTool() + " usage 2>/dev/null").c_str(), "r"))
		{
			char buf[512];
			while (fgets(buf, sizeof buf, p)) out += buf;
			pclose(p);
		}
		std::vector<StRow> games, other, big;
		std::stringstream in(out);
		std::string l;
		auto name = [&](const std::string& id) {
			for (auto& s : shelfSystems) if (s.first == id) return s.second;
			return id;
		};
		while (std::getline(in, l))
		{
			size_t eq = l.find('=');
			if (eq == std::string::npos) continue;
			std::string k = l.substr(0, eq);
			long long v = atoll(l.c_str() + eq + 1);
			if (k == "state") { stCounting = true; continue; }
			if (k == "total") { stTotal = v; continue; }
			if (k == "free") { stFree = v; continue; }
			if (k == "sys.total") { stSysTotal = v; continue; }
			if (k == "sys.free") { stSysFree = v; continue; }
			if (k == "time") continue;
			if (k == "big")
			{
				// "<KB> <system>/<name>": the game's name, its system's after it
				std::string rest = l.substr(eq + 1);
				size_t sp = rest.find(' '), sl = rest.find('/', sp == std::string::npos ? 0 : sp);
				if (sp != std::string::npos && sl != std::string::npos)
					big.push_back({ rest.substr(sl + 1) + " (" + name(rest.substr(sp + 1, sl - sp - 1)) + ")", "", v });
				continue;
			}
			if (k.compare(0, 5, "roms.") == 0) { if (v > 0) games.push_back({ name(k.substr(5)), "", v }); continue; }
			static const struct { const char* key; const char* label; const char* cache; } K[] = {
				{ "art", "Box art", "" }, { "saves", "Saves", "" }, { "states", "Save states", "" }, { "screenshots", "Screenshots", "" },
				{ "pc", "PC games", "" }, { "bios", "BIOS files", "" }, { "cache.menu", "The menu's cache", "menu" }, { "cache.browser", "The browser's cache", "browser" } };
			for (auto& x : K) if (k == x.key) other.push_back({ x.label, x.cache, v });
		}
		std::sort(games.begin(), games.end(), [](const StRow& a, const StRow& b) { return a.kb > b.kb; });
		stRows = games;
		stRows.insert(stRows.end(), other.begin(), other.end());
		// then the largest games, under a heading row (kb -1: no size, no bar)
		if (!big.empty()) { stRows.push_back({ "Largest games", "", -1 }); stRows.insert(stRows.end(), big.begin(), big.end()); }
	}

	void Settings::openStorage()
	{
		readStorage();
		stSel = 0; stTop = 0; stAsk = false;
		mOpen = true; wizard = false; inGroups = false; armed = -1;
		page = STORAGE;
		if (log) log("storage open: " + std::to_string(stRows.size()) + " kinds" + (stCounting ? ", counting" : "") +
			(stSysTotal > 0 ? ", the system's storage " + sizeText(stSysFree) + " free of " + sizeText(stSysTotal) : ""));
	}

	Settings::Result Settings::pressStorage(Key k)
	{
		const int n = (int)stRows.size(), VIS = 8;
		if (k == Key::B) { if (stAsk) { stAsk = false; return MOVED; } page = LIST; return MOVED; }
		if (k == Key::START) { page = LIST; mOpen = false; return CLOSED; }
		if (k == Key::A) { readStorage(); stSel = std::min(stSel, std::max(0, (int)stRows.size() - 1)); stAsk = false; return MOVED; }
		if (k == Key::X && n && !stRows[stSel].cache.empty())
		{
			if (!stAsk) { stAsk = true; return MOVED; }
			const std::string c = stRows[stSel].cache;
			if (system((storageTool() + " clear-cache " + c + " >/dev/null 2>&1").c_str()) != 0) {}
			if (log) log("storage cleared " + c);
			readStorage();
			stAsk = false;
			return MOVED;
		}
		stAsk = false;
		if (!n) return NONE;
		int to = stSel;
		if (k == Key::UP) to = std::max(0, stSel - 1);
		else if (k == Key::DOWN) to = std::min(n - 1, stSel + 1);
		else if (k == Key::L || k == Key::LEFT) to = std::max(0, stSel - (VIS - 1));
		else if (k == Key::R || k == Key::RIGHT) to = std::min(n - 1, stSel + (VIS - 1));
		else return NONE;
		if (to == stSel) return NONE;
		stSel = to;
		if (stSel < stTop) stTop = stSel;
		if (stSel >= stTop + VIS) stTop = stSel - VIS + 1;
		return MOVED;
	}

	void Settings::renderStorage()
	{
		SPal p = pal(light);
		const int VIS = 8;
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon("gear", 50, 56, 3);
		text("Storage", true, 17, 170, 62, p.muted, true, 1.4f);
		if (stTotal > 0)
		{
			text(sizeText(stFree) + " free of " + sizeText(stTotal), true, 26, 170, 88, p.ink);
			meter(50, 200, 540, (double)(stTotal - stFree) / stTotal);
		}
		else text(stCounting ? "Counting..." : "Not counted yet", true, 26, 170, 88, p.ink);
		wrapped(stCounting ? "The card is being counted: A shows the new count when it is done." : (stSysTotal > 0 ? "The card holds the games. A counts again." : "The card holds the games and everything else. A counts again."), 20, 50, 240, 540, 3, p.muted);
		// (the games on a card of their own and the rest on the handheld - ROCKNIX's sideload on the Thor -: that one's room
		// said; else BananaOS's own card, which holds everything)
		if (stSysTotal > 0)
			wrapped("The settings, saves' copies and the menu itself are on the handheld's own storage: " + sizeText(stSysFree) + " free of " + sizeText(stSysTotal) + ".", 20, 50, 340, 540, 3, p.muted);
		else wrapped("The handheld's own storage holds Android, encrypted. BananaOS runs from the card and never touches it.", 20, 50, 340, 540, 3, p.muted);
		be->endScreen();

		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		long long most = 1;
		for (auto& r : stRows) most = std::max(most, r.kb);
		for (int i = 0; i < VIS && stTop + i < (int)stRows.size(); i++)
		{
			int v = stTop + i;
			float y = 80 + i * 41;
			bool on = v == stSel;
			if (stRows[v].kb < 0)
			{
				// (a heading: the accent's colour, nothing to measure)
				if (on) box("pick", true, 18, y, 604, 37);
				text(fit(stRows[v].label, true, 17, 560), true, 17, 30, y + 12, on ? p.onPick : p.accent, true, 1.2f);
				continue;
			}
			box(on ? "pick" : "slot", on, 18, y, 604, 37);
			Color c = on ? p.onPick : p.ink;
			std::string sz = sizeText(stRows[v].kb);
			float tw = text(sz, false, 17, 0, 0, c, false, 0, true);
			text(fit(stRows[v].label, true, 18, 300), true, 18, 34, y + 9, c);
			if (stRows[v].kb > 0) be->fill(std::round(X(340)), std::round(X(y + 16)), std::max(1.f, std::round(X(150.f * stRows[v].kb / most))), std::round(X(6)), on ? p.onPick : p.accent);
			text(sz, false, 17, 606 - tw, y + 10, on ? p.onPick : p.muted);
		}
		box("bubble", false, 18, 14, 604, 54);
		text("Storage", true, 22, 38, 28, p.ink);
		float bw = faceWidth("B", "Back");
		face("B", "Back", 18, bw);
		if (!stRows.empty() && !stRows[stSel].cache.empty())
		{
			std::string l = stAsk ? "Clear: X again" : "Clear";
			float xw = faceWidth("X", l);
			face("X", l, 622 - xw, xw);
		}
		else
		{
			float aw = faceWidth("A", "Count again");
			face("A", "Count again", 622 - aw, aw);
		}
		be->endScreen();
	}
}
