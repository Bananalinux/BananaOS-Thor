// banana-ui: a game's cheats (design: docs/superpowers/specs/2026-11-30-cheats-design.md). One page for every emulator:
// the rows come from usr/libexec/banana/banana-cheats (the emulator's own cheat file, else the user's, else the card's
// database), a change goes back through it (kept in the emulator's own file; a running game gets it at once where its
// emulator can take it). The page says when a change counts: Live, On restart (the emulator reads its cheats as a game
// starts), Not supported (with another emulator of the system offered where one can).
//
// Opened from the in-game menu's Cheats tab (its cheatsOpen hook), the game page's Cheats row, and the quick menu's
// Cheats tile while a game runs. A change is given to a running RetroArch by stepping its cheat index there, which takes
// a moment a step: it runs on a thread, the page shows "Applying..." and takes the result when it is done.
//
// Keys: up/down a row, L/R a page, A (or left/right, or a tap) turns the row on or off, X every one off, Y only those on
// / all, B back. With no emulator that takes cheats, A gives the game the one offered.
// (host tests: BANANA_CHEATS for the tool, BANANA_ROCKNIX_OPTIONS for rocknix-options)
#include "settings.h"
#include "settings_draw.h"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <mutex>
#include <sstream>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace banana
{
	using rnds::Color;

	struct Settings::ChJob
	{
		std::atomic<bool> done{ false };
		std::mutex m;
		std::string out;
	};

	static std::string chTool()
	{
		const char* v = getenv("BANANA_CHEATS");
		return v && *v ? v : "/usr/libexec/banana/banana-cheats";
	}

	static std::string chOptionsTool()
	{
		const char* v = getenv("BANANA_ROCKNIX_OPTIONS");
		return v && *v ? v : "/usr/libexec/banana/rocknix-options";
	}

	// a program waited for, its output back (no shell)
	static std::string chCapture(const std::vector<std::string>& argv)
	{
		int fd[2];
		if (argv.empty() || access(argv[0].c_str(), X_OK) != 0 || pipe(fd) != 0) return "";
		pid_t p = fork();
		if (p == 0)
		{
			dup2(fd[1], 1); ::close(fd[0]); ::close(fd[1]);
			int nul = ::open("/dev/null", O_WRONLY); if (nul >= 0) dup2(nul, 2);
			std::vector<char*> a;
			for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
			a.push_back(nullptr);
			execv(a[0], a.data());
			_exit(127);
		}
		::close(fd[1]);
		std::string out;
		char buf[4096];
		ssize_t n;
		while (p > 0 && ((n = ::read(fd[0], buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR))) if (n > 0) out.append(buf, n);
		::close(fd[0]);
		if (p > 0) while (waitpid(p, nullptr, 0) < 0 && errno == EINTR) {}
		return out;
	}

	static std::vector<std::string> chArgs(const std::string& cmd, const std::string& system, const std::string& rom,
		const std::vector<std::string>& more, const std::string& emu, const std::string& core)
	{
		std::vector<std::string> a = { chTool(), cmd, system, rom };
		a.insert(a.end(), more.begin(), more.end());
		if (!emu.empty()) { a.push_back(emu); a.push_back(core); }
		return a;
	}

	// "%1 of %2 on" in the menu's language with the numbers put in (one string to translate, not three pieces)
	static std::string chCount(int on, int count)
	{
		std::string t = lang::tr("%1 of %2 on");
		for (auto [k, v] : { std::pair<const char*, int>{ "%1", on }, { "%2", count } })
		{
			const size_t at = t.find(k);
			if (at != std::string::npos) t.replace(at, 2, std::to_string(v));
		}
		return t;
	}

	static std::string chBase(const std::string& rom)
	{
		std::string b = rom.substr(rom.find_last_of('/') == std::string::npos ? 0 : rom.find_last_of('/') + 1);
		const size_t dot = b.find_last_of('.');
		return dot == std::string::npos || dot == 0 ? b : b.substr(0, dot);
	}

	std::string Settings::cheatsCaps(const std::string& romPath, const std::string& rxSystem) const
	{
		std::string o = chCapture(chArgs("caps", rxSystem, romPath, {}, "", ""));
		while (!o.empty() && (o.back() == '\n' || o.back() == '\r')) o.pop_back();
		return o;
	}

	std::string Settings::cheatsValue(const std::string& romPath, const std::string& rxSystem) const
	{
		std::istringstream in(cheatsCaps(romPath, rxSystem));
		std::string mode;
		int count = 0, on = 0;
		if (!(in >> mode >> count >> on)) return lang::tr("Not supported");
		if (mode == "none") return lang::tr("Not supported");
		if (!count) return lang::tr("None for this game");
		return chCount(on, count) + "  \xc2\xb7  " + lang::tr(mode == "live" ? "Live" : "On restart");
	}

	std::string Settings::gameCheatsState() const
	{
		if (page != GAME || !mOpen) return "closed";
		for (int i = 0; i < (int)pgRows.size(); i++)
			if (pgRows[i] == PG_CHEATS)
				return "row=" + std::to_string(i) + " of=" + std::to_string(pgRows.size()) + " sel=" + std::to_string(pgRow) + " value=" + pgCheats;
		return "none";
	}

	bool Settings::cheatsTile() const
	{
		return !gRxSystem.empty() && !gRomPath.empty() && access(chTool().c_str(), X_OK) == 0;
	}

	void Settings::openCheats(const std::string& romPath, const std::string& rxSystem, const std::string& emu, const std::string& core)
	{
		chBack = mOpen ? page : CHEATS;	// (CHEATS: opened with the menu closed - B closes it again)
		mOpen = true;
		wizard = false;
		inGroups = false;
		armed = -1;
		message.clear();
		page = CHEATS;
		chRom = romPath; chSystem = rxSystem; chEmu = emu; chCore = core;
		chSel = chTop = 0;
		chOnly = false;
		chHardcoreSeen = false;
		chNote.clear();
		chJob.reset();
		chLoad();
	}

	void Settings::chLoad()
	{
		chRows.clear();
		chMode = "none"; chLabel.clear(); chSource.clear(); chFile.clear(); chWhy.clear(); chOffer.clear(); chOfferLabel.clear();
		chHardcore = chRunning = chCanRestart = false;
		std::istringstream in(chCapture(chArgs("list", chSystem, chRom, {}, chEmu, chCore)));
		std::string ln;
		while (std::getline(in, ln))
		{
			std::vector<std::string> c;
			size_t at = 0;
			for (;;) { size_t t = ln.find('\t', at); c.push_back(ln.substr(at, t == std::string::npos ? t : t - at)); if (t == std::string::npos) break; at = t + 1; }
			if (c.size() < 2) continue;
			if (c[0] == "#mode") chMode = c[1];
			else if (c[0] == "#emulator") chLabel = c[1];
			else if (c[0] == "#source") chSource = c[1];
			else if (c[0] == "#file") chFile = c[1];
			else if (c[0] == "#why") chWhy = c[1];
			else if (c[0] == "#running") chRunning = c[1] == "1";
			else if (c[0] == "#hardcore") chHardcore = c[1] == "1";
			else if (c[0] == "#restart") chCanRestart = c[1] == "1";
			else if (c[0] == "#offer" && c.size() >= 3) { chOffer = c[1]; chOfferLabel = c[2]; }
			else if (c[0][0] != '#' && c.size() >= 4)
			{
				ChRow r;
				r.id = atoi(c[0].c_str()); r.section = c[1]; r.name = c[2]; r.on = c[3] == "1";
				chRows.push_back(r);
			}
		}
		const int n = (int)chShown().size();
		chSel = std::max(0, std::min(chSel, n - 1));
		chTop = std::max(0, std::min(chTop, chSel));
	}

	std::vector<int> Settings::chShown() const
	{
		std::vector<int> v;
		for (int i = 0; i < (int)chRows.size(); i++) if (!chOnly || chRows[i].on) v.push_back(i);
		return v;
	}

	std::string Settings::cheatsState() const
	{
		if (page != CHEATS || !mOpen) return "closed";
		int on = 0;
		for (const ChRow& r : chRows) on += r.on;
		std::string s = "mode=" + chMode + " rows=" + std::to_string(chRows.size()) + " on=" + std::to_string(on) +
			" sel=" + std::to_string(chSel) + " busy=" + (chJob ? "1" : "0") + " last=" + (chNote.empty() ? "-" : chNote);
		if (chOnly) s += " only";
		if (!chOffer.empty()) s += " offer=" + chOffer;
		const std::vector<int> shown = chShown();
		if (chSel >= 0 && chSel < (int)shown.size()) s += " row=" + chRows[shown[chSel]].name + (chRows[shown[chSel]].on ? ":on" : ":off");
		return s;
	}

	void Settings::chStart(const std::vector<std::string>& args)
	{
		auto job = std::make_shared<ChJob>();
		chJob = job;
		chNote.clear();
		std::thread([job, args]
		{
			std::string o = chCapture(args);
			while (!o.empty() && (o.back() == '\n' || o.back() == '\r')) o.pop_back();
			{ std::lock_guard<std::mutex> l(job->m); job->out = o.empty() ? "failed" : o; }
			job->done = true;
		}).detach();
	}

	bool Settings::chPoll()
	{
		if (!chJob || !chJob->done) return false;
		{ std::lock_guard<std::mutex> l(chJob->m); chNote = chJob->out; }
		chJob.reset();
		chLoad();	// (the file as it is now: the change, and anything RetroArch wrote)
		return true;
	}

	void Settings::chToggle(int row)
	{
		const std::vector<int> shown = chShown();
		if (row < 0 || row >= (int)shown.size() || chJob) return;
		const ChRow& r = chRows[shown[row]];
		// (hardcore RetroAchievements: RetroArch pauses them when a cheat goes on; said once before the first)
		if (!r.on && chHardcore && !chHardcoreSeen) { chHardcoreSeen = true; chNote = "hardcore"; return; }
		chStart(chArgs("set", chSystem, chRom, { std::to_string(r.id), r.on ? "0" : "1" }, chEmu, chCore));
	}

	int Settings::chVisible() const { return material() && lay() ? listRows() : ROWS; }

	Settings::Result Settings::pressCheats(Key k)
	{
		chPoll();
		const int n = (int)chShown().size();
		auto keep = [&] {
			if (chSel < chTop) chTop = chSel;
			if (chSel >= chTop + chVisible()) chTop = chSel - chVisible() + 1;
		};
		if (k == Key::B)
		{
			message.clear();
			if (chBack == CHEATS) { close(); return CLOSED; }
			page = chBack;
			if (page == GAME && !pgRom.empty()) pgCheats = cheatsValue(pgPath, pgRxSystem);	// (the game page's row: its count now)
			return MOVED;
		}
		if (k == Key::START) { page = LIST; mOpen = false; return CLOSED; }
		if (chJob) return NONE;	// (a change on its way: the rest waits)
		switch (k)
		{
		case Key::UP: case Key::DOWN:
			if (!n) return NONE;
			chSel = (chSel + (k == Key::UP ? n - 1 : 1)) % n;
			keep();
			return MOVED;
		case Key::L: case Key::R:
			if (!n) return NONE;
			chSel = std::max(0, std::min(n - 1, chSel + (k == Key::L ? -chVisible() : chVisible())));
			keep();
			return MOVED;
		case Key::A: case Key::LEFT: case Key::RIGHT:
			if (chMode == "none")
			{
				// another emulator of the system that takes cheats, for this game (as the game page's Emulator row keeps it)
				if (k != Key::A || chOffer.empty()) return NONE;
				std::string base = chRom.substr(chRom.find_last_of('/') == std::string::npos ? 0 : chRom.find_last_of('/') + 1);
				chCapture({ chOptionsTool(), "set", chSystem, base, "emulator", chOffer });
				chEmu.clear(); chCore.clear();
				chNote = "switched";
				chLoad();
				return CHANGED;
			}
			chToggle(chSel);
			return MOVED;
		case Key::X:
		{
			if (chMode == "restart" && chRunning && chCanRestart)
			{
				// "Restart game for me" (DraStic): banana-cheats saves a state, ends the game, starts it again through the
				// launch file and loads the state. It needs the game running, not frozen under the menu: the menu closes
				// and the tool runs on its own (a session of its own, not waited for)
				const std::vector<std::string> a = chArgs("restart", chSystem, chRom, {}, "", "");
				pid_t p = fork();
				if (p == 0)
				{
					setsid();
					if (fork() == 0)
					{
						int nul = ::open("/dev/null", O_RDWR);
						if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
						std::vector<char*> v;
						for (auto& x : a) v.push_back(const_cast<char*>(x.c_str()));
						v.push_back(nullptr);
						execv(v[0], v.data());
					}
					_exit(0);
				}
				if (p > 0) while (waitpid(p, nullptr, 0) < 0 && errno == EINTR) {}
				chNote = "restarting";
				close();
				return CLOSED;
			}
			int on = 0;
			for (const ChRow& r : chRows) on += r.on;
			if (!on) return NONE;
			chStart(chArgs("alloff", chSystem, chRom, {}, chEmu, chCore));
			return MOVED;
		}
		case Key::Y:
			chOnly = !chOnly;
			chSel = chTop = 0;
			return MOVED;
		default: return NONE;
		}
	}

	Settings::Result Settings::touchCheats(float x, float y)
	{
		if (y >= 418 && y <= 466) return x < 320 ? pressCheats(Key::B) : pressCheats(Key::A);
		const bool mat = material() && lay();
		const Measures m = measures();
		const float rowY = mat ? m.rowY : 82, pitch = mat ? m.rowPitch : 64;
		const int r = chTop + (int)((y - rowY) / pitch);
		if (y < rowY || r < chTop || r >= chTop + chVisible() || r >= (int)chShown().size()) return NONE;
		if (r != chSel) { chSel = r; return MOVED; }
		return pressCheats(Key::A);
	}

	void Settings::renderCheats()
	{
		chPoll();
		SPal p = pal(light);
		const std::vector<int> shown = chShown();
		const int n = (int)shown.size();
		const int sel = n ? std::min(chSel, n - 1) : -1;
		int on = 0;
		for (const ChRow& r : chRows) on += r.on;
		const bool busy = (bool)chJob;
		const std::string modeName = chMode == "live" ? "Live" : chMode == "restart" ? "On restart" : "Not supported";

		// the top screen: the game, how a change counts, the row's section and what happened last
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon("gamepad", 50, HEAD_ICON_Y, 3);
		text("Cheats", true, 17, 170, HEAD_SECTION_Y, p.muted, true, 1.4f);
		{ AsNamed named(*this); textFit(chBase(chRom), true, 30, 170, HEAD_LABEL_Y, 420, p.ink, true); }
		{
			std::string v = lang::tr(modeName);
			if (!chLabel.empty()) v += "  \xc2\xb7  " + chLabel;
			AsNamed named(*this);
			textFit(v, true, 22, 170, HEAD_VALUE_Y, 420, p.accent, true);
		}
		std::string help;
		if (busy) help = lang::tr("Applying the change to the game...");
		else if (chNote == "hardcore")
			help = lang::tr("Hardcore RetroAchievements are on: a cheat pauses them for this game until it starts again. Press A again to turn it on anyway.");
		else if (chNote.rfind("failed", 0) == 0)
			help = lang::tr(chNote == "failed safety state" ? "The save state before the first cheat couldn't be made, so nothing was changed." : "The change couldn't be made.");
		else if (chMode == "none")
		{
			help = lang::tr(chWhy == "title" ? "This game's title ID couldn't be read from its file, so its cheats can't be found."
				: chWhy == "core" ? "This core can't take cheats." : "This emulator can't take cheats from BananaOS.");
			if (!chOffer.empty()) help += " " + lang::tr("Press A to play this game with another emulator that can:") + " " + chOfferLabel + ".";
		}
		else if (chRows.empty())
			help = lang::tr("No cheats for this game on the card. Put a RetroArch .cht file named after the game in roms/cheats/<system>/ (for the 3DS: roms/cheats/<title ID>.txt).");
		else
		{
			const ChRow& r = chRows[shown.empty() ? 0 : shown[std::max(0, sel)]];
			if (sel >= 0 && !r.section.empty()) { AsNamed named(*this); help = r.section + ". "; }
			help += lang::tr(chMode == "live" ? (chRunning ? "A change reaches the game at once. The first cheat turned on makes a save state first."
					: "Kept for the game: it starts with the cheats that are on.")
				: chRunning && chCanRestart ? "This emulator reads its cheats when a game starts. X restarts the game for you: a save state first, then the game again with the cheats, then the state loaded."
				: "This emulator reads its cheats when a game starts: a change counts from the game's next start.");
			if (chNote == "restart") help += " " + lang::tr("Kept: it counts from the game's next start.");
			else if (chNote == "switched") help += " " + lang::tr("This game now starts in") + " " + chLabel + ".";
		}
		helpText(help, HELP_TOP, HELP_BOTTOM, p.muted);
		be->endScreen();

		// the bottom screen: the rows
		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		box("bubble", false, 18, 14, 604, 54);
		text("Cheats", true, 22, 38, 28, p.ink);
		{
			std::string count = chRows.empty() ? lang::tr(modeName) : chCount(on, (int)chRows.size());
			if (chOnly) count += "  \xc2\xb7  " + lang::tr("only on");
			AsNamed named(*this);
			const float w = text(count, true, 19, 0, 0, p.muted, false, 0, true);
			text(count, true, 19, 602 - w, 30, p.muted);
		}
		const bool mat = material() && lay();
		const Measures m = measures();
		const float rowY = mat ? m.rowY : 82, pitch = mat ? m.rowPitch : 64, rowH = mat ? m.rowH : 56;
		if (!n)
		{
			if (chMode == "none" && !chOffer.empty())
			{
				const std::string line = lang::tr("Takes cheats:") + " " + chOfferLabel;
				AsNamed named(*this);
				text(line, true, 20, 38, rowY + 16, p.muted);
			}
			else text(chMode == "none" ? "Not supported" : chRows.empty() ? "No cheats for this game" : "None on", true, 20, 38, rowY + 16, p.muted);
		}
		for (int r = chTop; r < n && r < chTop + chVisible(); r++)
		{
			const ChRow& row = chRows[shown[r]];
			const bool picked = r == sel;
			const float y = rowY + (r - chTop) * pitch;
			const std::string v = lang::tr(row.on ? "On" : "Off");
			box(picked ? "pick" : "slot", picked, 18, y, 604, rowH);
			if (mat)
			{
				Item it;
				it.label = row.name; it.kind = Item::CHOICE; it.key = "cheats";
				AsNamed named(*this);
				listRow(it, y, rowH, picked, v, false, false);
				continue;
			}
			const Color c = picked ? p.onPick : p.muted;
			{
				AsNamed named(*this);
				const float vw = text(v, true, 19, 0, 0, p.ink, false, 0, true);
				textFit(row.name, true, 20, 38, y + 16, 540 - vw, c, picked);
				text(v, true, 19, 586 - vw, y + 17, row.on ? (picked ? p.onPick : p.accent) : c);
			}
		}
		const float bw = faceWidth("B", "Back");
		face("B", "Back", 18, bw, 422);
		if (chMode == "restart" && chRunning && chCanRestart && n)
		{
			const float xw = faceWidth("X", "Restart game");
			face("X", "Restart game", 622 - xw - 12 - faceWidth("A", n && sel >= 0 && chRows[shown[sel]].on ? "Turn off" : "Turn on"), xw, 422);
		}
		const char* act = busy ? "Applying..." : chMode == "none" ? (chOffer.empty() ? "" : "Use it")
			: n && sel >= 0 && chRows[shown[sel]].on ? "Turn off" : "Turn on";
		if (*act)
		{
			const float aw = faceWidth("A", act);
			face("A", act, 622 - aw, aw, 422);
		}
		be->endScreen();
	}
}
