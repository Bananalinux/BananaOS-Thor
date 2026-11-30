// banana-ui: a running 3DS game's screen in AzaharPlus (the AYN Thor's sideload: rocknix/sideload/start_azaharplus.sh),
// changed while it plays. The quick menu over the game has a "3DS screen" tile; it opens this page: the For row (this
// game, the default here, or every game of its system) and the game page's AzaharPlus rows (rocknix-options rows: internal
// resolution, screen layout, secondary display layout...), without the emulator row (another emulator is a new start).
// A change is kept as the game page keeps it (rocknix-options set, ROCKNIX's system.cfg), then written into the
// running AzaharPlus' qt-config.ini (azaharplus-config) and AzaharPlus told to read it again (SIGUSR1 to the pid
// start_azaharplus.sh keeps in /run/banana/azaharplus.pid; its patch 0006 applies it without stopping the game).
//
// The full menu (Home held: the game frozen in its cgroup) reaches the same rows on the running game's own page
// (setRx sends them the same way). The signal is sent at once there too: a frozen process keeps it pending and handles
// it when it is thawed (cgroup v2 freezer and the SIGSTOP fallback alike; checked on the PC, kernel 6.18: SIGUSR1 to a
// frozen task sat in ShdPnd until cgroup.freeze went to 0, then its handler ran), so nothing is queued here.
//
// Only a process that is AzaharPlus is signalled: the pid file's pid alive and /proc/<pid>/comm "azahar"; anything
// else (no file, a stale pid, another program) leaves the setting kept for the next start and nothing signalled.
// (host tests: BANANA_AZAHARPLUS_CONFIG, BANANA_AZAHARPLUS_INI, BANANA_AZAHARPLUS_PID stand in for the tool, the
// config file and the pid file; BANANA_ROCKNIX_OPTIONS for rocknix-options)
#include "settings.h"
#include "settings_draw.h"
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <fstream>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	using rnds::Color;

	static std::string azEnv(const char* k, const std::string& d)
	{
		const char* v = getenv(k);
		return v && *v ? v : d;
	}

	// a program waited for, its exit status (-1: it couldn't run or ended on a signal); no shell, its output dropped
	static int azRun(const std::vector<std::string>& argv)
	{
		if (argv.empty()) return -1;
		pid_t p = fork();
		if (p == 0)
		{
			int nul = ::open("/dev/null", O_WRONLY);
			if (nul >= 0) { dup2(nul, 1); dup2(nul, 2); }
			std::vector<char*> a;
			for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
			a.push_back(nullptr);
			execv(a[0], a.data());
			_exit(127);
		}
		if (p < 0) return -1;
		int st = 0;
		while (waitpid(p, &st, 0) < 0) if (errno != EINTR) return -1;
		return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
	}

	pid_t Settings::azaharPid() const
	{
		std::ifstream f(azEnv("BANANA_AZAHARPLUS_PID", runDir + "/azaharplus.pid"));
		long pid = 0;
		if (!(f >> pid) || pid <= 1) return 0;
		std::ifstream c("/proc/" + std::to_string(pid) + "/comm");
		std::string comm;
		std::getline(c, comm);
		return comm == "azahar" ? (pid_t)pid : 0;
	}

	bool Settings::azaharLive(const std::string& system, const std::string& rom) const
	{
		return !gRxSystem.empty() && system == gRxSystem && !gRomFile.empty() && rom == gRomFile && azaharPid() > 0;
	}

	// the running game's settings into AzaharPlus' file, then the signal to read it again; what happened, for the page
	// and the tests: "applied", "not running", "not written", "not signalled"
	std::string Settings::azaharApply()
	{
		const pid_t pid = azaharPid();
		if (pid <= 0 || gRxSystem.empty() || gRomFile.empty()) return azNote = "not running";
		const std::string tool = azEnv("BANANA_AZAHARPLUS_CONFIG", "/usr/libexec/banana/azaharplus-config");
		const std::string ini = azEnv("BANANA_AZAHARPLUS_INI", "/storage/.config/azaharplus/user/config/qt-config.ini");
		if (azRun({ tool, ini, gRxSystem, gRomFile }) != 0) return azNote = "not written";
		return azNote = kill(pid, SIGUSR1) == 0 ? "applied" : "not signalled";
	}

	bool Settings::azaharTile() const { return azaharLive(gRxSystem, gRomFile); }

	void Settings::openAzScreen()
	{
		azBack = page == QUICK ? QUICK : page == GAMEMENU ? GAMEMENU : page == GAME ? GAME : LIST;
		mOpen = true;
		wizard = false;
		inGroups = false;
		armed = -1;
		message.clear();
		page = AZSCREEN;
		azWhole = false;	// (in a game: this game's, as the owner wants a change there kept)
		azSel = azTop = 0;
		azNote.clear();
		azLoad();
	}

	void Settings::azLoad()
	{
		azRx = rxRead(gRxSystem, azWhole ? "-" : gRomFile);
		azRx.erase(std::remove_if(azRx.begin(), azRx.end(), [](const RxRow& r) { return r.key == "emulator"; }), azRx.end());
		azSel = std::min(azSel, (int)azRx.size());
	}

	std::string Settings::azState() const
	{
		if (page != AZSCREEN || !mOpen) return "closed";
		std::string r = "sel=" + std::to_string(azSel) + " for=" + (azWhole ? "system" : "game");
		for (const RxRow& x : azRx) r += " " + x.key + "=" + (x.at > 0 && x.at < (int)x.values.size() ? x.values[x.at] : "-");
		if (!azNote.empty()) r += " last=" + azNote;
		return r;
	}

	// row 0 the For row, then azRx's
	Settings::Result Settings::azStep(int d)
	{
		if (azSel == 0)
		{
			azWhole = !azWhole;
			azLoad();
			return MOVED;
		}
		if (azSel - 1 >= (int)azRx.size()) return NONE;
		RxRow& r = azRx[azSel - 1];
		const int nv = (int)r.values.size();
		if (nv < 2) return NONE;
		r.at = (r.at + d + nv) % nv;
		rxSet(gRxSystem, azWhole ? "-" : gRomFile, r);
		azaharApply();
		return CHANGED;
	}

	int Settings::azVisible() const { return material() && lay() ? listRows() : ROWS; }

	Settings::Result Settings::pressAzScreen(Key k)
	{
		const int n = 1 + (int)azRx.size();
		switch (k)
		{
		case Key::UP: case Key::DOWN:
			azSel = (azSel + (k == Key::UP ? n - 1 : 1)) % n;
			if (azSel < azTop) azTop = azSel;
			if (azSel >= azTop + azVisible()) azTop = azSel - azVisible() + 1;
			return MOVED;
		case Key::LEFT: case Key::L: return azStep(-1);
		case Key::RIGHT: case Key::R: case Key::A: return azStep(1);
		case Key::B: page = azBack; message.clear(); return MOVED;
		case Key::START: page = LIST; mOpen = false; return CLOSED;
		default: return NONE;
		}
	}

	Settings::Result Settings::touchAzScreen(float x, float y)
	{
		if (y >= 418 && y <= 466) return x < 320 ? pressAzScreen(Key::B) : pressAzScreen(Key::A);
		const bool mat = material() && lay();
		const Measures m = measures();
		const float rowY = mat ? m.rowY : 82, pitch = mat ? m.rowPitch : 64;
		const int r = azTop + (int)((y - rowY) / pitch);
		if (y < rowY || r < azTop || r >= azTop + azVisible() || r > (int)azRx.size()) return NONE;
		if (r != azSel) { azSel = r; return MOVED; }
		return azStep(x < 320 ? -1 : 1);
	}

	void Settings::renderAzScreen()
	{
		SPal p = pal(light);
		const int n = 1 + (int)azRx.size();
		auto label = [&](int r) { return r == 0 ? std::string("For") : azRx[r - 1].label; };
		auto value = [&](int r) { return r == 0 ? std::string(azWhole ? "Every game of its system" : "This game") : azRx[r - 1].names[azRx[r - 1].at]; };
		const int sel = std::min(azSel, n - 1);

		// the top screen (behind the quick menu's sheet it is the game's; over the full menu it is this): the row's help
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon("gamepad", 50, HEAD_ICON_Y, 3);
		text("This game's 3DS screen", true, 17, 170, HEAD_SECTION_Y, p.muted, true, 1.4f);
		{ AsNamed named(*this); textFit(gStateName, true, 30, 170, HEAD_LABEL_Y, 420, p.ink, true); }
		std::string help = sel == 0 ? lang::tr("This game only, or every game of its system that has no choice of its own.")
			: lang::tr(azRx[sel - 1].help);
		help += " " + lang::tr(azNote == "not running" ? "The game isn't running in AzaharPlus: kept for its next start." : "Changes show in the game at once.");
		wrapped(help, 20, HELP_X, HELP_TOP, HELP_W, 7, p.muted);
		be->endScreen();

		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		box("bubble", false, 18, 14, 604, 54);
		text("3DS screen", true, 22, 38, 28, p.ink);
		const bool mat = material() && lay();
		const Measures m = measures();
		const float rowY = mat ? m.rowY : 82, pitch = mat ? m.rowPitch : 64, rowH = mat ? m.rowH : 56;
		for (int r = azTop; r < n && r < azTop + azVisible(); r++)
		{
			const bool on = r == sel;
			const float y = rowY + (r - azTop) * pitch;
			const std::string v = value(r);
			box(on ? "pick" : "slot", on, 18, y, 604, rowH);
			if (mat)
			{
				Item it;
				it.label = label(r); it.kind = Item::CHOICE; it.key = "sliders";
				listRow(it, y, rowH, on, v, true, false);
				continue;
			}
			const Color c = on ? p.onPick : p.muted;
			text(label(r), true, 20, 38, y + 16, c);
			const std::string vf = fit(v, true, 19, 330);
			const float vw = text(vf, true, 19, 0, 0, p.ink, false, 0, true);
			arrow(true, 576, y + 21, c);
			text(vf, true, 19, 566 - vw, y + 17, c);
			arrow(false, 556 - vw - 2 - std::round(13 / 2.0f + 1), y + 21, c);
		}
		const float bw = faceWidth("B", "Back");
		face("B", "Back", 18, bw, 422);
		const float aw = faceWidth("A", "Change");
		face("A", "Change", 622 - aw, aw, 422);
		be->endScreen();
	}
}
