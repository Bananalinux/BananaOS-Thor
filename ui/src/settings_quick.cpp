// banana-ui: the quick menu (the AYN Thor's Home button held for 3 s in a game: main.cpp brings it up over the bottom
// screen as a sheet, the game going on above it). One page on the bottom screen: the two screens' brightness and the
// volume as sliders, the running game's performance mode (outside a game on the Thor: the default for every game
// without its own), and the handheld's fan and stick lights where it has them.
// Left and right (or a tap) change one and it takes effect at once, through the same rows and tools as Settings; B
// closes it (and Home, main.cpp's). In a theme's material look (the Thor's) it is a board of tiles: the time and the
// date, the sliders as wide bars, the choices as tiles, and under them what the handheld is doing right now (the
// processor, the graphics, the memory, the power: the sysstat tool, asked once a second). The top screen isn't drawn.
#include "settings.h"
#include "settings_draw.h"
#include "sheet.h"
#include <algorithm>
#include <fstream>
#include <unistd.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	// a brightness slider's step nearest the fraction f of the way along (its values are thousandths: the RG DS's ten
	// tens, the Thor's 1% to 9% under them; stream A's A2)
	template <class Row> static int brightnessAt(const Row& it, float f)
	{
		int best = 0;
		for (int k = 0; k < (int)it.values.size(); k++)
			if (std::abs(atoi(it.values[k].c_str()) - f * 1000) < std::abs(atoi(it.values[best].c_str()) - f * 1000)) best = k;
		return best;
	}

	using rnds::Color;

	// a game's performance mode (as its game page's Performance row: per-game-perf.conf, banana-perf's profiles)
	static const char* const QUICK_PERF_VALUES[] = { "", "powersave", "balanced", "steady", "performance" };
	static const char* const QUICK_PERF_NAMES[] = { "As the system's", "Battery saver", "Balanced", "Steady", "Performance" };

	std::string Settings::defaultPerf()
	{
		const std::string v = getConfValue(data + "/settings.conf", "default_perf", "");
		for (int i = 1; i < 5; i++) if (v == QUICK_PERF_VALUES[i]) return v;
		return "";
	}

	std::string Settings::playPerf(const std::string& romName, const std::string& systemPerf)
	{
		std::string p = gamePerf(romName);
		if (p.empty()) p = defaultPerf();
		if (p.empty()) p = systemPerf;
		return p.empty() ? "balanced" : p;
	}

	// a program in the background, not waited for (as settings.cpp's spawn)
	static void quickSpawn(const char* path, const char* arg)
	{
		pid_t p = fork();
		if (p == 0)
		{
			if (fork() == 0) { setsid(); execl(path, path, arg, (char*)nullptr); _exit(127); }
			_exit(0);
		}
		if (p > 0) waitpid(p, nullptr, 0);
	}

	// armed (an action waiting for its second press) on the quick menu's Power off
	static constexpr int QUICK_POWER_ARMED = 9000;

	// the handheld (/etc/banana/board; BANANA_BOARD in the host tests)
	static std::string quickBoard()
	{
		if (const char* b = getenv("BANANA_BOARD")) return b;
		std::string s;
		if (FILE* f = fopen("/etc/banana/board", "r"))
		{
			char buf[64];
			if (fgets(buf, sizeof buf, f)) s = buf;
			fclose(f);
		}
		while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
		return s;
	}

	// the rows' place on the bottom panel (CSS px of the 640x480 canvas): big enough for a thumb
	static constexpr float Q_SLIDER_X = 300, Q_SLIDER_W = 236;

	// ---- the board (the material look) -------------------------------------------------------------------------------
	// its measures, the design's px on the 1240x1080 bottom screen: the sliders, the choices three a row, the meters two
	namespace
	{
		constexpr float QB_X = 64, QB_W = 1112, QB_GAP = 24;
		constexpr float QB_SL_Y = 128, QB_SL_H = 80, QB_SL_PITCH = 96;
		constexpr float QB_T_H = 104, QB_T_PITCH = 120, QB_M_H = 128, QB_M_PITCH = 144;
		constexpr float QB_CHIPS_Y = 968;	// (where the B and A chips' strip starts)
		struct QRect { float x, y, w, h; };
		// how many of the rows are sliders (they come first), and where everything is
		// (the Game menu's System tab: the board under its header and tab bar, top design px lower)
		constexpr float QB_GM_TOP = 162;
		struct QBoard
		{
			int sliders = 0, tiles = 0, cols = 3;
			float top = 0, tilesY = 0, metersY = 0, tH = QB_T_H, tPitch = QB_T_PITCH, slH = QB_SL_H, slPitch = QB_SL_PITCH;
			QRect slider(int i) const { return { QB_X, top + QB_SL_Y + i * slPitch, QB_W, slH }; }
			QRect tile(int i) const { const float w = (QB_W - (cols - 1) * QB_GAP) / cols; return { QB_X + (i % cols) * (w + QB_GAP), tilesY + (i / cols) * tPitch, w, tH }; }
			QRect meter(int i) const { const float w = (QB_W - QB_GAP) / 2; return { QB_X + (i % 2) * (w + QB_GAP), metersY + (i / 2) * QB_M_PITCH, w, QB_M_H }; }
			// (y0 > 0: the Game menu's System tab, under its tabs: lower sliders and four tiles a row, the Thor's 14 tiles
			// squeezed to unreadable in three, 2026-11-30)
			QBoard(int s, int t, float y0 = 0) : sliders(s), tiles(t), top(y0)
			{
				if (y0 > 0) { cols = 4; slH = 64; slPitch = 76; tH = 96; tPitch = 108; }
				tilesY = top + QB_SL_Y + s * slPitch + 8;
				// (more rows of tiles than fit above the chips - the B and A chips' strip starts at 968 -: the rows closer
				// and a little lower, all of them above it. Over a game the Thor has 15 tiles, five rows: the fifth was
				// drawn over the chips, 2026-11-23)
				const int rows = (t + cols - 1) / cols;
				const float room = QB_CHIPS_Y - 16 - tilesY, gap = tPitch - tH;
				if (rows > 0 && (rows - 1) * tPitch + tH > room) { tPitch = std::floor(room / rows); tH = tPitch - gap * 0.75f; }
				metersY = tilesY + rows * tPitch + 8;
			}
		};
	}

	int Settings::quickSliders() const
	{
		int n = 0;
		for (int q : qRows) { if (q < 0 || (items[q].kind != Item::BRIGHTNESS && items[q].kind != Item::VOLUME)) break; n++; }
		return n;
	}

	// what the handheld is doing (the sysstat tool's lines, name=value): asked again a second after the last time, in the
	// background (the tool takes ~100 ms on the Thor: waited for here, the menu stood still once a second, presses and
	// all); the headless test's settings run it at once
	bool Settings::quickPoll(double t)
	{
		if (page != QUICK || !mOpen) return false;
		bool changed = false;
		if (qDrop && !qShutting && qDropAt < 0) qDropAt = t;
		if (qDrop && qShutting && qDropShut < 0) qDropShut = t;
		if (qDrop && qShutting && t - qDropShut >= SHEET_DOWN_MS) { qDrop = qShutting = false; qDropHits.clear(); changed = true; }
		if (qDrop && (qShutting || t - qDropAt < SHEET_UP_MS + 40)) changed = true;	// (its way down or up drawn a frame at a time)
		if (!qClosing.empty() && appPoll)
			for (auto it = qClosing.begin(); it != qClosing.end();)
			{
				bool listed = false;
				for (const apps::App& a : appPoll->list()) listed |= a.id == *it;
				if (listed) ++it; else { it = qClosing.erase(it); changed = true; }
			}
		if (!qBoard || gmOn) return changed;	// (the Game menu's System tab has no meters)
		auto took = [&]
		{
			std::string out;
			if (!qStatJob.take(out)) return;
			std::map<std::string, std::string> got;
			size_t at = 0;
			while (at < out.size())
			{
				size_t nl = out.find('\n', at);
				if (nl == std::string::npos) nl = out.size();
				std::string l = out.substr(at, nl - at);
				at = nl + 1;
				while (!l.empty() && l.back() == '\r') l.pop_back();
				const size_t eq = l.find('=');
				if (eq != std::string::npos && eq > 0) got[l.substr(0, eq)] = l.substr(eq + 1);
			}
			// (the first answer has no processor load yet: the last one kept until there is one)
			if (!got.count("cpu") && qStats.count("cpu")) got["cpu"] = qStats["cpu"];
			changed |= got != qStats;
			qStats.swap(got);
		};
		took();
		if (qStatJob.running() || (qStatAt > 0 && t - qStatAt < 1000)) return changed;
		qStatAt = t;
		const char* e = getenv("BANANA_SYSSTAT");
		const std::string tool = e && *e ? e : "/usr/libexec/banana/sysstat";
		qStatJob.start("'" + tool + "' 2>/dev/null", sync);
		took();	// (sync: done already)
		return changed;
	}

	void Settings::openQuick()
	{
		mOpen = true;
		wizard = false;
		inGroups = false;
		armed = -1;
		message.clear();
		page = QUICK;
		qRows.clear();
		for (const char* k : { "top", "bottom" })
			for (int i = 0; i < (int)items.size(); i++) if (items[i].key == k && items[i].kind == Item::BRIGHTNESS) qRows.push_back(i);
		for (int i = 0; i < (int)items.size(); i++) if (items[i].kind == Item::VOLUME) { qRows.push_back(i); break; }
		if (!gRomFile.empty())
		{
			// over a game: Quit game first among the choices (the owner: easy to leave a game; -2), then its mode (-1)
			qRows.push_back(-2);
			qRows.push_back(-1);
			// (a 3DS game in AzaharPlus: its screen's rows, changed while it plays - settings_azahar.cpp; -10)
			if (azaharTile()) qRows.push_back(-10);
			qPerf = 0;
			const std::string pf = gamePerf(gRomFile);
			for (int i = 1; i < 5; i++) if (pf == QUICK_PERF_VALUES[i]) qPerf = i;
		}
		else if (quickBoard() == "thor")
		{
			// outside a game (the Thor, whose system-wide performance mode Android has here): the mode every game without
			// its own starts in (-1 too; settings.conf's default_perf, ahead of each system's), where the game's would be
			qRows.push_back(-1);
			qPerf = 0;
			const std::string pf = defaultPerf();
			for (int i = 1; i < 5; i++) if (pf == QUICK_PERF_VALUES[i]) qPerf = i;
		}
		// the Thor: what runs in the background (Discord while a game is played), its list dropping down from the tile (-5)
		if (appPoll && quickBoard() == "thor")
		{
			qRows.push_back(-5);
			appPoll->soon(now);
		}
		qDrop = qShutting = false; qDropSel = 0; qDropAct = 0; qDropArm = -1; qDropHits.clear();
		// the handheld's own (handheld caps: the fan, the stick lights), where it has them
		for (const char* k : { "fan", "leds", "leds_level", "leds_effect" })
			for (int i = 0; i < (int)items.size(); i++) if (items[i].key == k && !items[i].values.empty()) qRows.push_back(i);
		// (stream A: its rows and tiles of the quick menu)
		for (int i = 0; i < (int)items.size(); i++) if (items[i].key == "night_light" && !items[i].values.empty()) qRows.push_back(i);	// (Night light: Off, On, By the clock)
		// (Bottom screen: this system's own choice of the bottom screen in its games, bottom_in_games.<system>; the
		// running game's system as game.d/20-screens keeps it, the AYN Thor's)
		qBottomSys.clear();
		if (!gRomFile.empty()) { std::ifstream(runDir + "/screens-game") >> qBottomSys; if (!qBottomSys.empty()) qRows.push_back(-7); }
		// (Refresh: the top screen's rate for this game, per-game-refresh.conf, read by refresh-for in the launchers;
		// where the tool is, the AYN Thor's 60/120 Hz top panel)
		if (!gRomFile.empty() && access(((getenv("BANANA_LIBEXEC") && *getenv("BANANA_LIBEXEC") ? std::string(getenv("BANANA_LIBEXEC")) : std::string("/usr/libexec/banana")) + "/refresh-for").c_str(), X_OK) == 0) qRows.push_back(-8);
		// (stream B: its rows and tiles of the quick menu)
		if (!gRomPath.empty() && gameProfiles()) qRows.push_back(-6);	// (Game profile: its own page, this game's fan, lights, screens)
		// (stream C: its rows and tiles of the quick menu)
		// (stream D: its rows and tiles of the quick menu)
		// the Thor: Wi-Fi and Bluetooth (the Settings rows: the same tools), a screenshot of both screens (-4), and Power
		// off, last (-3): its power button only sleeps it (logind's HandlePowerKey), so the quick menu is where it is
		// turned off; a second press does it
		if (quickBoard() == "thor")
		{
			for (const char* k : { "wifi", "bluetooth" })
				for (int i = 0; i < (int)items.size(); i++) if (items[i].key == k && !items[i].values.empty()) { qRows.push_back(i); break; }
			qRows.push_back(-4);
			qRows.push_back(-3);
		}
		// (Screenshot, -9: both screens as one picture, the game's where it can be read - the menu's own, screenshot.h;
		// not beside the Thor's own tile, -4, which is this one on its own image and grim under ROCKNIX's sway)
		if (screenshot && !gRomFile.empty() && std::find(qRows.begin(), qRows.end(), -4) == qRows.end()) qRows.push_back(-9);
		// only its own rows read (and the clock's, for the header): every row of Settings, as Settings' open reads them, took
		// ~100 ms on the Thor before the sheet showed; Settings reads them all again when it opens
		for (int q : qRows) if (q >= 0) load(items[q]);
		for (auto& it : items) if (it.key == "clock") load(it);
		qSel = 0;
		qDrag = -1;
		qBoard = rnds::themeFiles.panels == "material";	// (until it is drawn: renderQuick knows)
		qStatAt = 0;
		quickPoll(now);
	}

	bool Settings::quickOpen() const { return mOpen && page == QUICK; }

	// the Game menu in place of the quick menu over a game: the AYN Thor (BANANA_GAME_MENU=1 for a test elsewhere, 0 to
	// keep the quick menu), unless settings.conf's game_menu is off
	bool Settings::gameMenuWanted() const
	{
		const char* e = getenv("BANANA_GAME_MENU");
		if (e && *e) return *e == '1';
		return quickBoard() == "thor" && getConfValue(data + "/settings.conf", "game_menu", "on") != "off";
	}

	std::string Settings::quickState()
	{
		if (page != QUICK || !mOpen) return "closed";
		std::string r = "sel=" + std::to_string(qSel);
		for (int q : qRows)
		{
			if (q == -9) { r += " screenshot"; continue; }
			if (q == -10) { r += " azscreen"; continue; }
			if (q == -6) { r += " profile"; continue; }	// (stream B)
			if (q == -8) { const std::string v = perGame("per-game-refresh.conf", gRomFile); r += " refresh=" + (v.empty() ? std::string("system") : v); continue; }
			if (q == -7) { r += " bottom_screen=" + getConfValue(data + "/settings.conf", "bottom_in_games." + qBottomSys, "auto"); continue; }
			if (q == -2) { r += " quit"; continue; }
			if (q == -3) { r += armed == QUICK_POWER_ARMED ? " power=armed" : " power"; continue; }
			if (q == -4) { r += " shot"; continue; }
			if (q == -5) { r += " running=" + std::to_string(dropApps().size()); continue; }
			if (q < 0) { r += std::string(" perf=") + QUICK_PERF_VALUES[qPerf]; continue; }
			const Item& it = items[q];
			r += " " + (it.key.empty() ? std::string("volume") : it.key) + "=" + (it.at >= 0 && it.at < (int)it.values.size() ? it.values[it.at] : "?");
		}
		// (a slider under a finger: the level live now, not kept until the lift)
		if (qDrag >= 0 && qDrag < (int)qRows.size() && qRows[qDrag] >= 0)
		{
			const Item& it = items[qRows[qDrag]];
			r += " drag=" + (qDragAt >= 0 && qDragAt < (int)it.values.size() ? it.values[qDragAt] : std::string("?"));
		}
		if (qDrop) r += qShutting ? " drop=closing" : " drop=" + std::to_string(qDropSel) + ":" + std::to_string(qDropAct) + (qDropArm >= 0 ? ":armed" : "");
		return r;
	}

	Settings::Result Settings::quickStep(int row, int dir, int to)
	{
		if (row < 0 || row >= (int)qRows.size()) return NONE;
		const int q = qRows[row];
		if (q != -3) armed = -1;
		if (q == -9) { close(); if (screenshot) screenshot(); return CLOSED; }
		if (q == -6) { openGameProfile(gRomPath, gStateName); return MOVED; }	// (stream B: the game's profile)
		if (q == -10) { openAzScreen(); return MOVED; }	// (the running AzaharPlus game's 3DS screen)
		if (q == -8)
		{
			// the system's (nothing kept), 60, 120 in turn, for this game: from its next start
			static const char* const V[3] = { "", "60", "120" };
			const std::string cur = perGame("per-game-refresh.conf", gRomFile);
			int at = cur == "60" ? 1 : cur == "120" ? 2 : 0;
			at = to >= 0 ? std::min(2, to) : (at + (dir < 0 ? 2 : 1)) % 3;
			setPerGame("per-game-refresh.conf", gRomFile, V[at]);
			return CHANGED;
		}
		if (q == -7)
		{
			// auto, on, off in turn, for this system; the game's hook applies it as the game goes on (resumed)
			static const char* const V[3] = { "auto", "on", "off" };
			const std::string cur = getConfValue(data + "/settings.conf", "bottom_in_games." + qBottomSys, "auto");
			int at = cur == "on" ? 1 : cur == "off" ? 2 : 0;
			at = to >= 0 ? std::min(2, to) : (at + (dir < 0 ? 2 : 1)) % 3;
			setConfValue(data + "/settings.conf", "bottom_in_games." + qBottomSys, V[at]);
			return CHANGED;
		}
		if (q == -2) return QUIT_GAME;
		if (q == -5) { dropOpen(); return MOVED; }
		if (q == -4)
		{
			// the screenshot: the quick menu closed first, the tool waits a moment so it is off the screen (both
			// screens to /data/screenshots, as the panels show them: the game's, or the menu's)
			const char* tool = getenv("BANANA_SCREENSHOT");
			// (BananaOS's own image, the menu on the panels itself: the menu's own picture of both screens, screenshot.h -
			// grim has no compositor to ask there. ROCKNIX's sway, BANANA_ROCKNIX: the tool, which sees a game's too)
			if (!(tool && *tool) && !getenv("BANANA_ROCKNIX") && screenshot) { close(); screenshot(); return CLOSED; }
			quickSpawn(tool && *tool ? tool : "/usr/libexec/banana/screenshot", "0.3");
			close();
			return SCREENSHOT;
		}
		if (q == -3)
		{
			// Power off: the first press arms it (the tile says so), the second turns the handheld off
			if (armed == QUICK_POWER_ARMED) { armed = -1; return POWEROFF; }
			armed = QUICK_POWER_ARMED;
			return CHANGED;
		}
		if (q < 0)
		{
			// the game's performance mode: saved for it (main.cpp applies it again as the game goes on); outside a game
			// the default for the games (banana-perf at each one's start, as for a game's own)
			int at = to >= 0 ? std::min(4, to) : (qPerf + dir + 5) % 5;
			if (at == qPerf) return NONE;
			qPerf = at;
			if (gRomFile.empty()) setConfValue(data + "/settings.conf", "default_perf", QUICK_PERF_VALUES[qPerf]);
			else setPerGame("per-game-perf.conf", gRomFile, QUICK_PERF_VALUES[qPerf]);
			return CHANGED;
		}
		Item& it = items[q];
		const int n = (int)it.values.size();
		if (n == 0) return NONE;
		const bool slider = it.kind == Item::BRIGHTNESS || it.kind == Item::VOLUME;
		int at = to >= 0 ? to : it.at + dir;
		at = slider ? std::min(n - 1, std::max(0, at)) : (at % n + n) % n;
		if (at == it.at) return NONE;
		if (it.kind == Item::VOLUME) volPending = false;	// (the level asked for wins over the script's late answer)
		it.at = at;
		save(it);	// (applied as Settings' row applies it: the backlight, the volume, the handheld tool)
		return CHANGED;
	}

	Settings::Result Settings::pressQuick(Key k)
	{
		if (qDrop) return pressDrop(k);
		const int n = (int)qRows.size();
		if (qBoard && n > 0)
		{
			// the board: the sliders one under the other, then the choices three a row
			const int ns = quickSliders(), nt = n - ns, t = qSel - ns;
			const int C = gmOn ? 4 : 3;	// (the tiles a row: QBoard's)
			int to = qSel;
			switch (k)
			{
			case Key::UP: to = qSel < ns ? (qSel > 0 ? qSel - 1 : n - 1) : t >= C ? qSel - C : ns > 0 ? ns - 1 : qSel; break;
			case Key::DOWN: to = qSel < ns - 1 ? qSel + 1 : qSel < ns ? (nt > 0 ? ns : 0) : t + C < nt ? qSel + C : t / C < (nt - 1) / C ? n - 1 : 0; break;
			case Key::LEFT: if (qSel < ns) return quickStep(qSel, -1); to = t % C > 0 ? qSel - 1 : qSel; break;
			case Key::RIGHT: if (qSel < ns) return quickStep(qSel, 1); to = t % C < C - 1 && t + 1 < nt ? qSel + 1 : qSel; break;
			case Key::L: if (gmOn) return gmTabTo(-1); return quickStep(qSel, -1);
			case Key::R: if (gmOn) return gmTabTo(1); return quickStep(qSel, 1);
			case Key::A: return quickStep(qSel, 1);
			case Key::B: close(); return CLOSED;
			default: return NONE;
			}
			if (to == qSel) return NONE;
			qSel = to;
			armed = -1;
			return MOVED;
		}
		switch (k)
		{
		case Key::UP: case Key::DOWN:
			if (n < 2) return NONE;
			qSel = (qSel + (k == Key::UP ? -1 : 1) + n) % n;
			armed = -1;
			return MOVED;
		case Key::LEFT: case Key::L: return quickStep(qSel, -1);
		case Key::RIGHT: case Key::R: case Key::A: return quickStep(qSel, 1);
		case Key::B: close(); return CLOSED;
		default: return NONE;
		}
	}

	int Settings::quickSliderAt(float x, float y) const
	{
		const int ns = quickSliders();
		const QBoard bd(ns, (int)qRows.size() - ns, gmOn ? QB_GM_TOP : 0);
		const float u = shift.u1, k = qPx > 0 ? qPx : px(1);	// (the scale the board was drawn at)
		for (int i = 0; i < ns; i++)
		{
			const QRect r = bd.slider(i);
			if (x >= 18 + (r.x - QB_X) * k && x < 18 + (r.x - QB_X + r.w) * k && y >= (r.y + 14) * u && y < (r.y + r.h + 14) * u) return i;
		}
		return -1;
	}

	int Settings::quickTileAt(float x, float y) const
	{
		const int ns = quickSliders(), nt = (int)qRows.size() - ns;
		const QBoard bd(ns, nt, gmOn ? QB_GM_TOP : 0);
		const float u = shift.u1, k = qPx > 0 ? qPx : px(1);
		for (int i = 0; i < nt; i++)
		{
			const QRect r = bd.tile(i);
			if (x >= 18 + (r.x - QB_X) * k && x < 18 + (r.x - QB_X + r.w) * k && y >= (r.y + 14) * u && y < (r.y + r.h + 14) * u) return i;
		}
		return -1;
	}

	float Settings::quickFrac(int slider, float x) const
	{
		const QRect r = QBoard(quickSliders(), 0).slider(slider);
		const float k = qPx > 0 ? qPx : px(1);
		return std::min(1.0f, std::max(0.0f, (x - 18) / (r.w * k)));
	}

	int Settings::quickLevel(int slider, float f) const
	{
		const Item& it = items[qRows[slider]];
		const int n = (int)it.values.size();
		return it.kind == Item::BRIGHTNESS ? brightnessAt(it, f) : (int)std::lround(f * (n - 1));	// (a brightness: the step nearest, the Thor's 1% to 9% too)
	}

	// the finger on a dragged slider at x (page units): the plate follows it, and the level where it is now is live
	bool Settings::quickDragTo(float x)
	{
		if (qDrag < 0 || qDrag >= quickSliders()) return false;
		const float f = quickFrac(qDrag, x);
		const int to = quickLevel(qDrag, f);
		const bool moved = f != qDragFrac;
		qDragFrac = f;
		if (to != qDragAt) { qDragAt = to; levelLive(items[qRows[qDrag]], to); }
		return moved;
	}

	bool Settings::touchMove(float x, float y)
	{
		if (!mOpen || page != QUICK || !qBoard || qDrag < 0) return false;
		shift.untouch(x, y);
		return quickDragTo(x / s);
	}

	Settings::Result Settings::touchQuick(float cx, float cy)
	{
		(void)cy;
		const int drag = qDrag;
		qDrag = -1;
		if (qDrop)
		{
			if (downY >= qChipY - 4 && downY <= qChipY + 44 && downX < 320) { dropShut(); return MOVED; }
			return touchDrop(downX, downY);
		}
		// B's chip closes it
		if (downY >= qChipY - 4 && downY <= qChipY + 44 && downX < 320) { levelLiveDone(); close(); return CLOSED; }
		// (the Game menu's tab bar over the System tab)
		if (gmOn && drag < 0) { const Result t = gmTabTouch(downX, downY); if (t != NONE) return t; }
		if (qBoard)
		{
			// the board: a slider's level where the finger lifted (dragged there, it has been live on the way), a choice
			// one on
			const int i = drag >= 0 ? drag : quickSliderAt(downX, downY);
			if (i >= 0)
			{
				qSel = i;
				levelLiveDone();
				Item& it = items[qRows[i]];
				const int to = quickLevel(i, quickFrac(i, cx));
				if (to == it.at && drag >= 0 && qDragAt != it.at)
				{
					// (back where it started: the level the drag left live put back)
					save(it);
					return CHANGED;
				}
				const Result res = quickStep(i, 0, to);
				return res == NONE ? MOVED : res;
			}
			const int t = quickTileAt(downX, downY);
			if (t >= 0)
			{
				qSel = quickSliders() + t;
				const Result res = quickStep(qSel, 1);
				return res == NONE ? MOVED : res;
			}
			return NONE;
		}
		const int r = (int)std::floor((downY - qY) / qPitch);
		if (downY < qY || r < 0 || r >= (int)qRows.size()) return NONE;
		const bool was = r == qSel;
		qSel = r;
		const int q = qRows[r];
		const bool slider = q >= 0 && (items[q].kind == Item::BRIGHTNESS || items[q].kind == Item::VOLUME);
		if (slider && cx >= Q_SLIDER_X - 12 && cx <= Q_SLIDER_X + Q_SLIDER_W + 12)
		{
			// a slider: the level where the finger lifted
			const int n = (int)items[q].values.size();
			float f = std::min(1.0f, std::max(0.0f, (cx - Q_SLIDER_X) / Q_SLIDER_W));
			// (as drawn: a brightness's ten steps 10% to 100%, a volume's 0% to 100%)
			int to = items[q].kind == Item::BRIGHTNESS ? brightnessAt(items[q], f) : (int)std::lround(f * (n - 1));
			Result res = quickStep(r, 0, to);
			return res == NONE ? MOVED : res;
		}
		if (!slider && downX >= Q_SLIDER_X)
		{
			// a choice: its left half one back, its right half one on
			Result res = quickStep(r, downX < Q_SLIDER_X + (608 - Q_SLIDER_X) / 2 ? -1 : 1);
			return res == NONE ? MOVED : res;
		}
		if (was && !slider) return quickStep(r, 1);
		return MOVED;
	}

	void Settings::renderQuick()
	{
		SPal p = pal(light);
		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		// laid out on the whole screen's height (the AYN Thor's bottom screen is taller than the canvas: 39 units more
		// above and below), the rows as tall as fit between the header and the chips
		float ax, ay, aw, ah;
		rnds::screenArea(be, s, ax, ay, aw, ah);
		float top = ay + 14, chipY = ay + ah - 58;
		qY = top + 62;
		const int n = std::max(1, (int)qRows.size());
		qPitch = std::min(64.0f, std::floor((chipY - 10 - qY) / n));
		float rh = qPitch - 6;
		const bool mat = material();
		if (mat && lay())
		{
			// (a screen layout: the title and the hints where every page has them, the rows the list's, closer when
			// there are more than fit)
			const Measures m = measures();
			top = 14; chipY = 422; qY = m.rowY;
			qPitch = std::min(m.rowPitch, ((968 + 14 - 16) * shift.u1 - qY) / n);
			rh = qPitch - (m.rowPitch - m.rowH);
		}
		qChipY = chipY;
		qBoard = mat && lay();
		if (qBoard)
		{
			renderQuickBoard(chipY);
			if (gmOn) gmIdleCover();
			be->endScreen();
			return;
		}
		// the header: the page's name, a hairline, the game
		box("bubble", false, 18, top, 604, 54);
		float tw = text("Quick menu", true, 22, 38, top + 14, p.ink);
		if (!gStateName.empty())
		{
			std::string g = fit(gStateName, false, 17, 560 - tw - 40);
			float gw = text(g, false, 17, 0, 0, p.muted, false, 0, true);
			text(g, false, 17, 602 - gw, top + 17, p.muted);
		}
		for (int r = 0; r < (int)qRows.size(); r++)
		{
			const bool on = r == qSel;
			const float y = qY + r * qPitch;
			const float Q_H = rh;
			box(on ? "pick" : "slot", on, 18, y, 604, Q_H);
			const Color ink = on ? p.onPick : p.ink, sub = on ? p.onPick : p.muted;
			const int q = qRows[r];
			std::string label, value;
			bool slider = false;
			float frac = 0;
			if (q == -8) { label = "Refresh rate"; const std::string v = perGame("per-game-refresh.conf", gRomFile); value = v.empty() ? "System's" : v + " Hz"; } else
			if (q == -7) { label = "Bottom screen"; const std::string v = getConfValue(data + "/settings.conf", "bottom_in_games." + qBottomSys, "auto"); value = v == "on" ? "Lit" : v == "off" ? "Dark" : "Auto"; } else
			if (q == -9) { label = "Screenshot"; value = ""; } else
			if (q == -6) { label = "Game profile"; value = "Fan, lights, screens"; } else	// (stream B)
			if (q == -10) { label = "3DS screen"; value = "Layout, resolution"; } else
			if (q == -2) { label = "Quit game"; value = ""; }
			else if (q == -3) { label = "Power off"; value = armed == QUICK_POWER_ARMED ? "Press again" : ""; }
			else if (q == -4) { label = "Screenshot"; value = ""; }
			else if (q == -5) { label = "Running"; value = runningValue(); }
			else if (q < 0) { label = "Performance"; value = QUICK_PERF_NAMES[qPerf]; }
			else
			{
				const Item& it = items[q];
				label = it.key == "top" ? "Top screen" : it.key == "bottom" ? "Bottom screen" : it.label;
				value = it.at >= 0 && it.at < (int)it.names.size() ? it.names[it.at] : "";
				slider = it.kind == Item::BRIGHTNESS || it.kind == Item::VOLUME;
				const int n = (int)it.values.size();
				frac = n > 1 ? (float)std::max(0, it.at) / (n - 1) : 0;
				if (it.kind == Item::BRIGHTNESS) frac = it.at >= 0 && it.at < n ? atoi(it.values[it.at].c_str()) / 1000.0f : 0;	// (its level: 10%, or the Thor's 1%, its lowest)
			}
			if (mat)
			{
				// the list's row: its icon tile and label; a level as a 12 px bar filled with the plate and the
				// percentage after it, a choice as the list's value between chevrons
				Item tmp;
				const Item& it = q < 0 ? tmp : items[q];
				if (q < 0) { tmp.key = q == -2 ? "quit" : q == -3 ? "poweroff" : q == -4 ? "screenshot" : q == -5 ? "running" : q == -9 ? "screenshot" : q == -6 || q == -10 ? "sliders" : q == -7 ? "bottom_screen" : q == -8 ? "refresh" : "perf"; tmp.kind = Item::ACTION; tmp.names = { value }; tmp.values = { value }; }
				tmp.label = label;
				Item shown = it;
				shown.label = label;
				if (!slider) { listRow(shown, y, Q_H, on, value, true, false); continue; }
				listRow(shown, y, Q_H, on, "", false, false);
				mbar(Q_SLIDER_X, y + Q_H / 2 - px(6), Q_SLIDER_W, frac);
				const float z = px(34);
				float vw = text(value, true, z / 0.92f, 0, 0, ink, false, 0, true);
				text(value, true, z / 0.92f, 622 - px(24) - vw, y + (Q_H - z * 1.2f) / 2, on ? p.ink : mcol("ink2"));
				continue;
			}
			const float ty0 = y + Q_H / 2 - 11;	// (the line's top: the text centred in the row)
			textFit(label, true, 19, 40, ty0, Q_SLIDER_X - 40 - 16, ink, on);
			if (slider)
			{
				// the slider: a track, its filled part, a knob; the level after it
				const float ty = y + Q_H / 2 - 3, th = 6;
				const Color track = on ? Color(0, 0, 0, 0.25f) : p.line, fillc = on ? p.onPick : p.pick;
				be->fill(std::round(X(Q_SLIDER_X)), std::round(X(ty)), std::round(X(Q_SLIDER_W)), std::round(X(th)), track);
				be->fill(std::round(X(Q_SLIDER_X)), std::round(X(ty)), std::round(X(Q_SLIDER_W * frac)), std::round(X(th)), fillc);
				const float kx = Q_SLIDER_X + Q_SLIDER_W * frac;
				be->fill(std::round(X(kx - 4)), std::round(X(y + Q_H / 2 - 10)), std::round(X(8)), std::round(X(20)), on ? p.onPick : p.ink);
				float vw = text(value, true, 18, 0, 0, sub, false, 0, true);
				text(value, true, 18, 604 - vw, ty0, sub);
			}
			else
			{
				float vw = text(fit(value, true, 18, 240), true, 18, 0, 0, sub, false, 0, true);
				arrow(true, 588, ty0 + 3, sub);
				text(fit(value, true, 18, 240), true, 18, 578 - vw, ty0, sub);
				arrow(false, 568 - vw - 2 - std::round(13 / 2.0f + 1), ty0 + 3, sub);
			}
		}
		if (qDrop)
		{
			int at = 0;
			for (int r = 0; r < (int)qRows.size(); r++) if (qRows[r] == -5) at = r;
			renderDrop(18, qY + at * qPitch, 604, rh, 18, qY, 604, chipY - 10 - qY);
		}
		float bw = faceWidth("B", qDrop ? "Back" : "Close");
		face("B", qDrop ? "Back" : "Close", 18, bw, chipY);
		float cw = faceWidth("A", qDrop ? "Choose" : "Change");
		face("A", qDrop ? "Choose" : "Change", 622 - cw, cw, chipY);
		be->endScreen();
	}

	// a meter's ring: a track and the part of it that is used, from the top clockwise (w px across, t px thick)
	static rnds::Bitmap quickRing(int w, float t, float frac, const Color& track, const Color& arc)
	{
		rnds::Bitmap b;
		b.w = b.h = w; b.alpha = false;
		b.px.assign((size_t)w * w * 4, 0);
		const float c = w / 2.0f, ro = c - 0.5f, ri = ro - t, end = std::max(0.0f, std::min(1.0f, frac)) * 6.2831853f;
		for (int y = 0; y < w; y++)
			for (int x = 0; x < w; x++)
			{
				const float dx = x + 0.5f - c, dy = y + 0.5f - c, d = std::hypot(dx, dy);
				const float cov = std::max(0.0f, std::min(1.0f, ro - d + 0.5f)) * std::max(0.0f, std::min(1.0f, d - ri + 0.5f));
				if (cov <= 0) continue;
				float a = std::atan2(dx, -dy);
				if (a < 0) a += 6.2831853f;
				// (the arc's end softened over a pixel's angle)
				const float on = frac >= 1 ? 1 : std::max(0.0f, std::min(1.0f, (end - a) * (ro - t / 2) + 0.5f));
				const Color k(track.r + (arc.r - track.r) * on, track.g + (arc.g - track.g) * on, track.b + (arc.b - track.b) * on, track.a + (arc.a - track.a) * on);
				uint8_t* o = &b.px[((size_t)y * w + x) * 4];
				o[0] = (uint8_t)std::lround(k.r * 255); o[1] = (uint8_t)std::lround(k.g * 255); o[2] = (uint8_t)std::lround(k.b * 255); o[3] = (uint8_t)std::lround(k.a * cov * 255);
			}
		return b;
	}

	void Settings::renderQuickBoard(float chipY)
	{
		SPal p = pal(light);
		qPx = px(1);	// (for the touches: px() is only this scale while the screen is begun)
		const int ns = quickSliders(), nt = (int)qRows.size() - ns;
		const QBoard bd(ns, nt, gmOn ? QB_GM_TOP : 0);
		const float u = shift.u1;
		auto bx = [&](float v) { return 18 + px(v - QB_X); };
		auto by = [&](float v) { return (v + 14) * u; };
		const Color ink2 = mcol("ink2"), dim = mcol("dim");
		float runTile[4] = { 0, 0, 0, 0 };	// (the Running tile, where its dropdown comes from)
		auto stat = [&](const char* k) { auto it = qStats.find(k); return it == qStats.end() ? std::string() : it->second; };
		auto num = [&](const char* k, double& v) { const std::string s = stat(k); if (s.empty()) return false; v = atof(s.c_str()); return true; };

		// the header: the time and the date; the game on the right (the Game menu's System tab: its own header and tabs)
		if (gmOn) gmHeader(p);
		else
		{
			const char* fixed = getenv("BANANA_NOW");
			time_t tt = fixed && *fixed ? (time_t)atoll(fixed) : time(nullptr);
			struct tm tmv;
			localtime_r(&tt, &tmv);
			bool h12 = false;
			for (const Item& it : items) if (it.key == "clock" && it.at >= 0 && it.at < (int)it.values.size()) h12 = it.values[it.at] == "12h";
			char clock[16], date[32];
			strftime(clock, sizeof clock, h12 ? "%I:%M %p" : "%H:%M", &tmv);
			strftime(date, sizeof date, "%a, %b %e", &tmv);
			std::string d = date;
			for (size_t i; (i = d.find("  ")) != std::string::npos;) d.erase(i, 1);
			const float top = 14;
			const float tw = text(clock[0] == '0' && h12 ? clock + 1 : clock, true, 22, 38, top + 14, p.ink);
			textWith(d, IR, "|ir", px(30), 38 + tw + px(24), top + 14 + px(6), ink2);
			if (!gStateName.empty())
			{
				std::string g = gStateName;
				float gw = textWith(g, IR, "|ir", px(30), 0, 0, ink2, false, 0, true);
				while (gw > px(520) && g.size() > 4) { g.pop_back(); while (!g.empty() && ((unsigned char)g.back() & 0xc0) == 0x80) g.pop_back(); gw = textWith(g + "...", IR, "|ir", px(30), 0, 0, ink2, false, 0, true); }
				if (g != gStateName) g += "...";
				textWith(g, IR, "|ir", px(30), 602 - gw, top + 14 + px(6), ink2);
			}
		}

		// the sliders: a slot, the level as a plate in it with the name on it, the percentage and an icon at its end
		for (int i = 0; i < ns; i++)
		{
			const Item& it = items[qRows[i]];
			const bool on = qSel == i;
			const QRect r = bd.slider(i);
			const int n = (int)it.values.size();
			float frac = n > 1 ? (float)std::max(0, it.at) / (n - 1) : 0;
			if (it.kind == Item::BRIGHTNESS) frac = it.at >= 0 && it.at < n ? atoi(it.values[it.at].c_str()) / 1000.0f : 0;	// (its level: 10%, or the Thor's 1%, its lowest)
			const bool dragged = qDrag == i && qDragAt >= 0 && qDragAt < n;
			if (dragged) frac = qDragFrac;	// (under the finger, not in steps)
			const int at = dragged ? qDragAt : it.at;
			const float x = bx(r.x), y = by(r.y), w = px(r.w), h = r.h * u, in = px(8);
			mpaint(on ? "rowsel" : "row", x, y, w, h);
			const std::string label = it.key == "top" ? "Top screen" : it.key == "bottom" ? "Bottom screen" : it.label;
			if (gmOn)
			{
				// (the Game menu's System tab, for the OLED: a thin track and a knob, never a wide bright plate - the
				// accent only on the selected one, a dimmed one on the others)
				const std::string value = at >= 0 && at < (int)it.names.size() ? it.names[at] : "";
				const float z = px(30), ty = y + (h - z * 1.2f) / 2;
				glyph(it.kind == Item::VOLUME ? "speaker" : "sun", 32, x + px(24), y + (h - px(32)) / 2, on ? p.accent : ink2);
				textWith(label, IM, "|im", z, x + px(76), ty, p.ink);
				const float tx0 = x + px(400), tx1 = x + w - px(150), cy = y + h / 2;
				const Color fill = on ? p.accent : Color(p.accent.r * 0.6f, p.accent.g * 0.6f, p.accent.b * 0.6f, 1);
				be->fill(std::round(X(tx0)), std::round(X(cy - px(4))), std::round(X(tx1 - tx0)), std::max(2.0f, std::round(X(px(8)))), mcol("raised2"));
				be->fill(std::round(X(tx0)), std::round(X(cy - px(4))), std::round(X((tx1 - tx0) * frac)), std::max(2.0f, std::round(X(px(8)))), fill);
				const float kx = tx0 + (tx1 - tx0) * frac;
				be->fill(std::round(X(kx - px(6))), std::round(X(cy - px(16))), std::round(X(px(12))), std::round(X(px(32))), fill);
				const float vw = textWith(value, IR, "|ir", px(28), 0, 0, ink2, false, 0, true);
				textWith(value, IR, "|ir", px(28), x + w - px(28) - vw, y + (h - px(28) * 1.2f) / 2, on ? p.ink : ink2);
				continue;
			}
			const float fw = std::max(frac > 0 ? px(56) : 0.0f, (w - 2 * in) * frac);
			if (fw > 0) mpaint("qfill", x + in, y + in, fw, h - 2 * in);
			const std::string value = at >= 0 && at < (int)it.names.size() ? it.names[at] : "";
			const float z = px(32), ty = y + (h - z * 1.2f) / 2, lx = x + in + px(24);
			// (the name in the slot's ink, and over the plate in the plate's)
			textWith(label, IM, "|im", z, lx, ty, p.ink);
			if (fw > 0)
			{
				be->pushClip(X(x + in), X(y), X(fw), X(h));
				textWith(label, IM, "|im", z, lx, ty, mcol("stateInk"));
				be->popClip();
			}
			const float gx = x + w - in - px(24) - px(32);
			const bool over = x + in + fw > gx - px(8);	// (the plate reaches the icon)
			glyph(it.kind == Item::VOLUME ? "speaker" : "sun", 32, gx, y + (h - px(32)) / 2, over ? mcol("stateInk") : on ? p.ink : ink2);
			const float vw = textWith(value, IR, "|ir", px(28), 0, 0, ink2, false, 0, true);
			const float vx = gx - px(20) - vw;
			textWith(value, IR, "|ir", px(28), vx, y + (h - px(28) * 1.2f) / 2, x + in + fw > vx + vw / 2 ? mcol("stateInk") : ink2);
		}

		// the choices: an icon's tile, the name and what it is set to
		for (int i = 0; i < nt; i++)
		{
			const int q = qRows[ns + i];
			const bool on = qSel == ns + i;
			const QRect r = bd.tile(i);
			const float x = bx(r.x), y = by(r.y), w = px(r.w), h = r.h * u;
			std::string label, value, g = "sliders";
			bool lit = true;	// (set to something: its icon on the plate, as the reference's switched-on tiles)
			if (q == -8) { label = "Refresh rate"; const std::string v = perGame("per-game-refresh.conf", gRomFile); value = v.empty() ? "System's" : v + " Hz"; g = "fast"; lit = !v.empty(); } else
			if (q == -7) { label = "Bottom screen"; const std::string v = getConfValue(data + "/settings.conf", "bottom_in_games." + qBottomSys, "auto"); value = (v == "on" ? "Lit" : v == "off" ? "Dark" : "Auto"); g = "toggle"; lit = v != "auto"; } else
			if (q == -9) { label = "Screenshot"; value = "Both screens"; g = "save"; lit = false; } else
			if (q == -6) { label = "Game profile"; value = "This game's"; g = "sliders"; lit = false; } else	// (stream B)
			if (q == -10) { label = "3DS screen"; value = "Layout, resolution"; g = hasGlyph("gpu", 32) ? "gpu" : "sliders"; lit = false; } else
			if (q == -2) { label = "Quit game"; value = "Saves kept"; g = "quit"; lit = true; }	// (thor-oled has quit / power, no poweroff)
			else if (q == -3)
			{
				label = "Power off";
				const bool a = armed == QUICK_POWER_ARMED;
				value = a ? "Press again" : "Turns it off";
				g = hasGlyph("power", 32) ? "power" : "poweroff";
				lit = a;
			}
			else if (q == -4) { label = "Screenshot"; value = "Both screens"; g = hasGlyph("camera", 32) ? "camera" : "file"; lit = false; }
			else if (q == -5)
			{
				label = "Running"; value = runningValue(); g = hasGlyph("list", 32) ? "list" : "open"; lit = !dropApps().empty();
				runTile[0] = x; runTile[1] = y; runTile[2] = w; runTile[3] = h;
			}
			else if (q < 0) { label = "Game mode"; value = QUICK_PERF_NAMES[qPerf]; g = "rocket"; lit = qPerf != 0; if (!qPerf) value = "System's"; }
			else
			{
				const Item& it = items[q];
				value = it.at >= 0 && it.at < (int)it.names.size() ? it.names[it.at] : "";
				const std::string v = it.at >= 0 && it.at < (int)it.values.size() ? it.values[it.at] : "";
				label = it.key == "leds_level" ? "Light level" : it.label;
				g = it.key == "fan" ? "fan" : it.key == "leds" ? "ring" : it.key == "leds_level" ? "sun" : it.key == "leds_effect" ? "motion" :
					it.key == "wifi" ? "wifi" : it.key == "bluetooth" ? (hasGlyph("bluetooth", 32) ? "bluetooth" : "toggle") : "sliders";
				if (it.key == "night_light") g = "sun";	// (stream A: Night light's tile)
				lit = v != "off" && v != "none";
				if (it.key == "fan")
				{
					double f;
					if (num("fan_pct", f)) value += " \xc2\xb7 " + std::to_string((int)std::lround(f)) + "%";
				}
			}
			mpaint(on ? "rowsel" : "tile", x, y, w, h);
			// (the Game menu's four a row: a smaller icon and words)
			const float tile = px(gmOn ? 48 : 64), tx = x + px(gmOn ? 14 : 20), tyy = y + (h - tile) / 2;
			const float zl = px(gmOn ? 24 : 28), zv = px(gmOn ? 20 : 24);
			mpaint(lit ? "iconOn" : "icon", tx, tyy, tile, tile);
			glyph(g, 32, tx + (tile - px(32)) / 2, tyy + (tile - px(32)) / 2, lit ? mcol("plateSub") : mcol("iconInk"));
			const float lx = tx + tile + px(gmOn ? 14 : 20), room = x + w - px(gmOn ? 10 : 16) - lx;
			auto cut = [&](std::string s2, const std::shared_ptr<rnds::Font>& f, const char* tag, float z)
			{
				if (textWith(s2, f, tag, z, 0, 0, ink2, false, 0, true) <= room) return s2;
				while (s2.size() > 3 && textWith(s2 + "...", f, tag, z, 0, 0, ink2, false, 0, true) > room) { s2.pop_back(); while (!s2.empty() && ((unsigned char)s2.back() & 0xc0) == 0x80) s2.pop_back(); }
				return s2 + "...";
			};
			textWith(cut(label, IM, "|im", zl), IM, "|im", zl, lx, y + h / 2 - zl * 1.3f, p.ink);
			textWith(cut(value, IR, "|ir", zv), IR, "|ir", zv, lx, y + h / 2 + px(4), on ? p.ink : ink2);
		}

		// the meters: a ring of how much, the number, and a line of detail
		struct Meter { const char* name; const char* glyph; std::string value, detail; float frac; bool good; };
		std::vector<Meter> ms;
		{
			double v, a, b;
			auto join = [](std::string x, const std::string& y) { if (!y.empty()) x += (x.empty() ? "" : " \xc2\xb7 ") + y; return x; };
			char buf[64];
			{
				Meter m = { "CPU", "chip", "\xe2\x80\x94", "", 0, false };
				if (num("cpu", v)) { m.value = std::to_string((int)std::lround(v)) + "%"; m.frac = (float)v / 100; }
				if (num("cpu_mhz", a)) { snprintf(buf, sizeof buf, "%.2f GHz", a / 1000); m.detail = buf; }
				if (num("cpu_c", b)) m.detail = join(m.detail, std::to_string((int)std::lround(b)) + " \xc2\xb0""C");
				ms.push_back(m);
			}
			{
				Meter m = { "GPU", "gpu", "\xe2\x80\x94", "", 0, false };
				if (num("gpu", v)) { m.value = std::to_string((int)std::lround(v)) + "%"; m.frac = (float)v / 100; }
				if (num("gpu_mhz", a)) { m.detail = std::to_string((int)std::lround(a)) + " MHz"; if (m.value.size() == 3 && m.frac == 0 && !num("gpu", v)) m.value = m.detail, m.detail.clear(); }
				if (num("gpu_c", b)) m.detail = join(m.detail, std::to_string((int)std::lround(b)) + " \xc2\xb0""C");
				ms.push_back(m);
			}
			{
				Meter m = { "Memory", "memory", "\xe2\x80\x94", "", 0, false };
				if (num("mem_used_mb", v)) { snprintf(buf, sizeof buf, v >= 1000 ? "%.1f GB" : "%.0f MB", v >= 1000 ? v / 1024 : v); m.value = buf; }
				if (num("mem_total_mb", a)) { snprintf(buf, sizeof buf, "of %.0f GB", a / 1024); m.detail = buf; }
				if (num("mem_pct", b)) { m.frac = (float)b / 100; m.detail = join(m.detail, std::to_string((int)std::lround(b)) + "% used"); }
				ms.push_back(m);
			}
			{
				Meter m = { "Power", "bolt", "\xe2\x80\x94", "", 0, false };
				const std::string st = stat("power_state");
				if (num("power_mw", v)) { snprintf(buf, sizeof buf, "%+.1f W", v / 1000); m.value = buf; }
				m.detail = st;
				if (num("battery", b)) { m.frac = (float)b / 100; m.detail = join(m.detail, std::to_string((int)std::lround(b)) + "%"); m.good = st == "Charging" || st == "Full"; }
				ms.push_back(m);
			}
		}
		const float room = 968 - 24;	// (what is left above the hints, design px)
		for (int i = 0; !gmOn && i < (int)ms.size(); i++)
		{
			const QRect r = bd.meter(i);
			if (r.y + r.h > room + 1) break;
			const Meter& m = ms[i];
			const float x = bx(r.x), y = by(r.y), w = px(r.w), h = r.h * u;
			mpaint("tile", x, y, w, h);
			// the ring, made for the screen's own pixels and kept by how full it is
			const float rs = px(88), rx = x + px(20), ry = y + (h - rs) / 2;
			const Color arc = m.good ? mcol("ok") : mcol("stateMid"), track = mcol("raised2");
			const int dw = std::max(8, (int)std::lround(X(rs) * shift.rk())), pc = (int)std::lround(std::max(0.0f, std::min(1.0f, m.frac)) * 100);
			char key[96];
			snprintf(key, sizeof key, "qring:%d:%d:%02x%02x%02x:%02x%02x%02x", dw, pc, (int)(arc.r * 255), (int)(arc.g * 255), (int)(arc.b * 255), (int)(track.r * 255), (int)(track.g * 255), (int)(track.b * 255));
			auto it = cache.find(key);
			if (it == cache.end())
			{
				const rnds::Bitmap b = quickRing(dw, std::max(2.0f, dw * 8.0f / 88), pc / 100.0f, track, arc);
				Cached c;
				c.tex = be->upload(b, true);
				it = put(key, c, b);
			}
			be->draw(keep(it).tex, X(rx), X(ry), X(rs), X(rs), Color(1, 1, 1));
			glyph(m.glyph, 32, rx + (rs - px(32)) / 2, ry + (rs - px(32)) / 2, m.good ? mcol("ok") : ink2);
			const float lx = rx + rs + px(24);
			textWith(m.name, IR, "|ir", px(22), lx, y + px(16), ink2);
			textWith(m.value, IM, "|im", px(40), lx, y + px(40), p.ink);
			textWith(m.detail, IR, "|ir", px(22), lx, y + h - px(16) - px(22) * 1.2f, dim);
		}
		// the Running tile's dropdown over the board: from the sliders' top down to the meters' end at most
		if (qDrop)
		{
			const size_t n = std::max<size_t>(1, dropApps().size());
			const float hd = std::min(968.0f - 24 - QB_SL_Y, 96 + n * 136.0f + 16);
			renderDrop(runTile[0], runTile[1], runTile[2], runTile[3], bx(QB_X), by(bd.top + QB_SL_Y), px(QB_W), hd * u);
		}
		const char* bLabel = qDrop ? "Back" : gmOn ? "Resume" : "Close";
		float bw = faceWidth("B", bLabel);
		face("B", bLabel, 18, bw, chipY);
		float cw = faceWidth("A", qDrop ? "Choose" : "Change");
		face("A", qDrop ? "Choose" : "Change", 622 - cw, cw, chipY);
	}

	// ---- the Running tile's dropdown ----------------------------------------------------------------------------------
	// the programs in the background (apps.h; the apps tool's list): each one's icon, name and where it is, and four
	// actions: Top and Bottom bring it to that screen full screen (the quick menu closes first: main runs the tool after
	// the sheet is gone), Hide puts it on a workspace no screen shows (it goes on running: Discord's voice too), Close ends it
	// (a second press, as Power off). It drops down from the tile with the sheet's spring and goes back up with its hop.

	std::vector<apps::App> Settings::dropApps() const
	{
		std::vector<apps::App> l;
		if (!appPoll) return l;
		l = appPoll->list();
		for (apps::App& a : l) if (qClosing.count(a.id)) a.where = "closing";
		return l;
	}

	std::string Settings::runningValue() const
	{
		const std::vector<apps::App> l = dropApps();
		if (l.empty()) return lang::tr("Nothing");
		if (l.size() == 1) return l[0].name;
		std::string t = lang::tr("{n} apps");
		const size_t at = t.find("{n}");
		if (at != std::string::npos) t.replace(at, 3, std::to_string(l.size()));
		return t;
	}

	float Settings::dropShown() const
	{
		if (!qDrop) return 0;
		if (qShutting) return qDropShut < 0 ? 1 : sheetDownAt(std::min(1.0, (now - qDropShut) / SHEET_DOWN_MS));
		return qDropAt < 0 ? 0 : sheetUpAt(std::min(1.0, (now - qDropAt) / SHEET_UP_MS));
	}

	void Settings::dropOpen()
	{
		qDrop = true;
		qDropAt = -1;
		qShutting = false;
		qDropArm = -1;
		qDropHits.clear();
		const std::vector<apps::App> l = dropApps();
		// (on the one shown now, else the first; its action the other screen: the one switch a player wants most)
		qDropSel = 0;
		for (int i = 0; i < (int)l.size(); i++) if (l[i].where == "top" || l[i].where == "bottom") { qDropSel = i; break; }
		qDropAct = !l.empty() && l[qDropSel].where == "top" ? 1 : 0;
		if (appPoll) appPoll->soon(now);
		if (log) log("quick menu: the Running list (" + std::to_string(l.size()) + ")");
	}

	void Settings::dropShut()
	{
		if (!qDrop || qShutting) return;
		qShutting = true;
		qDropShut = -1;
		qDropArm = -1;
	}

	Settings::Result Settings::pressDrop(Key k)
	{
		if (qShutting) return NONE;	// (on its way up: nothing more)
		const int n = (int)dropApps().size();
		switch (k)
		{
		case Key::B: dropShut(); return MOVED;
		case Key::UP: case Key::DOWN:
			if (n < 2) return NONE;
			qDropSel = (qDropSel + (k == Key::UP ? n - 1 : 1)) % n;
			qDropArm = -1;
			return MOVED;
		case Key::LEFT: case Key::RIGHT:
		{
			const int to = std::max(0, std::min(3, qDropAct + (k == Key::LEFT ? -1 : 1)));
			if (to == qDropAct) return NONE;
			qDropAct = to;
			qDropArm = -1;
			return MOVED;
		}
		case Key::A: return dropAct(qDropSel, qDropAct);
		default: return NONE;
		}
	}

	Settings::Result Settings::touchDrop(float x, float y)
	{
		if (qShutting) return NONE;
		for (const QHit& h : qDropHits)
			if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h)
			{
				if (h.act < 0) { if (qDropSel == h.row) return NONE; qDropSel = h.row; qDropArm = -1; return MOVED; }
				qDropSel = h.row;
				qDropAct = h.act;
				const Result r = dropAct(h.row, h.act);
				return r == NONE ? MOVED : r;
			}
		// (a tap outside it: back to the board)
		if (x >= qDropRect[0] && x < qDropRect[0] + qDropRect[2] && y >= qDropRect[1] && y < qDropRect[1] + qDropRect[3]) return NONE;
		dropShut();
		return MOVED;
	}

	Settings::Result Settings::dropAct(int row, int act)
	{
		const std::vector<apps::App> l = dropApps();
		if (row < 0 || row >= (int)l.size() || act < 0 || act > 3) return NONE;
		const apps::App& a = l[row];
		if (a.where == "closing") return NONE;
		if (act == 3)
		{
			// Close: the first press arms it, the second ends the program (its windows off the screens at once, SIGTERM,
			// SIGKILL after 5 s: the tool, in the background); the list says Closing until it has gone
			if (qDropArm != row) { qDropArm = row; return CHANGED; }
			qDropArm = -1;
			apps::spawn(apps::closeCmd(a.id));
			qClosing.insert(a.id);
			if (appPoll) appPoll->soon(now, 300);
			if (log) log("quick menu: close " + a.id);
			return CHANGED;
		}
		qDropArm = -1;
		if (act == 2)
		{
			if (a.where != "top" && a.where != "bottom") return NONE;	// (hidden already, or no window)
			appCmd = apps::hideCmd(a.id);
		}
		else
		{
			if (a.where == "starting") return NONE;	// (no window to show yet)
			const char* scr = act == 0 ? "top" : "bottom";
			appCmd = apps::showCmd(a.id, scr);
			// (the screen it starts on next time: the last one picked)
			setConfValue(data + "/settings.conf", "app_screen." + a.id, scr);
		}
		if (log) log("quick menu: " + std::string(act == 2 ? "hide " : act == 0 ? "top screen " : "bottom screen ") + a.id);
		qDrop = false;
		close();
		return APP_SWITCH;
	}

	std::string Settings::runningState() const
	{
		std::string r = qDrop ? (qShutting ? "closing" : "open") : "closed";
		r += " sel=" + std::to_string(qDropSel) + " act=" + std::to_string(qDropAct) + (qDropArm >= 0 ? " armed=" + std::to_string(qDropArm) : "");
		for (const apps::App& a : dropApps()) r += " | " + a.id + ":" + a.name + ":" + a.where;
		return r;
	}

	// fx..fh: the tile it comes from, x..h: where it is open (page units). It is drawn whole at its place, the part of it
	// that has come out of the tile shown (a clip from the tile's box to its own); past its place in the spring it dips
	// a little lower and comes back
	void Settings::renderDrop(float fx, float fy, float fw, float fh, float x, float y, float w, float h)
	{
		SPal p = pal(light);
		const bool mat = material();
		const float f = dropShown(), fc = std::min(1.0f, f), dip = f > 1 ? (f - 1) * h * 0.25f : 0;
		const float cx = fx + (x - fx) * fc, cy = fy + (y - fy) * fc, cw = fw + (w - fw) * fc, ch = fh + (h - fh) * fc;
		qDropRect[0] = x; qDropRect[1] = y; qDropRect[2] = w; qDropRect[3] = h;
		qDropHits.clear();
		if (ch <= 0 || cw <= 0) return;
		y += dip;
		be->pushClip(X(cx), X(cy + dip), X(cw), X(ch));
		const std::vector<apps::App> l = dropApps();
		const float u = mat ? shift.u1 : 1;
		auto W = [&](float v) { return mat ? px(v) : v * 604 / 1112; };	// (the board's design px across)
		auto H = [&](float v) { return mat ? v * u : v * 0.42f; };			// (and down)
		auto say = [&](const std::string& t, bool medium, float design, float tx, float ty, const Color& c, bool measure = false)
		{
			if (mat) return textWith(t, medium ? IM : IR, medium ? "|im" : "|ir", px(design), tx, ty, c, false, 0, measure);
			return text(t, medium, design * 0.6f, tx, ty, c, false, 0, measure);
		};
		auto cut = [&](std::string t, bool medium, float design, float room)
		{
			if (say(t, medium, design, 0, 0, p.ink, true) <= room) return t;
			while (t.size() > 3 && say(t + "...", medium, design, 0, 0, p.ink, true) > room) { t.pop_back(); while (!t.empty() && ((unsigned char)t.back() & 0xc0) == 0x80) t.pop_back(); }
			return t + "...";
		};
		const Color ink2 = mat ? mcol("ink2") : p.muted;
		if (mat) mpaint("card", x, y, w, h); else box("bubble", false, x, y, w, h);
		// the header: the list's name, and what the actions do
		say("Running", true, 32, x + W(32), y + H(26), p.ink);
		{
			const std::string sub = l.empty() ? "" : lang::tr("Keeps running while you play");
			const float sw = say(sub, false, 24, 0, 0, ink2, true);
			say(sub, false, 24, x + w - W(32) - sw, y + H(32), ink2);
		}
		const float top = y + H(96), rh = H(136), room = h - H(96) - H(16);
		if (l.empty())
		{
			say(cut(lang::tr("Nothing runs in the background"), true, 28, w - W(64)), true, 28, x + W(32), top + H(8), p.ink);
			say(cut(lang::tr("Apps such as Discord stay open here while you play"), false, 24, w - W(64)), false, 24, x + W(32), top + H(56), ink2);
			be->popClip();
			return;
		}
		const int vis = std::max(1, (int)(room / rh)), n = (int)l.size();
		const int first = std::max(0, std::min(qDropSel - vis + 1, n - vis));
		static const char* const ACTS[] = { "Top", "Bottom", "Hide", "Close" };
		const float chipW = W(150), gap = W(12), chipH = H(64);
		for (int i = first; i < n && i < first + vis; i++)
		{
			const apps::App& a = l[i];
			const bool on = i == qDropSel;
			const float ry = top + (i - first) * rh, rx = x + W(16), rw = w - W(32), rhh = rh - H(12);
			if (mat) mpaint(on ? "rowsel" : "row", rx, ry, rw, rhh); else box(on ? "pick" : "slot", on, rx, ry, rw, rhh);
			qDropHits.push_back({ rx, ry, rw, rhh, i, -1 });
			// the icon: the app's picture, else a tile with the open glyph
			const float is = W(64), ix = rx + W(20), iy = ry + (rhh - is) / 2;
			bool pic = false;
			if (!a.icon.empty())
			{
				auto it = cache.find("appicon:" + a.icon);
				if (it == cache.end())
				{
					rnds::Bitmap b = rnds::decodeFile(a.icon);
					Cached c;
					if (!b.empty() && !b.alpha) { c.tex = be->upload(b, true); c.w = (float)b.w / std::max(1, b.h); }
					it = put("appicon:" + a.icon, c, b);
				}
				Cached& c = keep(it);
				if (c.tex) { be->draw(c.tex, X(ix), X(iy), X(is), X(is), Color(1, 1, 1)); pic = true; }
			}
			if (!pic)
			{
				const bool shown = a.where == "top" || a.where == "bottom";
				if (mat) mpaint(shown ? "iconOn" : "icon", ix, iy, is, is); else box("slot", false, ix, iy, is, is);
				glyph("open", 32, ix + (is - W(32)) / 2, iy + (is - W(32)) / 2, mat ? (shown ? mcol("plateSub") : mcol("iconInk")) : p.ink);
			}
			const std::string where = a.where == "top" ? "On the top screen" : a.where == "bottom" ? "On the bottom screen" :
				a.where == "hidden" ? "In the background" : a.where == "starting" ? "Starting..." : a.where == "closing" ? "Closing..." : "No window";
			const float lx = ix + is + W(20), cx0 = rx + rw - W(16) - 4 * chipW - 3 * gap, nroom = cx0 - W(16) - lx;
			say(cut(a.name, true, 28, nroom), true, 28, lx, ry + rhh / 2 - H(40), !mat && on ? p.onPick : p.ink);
			say(cut(lang::tr(where), false, 22, nroom), false, 22, lx, ry + rhh / 2 + H(4), !mat && on ? p.onPick : ink2);	// (on the list look's pick: its ink)
			// the actions: the one selected on the plate (Close armed: the danger plate, "Press again"), the screen it is
			// on now lit as chosen
			for (int k = 0; k < 4; k++)
			{
				const float kx = cx0 + k * (chipW + gap), ky = ry + (rhh - chipH) / 2;
				const bool sel = on && qDropAct == k, armedHere = k == 3 && qDropArm == i;
				const bool here = (k == 0 && a.where == "top") || (k == 1 && a.where == "bottom") || (k == 2 && a.where == "hidden");
				if (mat) mpaint(armedHere ? "danger" : sel ? "kbkeyOn" : here ? "raised" : "kbkey", kx, ky, chipW, chipH);
				else box(sel || armedHere ? "pick" : "slot", sel || armedHere, kx, ky, chipW, chipH);
				const std::string t = cut(lang::tr(armedHere ? "Press again" : ACTS[k]), true, 22, chipW - W(12));
				const Color c = armedHere ? (mat ? mcol("dangerInk") : p.onPick) : sel ? (mat ? mcol("stateInk") : p.onPick) : here ? p.ink : ink2;
				const float tw = say(t, true, 22, 0, 0, c, true);
				say(t, true, 22, kx + (chipW - tw) / 2, ky + (chipH - H(22) * 1.2f) / 2, c);
				qDropHits.push_back({ kx, ky, chipW, chipH, i, k });
			}
		}
		be->popClip();
	}
}
