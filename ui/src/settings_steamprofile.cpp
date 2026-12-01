// banana-ui: a Steam game's profile (the AYN Thor's Steam tab): the settings BananaOS picked for the game by itself
// (usr/libexec/banana/steam-profile: its engine's, the curated database's, what the handheld learned from crashes) and
// why, with the owner's few knobs over them and "Reset to recommended". Opened from the game page's Steam profile row
// (a game of the Steam tab: ROCKNIX's .desktop entry, "steam://rungameid/<id>"). Every row starts at "Recommended":
// the owner's own key only for what was chosen here. docs/THOR-STEAM-PROFILES.md
#include "settings.h"
#include "settings_draw.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	using rnds::Color;

	struct SpChoice { const char* key; const char* label; const char* help; std::vector<const char*> names, values; };
	static const std::vector<SpChoice>& spChoices()
	{
		static const std::vector<SpChoice> c = {
			{ "d3d", "Direct3D 9-11", "How the game's Direct3D 9, 10 and 11 is drawn: DXVK (through Vulkan, fast) or WineD3D (through OpenGL, for a game DXVK draws wrong). Direct3D 12 is always VKD3D-Proton.",
				{ "Recommended", "DXVK", "WineD3D" }, { "", "dxvk", "wined3d" } },
			{ "fps", "Frame cap", "The frame rate the game is held to: 30, 40 and 60 divide the top screen's 120 Hz evenly, and leave the cores cooler.",
				{ "Recommended", "30 fps", "40 fps", "60 fps", "Off" }, { "", "30", "40", "60", "off" } },
			{ "preset", "x86 translation", "How careful FEX is with the game's x86 code: Careful for a game that crashes or glitches, Fast for one that runs well already.",
				{ "Recommended", "Careful", "Balanced", "Fast" }, { "", "compatible", "balanced", "fast" } },
		};
		return c;
	}

	static std::string spLib(const char* tool)
	{
		const char* lx = getenv("BANANA_LIBEXEC");
		std::string p = std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/" + tool;
		return access(p.c_str(), X_OK) == 0 ? p : "";
	}
	static std::string spTool() { return spLib("steam-profile"); }

	// a Steam tab entry's app id: ROCKNIX's .desktop file, its "Exec=steam steam://rungameid/<id>"; "" for anything else
	std::string Settings::steamAppOf(const std::string& path)
	{
		if (path.size() < 8 || strcasecmp(path.c_str() + path.size() - 8, ".desktop") != 0) return "";
		std::ifstream f(path);
		for (std::string l; std::getline(f, l);)
		{
			if (l.compare(0, 5, "Exec=") != 0) continue;
			const size_t k = l.find("steam://rungameid/");
			if (k == std::string::npos) return "";
			std::string id = l.substr(k + 18);
			id.erase(std::min(id.size(), id.find_first_not_of("0123456789")));
			// (a non-Steam shortcut's id is above 2^31: no profile for it)
			return id.empty() || id.size() > 10 || std::stoull(id) >= 2147483648ULL ? "" : id;
		}
		return "";
	}

	bool Settings::steamProfiles(const std::string& path) const { return !spTool().empty() && !steamAppOf(path).empty(); }

	// the profile as it applies (steam-profile show): each key's value and layer, the step and the reason
	void Settings::spLoad()
	{
		spVal.clear(); spLayer.clear(); spWhy.clear(); spStep.clear();
		spAt.assign(spChoices().size(), 0);
		spDirty.assign(spChoices().size(), false);
		// (the frame cap is pc-perf's: no row where it isn't on this system)
		spRows.clear();
		for (int i = 0; i < (int)spChoices().size(); i++)
			if (std::string(spChoices()[i].key) != "fps" || !spLib("pc-perf").empty()) spRows.push_back(i);
		const std::string tool = spTool();
		if (tool.empty() || spApp.empty()) return;
		std::string out;
		if (FILE* f = popen(("'" + tool + "' show " + spApp + " 2>/dev/null").c_str(), "r")) { char b[512]; while (fgets(b, sizeof b, f)) out += b; pclose(f); }
		size_t at = 0;
		while (at < out.size())
		{
			size_t nl = out.find('\n', at);
			std::string l = out.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
			at = nl == std::string::npos ? out.size() : nl + 1;
			const size_t eq = l.find(" = ");
			if (eq == std::string::npos) continue;
			const std::string k = l.substr(0, eq);
			std::string v = l.substr(eq + 3), layer;
			if (k == "why") { spWhy = v; continue; }
			if (k == "step") { spStep = v; continue; }
			const size_t par = v.rfind(" (");
			if (par != std::string::npos && v.back() == ')') { layer = v.substr(par + 2, v.size() - par - 3); v.erase(par); }
			spVal[k] = v; spLayer[k] = layer;
		}
		for (int i = 0; i < (int)spChoices().size(); i++)
		{
			const std::string k = spChoices()[i].key;
			if (spLayer[k] != "yours") continue;
			for (int j = 1; j < (int)spChoices()[i].values.size(); j++) if (spVal[k] == spChoices()[i].values[j]) spAt[i] = j;
		}
	}

	void Settings::openSteamProfile(const std::string& path, const std::string& title)
	{
		spBack = page == GAME ? GAME : LIST;
		mOpen = true;
		wizard = false;
		inGroups = false;
		armed = -1;
		message.clear();
		page = STEAMPROFILE;
		spApp = steamAppOf(path);
		spTitle = title;
		spSel = 0;
		spChanged = false;
		spResetArmed = false;
		spLoad();
	}

	std::string Settings::steamProfileState() const
	{
		if (page != STEAMPROFILE || !mOpen) return "closed";
		std::string r = "app=" + spApp + " sel=" + std::to_string(spSel);
		for (int i : spRows) r += std::string(" ") + spChoices()[i].key + "=" + (spAt[i] ? spChoices()[i].values[spAt[i]] : "-");
		auto f = [&](const char* k) { auto it = spVal.find(k); return it == spVal.end() ? std::string("-") : it->second; };
		return r + " applies:d3d=" + f("d3d") + ",fps=" + f("fps") + ",preset=" + f("preset") + " step=" + spStep;
	}

	// run the tool with these words (no shell: the words as they are)
	static void spRun(const std::vector<std::string>& a)
	{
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
	}

	// the rows as the owner's keys (steam-profile set: an empty value drops one, the recommended applies again)
	void Settings::steamProfileSave()
	{
		if (!spChanged || spApp.empty()) return;
		const std::string tool = spTool();
		if (tool.empty()) return;
		// (only the rows changed here: an owner's key the rows have no choice for - fps=45 by hand - stays)
		std::vector<std::string> a = { tool, "set", spApp };
		for (int i : spRows) if (spDirty[i]) a.push_back(std::string(spChoices()[i].key) + "=" + spChoices()[i].values[spAt[i]]);
		if (a.size() == 3) { spChanged = false; return; }
		spRun(a);
		spChanged = false;
	}

	Settings::Result Settings::pressSteamProfile(Key k)
	{
		const int n = (int)spRows.size();
		if (k != Key::Y) spResetArmed = false;
		auto step = [&](int d)
		{
			if (spSel >= n) return NONE;
			const int i = spRows[spSel], m = (int)spChoices()[i].values.size();
			spAt[i] = (spAt[i] + d + m) % m;
			spChanged = true; spDirty[i] = true;
			return MOVED;
		};
		switch (k)
		{
		case Key::UP: if (spSel > 0) { spSel--; return MOVED; } return NONE;
		case Key::DOWN: if (spSel + 1 < n) { spSel++; return MOVED; } return NONE;
		case Key::LEFT: case Key::L: return step(-1);
		case Key::RIGHT: case Key::R: case Key::A: return step(1);
		case Key::Y:
			// Reset to recommended: pressed twice (what the handheld learned goes too)
			if (!spResetArmed) { spResetArmed = true; return MOVED; }
			spResetArmed = false;
			if (!spTool().empty() && !spApp.empty()) spRun({ spTool(), "reset", spApp });
			spChanged = false;
			spLoad();
			return MOVED;
		case Key::B: steamProfileSave(); page = spBack; message.clear(); return MOVED;
		case Key::START: steamProfileSave(); page = LIST; mOpen = false; return CLOSED;
		default: return NONE;
		}
	}

	Settings::Result Settings::touchSteamProfile(float x, float y)
	{
		if (y >= 418 && y <= 466) return pressSteamProfile(x < 220 ? Key::B : x < 420 ? Key::Y : Key::A);
		const bool mat = material() && lay();
		const Measures m = measures();
		const float rowY = mat ? m.rowY : 80, pitch = mat ? m.rowPitch : 41;
		const int r = (int)((y - rowY) / pitch);
		if (y < rowY || r < 0 || r >= (int)spRows.size()) return NONE;
		if (r != spSel) { spSel = r; spResetArmed = false; return MOVED; }
		return pressSteamProfile(x < 320 ? Key::LEFT : Key::RIGHT);
	}

	void Settings::renderSteamProfile()
	{
		SPal p = pal(light);
		auto v = [&](const char* k) { auto it = spVal.find(k); return it == spVal.end() ? std::string() : it->second; };
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon("gamepad", 50, HEAD_ICON_Y, 3);
		text("This game's Steam profile", true, 17, 170, HEAD_SECTION_Y, p.muted, true, 1.4f);
		{ AsNamed named(*this); textFit(spTitle, true, 30, 170, HEAD_LABEL_Y, 420, p.ink, true); }
		// what applies now, then why (the tool's own words: the note, the step, the owner's keys)
		std::string now = (v("d3d") == "wined3d" ? "WineD3D" : "DXVK") + std::string(", ") + (v("fps").empty() || v("fps") == "off" ? "no frame cap" : v("fps") + " fps")
			+ ", " + (v("preset") == "compatible" ? "careful" : v("preset").empty() ? "balanced" : v("preset")) + " translation";
		if (!v("proton").empty()) now += ", " + v("proton");
		textFit(now, true, 20, 170, HEAD_VALUE_Y, 420, p.accent, true);
		std::string why = spApp.empty() ? std::string("Not a Steam game: nothing is changed for it.")
			: spWhy.empty() ? std::string("No profile yet.") : "Why: " + spWhy;
		if (v("support") == "unsupported") why = "Won't play here: " + v("note") + " BananaOS never works around an anti-cheat.";
		if (!v("args").empty()) why += " Start options: " + v("args") + ".";
		if (spSel < (int)spRows.size()) why += " " + std::string(spChoices()[spRows[spSel]].help);
		wrapped(why, 18, HELP_X, HELP_TOP, HELP_W, 8, p.muted);
		be->endScreen();

		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		box("bubble", false, 18, 14, 604, 54);
		text(fit(spTitle, true, 22, 560), true, 22, 38, 28, p.ink);
		const bool mat = material() && lay();
		const Measures m = measures();
		const float rowY = mat ? m.rowY : 80, pitch = mat ? m.rowPitch : 41, rowH = mat ? m.rowH : 37;
		for (int r = 0; r < (int)spRows.size(); r++)
		{
			const int i = spRows[r];
			const bool on = r == spSel;
			const float y = rowY + r * pitch;
			const std::string value = spChoices()[i].names[spAt[i]];
			box(on ? "pick" : "slot", on, 18, y, 604, rowH);
			if (mat)
			{
				Item it;
				it.label = spChoices()[i].label; it.kind = Item::CHOICE; it.key = "sliders";
				listRow(it, y, rowH, on, value, true, false);
				continue;
			}
			const Color c = on ? p.onPick : p.ink;
			float tw = text(value, true, 17, 0, 0, c, false, 0, true);
			text(fit(spChoices()[i].label, true, 18, 560 - tw - 24), true, 18, 34, y + 9, c);
			text(value, true, 17, 606 - tw, y + 10, on ? p.onPick : (spAt[i] ? p.accent : p.muted));
		}
		float bw = faceWidth("B", "Back");
		face("B", "Back", 18, bw, 422);
		const char* reset = spResetArmed ? "Y again: reset" : "Reset to recommended";
		float yw = faceWidth("Y", reset);
		face("Y", reset, 320 - yw / 2, yw, 422);
		float aw = faceWidth("A", "Change");
		face("A", "Change", 622 - aw, aw, 422);
		be->endScreen();
	}
}
