// banana-ui: Settings > System > Controls, the controller test (docs/THOR-VS-ANDROID.md, C1). Both sticks as dots in
// their circles, the triggers' travel as bars, every button lit while it is held, and a finger on either touchscreen
// as a dot on that screen. All of it raw, as the kernel sends it (input.h's PadView): what a game sees, not what the
// menu makes of it. Every button is being tested, so none of them leaves the page by itself: B three times in a row
// does. Start three times calibrates the sticks: let go (their rest and its wobble), rolled round their edges (their
// reach), written to banana/controls.conf and onto the pad by banana-pad (system/pad: the axes' range and dead zone,
// EVIOCSABS), for every program; again at each game's start (game.d/40-pad). Not on ROCKNIX, where games read
// InputPlumber's virtual pad and not this one.
#include "settings.h"
#include "settings_draw.h"
#include "input.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>
#include <linux/input-event-codes.h>

namespace banana
{
	using rnds::Color;

	// the buttons drawn, by evdev code: the AYN Thor's pad (rsinput's keymap) and what other pads call the same places
	static const struct { int code, alt; const char* name; } CTL_KEYS[] = {
		{ BTN_DPAD_UP, KEY_UP, "Up" }, { BTN_DPAD_DOWN, KEY_DOWN, "Down" }, { BTN_DPAD_LEFT, KEY_LEFT, "Left" }, { BTN_DPAD_RIGHT, KEY_RIGHT, "Right" },
		{ BTN_EAST, 0, "East" }, { BTN_SOUTH, 0, "South" }, { BTN_NORTH, 0, "North" }, { BTN_WEST, 0, "West" },
		{ BTN_TL, 0, "L" }, { BTN_TR, 0, "R" }, { BTN_TL2, 0, "L2" }, { BTN_TR2, 0, "R2" },
		{ BTN_THUMBL, 0, "L3" }, { BTN_THUMBR, 0, "R3" }, { BTN_SELECT, 0, "Select" }, { BTN_START, 0, "Start" },
		{ BTN_MODE, 0, "Home" }, { BTN_BACK, BTN_Z, "Back" }, { KEY_F24, KEY_HOME, "AYN" },
	};

	// Home + a button in a game (Settings > System > Hotkeys, the Thor's rows; main.cpp's HomeTap finds the pair): the
	// buttons RetroArch's profile for the pad leaves free with its hotkey (Home), so no game does two things at once
	const Settings::HomeShortcut Settings::HOME_SHORTCUTS[7] = {
		{ BTN_DPAD_UP, "up", "Home + Up", "brighter" }, { BTN_DPAD_DOWN, "down", "Home + Down", "dimmer" },
		{ BTN_DPAD_LEFT, "left", "Home + Left", "off" }, { BTN_DPAD_RIGHT, "right", "Home + Right", "off" },
		{ BTN_SELECT, "select", "Home + Select", "screenshot" }, { BTN_THUMBL, "l3", "Home + L3", "strip" }, { BTN_THUMBR, "r3", "Home + R3", "off" },
	};

	// a tool of usr/libexec/banana (BANANA_LIBEXEC: the tests' stand-in directory)
	std::string Settings::libexecTool(const char* name)
	{
		const char* lx = getenv("BANANA_LIBEXEC");
		return std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/" + name;
	}

	// Settings > System > Pads: its four rows' pads, as input.cpp has them open now
	void Settings::padsRefresh()
	{
		const std::vector<std::string> pads = inputPads();
		for (auto& it : items)
			if (it.key.compare(0, 4, "pad_") == 0 && it.kind == Item::INFO)
			{
				const int n = atoi(it.key.c_str() + 4);
				if (n < 1) continue;
				it.names = { n <= (int)pads.size() ? pads[n - 1] : std::string("None") };
			}
	}

	std::string Settings::homeShortcut(int code) const
	{
		for (auto& h : HOME_SHORTCUTS)
			if (h.code == code) return getConfValue(data + "/settings.conf", std::string("home_") + h.key, h.def);
		return "";
	}

	void Settings::openControls()
	{
		mOpen = true;
		wizard = false;
		inGroups = false;
		armed = -1;
		message.clear();
		page = CONTROLS;
		ctlBack = ctlStart = ctlCal = 0;
		ctlNote.clear();
		ctlSerial = inputPad().serial - 1;
		inputRawAxes(true);	// (the right stick and the triggers reach the page only while it is up)
	}

	void Settings::closeControls()
	{
		if (page != CONTROLS) return;
		inputRawAxes(false);
		page = LIST;
		message.clear();
	}

	Settings::Result Settings::pressControls(Key k)
	{
		// the calibration's steps: A goes on, B stops it
		if (ctlCal)
		{
			if (k == Key::B) { ctlCal = 0; ctlNote = "Calibration stopped: nothing changed."; return MOVED; }
			if (k != Key::A) return NONE;
			if (ctlCal == 1) { ctlCal = 2; for (auto& e : ctlEdge) { e[0] = INT32_MAX; e[1] = INT32_MIN; } ctlSample(); return MOVED; }
			ctlCalibrate();
			return MOVED;
		}
		// (every button lights; only B three times running leaves, Start three times calibrates)
		if (k == Key::START && !getenv("BANANA_ROCKNIX") && inputPad().has[PadView::LX] && ++ctlStart >= 3)
		{
			ctlStart = ctlBack = 0;
			ctlCal = 1;
			ctlNote.clear();
			for (auto& r : ctlRest) { r[0] = INT32_MAX; r[1] = INT32_MIN; }
			ctlSample();
			return MOVED;
		}
		if (k != Key::START) ctlStart = 0;
		if (k != Key::B) { ctlBack = 0; return MOVED; }
		if (++ctlBack < 3) return MOVED;
		closeControls();
		return MOVED;
	}

	bool Settings::controlsPoll()
	{
		if (page != CONTROLS || inputPad().serial == ctlSerial) return false;
		ctlSerial = inputPad().serial;
		ctlSample();
		return true;
	}

	// the sticks' four axes, in the order banana-pad's controls.conf names them
	static const int CTL_CAL[4] = { PadView::LX, PadView::LY, PadView::RX, PadView::RY };
	static const char* const CTL_CAL_NAME[4] = { "lx", "ly", "rx", "ry" };

	// (each step keeps the lowest and highest value each axis had: at rest, then rolled)
	void Settings::ctlSample()
	{
		const PadView& v = inputPad();
		for (int i = 0; i < 4 && ctlCal; i++)
		{
			int* m = ctlCal == 1 ? ctlRest[i] : ctlEdge[i];
			const int x = v.axis[CTL_CAL[i]];
			m[0] = std::min(m[0], x); m[1] = std::max(m[1], x);
		}
	}

	// the measurements into controls.conf, and onto the pad
	void Settings::ctlCalibrate()
	{
		const PadView& v = inputPad();
		const std::string head = "# the sticks' calibration (Settings > System > Controls): each axis let go (its lowest and highest), then\n"
			"# rolled round its edge (its lowest and highest). banana-pad apply puts it onto the pad.\n";
		std::string out;
		int n = 0;
		char b[96];
		for (int i = 0; i < 4; i++)
		{
			const int* r = ctlRest[i];
			const int* e = ctlEdge[i];
			// (a stick that wasn't rolled out both ways, or wobbled at rest more than a quarter of its reach: left out)
			if (!v.has[CTL_CAL[i]] || r[0] > r[1] || e[0] >= r[0] - 8 || e[1] <= r[1] + 8 || (r[1] - r[0]) * 4 > e[1] - e[0]) continue;
			snprintf(b, sizeof b, "%s = %d %d %d %d\n", CTL_CAL_NAME[i], r[0], r[1], e[0], e[1]);
			out += b;
			n++;
		}
		ctlCal = 0;
		if (!n) { ctlNote = "Not calibrated: roll each stick all the way round its edge, then press A."; return; }
		std::string dev = "AYN Odin2 Gamepad";
		{ std::ifstream f("/sys/class/input/js0/device/name"); std::string l; if (std::getline(f, l) && !l.empty()) dev = l; }
		const std::string conf = data + "/controls.conf";
		{ std::ofstream f(conf + ".new"); f << head << "device = " << dev << "\n" << out; }
		rename((conf + ".new").c_str(), conf.c_str());
		const char* lx = getenv("BANANA_LIBEXEC");
		const std::string tool = std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/banana-pad";
		int rc = -1;
		if (access(tool.c_str(), X_OK) == 0)
		{
			const pid_t p = fork();
			if (p == 0) { execl(tool.c_str(), tool.c_str(), "apply", conf.c_str(), (char*)nullptr); _exit(127); }
			int st = 0;
			if (p > 0 && waitpid(p, &st, 0) == p && WIFEXITED(st)) rc = WEXITSTATUS(st);
		}
		ctlNote = rc == 0 ? "Calibrated: every game gets the sticks' new centre and dead zone." :
			"Kept for the next game: the pad didn't take it now.";
		ctlNote = std::to_string(n) + (n == 1 ? " axis. " : " axes. ") + ctlNote;
	}

	std::string Settings::controlsState() const
	{
		const PadView& v = inputPad();
		std::string r = page == CONTROLS ? "open" : "closed";
		char b[64];
		for (int a = 0; a < PadView::AXES; a++) if (v.has[a]) { snprintf(b, sizeof b, " a%d=%d", a, v.axis[a]); r += b; }
		for (auto& c : CTL_KEYS) if (v.key[c.code] || (c.alt && v.key[c.alt])) r += std::string(" ") + c.name;
		for (int s = 0; s < 2; s++) if (v.touch[s].down) { snprintf(b, sizeof b, " touch%d", s); r += b; }
		return r + " back=" + std::to_string(ctlBack) + " cal=" + std::to_string(ctlCal) + (ctlNote.empty() ? "" : " note=" + ctlNote);
	}

	// an axis as -1..1 round its range's middle (a stick), or 0..1 from its lowest (a trigger)
	static float ctlNorm(const PadView& v, int a, bool trigger)
	{
		if (!v.has[a] || v.hi[a] <= v.lo[a]) return 0;
		const float f = (float)(v.axis[a] - v.lo[a]) / (v.hi[a] - v.lo[a]);
		return std::max(trigger ? 0.0f : -1.0f, std::min(1.0f, trigger ? f : f * 2 - 1));
	}

	void Settings::renderControls()
	{
		SPal p = pal(light);
		const PadView& v = inputPad();
		auto rect = [&](float x, float y, float w, float h, const Color& c) { be->fill(X(x), X(y), X(w), X(h), c); };
		// a ring of small squares, and a dot: a stick's circle (the canvas has no circles)
		auto ring = [&](float cx, float cy, float r, const Color& c)
		{
			for (int i = 0; i < 72; i++) { const float t = i * 6.2831853f / 72; rect(cx + r * std::cos(t) - 1.5f, cy + r * std::sin(t) - 1.5f, 3, 3, c); }
		};
		auto dot = [&](float cx, float cy, float r, const Color& c) { for (float d = -r; d <= r; d += 1) { const float w = std::sqrt(std::max(0.0f, r * r - d * d)); rect(cx - w, cy + d, 2 * w, 1.2f, c); } };
		auto stick = [&](float cx, float cy, int ax, int ay, const char* label)
		{
			const float r = 70;
			ring(cx, cy, r, p.line);
			rect(cx - r, cy, 2 * r, 1, p.line); rect(cx, cy - r, 1, 2 * r, p.line);
			if (!v.has[ax] || !v.has[ay]) { text("none", false, 16, cx - 20, cy - 10, p.muted); }
			else dot(cx + ctlNorm(v, ax, false) * r, cy + ctlNorm(v, ay, false) * r, 9, p.accent);
			text(label, true, 16, cx - r, cy + r + 8, p.muted, true);
			char b[48];
			if (v.has[ax]) { snprintf(b, sizeof b, "%d, %d", v.axis[ax], v.axis[ay]); text(b, false, 15, cx - r, cy + r + 28, p.ink); }
		};
		auto trigger = [&](float x, float y, int a, const char* label)
		{
			const float h = 140, f = ctlNorm(v, a, true);
			rect(x, y, 26, h, p.line);
			if (v.has[a]) rect(x + 3, y + 3 + (h - 6) * (1 - f), 20, (h - 6) * f, p.accent);
			text(label, true, 16, x - 2, y + h + 8, p.muted, true);
			char b[24];
			snprintf(b, sizeof b, v.has[a] ? "%d" : "-", v.axis[a]);
			text(b, false, 15, x - 2, y + h + 28, p.ink);
		};
		auto touchDot = [&](int s)
		{
			if (!v.touch[s].down) return;
			dot(v.touch[s].x * 640, v.touch[s].y * 480, 14, p.accent);
		};

		// ---- the top screen: what the page is, how to leave, and a finger on this screen ----
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon("gamepad", 50, 56, 3);
		text("Controls", true, 17, 170, 62, p.muted, true, 1.4f);
		text("Controller test", true, 30, 170, 88, p.ink);
		const bool canCal = !getenv("BANANA_ROCKNIX") && v.has[PadView::LX];
		if (ctlCal == 1) wrapped("Calibrating, 1 of 2: let go of both sticks, then press A.", 20, 50, 196, 540, 7, p.ink);
		else if (ctlCal == 2) wrapped("Calibrating, 2 of 2: roll both sticks slowly all the way round their edges, two or three times, then press A. B stops.", 20, 50, 196, 540, 7, p.ink);
		else wrapped(std::string("Move the sticks, pull the triggers and press every button: each lights up as the pad reports it, the "
			"numbers are what games get. Touch either screen to see the finger. Press B three times in a row to go back.") +
			(canCal ? " Start three times calibrates the sticks." : ""), 20, 50, 196, 540, 7, p.muted);
		if (!ctlNote.empty() && !ctlCal) wrapped(ctlNote, 20, 50, 340, 540, 2, p.ink);
		if (ctlBack > 0) text(ctlBack == 1 ? "B twice more to go back" : "B once more to go back", true, 20, 50, 400, p.accent);
		else if (ctlStart > 0) text(ctlStart == 1 ? "Start twice more to calibrate" : "Start once more to calibrate", true, 20, 50, 400, p.accent);
		touchDot(0);
		be->endScreen();

		// ---- the bottom screen: the sticks, the triggers, the buttons ----
		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		trigger(30, 40, PadView::L2, "L2");
		stick(180, 120, PadView::LX, PadView::LY, "Left");
		stick(460, 120, PadView::RX, PadView::RY, "Right");
		trigger(584, 40, PadView::R2, "R2");
		const int n = (int)(sizeof CTL_KEYS / sizeof CTL_KEYS[0]), per = 7;
		for (int i = 0; i < n; i++)
		{
			const float w = 82, h = 34, x = 22 + (i % per) * (w + 4), y = 280 + (i / per) * (h + 8);
			const bool on = v.key[CTL_KEYS[i].code] || (CTL_KEYS[i].alt && v.key[CTL_KEYS[i].alt]);
			rect(x, y, w, h, on ? p.accent : p.line);
			text(fit(CTL_KEYS[i].name, true, 16, w - 10), true, 16, x + 6, y + 7, on ? p.blackish : p.ink);
		}
		touchDot(1);
		be->endScreen();
	}
}

namespace banana
{
	// ---- Settings > System > Pads > Remap buttons: any button as any other, for a system's games or one game ----
	// banana/remap.conf, a line a system or a game ("<system> <from>=<to> ...", "<system>/<ROM file> ..."), which
	// game.d/41-remap hands to banana-pad remap as the game starts. The buttons by evdev code, as the pad sends them
	static const struct { int code; const char* name; } REMAP_KEYS[] = {
		{ BTN_EAST, "A (right)" }, { BTN_SOUTH, "B (bottom)" }, { BTN_NORTH, "X (top)" }, { BTN_WEST, "Y (left)" },
		{ BTN_TL, "L" }, { BTN_TR, "R" }, { BTN_THUMBL, "L3" }, { BTN_THUMBR, "R3" }, { BTN_SELECT, "Select" }, { BTN_START, "Start" },
	};
	static const int REMAP_N = (int)(sizeof REMAP_KEYS / sizeof REMAP_KEYS[0]);

	void Settings::openRemap()
	{
		mOpen = true;
		wizard = false;
		inGroups = false;
		armed = -1;
		message.clear();
		page = REMAP;
		remapRow = 0;
		// the scopes: the game over which the menu is (or was last), then each system of the systems list
		remapScopes.clear();
		if (!remapSys.empty() && !remapRom.empty())
		{
			const std::string f = remapRom.substr(remapRom.rfind('/') + 1);
			remapScopes.push_back({ remapSys + "/" + f, f });
		}
		std::ifstream in(systemsListPath().empty() ? std::string("/etc/banana/systems.conf") : systemsListPath());
		std::string ln, id;
		while (std::getline(in, ln))
		{
			const size_t a = ln.find_first_not_of(" \t");
			if (a == std::string::npos || ln[a] == '#') continue;
			if (ln[a] == '[') { id = ln.substr(a + 1, ln.find(']', a) - a - 1); continue; }
			if (!id.empty() && ln.compare(a, 4, "name") == 0 && ln.find('=') != std::string::npos)
			{
				std::string n = ln.substr(ln.find('=') + 1);
				n.erase(0, n.find_first_not_of(" \t"));
				remapScopes.push_back({ id, n });
				id.clear();
			}
		}
		remapScope = 0;
		remapLoad();
	}

	// the scope's line in remap.conf as each button's target
	// a remap.conf line as its scope and its pairs: "<scope>\t<pairs>" (a game's file name has spaces: No-Intro's
	// "Super Mario World (USA).sfc"); a line without a tab (none were written so) is "<scope> <pairs>"
	static void remapLine(const std::string& ln, std::string& key, std::string& pairs)
	{
		size_t t = ln.find('\t');
		if (t == std::string::npos) t = ln.find(' ');
		key = ln.substr(0, t);
		pairs = t == std::string::npos ? std::string() : ln.substr(t + 1);
	}

	void Settings::remapLoad()
	{
		remapTo.assign(REMAP_N, -1);
		if (remapScope < 0 || remapScope >= (int)remapScopes.size()) return;
		std::ifstream in(data + "/remap.conf");
		std::string k, pairs, ln;
		while (std::getline(in, ln))
		{
			remapLine(ln, k, pairs);
			if (k != remapScopes[remapScope].first) continue;
			std::istringstream is(pairs);
			for (std::string p; is >> p; )
			{
				const int from = atoi(p.c_str()), to = atoi(p.c_str() + p.find('=') + 1);
				for (int i = 0; i < REMAP_N; i++) if (REMAP_KEYS[i].code == from)
					for (int j = 0; j < REMAP_N; j++) if (REMAP_KEYS[j].code == to) remapTo[i] = j;
			}
		}
	}

	// the scope's line written (none for the buttons as they are), the others kept
	void Settings::remapSave()
	{
		if (remapScope < 0 || remapScope >= (int)remapScopes.size()) return;
		const std::string key = remapScopes[remapScope].first, path = data + "/remap.conf";
		std::string out, ln, line;
		for (int i = 0; i < REMAP_N; i++)
			if (remapTo[i] >= 0 && remapTo[i] != i) line += (line.empty() ? "" : " ") + std::to_string(REMAP_KEYS[i].code) + "=" + std::to_string(REMAP_KEYS[remapTo[i]].code);
		{
			std::ifstream in(path);
			while (std::getline(in, ln))
			{
				std::string k, pairs;
				remapLine(ln, k, pairs);
				if (k == key) continue;
				out += ln + "\n";
			}
		}
		if (!line.empty()) out += key + "\t" + line + "\n";
		{ std::ofstream f(path + ".new"); f << out; }
		rename((path + ".new").c_str(), path.c_str());
	}

	Settings::Result Settings::pressRemap(Key k)
	{
		const int n = (int)remapScopes.size();
		switch (k)
		{
		case Key::UP: remapRow = (remapRow + REMAP_N - 1) % REMAP_N; return MOVED;
		case Key::DOWN: remapRow = (remapRow + 1) % REMAP_N; return MOVED;
		case Key::LEFT: case Key::RIGHT:
		{
			if (!n) return NONE;
			// (itself, then every other button in turn)
			int t = remapTo[remapRow] < 0 ? remapRow : remapTo[remapRow];
			t = (t + (k == Key::RIGHT ? 1 : REMAP_N - 1)) % REMAP_N;
			remapTo[remapRow] = t == remapRow ? -1 : t;
			remapSave();
			return CHANGED;
		}
		case Key::L: case Key::R:
			if (n < 2) return NONE;
			remapScope = (remapScope + (k == Key::R ? 1 : n - 1)) % n;
			remapLoad();
			return MOVED;
		case Key::Y:
			// (all of this scope's buttons back as they are)
			remapTo.assign(REMAP_N, -1);
			remapSave();
			return CHANGED;
		case Key::B: page = LIST; message.clear(); return MOVED;
		default: return NONE;
		}
	}

	std::string Settings::remapState() const
	{
		if (page != REMAP) return "closed";
		std::string r = "scope=" + (remapScope < (int)remapScopes.size() ? remapScopes[remapScope].first : std::string("-")) + " row=" + std::to_string(remapRow) + " ";
		for (int i = 0; i < REMAP_N; i++)
			if (remapTo[i] >= 0) r += std::string(REMAP_KEYS[i].name) + ">" + REMAP_KEYS[remapTo[i]].name + ";";
		return r;
	}

	void Settings::renderRemap()
	{
		SPal p = pal(light);
		const std::string scope = remapScope < (int)remapScopes.size() ? remapScopes[remapScope].second : std::string("No systems");
		const bool game = remapScope < (int)remapScopes.size() && remapScopes[remapScope].first.find('/') != std::string::npos;
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		text("Remap buttons", true, 17, 50, 62, p.muted, true, 1.4f);
		text(fit(scope, true, 30, 540), true, 30, 50, 88, p.ink);
		wrapped(std::string(game ? "This game only: its own line wins over its system's. " : "Every game of this system. ") +
			"Left and right choose what the button does, L and R another system" + (remapScopes.size() && !remapScopes[0].first.empty() && remapScopes[0].first.find('/') != std::string::npos ? " or the game" : "") +
			", Y puts them all back. It counts as a game starts or goes on again; not in the menu, and not on ROCKNIX.", 20, 50, 196, 540, 7, p.muted);
		be->endScreen();
		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		for (int i = 0; i < REMAP_N; i++)
		{
			const float y = 66 + i * 40;
			const bool on = i == remapRow;
			be->fill(X(30), X(y), X(580), X(36), on ? p.accent : p.line);
			text(REMAP_KEYS[i].name, true, 18, 46, y + 8, on ? p.blackish : p.ink);
			const std::string v = remapTo[i] < 0 ? std::string("Itself") : REMAP_KEYS[remapTo[i]].name;
			text(v, true, 18, 360, y + 8, on ? p.blackish : remapTo[i] < 0 ? p.muted : p.accent);
		}
		be->endScreen();
	}
}
