// banana-ui: the Game menu - the AYN Thor's Home button tapped in a game (main.cpp's homeMenu: the game paused in its
// cgroup, the menu on the bottom screen as the quick menu's sheet, the top screen left to the game's last picture).
// Tabs along the top, L / R between them, opened on Game every time:
//   Game     Resume, then Save, Load, Restart, Quit, then the slots (Auto, 1-6, Undo): Save and Load use the slot the
//            strip has. Quit asks: save your spot and quit, quit without saving, keep playing
//   States   every slot with its picture and time: A loads, X saves there, Y deletes (Y twice)
//   Cheats   the cheats work's page (cheatsOpen), where banana-cheats says the game has any
//   <emu>    the emulator's own: the 3DS screen rows (AZSCREEN) for AzaharPlus, its own menu where it has one
//   System   the quick menu's board (settings_quick.cpp, QUICK with gmOn: drawn under this header and tab bar)
// What it asks of the emulator goes through game-ctl (usr/libexec/banana/game-ctl: caps, states, save, load...), run off
// the menu's thread (gmJob); main lets the game run while it does (a frozen RetroArch can't answer) and freezes it again
// after, or closes the menu (a load, a restart: back into the game).
// OLED: true black, the accent's plate only under the selection, everything moved a few px each time it opens, dimmed
// after 20 s without a press, and after 2 min black with a small "Paused" that moves every 10 s.
// (host tests: BANANA_GAME_CTL, BANANA_CHEATS stand in for the tools; BANANA_GAME_MENU=1 off the Thor)
#include "settings.h"
#include "settings_draw.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>
#include <unistd.h>

namespace banana
{
	using rnds::Color;

	namespace
	{
		// the slots, as game-ctl names them (gmStates' order)
		const char* const GM_SLOTS[8] = { "auto", "1", "2", "3", "4", "5", "6", "undo" };
		const char* const GM_TAB_KEYS[5] = { "game", "states", "cheats", "emu", "system" };
		// the design's px on the 1240 x 1080 bottom screen
		constexpr float GX = 64, GW = 1112;
		constexpr float TAB_Y = 168, TAB_H = 60, BODY_Y = 268, CHIPS_Y = 968;
		constexpr double GM_DIM_MS = 20000, GM_DARK_MS = 120000;

		std::string gmQuote(const std::string& s)
		{
			std::string r = "'";
			for (char c : s) { if (c == '\'') r += "'\\''"; else r += c; }
			return r + "'";
		}

		std::string libexec()
		{
			const char* l = getenv("BANANA_LIBEXEC");
			return l && *l ? l : "/usr/libexec/banana";
		}

		// a slot's time: today's as the clock, older as the day
		std::string gmWhen(long long mt)
		{
			if (mt <= 0) return "";
			const char* fixed = getenv("BANANA_NOW");
			time_t tt = (time_t)mt, nt = fixed && *fixed ? (time_t)atoll(fixed) : time(nullptr);
			struct tm a, b;
			localtime_r(&tt, &a);
			localtime_r(&nt, &b);
			char w[24];
			strftime(w, sizeof w, a.tm_yday == b.tm_yday && a.tm_year == b.tm_year ? "%H:%M" : "%d %b", &a);
			return w;
		}
	}

	double Settings::gmClock()
	{
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	std::string Settings::gmTool() const
	{
		const char* t = getenv("BANANA_GAME_CTL");
		return t && *t ? t : libexec() + "/game-ctl";
	}

	bool Settings::gmHas(const std::string& cap) const { return std::find(gmCaps.begin(), gmCaps.end(), cap) != gmCaps.end(); }

	std::string Settings::gmEmuName() const
	{
		if (gmEmu == "retroarch" || gmEmu == "retroarch32") return "RetroArch";
		if (gmEmu == "azaharplus") return "AzaharPlus";
		if (gmEmu == "azahar") return "Azahar";
		if (gmEmu == "drastic") return "DraStic";
		if (gmEmu == "bananads") return "BananaDS";
		if (gmEmu == "ppsspp") return "PPSSPP";
		if (gmEmu == "dolphin") return "Dolphin";
		if (gmEmu.empty()) return "";
		std::string n = gmEmu;
		n[0] = (char)toupper((unsigned char)n[0]);
		return n;
	}

	// ---- what the emulator can do and what is saved ---------------------------------------------------------------------
	// game-ctl's lines (states, or menu's "caps ..." then the states): the caps kept, the states' slots
	static std::string gmRunTool(const std::string& cmd)
	{
		std::string out;
		if (FILE* f = popen(cmd.c_str(), "r"))
		{
			char b[4096];
			while (fgets(b, sizeof b, f)) out += b;
			pclose(f);
		}
		return out;
	}

	void Settings::gmStatesRead() { gmStatesTake(gmRunTool(gmQuote(gmTool()) + " states 2>/dev/null")); }

	void Settings::gmStatesTake(const std::string& out)
	{
		long long mt[8] = {};
		std::string file[8];
		std::istringstream in(out);
		std::string l;
		while (std::getline(in, l))
		{
			const size_t a = l.find('\t'), b = a == std::string::npos ? a : l.find('\t', a + 1);
			if (b == std::string::npos) continue;
			const std::string slot = l.substr(0, a);
			for (int i = 0; i < 8; i++)
				if (slot == GM_SLOTS[i]) { mt[i] = atoll(l.substr(a + 1, b - a - 1).c_str()); file[i] = l.substr(b + 1); }
		}
		for (int i = 0; i < 8; i++)
		{
			GmState& g = gmStates[i];
			if (g.mtime == mt[i] && g.file == file[i]) continue;
			g = GmState();
			g.mtime = mt[i];
			g.file = file[i];
		}
	}

	void Settings::gmRead()
	{
		gmCaps.clear();
		gmEmu.clear();
		gmCore.clear();
		{
			const char* r = getenv("BANANA_RUN");
			std::ifstream f(std::string(r && *r ? r : "/run/banana") + "/game-emu");
			std::string l;
			while (std::getline(f, l))
			{
				if (l.compare(0, 4, "emu=") == 0) gmEmu = l.substr(4);
				else if (l.compare(0, 5, "core=") == 0) gmCore = l.substr(5);
			}
		}
		// (one start of the tool: its caps, then the states)
		const std::string out = gmRunTool(gmQuote(gmTool()) + " menu 2>/dev/null");
		const std::string first = out.substr(0, out.find('\n'));
		if (first.compare(0, 4, "caps") == 0)
		{
			std::istringstream in(first.substr(4));
			for (std::string w; in >> w;) gmCaps.push_back(w);
		}
		for (auto& g : gmStates) g = GmState();
		if (gmHas("save") || gmHas("load")) gmStatesTake(out.find('\n') == std::string::npos ? "" : out.substr(out.find('\n') + 1));
		// the cheats' tool (the cheats work): "<live|restart|none> <count> <on>"; no tool, no tab
		gmCheatsCaps.clear();
		const char* ct = getenv("BANANA_CHEATS");
		const std::string cheats = ct && *ct ? ct : libexec() + "/banana-cheats";
		if (cheatsOpen && access(cheats.c_str(), X_OK) == 0 && !gRxSystem.empty() && !gRomPath.empty())
			if (FILE* f = popen((gmQuote(cheats) + " caps " + gmQuote(gRxSystem) + " " + gmQuote(gRomPath) + " 2>/dev/null").c_str(), "r"))
			{
				char b[256];
				if (fgets(b, sizeof b, f)) gmCheatsCaps = b;
				pclose(f);
				while (!gmCheatsCaps.empty() && (gmCheatsCaps.back() == '\n' || gmCheatsCaps.back() == '\r')) gmCheatsCaps.pop_back();
			}
	}

	void Settings::openGameMenu()
	{
		const double c0 = gmClock();
		openQuick();	// (the System tab's rows, and everything the quick menu reads)
		const double c1 = gmClock();
		// (Quit is the Game tab's, the 3DS screen the emulator tab's)
		qRows.erase(std::remove_if(qRows.begin(), qRows.end(), [](int q) { return q == -2 || q == -10; }), qRows.end());
		qSel = 0;
		gmOn = true;
		gmRead();
		if (log) log("game menu: the System rows in " + std::to_string((int)(c1 - c0)) + " ms, game-ctl and the cheats' tool in " + std::to_string((int)(gmClock() - c1)) + " ms");
		gmTabs.clear();
		gmTabs.push_back(GM_GAME);
		if ((gmHas("save") || gmHas("load")) && !gmHas("one-slot")) gmTabs.push_back(GM_STATES);	// (DraStic: one slot, no page of them)
		if (!gmCheatsCaps.empty() && gmCheatsCaps != "none 0 0") gmTabs.push_back(GM_CHEATS);
		if (azaharTile() || gmHas("emu-menu")) gmTabs.push_back(GM_EMU);
		gmTabs.push_back(GM_SYSTEM);
		gmTab = GM_GAME;
		gmRow = 0; gmCol = 0;
		gmStSel = 0; gmEmuSel = 0; gmDelArmed = -1; gmAsk = gmAskNext ? 0 : -1;
		gmAskNext = false;
		if (gmAsk == 0) { gmRow = 1; gmCol = 0; }
		// (the slot Save and Load use: the newest numbered one, else 1)
		gmSlot = 1;
		long long best = 0;
		for (int i = 1; i <= 6; i++) if (gmStates[i].mtime > best) { best = gmStates[i].mtime; gmSlot = i; }
		gmBusy.clear(); gmNote.clear();
		gmJobOn = false;
		gmIdleAt = gmClock();
		static int opens = 0;
		gmShiftX = (opens++ % 5 - 2) * 3;
		page = GAMEMENU;
	}

	bool Settings::gameMenuTab(const std::string& name)
	{
		if (!gmOn) return false;
		for (int t : gmTabs)
			if (name == GM_TAB_KEYS[t])
			{
				gmTab = t;
				page = t == GM_SYSTEM ? QUICK : GAMEMENU;
				return true;
			}
		return false;
	}

	std::string Settings::gameMenuState()
	{
		if (!mOpen || !gmOn) return "closed";
		std::string r = std::string("tab=") + GM_TAB_KEYS[gmTab] + " page=" + (page == QUICK ? "quick" : page == AZSCREEN ? "azscreen" : page == GAMEMENU ? "gamemenu" : "other");
		r += " row=" + std::to_string(gmRow) + " col=" + std::to_string(gmCol) + " slot=" + GM_SLOTS[gmSlot];
		r += " stsel=" + std::string(GM_SLOTS[gmStSel]) + " emusel=" + std::to_string(gmEmuSel);
		r += " tabs=";
		for (size_t i = 0; i < gmTabs.size(); i++) r += (i ? "," : "") + std::string(GM_TAB_KEYS[gmTabs[i]]);
		r += " states=";
		bool any = false;
		for (int i = 0; i < 8; i++) if (gmStates[i].mtime) { r += (any ? "," : "") + std::string(GM_SLOTS[i]); any = true; }
		if (!any) r += "-";
		r += " ask=" + (gmAsk < 0 ? std::string("-") : std::to_string(gmAsk));
		if (gmDelArmed >= 0) r += " delete=" + std::string(GM_SLOTS[gmDelArmed]);
		r += " busy=" + (gmJobOn ? gmCmdNow : std::string("-"));
		if (!gmNote.empty()) r += " note=" + gmNote;
		const double idle = gmClock() - gmIdleAt;
		r += idle >= GM_DARK_MS ? " idle=dark" : idle >= GM_DIM_MS ? " idle=dim" : "";
		return r;
	}

	// ---- commands -----------------------------------------------------------------------------------------------------
	Settings::Result Settings::gmRun(const std::string& args, const std::string& busy)
	{
		if (gmJobOn) return NONE;
		gmCmdNow = args;
		gmBusy = busy;
		gmNote.clear();
		gmJobOn = true;
		gmJob.start(gmQuote(gmTool()) + " " + args + " 2>&1; echo \"rc=$?\"", sync);
		if (log) log("game menu: game-ctl " + args);
		return GAME_CMD;
	}

	Settings::Result Settings::gameCmdFinish()
	{
		if (!gmJobOn || gmJob.running()) return NONE;
		std::string out;
		gmJob.take(out);
		gmJobOn = false;
		gmBusy.clear();
		int rc = 1;
		std::string why;
		{
			std::istringstream in(out);
			std::string l;
			while (std::getline(in, l))
			{
				if (l.compare(0, 3, "rc=") == 0) rc = atoi(l.c_str() + 3);
				else if (l.compare(0, 10, "game-ctl: ") == 0 && l.find("moved to the slot") == std::string::npos) why = l.substr(10);
			}
		}
		const std::string verb = gmCmdNow.substr(0, gmCmdNow.find(' '));
		const std::string arg = gmCmdNow.find(' ') == std::string::npos ? "" : gmCmdNow.substr(gmCmdNow.find(' ') + 1);
		auto slotName = [&](const std::string& a)
		{
			if (gmHas("one-slot")) return lang::tr("the quick slot");
			if (a == "auto") return lang::tr("Auto");
			if (a == "undo") return lang::tr("Undo");
			std::string t = lang::tr("slot {n}");
			const size_t at = t.find("{n}");
			if (at != std::string::npos) t.replace(at, 3, a);
			return t;
		};
		if (log) log("game menu: game-ctl " + gmCmdNow + ": rc " + std::to_string(rc) + (why.empty() ? "" : " (" + why + ")"));
		gmNoteAt = gmClock();
		if (rc != 0)
		{
			gmNote = (verb == "save" ? lang::tr("Couldn't save") : verb == "load" ? lang::tr("Couldn't load") :
				verb == "quit-prepare" ? lang::tr("Couldn't save your spot") : lang::tr("Didn't work")) + (why.empty() ? "" : ": " + why);
			gmStatesRead();
			return CHANGED;
		}
		if (verb == "save") { gmNote = lang::tr("Saved to") + " " + slotName(arg); gmStatesRead(); return CHANGED; }
		if (verb == "delete") { gmNote = lang::tr("Deleted") + " " + slotName(arg); gmStatesRead(); return CHANGED; }
		if (verb == "quit-prepare") return QUIT_GAME;
		// (a load, a restart, the emulator's own menu: back into the game)
		close();
		return CLOSED;
	}

	// ---- the tabs -------------------------------------------------------------------------------------------------------
	Settings::Result Settings::gmTabTo(int dir)
	{
		if (gmTabs.size() < 2 || gmJobOn) return NONE;
		int at = 0;
		for (int i = 0; i < (int)gmTabs.size(); i++) if (gmTabs[i] == gmTab) at = i;
		at = (at + dir + (int)gmTabs.size()) % (int)gmTabs.size();
		gmTab = gmTabs[at];
		gmDelArmed = -1;
		armed = -1;
		if (gmTab == GM_SYSTEM) { page = QUICK; qSel = 0; }
		else page = GAMEMENU;
		return MOVED;
	}

	bool Settings::gmWake()
	{
		const bool dimmed = gmClock() - gmIdleAt >= GM_DIM_MS;
		gmIdleAt = gmClock();
		return dimmed;
	}

	Settings::Result Settings::pressGameMenu(Key k)
	{
		if (gmJobOn) return NONE;	// (a command running: its line says so; nothing else until it is done)
		if (gmAsk >= 0)
		{
			// the quit question: its choices one under the other
			const bool canSave = gmHas("quit-save");
			const int n = canSave ? 3 : 2;
			switch (k)
			{
			case Key::UP: gmAsk = (gmAsk + n - 1) % n; return MOVED;
			case Key::DOWN: gmAsk = (gmAsk + 1) % n; return MOVED;
			case Key::B: gmAsk = -1; return MOVED;
			case Key::A:
			{
				const int a = gmAsk;
				gmAsk = -1;
				if (canSave)
				{
					if (a == 0) return gmRun("quit-prepare save", lang::tr("Saving your spot"));
					if (a == 1) return gmRun("quit-prepare nosave", lang::tr("Quitting"));
					return MOVED;
				}
				return a == 0 ? QUIT_GAME : MOVED;
			}
			default: return NONE;
			}
		}
		switch (k)
		{
		case Key::L: return gmTabTo(-1);
		case Key::R: return gmTabTo(1);
		case Key::B: close(); return CLOSED;
		default: break;
		}
		if (gmTab == GM_GAME)
		{
			// rows: 0 Resume; 1 Save, Load, Restart, Quit (those it can); 2 the slots
			std::vector<int> tiles;	// 0 save 1 load 2 restart 3 quit
			if (gmHas("save")) tiles.push_back(0);
			if (gmHas("load")) tiles.push_back(1);
			if (gmHas("reset")) tiles.push_back(2);
			tiles.push_back(3);
			const bool strip = (gmHas("save") || gmHas("load")) && !gmHas("one-slot");
			const int rows = strip ? 3 : 2;
			switch (k)
			{
			case Key::UP: if (gmRow == 0) return NONE; gmRow--; gmCol = std::min(gmCol, (int)tiles.size() - 1); return MOVED;
			case Key::DOWN: if (gmRow >= rows - 1) return NONE; gmRow++; if (gmRow == 1) gmCol = std::min(gmCol, (int)tiles.size() - 1); return MOVED;
			case Key::LEFT:
				if (gmRow == 1 && gmCol > 0) { gmCol--; return MOVED; }
				if (gmRow == 2 && gmSlot > 0) { gmSlot--; return MOVED; }
				return NONE;
			case Key::RIGHT:
				if (gmRow == 1 && gmCol + 1 < (int)tiles.size()) { gmCol++; return MOVED; }
				if (gmRow == 2 && gmSlot < 7) { gmSlot++; return MOVED; }
				return NONE;
			case Key::A:
				if (gmRow == 0) { close(); return CLOSED; }
				if (gmRow == 2)
				{
					// a slot: loaded (an empty one: saved into, where it can be)
					if (gmStates[gmSlot].mtime && gmHas("load")) return gmRun(std::string("load ") + GM_SLOTS[gmSlot], lang::tr("Loading"));
					if (!gmStates[gmSlot].mtime && gmSlot >= 1 && gmSlot <= 6 && gmHas("save")) return gmRun(std::string("save ") + GM_SLOTS[gmSlot], lang::tr("Saving"));
					return NONE;
				}
				switch (tiles[std::min(gmCol, (int)tiles.size() - 1)])
				{
				case 0:
					// (Auto and Undo are the menu's own: a save goes to a numbered slot)
					if (gmSlot < 1 || gmSlot > 6) gmSlot = 1;
					return gmRun(std::string("save ") + GM_SLOTS[gmSlot], lang::tr("Saving"));
				case 1:
					if (!gmStates[gmSlot].mtime) { gmNote = lang::tr("That slot is empty"); gmNoteAt = gmClock(); return CHANGED; }
					return gmRun(std::string("load ") + GM_SLOTS[gmSlot], lang::tr("Loading"));
				case 2: return gmRun("reset", lang::tr("Restarting"));
				default: gmAsk = 0; return MOVED;
				}
			default: return NONE;
			}
		}
		if (gmTab == GM_STATES)
		{
			// a grid of four: Auto, Undo, 1, 2 / 3, 4, 5, 6
			static const int ORDER[8] = { 0, 7, 1, 2, 3, 4, 5, 6 };
			int at = 0;
			for (int i = 0; i < 8; i++) if (ORDER[i] == gmStSel) at = i;
			const int was = at;
			switch (k)
			{
			case Key::LEFT: if (at % 4) at--; break;
			case Key::RIGHT: if (at % 4 < 3) at++; break;
			case Key::UP: if (at >= 4) at -= 4; break;
			case Key::DOWN: if (at < 4) at += 4; break;
			case Key::A:
				if (!gmStates[gmStSel].mtime) return NONE;
				return gmRun(std::string("load ") + GM_SLOTS[gmStSel], lang::tr("Loading"));
			case Key::X:
				if (gmStSel < 1 || gmStSel > 6 || !gmHas("save")) return NONE;
				gmSlot = gmStSel;
				return gmRun(std::string("save ") + GM_SLOTS[gmStSel], lang::tr("Saving"));
			case Key::Y:
				if (!gmStates[gmStSel].mtime || !gmHas("delete")) return NONE;
				if (gmDelArmed != gmStSel) { gmDelArmed = gmStSel; return MOVED; }
				gmDelArmed = -1;
				return gmRun(std::string("delete ") + GM_SLOTS[gmStSel], lang::tr("Deleting"));
			default: return NONE;
			}
			if (at == was) return NONE;
			gmStSel = ORDER[at];
			gmDelArmed = -1;
			return MOVED;
		}
		if (gmTab == GM_CHEATS)
		{
			if (k != Key::A || !cheatsOpen) return NONE;
			cheatsOpen(gRomPath, gRxSystem, gmEmu, gmCore);
			return MOVED;
		}
		if (gmTab == GM_EMU)
		{
			const int n = (azaharTile() ? 1 : 0) + (gmHas("emu-menu") ? 1 : 0);
			switch (k)
			{
			case Key::UP: if (gmEmuSel > 0) { gmEmuSel--; return MOVED; } return NONE;
			case Key::DOWN: if (gmEmuSel + 1 < n) { gmEmuSel++; return MOVED; } return NONE;
			case Key::A:
				if (azaharTile() && gmEmuSel == 0) { openAzScreen(); return MOVED; }
				if (gmHas("emu-menu")) return gmRun("emu-menu", lang::tr("Opening"));
				return NONE;
			default: return NONE;
			}
		}
		return NONE;
	}

	// ---- drawing ---------------------------------------------------------------------------------------------------------
	void Settings::gmHeader(const SPal& p)
	{
		const float u = shift.u1;
		gmK = px(1);
		gmU = u;
		auto bx = [&](float v) { return 18 + px(v - GX + gmShiftX); };
		auto by = [&](float v) { return (v + 14) * u; };
		const Color ink2 = mcol("ink2"), dim = mcol("dim");
		// the game (its title in the theme's face), then the emulator and what it is doing; the clock on the right
		{
			const float titleW = px(760);
			std::string g = gStateName.empty() ? lang::tr("Game") : gStateName;
			float gw = textWith(g, IM, "|im", px(46), 0, 0, p.ink, false, 0, true);
			while (gw > titleW && g.size() > 4) { g.pop_back(); while (!g.empty() && ((unsigned char)g.back() & 0xc0) == 0x80) g.pop_back(); gw = textWith(g + "...", IM, "|im", px(46), 0, 0, p.ink, false, 0, true); }
			if (g != (gStateName.empty() ? lang::tr("Game") : gStateName)) g += "...";
			textWith(g, IM, "|im", px(46), bx(GX), by(36), p.ink);
		}
		std::string sub;
		Color subc = ink2;
		if (gmJobOn) { sub = gmBusy + "..."; subc = p.accent; }
		else if (!gmNote.empty() && gmClock() - gmNoteAt < 6000) { sub = gmNote; subc = gmNote.find("Couldn") == 0 || gmNote.find("Didn") == 0 || gmNote.find(lang::tr("Couldn't")) == 0 ? mcol("dangerText") : mcol("ok"); }
		else
		{
			const std::string e = gmEmuName();
			sub = (e.empty() ? "" : e + (gmCore.empty() || gmCore == gmEmu ? "" : ", " + gmCore) + " \xc2\xb7 ") + lang::tr("Paused");
		}
		textWith(sub, IR, "|ir", px(28), bx(GX), by(100), subc);
		{
			const char* fixed = getenv("BANANA_NOW");
			time_t tt = fixed && *fixed ? (time_t)atoll(fixed) : time(nullptr);
			struct tm tmv;
			localtime_r(&tt, &tmv);
			bool h12 = false;
			for (const Item& it : items) if (it.key == "clock" && it.at >= 0 && it.at < (int)it.values.size()) h12 = it.values[it.at] == "12h";
			char clock[16];
			strftime(clock, sizeof clock, h12 ? "%I:%M %p" : "%H:%M", &tmv);
			const char* c = clock[0] == '0' && h12 ? clock + 1 : clock;
			const float cw = textWith(c, IM, "|im", px(36), 0, 0, ink2, false, 0, true);
			textWith(c, IM, "|im", px(36), bx(GX + GW) - cw, by(44), ink2);
		}
		// the tab bar: L and R at its ends, the tabs between, the one up in the accent with a short line under it
		const float ky = by(TAB_Y), kh = TAB_H * u, kw = px(56);
		for (int side = 0; side < 2; side++)
		{
			const float x = side ? bx(GX + GW) - kw : bx(GX);
			mpaint("pill", x, ky + (kh - px(52)) / 2, kw, px(52));
			const char* key = side ? "R" : "L";
			const float tw = text(key, true, 18, 0, 0, p.ink, false, 0, true);
			text(key, true, 18, x + (kw - tw) / 2, ky + (kh - px(52)) / 2 + px(10), p.ink);
		}
		std::vector<std::string> names;
		for (int t : gmTabs)
			names.push_back(t == GM_GAME ? lang::tr("Game") : t == GM_STATES ? lang::tr("States") : t == GM_CHEATS ? lang::tr("Cheats") :
				t == GM_SYSTEM ? lang::tr("System") : (azaharTile() && !gmHas("emu-menu") ? lang::tr("3DS screen") : gmEmuName()));
		const float z = px(32);
		float total = 0;
		std::vector<float> ws;
		for (auto& n : names) { ws.push_back(textWith(n, IM, "|im", z, 0, 0, p.ink, false, 0, true)); total += ws.back(); }
		const float x0 = bx(GX) + kw + px(36), x1 = bx(GX + GW) - kw - px(36);
		const float gap = names.size() > 1 ? std::max(px(16), (x1 - x0 - total) / (names.size() - 1)) : 0;
		float x = names.size() > 1 ? x0 : (x0 + x1 - total) / 2;
		for (size_t i = 0; i < names.size(); i++)
		{
			const bool on = gmTabs[i] == gmTab;
			textWith(names[i], IM, "|im", z, x, ky + (kh - z * 1.2f) / 2, on ? p.accent : ink2);
			if (on) be->fill(std::round(X(x)), std::round(X(ky + kh - px(4))), std::round(X(ws[i])), std::max(2.0f, std::round(X(px(5)))), p.accent);
			x += ws[i] + gap;
		}
		be->fill(std::round(X(bx(GX))), std::round(X(ky + kh + px(14))), std::round(X(px(GW))), std::max(1.0f, std::round(X(px(2)))), mcol("raised2"));
		(void)dim;
	}

	void Settings::gmIdleCover()
	{
		const double idle = gmClock() - gmIdleAt;
		if (idle < GM_DIM_MS) return;
		float ax, ay, aw, ah;
		rnds::screenArea(be, s, ax, ay, aw, ah);
		if (idle < GM_DARK_MS)
		{
			be->fill(0, 0, std::ceil(X(ax + aw + 40)), std::ceil(X(ay + ah + 40)), Color(0, 0, 0, 0.6f));
			return;
		}
		// black, and a small "Paused" that moves every 10 s (never the same pixels lit for long)
		be->fill(0, 0, std::ceil(X(ax + aw + 40)), std::ceil(X(ay + ah + 40)), Color(0, 0, 0, 1));
		const long step = (long)(idle / 10000);
		const float fx = (float)((step * 37) % 61) / 60.0f, fy = (float)((step * 23) % 43) / 42.0f;
		const std::string t = lang::tr("Paused");
		const float tw = textWith(t, IR, "|ir", px(26), 0, 0, mcol("dim"), false, 0, true);
		textWith(t, IR, "|ir", px(26), ax + 20 + fx * (aw - 40 - tw), ay + 20 + fy * (ah - 60), Color(0.35f, 0.34f, 0.32f, 1));
	}

	int Settings::gmIdleWake(double t) const
	{
		if (!gmOn || !mOpen) return -1;
		if (gmJobOn) return 30;
		const double idle = gmClock() - gmIdleAt;
		if (!gmNote.empty() && gmClock() - gmNoteAt < 6000) return (int)(gmNoteAt + 6000 - gmClock()) + 1;
		if (idle < GM_DIM_MS) return (int)(GM_DIM_MS - idle) + 1;
		if (idle < GM_DARK_MS) return (int)(GM_DARK_MS - idle) + 1;
		return (int)(10000 - std::fmod(idle, 10000.0)) + 1;
	}

	void Settings::renderGameMenu()
	{
		SPal p = pal(light);
		// (the top screen is the game's: the sheet shows the bottom one only; drawn black for a host that shows both)
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		be->endScreen();
		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		gmHeader(p);
		const float u = shift.u1;
		auto bx = [&](float v) { return 18 + px(v - GX + gmShiftX); };
		auto by = [&](float v) { return (v + 14) * u; };
		const Color ink2 = mcol("ink2"), dim = mcol("dim");
		const Color selInk = p.ink;	// (the look's selection is an accent ring round the dark material: its text stays the ink)
		// a tile: the material, the accent's plate when selected; an icon over its name, a line under
		auto tile = [&](float x0, float y0, float w0, float h0, const char* g, const std::string& label, const std::string& sub, bool on, bool danger)
		{
			const float x = bx(x0), y = by(y0), w = px(w0), h = h0 * u;
			mpaint(on ? "rowsel" : "tile", x, y, w, h);
			const Color c = on ? selInk : danger ? mcol("dangerText") : p.ink;
			const float gs = px(48);
			glyph(g, 32, x + (w - gs) / 2, y + px(30), on ? selInk : danger ? mcol("dangerText") : p.accent);
			const float lw = textWith(label, IM, "|im", px(32), 0, 0, c, false, 0, true);
			textWith(label, IM, "|im", px(32), x + (w - lw) / 2, y + px(94), c);
			if (!sub.empty())
			{
				const float sw = textWith(sub, IR, "|ir", px(24), 0, 0, ink2, false, 0, true);
				textWith(sub, IR, "|ir", px(24), x + (w - sw) / 2, y + px(140), on ? selInk : ink2);
			}
		};
		// a slot: its picture (the emulator's), its name and time
		auto slot = [&](float x0, float y0, float w0, int i, bool on, bool armedDel)
		{
			GmState& st = gmStates[i];
			const float x = bx(x0), y = by(y0), w = px(w0), pw = w - px(16), ph = pw * 2 / 3, h = ph + px(16) + px(48);
			mpaint(on ? "rowsel" : "tile", x, y, w, h);
			if (st.mtime && !st.tried)
			{
				st.tried = true;
				rnds::Bitmap b = rnds::decodeFile(st.file + ".png");
				if (!b.empty()) st.tex = be->upload(b, true);
			}
			if (st.tex) be->draw(st.tex, X(x + px(8)), X(y + px(8)), X(pw), X(ph), Color(1, 1, 1, 1));
			else
			{
				const std::string e = st.mtime ? lang::tr("No picture") : lang::tr("Empty");
				const float ew = textWith(e, IR, "|ir", px(22), 0, 0, dim, false, 0, true);
				textWith(e, IR, "|ir", px(22), x + (w - ew) / 2, y + px(8) + ph / 2 - px(14), dim);
			}
			const std::string n = i == 0 ? lang::tr("Auto") : i == 7 ? lang::tr("Undo") : GM_SLOTS[i];
			const Color c = on ? selInk : p.ink;
			textWith(armedDel ? lang::tr("Y again") : n, IM, "|im", px(24), x + px(12), y + h - px(40), armedDel ? mcol("dangerText") : c);
			const std::string wh = w0 >= 200 ? gmWhen(st.mtime) : "";	// (the strip's narrow slots: the name alone)
			const float ww = textWith(wh, IR, "|ir", px(20), 0, 0, ink2, false, 0, true);
			textWith(wh, IR, "|ir", px(20), x + w - px(12) - ww, y + h - px(38), on ? selInk : ink2);
			return h / u;
		};

		std::string bLabel = lang::tr("Resume"), aLabel = lang::tr("Choose"), xLabel;
		if (gmTab == GM_GAME)
		{
			// Resume, large
			{
				const float x = bx(GX), y = by(BODY_Y), w = px(GW), h = 128 * u;
				const bool on = gmRow == 0;
				mpaint(on ? "rowsel" : "tile", x, y, w, h);
				glyph("play", 32, x + px(40), y + (h - px(48)) / 2, on ? selInk : p.accent);
				textWith(lang::tr("Resume"), IM, "|im", px(40), x + px(120), y + px(24), on ? selInk : p.ink);
				textWith(lang::tr("Back to the game"), IR, "|ir", px(26), x + px(120), y + px(76), on ? selInk : ink2);
			}
			// the tiles it can do
			std::vector<int> tiles;
			if (gmHas("save")) tiles.push_back(0);
			if (gmHas("load")) tiles.push_back(1);
			if (gmHas("reset")) tiles.push_back(2);
			tiles.push_back(3);
			const int nt = (int)tiles.size();
			const float tw = (GW - (nt - 1) * 24) / nt, ty = BODY_Y + 152;
			if (gmHas("one-slot")) gmSlot = 1;
			const std::string slotLabel = gmHas("one-slot") ? lang::tr("Quick slot") : gmSlot >= 1 && gmSlot <= 6 ? lang::tr("Slot") + " " + GM_SLOTS[gmSlot] : gmSlot == 0 ? lang::tr("Auto") : lang::tr("Undo");
			for (int i = 0; i < nt; i++)
			{
				const bool on = gmRow == 1 && gmCol == i;
				const float x = GX + i * (tw + 24);
				switch (tiles[i])
				{
				case 0: tile(x, ty, tw, 190, "save", lang::tr("Save"), gmSlot >= 1 && gmSlot <= 6 ? slotLabel : lang::tr("Slot") + " 1", on, false); break;
				case 1: tile(x, ty, tw, 190, "load", lang::tr("Load"), slotLabel, on, false); break;
				case 2: tile(x, ty, tw, 190, "restart", lang::tr("Restart"), "", on, false); break;
				default: tile(x, ty, tw, 190, "quit", lang::tr("Quit"), gmHas("quit-save") ? lang::tr("Asks first") : "", on, true); break;
				}
			}
			// the slots
			if ((gmHas("save") || gmHas("load")) && !gmHas("one-slot"))
			{
				const float sy = ty + 190 + 34;
				textWith(lang::tr("Slots"), IR, "|ir", px(24), bx(GX), by(sy), ink2);
				const std::string hint = lang::tr("Left / right: the slot. A: load it");
				const float hw = textWith(hint, IR, "|ir", px(22), 0, 0, dim, false, 0, true);
				textWith(hint, IR, "|ir", px(22), bx(GX + GW) - hw, by(sy + 2), dim);
				const float sw = (GW - 7 * 12) / 8;
				for (int i = 0; i < 8; i++) slot(GX + i * (sw + 12), sy + 38, sw, i, gmRow == 2 && gmSlot == i, false);
			}
			if (gmRow == 0) aLabel = lang::tr("Resume");
		}
		else if (gmTab == GM_STATES)
		{
			static const int ORDER[8] = { 0, 7, 1, 2, 3, 4, 5, 6 };
			const float sw = (GW - 3 * 20) / 4;
			float sh = 0;
			for (int k = 0; k < 8; k++)
			{
				const int i = ORDER[k];
				sh = slot(GX + (k % 4) * (sw + 20), BODY_Y + (k / 4) * (sh + 20), sw, i, gmStSel == i, gmDelArmed == i);
			}
			// what the selected one is
			const float iy = BODY_Y + 2 * (sh + 20) + 4;
			const GmState& st = gmStates[gmStSel];
			std::string line = (gmStSel == 0 ? lang::tr("Auto: your spot from the last quit") : gmStSel == 7 ? lang::tr("Undo: the game before the last load") :
				lang::tr("Slot") + " " + GM_SLOTS[gmStSel]);
			if (st.mtime) line += " \xc2\xb7 " + gmWhen(st.mtime);
			else line += " \xc2\xb7 " + lang::tr("empty");
			textWith(line, IM, "|im", px(28), bx(GX), by(iy), p.ink);
			textWith(lang::tr("Loading keeps the game as it is now in Undo first."), IR, "|ir", px(24), bx(GX), by(iy + 44), ink2);
			aLabel = st.mtime ? lang::tr("Load") : "";
			if (gmStSel >= 1 && gmStSel <= 6 && gmHas("save")) xLabel = lang::tr("Save here");
			bLabel = lang::tr("Resume");
		}
		else if (gmTab == GM_CHEATS)
		{
			const float x = bx(GX), y = by(BODY_Y), w = px(GW), h = 150 * u;
			mpaint("rowsel", x, y, w, h);
			glyph("list", 32, x + px(40), y + (h - px(48)) / 2, selInk);
			textWith(lang::tr("Cheats"), IM, "|im", px(40), x + px(120), y + px(30), selInk);
			std::istringstream in(gmCheatsCaps);
			std::string mode;
			int count = 0, on = 0;
			in >> mode >> count >> on;
			std::string sub = std::to_string(on) + " " + lang::tr("of") + " " + std::to_string(count) + " " + lang::tr("on") + " \xc2\xb7 " +
				(mode == "live" ? lang::tr("changes apply at once") : mode == "restart" ? lang::tr("changes apply at the next start") : lang::tr("not supported here"));
			textWith(sub, IR, "|ir", px(26), x + px(120), y + px(86), selInk);
			aLabel = lang::tr("Open");
		}
		else if (gmTab == GM_EMU)
		{
			std::vector<std::pair<std::string, std::string>> rows;
			if (azaharTile()) rows.push_back({ lang::tr("3DS screen"), lang::tr("Layout, resolution, the second screen") });
			if (gmHas("emu-menu")) rows.push_back({ lang::tr("Open") + " " + gmEmuName() + lang::tr("'s own menu"), lang::tr("Everything else it has; the game goes on under it") });
			for (int i = 0; i < (int)rows.size(); i++)
			{
				const bool on = gmEmuSel == i;
				const float x = bx(GX), y = by(BODY_Y + i * 140), w = px(GW), h = 124 * u;
				mpaint(on ? "rowsel" : "tile", x, y, w, h);
				textWith(rows[i].first, IM, "|im", px(34), x + px(40), y + px(22), on ? selInk : p.ink);
				textWith(rows[i].second, IR, "|ir", px(24), x + px(40), y + px(72), on ? selInk : ink2);
			}
			aLabel = lang::tr("Open");
		}

		// the quit question, over the tab
		if (gmAsk >= 0)
		{
			const int nch = gmHas("quit-save") ? 3 : 2;
			const float x = bx(GX + 40), y = by(300), w = px(GW - 80), h = (160 + nch * 110 + 30) * u;
			be->fill(0, 0, std::ceil(X(700)), std::ceil(X(700)), Color(0, 0, 0, 0.7f));
			mpaint("card", x, y, w, h);
			std::string q = lang::tr("Quit") + " " + (gStateName.empty() ? lang::tr("the game") : gStateName) + "?";
			textWith(q, IM, "|im", px(38), x + px(40), y + px(36), p.ink);
			const bool canSave = gmHas("quit-save");
			textWith(canSave ? lang::tr("Save your spot to pick up right here next time, or quit without it.")
				: lang::tr("This emulator can't keep your spot: anything since your last save in the game is lost."),
				IR, "|ir", px(24), x + px(40), y + px(96), ink2);
			std::vector<std::string> ch;
			if (canSave) ch = { lang::tr("Save your spot and quit"), lang::tr("Quit without saving"), lang::tr("Keep playing") };
			else ch = { lang::tr("Quit"), lang::tr("Keep playing") };
			for (int i = 0; i < (int)ch.size(); i++)
			{
				const bool on = gmAsk == i;
				const float ry = y + px(160) + i * px(110);
				mpaint(on ? "rowsel" : "tile", x + px(40), ry, w - px(80), px(92));
				const bool danger = canSave ? i == 1 : i == 0;
				textWith(ch[i], IM, "|im", px(30), x + px(76), ry + px(26), on ? selInk : danger ? mcol("dangerText") : p.ink);
			}
			bLabel = lang::tr("Back");
			aLabel = lang::tr("Choose");
			xLabel.clear();
		}

		// the hints
		const float chipY = by(CHIPS_Y) - 14 * u + 14 * u;
		{
			float ax, ay, aw, ah;
			rnds::screenArea(be, s, ax, ay, aw, ah);
			(void)ax; (void)aw;
			const float cy = lay() ? 422 : ay + ah - 58;
			const float bw = faceWidth("B", bLabel);
			face("B", bLabel, 18, bw, cy);
			float rx = 622;
			if (!aLabel.empty() && !gmJobOn) { const float aw2 = faceWidth("A", aLabel); rx -= aw2; face("A", aLabel, rx, aw2, cy); rx -= 12; }
			if (!xLabel.empty() && !gmJobOn) { const float xw = faceWidth("X", xLabel); rx -= xw; face("X", xLabel, rx, xw, cy); }
		}
		(void)chipY;
		gmIdleCover();
		be->endScreen();
	}

	// ---- touch -------------------------------------------------------------------------------------------------------------
	Settings::Result Settings::gmTabTouch(float x, float y)
	{
		if (gmK <= 0 || gmU <= 0) return NONE;
		const float dy = y / gmU - 14;	// (the design's px)
		if (dy < TAB_Y - 10 || dy > TAB_Y + TAB_H + 10) return NONE;
		const float dx = (x - 18) / gmK + GX - gmShiftX;
		if (dx < GX + 80) return gmTabTo(-1);
		if (dx > GX + GW - 80) return gmTabTo(1);
		// (the tabs share the bar between the keys evenly enough for a finger)
		const float slot = (GW - 160) / std::max<size_t>(1, gmTabs.size());
		const int i = std::min((int)gmTabs.size() - 1, std::max(0, (int)((dx - GX - 80) / slot)));
		if (gmTabs[i] == gmTab) return NONE;
		gmTab = gmTabs[i];
		gmDelArmed = -1;
		if (gmTab == GM_SYSTEM) { page = QUICK; qSel = 0; }
		else page = GAMEMENU;
		return MOVED;
	}

	Settings::Result Settings::touchGameMenu(float cx, float cy)
	{
		(void)cx; (void)cy;
		if (gmJobOn) return NONE;
		if (gmK <= 0 || gmU <= 0) return NONE;
		// the chips
		if (downY >= 418 && downY <= 470 && gmAsk < 0)
		{
			if (downX < 320) return pressGameMenu(Key::B);
			return pressGameMenu(Key::A);
		}
		{
			const Result t = gmAsk < 0 ? gmTabTouch(downX, downY) : NONE;
			if (t != NONE) return t;
		}
		const float dx = (downX - 18) / gmK + GX - gmShiftX, dy = downY / gmU - 14;
		if (gmAsk >= 0)
		{
			const int n = gmHas("quit-save") ? 3 : 2;
			const int i = (int)std::floor((dy - 300 - 160) / 110);
			if (dy < 460 || i < 0 || i >= n) { gmAsk = -1; return MOVED; }
			gmAsk = i;
			return pressGameMenu(Key::A);
		}
		if (gmTab == GM_GAME)
		{
			if (dy >= BODY_Y && dy < BODY_Y + 128) { gmRow = 0; return pressGameMenu(Key::A); }
			int nt = (gmHas("save") ? 1 : 0) + (gmHas("load") ? 1 : 0) + (gmHas("reset") ? 1 : 0) + 1;
			const float tw = (GW - (nt - 1) * 24) / nt, ty = BODY_Y + 152;
			if (dy >= ty && dy < ty + 190)
			{
				const int i = std::min(nt - 1, std::max(0, (int)((dx - GX) / (tw + 24))));
				gmRow = 1; gmCol = i;
				return pressGameMenu(Key::A);
			}
			const float sy = ty + 190 + 34 + 38, sw = (GW - 7 * 12) / 8;
			if (!gmHas("one-slot") && dy >= sy && dy < sy + sw)
			{
				const int i = std::min(7, std::max(0, (int)((dx - GX) / (sw + 12))));
				if (gmRow == 2 && gmSlot == i) return pressGameMenu(Key::A);
				gmRow = 2; gmSlot = i;
				return MOVED;
			}
			return NONE;
		}
		if (gmTab == GM_STATES)
		{
			static const int ORDER[8] = { 0, 7, 1, 2, 3, 4, 5, 6 };
			const float sw = (GW - 3 * 20) / 4, sh = (sw - 16) * 2 / 3 + 64;
			const int c = (int)((dx - GX) / (sw + 20)), r = (int)((dy - BODY_Y) / (sh + 20));
			if (dy < BODY_Y || c < 0 || c > 3 || r < 0 || r > 1) return NONE;
			const int i = ORDER[r * 4 + c];
			if (gmStSel == i) return pressGameMenu(Key::A);
			gmStSel = i;
			gmDelArmed = -1;
			return MOVED;
		}
		if (gmTab == GM_CHEATS) return dy >= BODY_Y && dy < BODY_Y + 150 ? pressGameMenu(Key::A) : NONE;
		if (gmTab == GM_EMU)
		{
			const int i = (int)((dy - BODY_Y) / 140);
			const int n = (azaharTile() ? 1 : 0) + (gmHas("emu-menu") ? 1 : 0);
			if (dy < BODY_Y || i < 0 || i >= n) return NONE;
			gmEmuSel = i;
			return pressGameMenu(Key::A);
		}
		return NONE;
	}
}
