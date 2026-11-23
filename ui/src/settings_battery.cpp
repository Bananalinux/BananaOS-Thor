// banana-ui: Settings > Sleep & power > Battery (the AYN Thor). What Android shows only in parts: the charge, the
// battery's health against its design, its cycles and temperature, the power going out of it now, the time left from
// the last minutes' draw, a day's graph of the charge, and what each game drew (hours a full charge lasts at its pace).
// The work is usr/libexec/banana/battery's (the kernel's numbers, the history on the card, the games' counts through
// game.d/30-battery): this page only asks it and draws what it says; a value the kernel doesn't give is left out.
#include "settings.h"
#include "settings_draw.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	using rnds::Color;

	// the AYN Thor (as settings.cpp's board_(): /etc/banana/board, BANANA_BOARD in the tests)
	static bool batThor()
	{
		if (const char* b = getenv("BANANA_BOARD")) return std::string(b) == "thor";
		char l[32] = "";
		if (FILE* f = fopen("/etc/banana/board", "r")) { if (!fgets(l, sizeof l, f)) l[0] = 0; fclose(f); }
		return std::string(l).substr(0, 4) == "thor";
	}
	// the tool (BANANA_LIBEXEC: the tests' stand-in directory); "" where the image has none
	static std::string batteryTool()
	{
		const char* lx = getenv("BANANA_LIBEXEC");
		std::string p = std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/battery";
		return access(p.c_str(), X_OK) == 0 ? p : "";
	}
	static std::string batOut(const std::string& tool, const char* a, const char* b = nullptr)
	{
		std::string cmd = "'" + tool + "' " + a + (b ? std::string(" ") + b : "") + " 2>/dev/null";
		std::string out;
		if (FILE* f = popen(cmd.c_str(), "r")) { char buf[512]; while (fgets(buf, sizeof buf, f)) out += buf; pclose(f); }
		return out;
	}

	std::string Settings::batteryToolPath() { return batteryTool(); }
	bool Settings::batteryLimit()
	{
		static int has = -1;
		if (has < 0) { const std::string t = batThor() ? batteryTool() : ""; has = !t.empty() && batOut(t, "limit-caps").find("limit") != std::string::npos; }
		return has == 1;
	}

	bool Settings::batteryPage() { return batThor() && !batteryTool().empty(); }

	// a line on the history each minute the menu is up (main.cpp's minute tick): in the background, never waited for
	void Settings::batterySample()
	{
		static const std::string tool = batteryTool();
		if (tool.empty() || !batThor()) return;
		pid_t p = fork();
		if (p == 0)
		{
			if (fork() == 0) { setsid(); execl(tool.c_str(), tool.c_str(), "sample", (char*)nullptr); _exit(127); }
			_exit(0);
		}
		if (p > 0) waitpid(p, nullptr, 0);
	}

	void Settings::openBattery()
	{
		mOpen = true;
		wizard = false;
		inGroups = false;
		armed = -1;
		message.clear();
		page = BATTERY;
		batSel = 0;
		batInfo.clear(); batHist.clear(); batGames.clear();
		const std::string tool = batteryTool();
		if (tool.empty()) return;
		std::istringstream in(batOut(tool, "info"));
		for (std::string l; std::getline(in, l);)
			if (size_t e = l.find('='); e != std::string::npos) batInfo[l.substr(0, e)] = l.substr(e + 1);
		std::istringstream h(batOut(tool, "history", "24"));
		for (std::string l; std::getline(h, l);)
		{
			long t = 0; int pct = 0, mw = 0; char st[32] = "";
			if (sscanf(l.c_str(), "%ld %d %d %31s", &t, &pct, &mw, st) >= 2) batHist.push_back({ t, pct, st[0] == 'C' || st[0] == 'F' });
		}
		std::istringstream g(batOut(tool, "games"));
		for (std::string l; std::getline(g, l);)
		{
			std::vector<std::string> f;
			std::stringstream ls(l);
			for (std::string x; std::getline(ls, x, '\t');) f.push_back(x);
			if (f.size() < 5) continue;
			BatGame b;
			b.rom = f[0]; b.sys = f[1]; b.secs = atol(f[2].c_str()); b.mwh = atol(f[3].c_str()); b.hours = atof(f[4].c_str());
			size_t s = b.rom.find_last_of('/');
			b.name = s == std::string::npos ? b.rom : b.rom.substr(s + 1);
			if (size_t d = b.name.find_last_of('.'); d != std::string::npos && d > 0) b.name = b.name.substr(0, d);
			batGames.push_back(b);
		}
	}

	std::string Settings::batteryState() const
	{
		if (page != BATTERY || !mOpen) return "closed";
		std::string r;
		for (auto& kv : batInfo) r += kv.first + "=" + kv.second + " ";
		r += "history=" + std::to_string(batHist.size()) + " games=" + std::to_string(batGames.size()) + " sel=" + std::to_string(batSel);
		return r;
	}

	Settings::Result Settings::pressBattery(Key k)
	{
		switch (k)
		{
		case Key::UP: if (batSel > 0) { batSel--; return MOVED; } return NONE;
		case Key::DOWN: if (batSel + 1 < (int)batGames.size()) { batSel++; return MOVED; } return NONE;
		case Key::B: case Key::LEFT: page = LIST; message.clear(); return MOVED;
		case Key::START: page = LIST; mOpen = false; return CLOSED;
		default: return NONE;
		}
	}

	void Settings::renderBattery()
	{
		SPal p = pal(light);
		auto get = [&](const char* k) -> std::string { auto it = batInfo.find(k); return it == batInfo.end() ? "" : it->second; };
		auto hm = [](long minutes) { char t[32]; if (minutes >= 60) snprintf(t, sizeof t, "%ld h %02ld min", minutes / 60, minutes % 60); else snprintf(t, sizeof t, "%ld min", minutes); return std::string(t); };

		// ---- the top screen: the charge and the battery's own numbers ----
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		text("Battery", true, 17, 50, 46, p.muted, true, 1.4f);
		const std::string pct = get("percent"), st = get("state");
		text(pct.empty() ? std::string("No battery found") : pct + " %", true, 44, 50, 72, p.ink);
		std::string state = st == "Charging" ? "Charging" : st == "Full" ? "Full" : st == "Discharging" ? "On the battery" : st;
		if (!get("minutes").empty()) state += " \xc2\xb7 about " + hm(atol(get("minutes").c_str())) + " left";
		if (!get("minutes_full").empty()) state += " \xc2\xb7 full in " + hm(atol(get("minutes_full").c_str()));
		if (!state.empty()) text(fit(state, true, 22, 540), true, 22, 50, 134, p.accent);
		struct { const char* key; const char* label; const char* unit; } rows[] = {
			{ "watts", "Power now", " W" }, { "health", "Health (capacity left)", " %" }, { "cycles", "Charge cycles", "" }, { "temp_c", "Temperature", " \xc2\xb0" "C" },
		};
		float y = 190;
		const bool mat = material() && lay();
		if (mat)
		{
			// the material look: the numbers as tiles, two a row, each its value large over its name
			int k = 0;
			for (auto& r : rows)
			{
				std::string v = get(r.key);
				if (v.empty()) continue;
				if (std::string(r.key) == "watts" && v[0] == '-') v = v.substr(1);
				const float tx = 50 + (k % 2) * 276, ty = 186 + (k / 2) * 104;
				box("slot", false, tx, ty, 264, 92);
				text(v + r.unit, true, 30, tx + 18, ty + 12, p.ink);
				text(r.label, false, 17, tx + 18, ty + 58, p.muted);
				k++;
			}
		}
		else for (auto& r : rows)
		{
			std::string v = get(r.key);
			if (v.empty()) continue;
			if (std::string(r.key) == "watts" && !v.empty() && v[0] == '-') v = v.substr(1);
			text(r.label, false, 20, 50, y, p.muted);
			const std::string val = v + r.unit;
			const float w = text(val, true, 20, 0, 0, p.ink, false, 0, true);
			text(val, true, 20, 590 - w, y, p.ink);
			y += 40;
		}
		be->endScreen();

		// ---- the bottom screen: the last day's charge, then what each game drew ----
		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		box("bubble", false, 18, 14, 604, 54);
		text("The last 24 hours", true, 22, 38, 28, p.ink);
		// the graph: a bar each quarter of an hour (96 of them), its height the charge then, the accent while charging
		const float gx = 38, gy = 86, gw = 564, gh = 150;
		be->fill(X(gx), X(gy + gh), X(gw), X(2), p.line);
		be->fill(X(gx), X(gy), X(gw), X(1), p.line);
		// (now: the clock, BANANA_NOW in the tests)
		const char* bn = getenv("BANANA_NOW");
		const long nowT = bn && *bn ? atol(bn) : (long)time(nullptr);
		int lastPct[96]; bool lastChg[96];
		for (int i = 0; i < 96; i++) { lastPct[i] = -1; lastChg[i] = false; }
		for (auto& s : batHist)
		{
			long age = nowT - s.t;
			if (age < 0 || age >= 86400) continue;
			int b = 95 - (int)(age / 900);
			lastPct[b] = s.pct; lastChg[b] = s.chg;
		}
		const float bw = gw / 96;
		for (int i = 0; i < 96; i++)
		{
			if (lastPct[i] < 0) continue;
			const float h = gh * std::min(100, std::max(1, lastPct[i])) / 100.0f;
			be->fill(X(gx + i * bw + 1), X(gy + gh - h), X(std::max(1.0f, bw - 2)), X(h), lastChg[i] ? p.accent : p.muted);
		}
		if (batHist.empty()) text("Nothing yet: the menu notes the charge each minute it is up.", false, 18, gx + 10, gy + 60, p.muted);
		text("24 h ago", false, 15, gx, gy + gh + 8, p.muted);
		{ const float w = text("now", false, 15, 0, 0, p.muted, false, 0, true); text("now", false, 15, gx + gw - w, gy + gh + 8, p.muted); }
		// the games: hours a full charge lasts at each one's draw
		float ry = 276;
		text("Games on the battery", true, 18, 38, ry, p.ink);
		ry += 30;
		if (batGames.empty()) wrapped("Play a game on the battery for a while and it shows here, with how long a full charge lasts at its pace.", 18, 38, ry, 564, 3, p.muted);
		const int VIS = mat ? 3 : 4;
		const int first = std::max(0, std::min(batSel - VIS + 1, (int)batGames.size() - VIS));
		for (int i = first; i < (int)batGames.size() && i < first + VIS; i++)
		{
			const BatGame& g = batGames[i];
			const bool on = i == batSel;
			char v[64];
			const double w = g.secs > 0 ? g.mwh * 3.6 / g.secs : 0;	// (mWh over seconds, in watts)
			snprintf(v, sizeof v, "%.1f W \xc2\xb7 about %.1f h a charge", w, g.hours);
			if (mat)
			{
				// (the material look's list rows: a glyph tile, the name, the value at the right)
				box(on ? "pick" : "slot", on, 18, ry - 6, 604, 50);
				Item it;
				it.label = g.name; it.kind = Item::INFO; it.key = "battery";
				listRow(it, ry - 6, 50, on, v, false, false);
				ry += 56;
				continue;
			}
			box(on ? "pick" : "slot", on, 18, ry - 4, 604, 36);
			const float vw = text(v, false, 17, 0, 0, p.ink, false, 0, true);
			text(fit(g.name, true, 18, 560 - vw - 20), true, 18, 34, ry + 2, on ? p.onPick : p.ink);
			text(v, false, 17, 606 - vw, ry + 3, on ? p.onPick : p.muted);
			ry += 40;
		}
		be->endScreen();
	}
}
