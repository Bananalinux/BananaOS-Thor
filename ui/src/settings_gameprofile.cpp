// banana-ui: a game's profile (the AYN Thor): its fan, its stick lights and their brightness, the screens' brightness
// and the top screen's refresh rate kept for one game, in force while it plays and the owner's own back when it ends
// (usr/libexec/banana/game-profile; game.d/31-profile applies it). Opened from the game's page (X in the library:
// "Game profile") and from the quick menu over a game. Each row starts at "As in Settings": a game has a profile only
// for what was chosen for it. Its performance mode stays the game page's Performance row.
#include "settings.h"
#include "settings_draw.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	using rnds::Color;

	struct GpChoice { const char* key; const char* label; const char* help; std::vector<const char*> names, values; };
	static const std::vector<GpChoice>& gpChoices()
	{
		static const std::vector<GpChoice> c = {
			{ "fan", "Fan", "How soon and how hard the fan spins while this game plays.",
				{ "As in Settings", "Quiet", "Balanced", "Strong", "Custom" }, { "", "quiet", "moderate", "aggressive", "custom" } },
			{ "leds", "Stick lights", "The lights round the sticks while this game plays.",
				{ "As in Settings", "Off", "Battery", "By system", "Yellow", "Red", "Green", "Blue", "Purple", "Pink", "Cyan", "White" },
				{ "", "off", "battery", "system", "yellow", "red", "green", "blue", "purple", "pink", "cyan", "white" } },
			{ "leds_level", "Light brightness", "How bright the stick lights are while this game plays.",
				{ "As in Settings", "Low", "Medium", "High" }, { "", "low", "medium", "high" } },
			{ "brightness", "Screens' brightness", "Both screens at this level while this game plays; yours again when it ends.",
				{ "As in Settings", "10%", "25%", "50%", "75%", "100%" }, { "", "10", "25", "50", "75", "100" } },
			{ "refresh", "Top screen refresh", "The top screen's rate for this game: 60 Hz saves battery, 120 Hz is smoother.",
				{ "As in Settings", "60 Hz", "120 Hz" }, { "", "60", "120" } },
		};
		return c;
	}

	static std::string gpTool()
	{
		const char* lx = getenv("BANANA_LIBEXEC");
		std::string p = std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/game-profile";
		return access(p.c_str(), X_OK) == 0 ? p : "";
	}

	bool Settings::gameProfiles() const { return !gpTool().empty() && itemByKey("fan") != nullptr; }

	void Settings::openGameProfile(const std::string& rom, const std::string& title)
	{
		gpBack = page == QUICK ? QUICK : page == GAME ? GAME : LIST;
		mOpen = true;
		wizard = false;
		inGroups = false;
		armed = -1;
		message.clear();
		page = GAMEPROFILE;
		gpRom = rom;
		gpTitle = title;
		gpSel = 0;
		gpChanged = false;
		gpAt.assign(gpChoices().size(), 0);
		gpRows.clear();
		for (int i = 0; i < (int)gpChoices().size(); i++)
		{
			const std::string k = gpChoices()[i].key;
			// (the lights' rows only with lights, the fan's with a fan; refresh on the Thor's top screen: always offered)
			if ((k == "fan" && !itemByKey("fan")) || ((k == "leds" || k == "leds_level") && !itemByKey("leds"))) continue;
			gpRows.push_back(i);
		}
		// (the refresh row is stream A's per-game refresh rate, per-game-refresh.conf by the game's file name, as the
		// quick menu's Refresh rate tile keeps it; the launchers apply it)
		{
			const std::string v = perGame("per-game-refresh.conf", rom.substr(rom.find_last_of('/') + 1));
			for (int i = 0; i < (int)gpChoices().size(); i++)
				if (std::string(gpChoices()[i].key) == "refresh")
					for (int j = 1; j < (int)gpChoices()[i].values.size(); j++) if (v == gpChoices()[i].values[j]) gpAt[i] = j;
		}
		const std::string tool = gpTool();
		if (tool.empty() || rom.empty()) return;
		std::string out;
		if (FILE* f = popen(("'" + tool + "' get '" + gpQuote(rom) + "' 2>/dev/null").c_str(), "r")) { char b[256]; while (fgets(b, sizeof b, f)) out += b; pclose(f); }
		size_t at = 0;
		while (at < out.size())
		{
			size_t nl = out.find('\n', at);
			std::string l = out.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
			at = nl == std::string::npos ? out.size() : nl + 1;
			const size_t eq = l.find('=');
			if (eq == std::string::npos) continue;
			const std::string k = l.substr(0, eq), v = l.substr(eq + 1);
			for (int i = 0; i < (int)gpChoices().size(); i++)
				if (k == gpChoices()[i].key)
					for (int j = 1; j < (int)gpChoices()[i].values.size(); j++) if (v == gpChoices()[i].values[j]) gpAt[i] = j;
		}
	}

	std::string Settings::gpQuote(const std::string& x)
	{
		std::string r;
		for (char c : x) { if (c == '\'') r += "'\\''"; else r += c; }
		return r;
	}

	std::string Settings::gameProfileState() const
	{
		if (page != GAMEPROFILE || !mOpen) return "closed";
		std::string r = "sel=" + std::to_string(gpSel);
		for (int i : gpRows) r += std::string(" ") + gpChoices()[i].key + "=" + (gpAt[i] ? gpChoices()[i].values[gpAt[i]] : "-");
		return r;
	}

	// what the rows say, kept for the game (game-profile set: an empty value drops the key)
	void Settings::gameProfileSave()
	{
		if (!gpChanged || gpRom.empty()) return;
		const std::string tool = gpTool();
		if (tool.empty()) return;
		std::vector<std::string> a = { tool, "set", gpRom };
		for (int i : gpRows)
		{
			if (std::string(gpChoices()[i].key) == "refresh")
			{
				const std::string f = gpRom.substr(gpRom.find_last_of('/') + 1), v = gpChoices()[i].values[gpAt[i]];
				if (perGame("per-game-refresh.conf", f) != v) setPerGame("per-game-refresh.conf", f, v);
				continue;
			}
			a.push_back(std::string(gpChoices()[i].key) + "=" + gpChoices()[i].values[gpAt[i]]);
		}
		pid_t p = fork();
		if (p == 0)
		{
			std::vector<char*> v;
			for (auto& s : a) v.push_back(const_cast<char*>(s.c_str()));
			v.push_back(nullptr);
			execv(v[0], v.data());
			_exit(127);
		}
		if (p > 0) waitpid(p, nullptr, 0);
		gpChanged = false;
	}

	Settings::Result Settings::pressGameProfile(Key k)
	{
		const int n = (int)gpRows.size();
		auto step = [&](int d)
		{
			if (gpSel >= n) return NONE;
			const int i = gpRows[gpSel], m = (int)gpChoices()[i].values.size();
			gpAt[i] = (gpAt[i] + d + m) % m;
			gpChanged = true;
			return MOVED;
		};
		switch (k)
		{
		case Key::UP: if (gpSel > 0) { gpSel--; return MOVED; } return NONE;
		case Key::DOWN: if (gpSel + 1 < n) { gpSel++; return MOVED; } return NONE;
		case Key::LEFT: case Key::L: return step(-1);
		case Key::RIGHT: case Key::R: case Key::A: return step(1);
		case Key::Y: for (int i : gpRows) if (gpAt[i]) { gpAt[i] = 0; gpChanged = true; } return MOVED;
		case Key::B: gameProfileSave(); page = gpBack; message.clear(); return MOVED;
		case Key::START: gameProfileSave(); page = LIST; mOpen = false; return CLOSED;
		default: return NONE;
		}
	}

	Settings::Result Settings::touchGameProfile(float x, float y)
	{
		if (y >= 418 && y <= 466) return pressGameProfile(x < 220 ? Key::B : x < 420 ? Key::Y : Key::A);
		const bool mat = material() && lay();
		const Measures m = measures();
		const float rowY = mat ? m.rowY : 80, pitch = mat ? m.rowPitch : 41;
		const int r = (int)((y - rowY) / pitch);
		if (y < rowY || r < 0 || r >= (int)gpRows.size()) return NONE;
		if (r != gpSel) { gpSel = r; return MOVED; }
		return pressGameProfile(x < 320 ? Key::LEFT : Key::RIGHT);
	}

	void Settings::renderGameProfile()
	{
		SPal p = pal(light);
		const int sel = gpSel < (int)gpRows.size() ? gpRows[gpSel] : -1;
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon("gamepad", 50, HEAD_ICON_Y, 3);
		text("This game's profile", true, 17, 170, HEAD_SECTION_Y, p.muted, true, 1.4f);
		{ AsNamed named(*this); textFit(gpTitle, true, 30, 170, HEAD_LABEL_Y, 420, p.ink, true); }
		wrapped(sel >= 0 ? std::string(gpChoices()[sel].help) + " \"As in Settings\" leaves it to Settings."
			: std::string("Nothing to choose on this handheld."), 20, HELP_X, HELP_TOP, HELP_W, 7, p.muted);
		be->endScreen();

		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		box("bubble", false, 18, 14, 604, 54);
		text(fit(gpTitle, true, 22, 560), true, 22, 38, 28, p.ink);
		const bool mat = material() && lay();
		const Measures m = measures();
		const float rowY = mat ? m.rowY : 80, pitch = mat ? m.rowPitch : 41, rowH = mat ? m.rowH : 37;
		for (int r = 0; r < (int)gpRows.size(); r++)
		{
			const int i = gpRows[r];
			const bool on = r == gpSel;
			const float y = rowY + r * pitch;
			const std::string value = gpChoices()[i].names[gpAt[i]];
			box(on ? "pick" : "slot", on, 18, y, 604, rowH);
			if (mat)
			{
				Item it;
				it.label = gpChoices()[i].label; it.kind = Item::CHOICE; it.key = "sliders";
				listRow(it, y, rowH, on, value, true, false);
				continue;
			}
			const Color c = on ? p.onPick : p.ink;
			float tw = text(value, true, 17, 0, 0, c, false, 0, true);
			text(fit(gpChoices()[i].label, true, 18, 560 - tw - 24), true, 18, 34, y + 9, c);
			text(value, true, 17, 606 - tw, y + 10, on ? p.onPick : (gpAt[i] ? p.accent : p.muted));
		}
		float bw = faceWidth("B", "Back");
		face("B", "Back", 18, bw, 422);
		float yw = faceWidth("Y", "All as in Settings");
		face("Y", "All as in Settings", 320 - yw / 2, yw, 422);
		float aw = faceWidth("A", "Change");
		face("A", "Change", 622 - aw, aw, 422);
		be->endScreen();
	}
}
