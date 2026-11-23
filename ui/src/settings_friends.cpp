// banana-ui: the Friends window - a panel over the main menu on the top screen (the owner, 2026-11-19: the friends icon
// in the top screen's bottom-left corner opens "a window on top of the menu that displays friends from both
// platforms"). The owner's Steam friends, online first, each with their avatar, name and what they are doing when they
// let friends see it (the steam tool's `steam friends`: friends.h), and Discord's row, which opens the Discord app
// (Legcord, run-discord): Discord lets no other app show a user's Discord friends, so the window says that rather than
// pretending. Opened by a tap on the icon or R3 (the right stick pressed) on the main menu; B, R3 or a tap outside it
// closes it. Fades in and slides up in 250 ms (out the same way). Asked again a minute after each answer while it is
// open, never otherwise. Drawn by the host over the menu's top screen (be.overlay); its input given to it while open.
#include "settings.h"
#include "settings_draw.h"
#include "friends.h"
#include "lang.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <unistd.h>

using rnds::Color;

namespace banana
{
	namespace
	{
		std::string fill(std::string t, const std::string& key, const std::string& v)
		{
			if (size_t at = t.find(key); at != std::string::npos) t.replace(at, key.size(), v);
			return t;
		}
		const double FR_EVERY = 60000;	// the list asked again while the window is open (ms after the last answer)
		const double FR_ANIM = 250;		// the window's fade and slide (ms)
		const float W_PITCH = 54, W_ROW = 48, W_HEAD = 58, W_FOOT = 44;	// the window's rows and bands (the settings' units)
		std::string clockOf(long long t)
		{
			if (t <= 0) return "";
			time_t tt = (time_t)t;
			struct tm a;
			if (!localtime_r(&tt, &a)) return "";
			char b[16];
			strftime(b, sizeof b, "%H:%M", &a);
			return b;
		}
		std::string trimS(const std::string& x)
		{
			const size_t a = x.find_first_not_of(" \t\r\n");
			if (a == std::string::npos) return "";
			return x.substr(a, x.find_last_not_of(" \t\r\n") - a + 1);
		}
		std::string quote(const std::string& x)
		{
			std::string r = "'";
			for (char c : x) { if (c == '\'') r += "'\\''"; else r += c; }
			return r + "'";
		}
		long long nowSecs()
		{
			const char* fixed = getenv("BANANA_NOW");	// (the tests' fixed time, as the theme's clock)
			return fixed && *fixed ? atoll(fixed) : (long long)time(nullptr);
		}
		// a friend's dot: in a game, online, away-ish, offline
		uint32_t dotOf(const friends::Friend& f)
		{
			if (!f.online()) return 0x6b6b6b;
			if (!f.game.empty()) return 0x8bc34a;
			if (f.state == "online" || f.state == "play" || f.state == "trade") return 0x4fc3f7;
			return 0xf0b429;
		}
		float ease(float p) { p = std::min(1.0f, std::max(0.0f, p)); return 1 - (1 - p) * (1 - p) * (1 - p); }
		Color withA(Color c, float a) { c.a *= a; return c; }
	}

	bool Settings::friendsAvailable() const { return !steamTool.empty(); }

	std::string Settings::friendsFile()
	{
		const char* pc = getenv("BANANA_PC");
		return std::string(pc && *pc ? pc : "/data/pc") + "/steam/friends.tsv";
	}

	bool Settings::discordInstalled() const
	{
		const char* d = getenv("BANANA_LEGCORD");
		return access((std::string(d && *d ? d : "/storage/legcord") + "/legcord").c_str(), X_OK) == 0;
	}

	std::string Settings::discordApp() const
	{
		const char* a = getenv("BANANA_DISCORD_APP");
		std::string f = a && *a ? a : "/usr/share/banana/apps/discord/Discord.app";
		return access(f.c_str(), F_OK) == 0 ? f : "";
	}

	// ---- the list (the window's data) ------------------------------------------------------------------------------

	void Settings::frBuild()
	{
		const int was = frSel >= 0 && frSel < (int)frRows.size() && frRows[frSel].kind == friends::FRIEND ? frRows[frSel].index : -1;
		const std::string wasId = was >= 0 && was < (int)frList.size() ? frList[was].id : "";
		const friends::Kind wasKind = frSel >= 0 && frSel < (int)frRows.size() ? frRows[frSel].kind : friends::DISCORD;
		const bool hadFriends = std::any_of(frRows.begin(), frRows.end(), [](const friends::Row& r) { return r.kind == friends::FRIEND; });
		// (Steam no longer taking the handheld's sign-in: the sign-in row again; a failed ask with no list: why)
		const bool failed = frLine.compare(0, 6, "failed") == 0, relogin = failed && frLine.find("log in again") != std::string::npos;
		frRows = friends::rows(frList, !discordApp().empty(), !steamUser.empty() && !relogin, frLoaded,
			failed ? lang::tr("Couldn't reach Steam. Check Wi-Fi; the window tries again every minute.") : "");
		// the same friend (or the same kind of row) picked as before the list changed
		int to = -1;
		for (int i = 0; i < (int)frRows.size() && to < 0; i++)
			if (wasId.empty() ? frRows[i].kind == wasKind : frRows[i].kind == friends::FRIEND && frList[frRows[i].index].id == wasId) to = i;
		// (no friends listed before: their first one now, else the sign-in when it is there)
		if (!hadFriends)
		{
			int signin = -1, first = -1;
			for (int i = 0; i < (int)frRows.size(); i++)
			{
				if (frRows[i].kind == friends::FRIEND && first < 0) first = i;
				if (frRows[i].kind == friends::SIGNIN) signin = i;
			}
			if (first >= 0) to = first;
			else if (signin >= 0 && wasKind != friends::SIGNIN) to = signin;
		}
		frSel = to >= 0 ? to : std::min(std::max(0, frSel), (int)frRows.size() - 1);
		if (frSel >= 0 && frSel < (int)frRows.size() && !friends::pickable(frRows[frSel]))
		{
			const int dn = friends::step(frRows, frSel, 1);
			frSel = dn != frSel ? dn : friends::step(frRows, frSel, -1);
		}
		frKeep();
	}

	void Settings::frKeep()
	{
		const int n = (int)frRows.size(), vis = std::max(1, frVis);
		if (frSel < frTop) frTop = frSel;
		if (frSel >= frTop + vis) frTop = frSel - vis + 1;
		// (a header right above the picked row shown with it)
		if (frSel == frTop && frTop > 0 && frRows[frTop - 1].kind == friends::HEADER) frTop--;
		frTop = std::max(0, std::min(frTop, std::max(0, n - vis)));
	}

	void Settings::frRefresh()
	{
		if (steamTool.empty() || steamUser.empty() || frJob.running()) return;
		frJob.start(quote(steamTool) + " friends 2>/dev/null", sync);
		frAskAt = -1;	// (the next ask a minute after this one's answer: set by pollFriends, which has the time)
	}

	bool Settings::pollFriends(double t)
	{
		if (!frWin) return false;
		bool changed = false;
		// signed in (or out) since the window opened: the rows again, and the list asked for
		if (steamUser != frUserWas)
		{
			frUserWas = steamUser;
			frBuild();
			frRefresh();
			changed = true;
		}
		std::string out;
		if (frJob.take(out))
		{
			const std::string was = frLine;
			frLine = trimS(out);
			if (log) log("friends: " + frLine);
			if ((was.compare(0, 6, "failed") == 0) != (frLine.compare(0, 6, "failed") == 0) || was.find("log in again") != frLine.find("log in again")) frBuild();
			changed = true;
		}
		long long mt = 0;
		std::vector<friends::Friend> fs = friends::load(friendsFile(), &mt);
		if (mt != frMtime || (mt == 0 && !frList.empty()))
		{
			frMtime = mt;
			frList = std::move(fs);
			frLoaded = mt > 0 || frLine.compare(0, 7, "friends") == 0 || frLine.compare(0, 6, "failed") == 0;
			frBuild();
			changed = true;
		}
		else if (!frLoaded && !frJob.running() && !frLine.empty()) { frLoaded = true; frBuild(); changed = true; }
		if (!frJob.running() && frAskAt < 0) frAskAt = t + FR_EVERY;
		else if (!frJob.running() && t >= frAskAt) frRefresh();
		return changed;
	}

	// ---- the window ------------------------------------------------------------------------------------------------

	void Settings::openFriendsWindow(double t)
	{
		if (frWin && frWinCloseAt < 0) return;
		const bool reopening = frWin;	// (asked for again while it was going: it comes back from where it was)
		frWin = true;
		frWinCloseAt = -1;
		if (!reopening) frWinAt = t;
		now = t;
		steamStatus();
		frTex.clear();
		frLine.clear();
		frUserWas = steamUser;
		frList = friends::load(friendsFile(), &frMtime);
		frLoaded = frMtime > 0;
		frRows.clear(); frSel = 0; frTop = 0;
		{
			float x, y, w, h;
			frWinRect(x, y, w, h);
			frVis = std::max(1, (int)std::floor((h - W_HEAD - W_FOOT) / W_PITCH));
		}
		frBuild();
		frKeep();
		frDown = false;
		frRefresh();
		if (log) log("friends: open, user=" + steamUser + " friends=" + std::to_string(frList.size()));
	}

	void Settings::closeFriendsWindow(double t)
	{
		if (!frWin || frWinCloseAt >= 0) return;
		if (steamQrShown()) steamCancel();	// (a sign-in under way from the window stops with it)
		frWinCloseAt = t;
		frDown = false;
		if (log) log("friends: close");
	}

	float Settings::frWinShown(double t) const
	{
		if (!frWin) return 0;
		if (frWinCloseAt >= 0) return 1 - ease((float)((t - frWinCloseAt) / FR_ANIM));
		return ease((float)((t - frWinAt) / FR_ANIM));
	}

	bool Settings::friendsWindowTick(double t)
	{
		if (!frWin) return false;
		now = t;
		if (frWinCloseAt >= 0 && t - frWinCloseAt >= FR_ANIM)
		{
			frWin = false;
			frTex.clear();
			return true;
		}
		bool changed = pollSteam();
		changed |= pollFriends(t);
		// (the fade: a frame each time round while it runs)
		const bool moving = frWinCloseAt >= 0 || t - frWinAt < FR_ANIM + 20;
		return changed || moving;
	}

	int Settings::friendsWindowWake(double t) const
	{
		if (!frWin) return -1;
		if (frWinCloseAt >= 0 || t - frWinAt < FR_ANIM + 20) return 16;	// (the fade's next frame)
		if (frJob.running() || frAskAt < 0 || steamPid > 0) return 250;
		return std::max(0, (int)(frAskAt - t) + 1);
	}

	std::string Settings::friendsState() const
	{
		if (!frWin) return "closed";
		std::string r = std::string(frWinCloseAt >= 0 ? "closing " : "") + "user=" + steamUser + " friends=" + std::to_string(frList.size()) +
			" online=" + std::to_string(friends::onlineCount(frList)) + " sel=" + std::to_string(frSel) + " top=" + std::to_string(frTop) +
			" rows=" + std::to_string(frRows.size()) + " shown=";
		for (int i = frTop; i < (int)frRows.size() && i < frTop + frVis; i++)
		{
			const friends::Row& x = frRows[i];
			r += x.kind == friends::DISCORD ? "[Discord]" : x.kind == friends::SIGNIN ? "[Sign in]" : x.kind == friends::FRIEND ? frList[x.index].name : "(" + x.text + ")";
			r += "|";
		}
		if (steamQrShown()) r += " qr";
		if (!frLine.empty()) r += " line=" + frLine;
		return r;
	}

	Settings::Result Settings::frActivate(double t)
	{
		if (frSel < 0 || frSel >= (int)frRows.size()) return NONE;
		const friends::Row& r = frRows[frSel];
		if (r.kind == friends::DISCORD)
		{
			// the Discord app from its shelf entry (run-discord fetches Legcord the first time, in a terminal that shows it)
			const std::string app = discordApp();
			if (app.empty()) return NONE;
			if (log) log("friends: open Discord");
			shelfLaunch = app;
			closeFriendsWindow(t);
			return CLOSED;
		}
		if (r.kind == friends::SIGNIN)
		{
			if (steamQrShown() || steamPid > 0) return NONE;	// (a sign-in under way)
			steamKind = 0; steamLine.clear();
			startSteamQr(true);
			if (log) log("friends: steam sign-in");
			return MOVED;
		}
		return NONE;	// (a friend: everything about them is on their row)
	}

	Settings::Result Settings::pressFriendsWindow(Key k, double t)
	{
		if (!frWin || frWinCloseAt >= 0) return NONE;
		now = t;
		const int n = (int)frRows.size(), vis = std::max(1, frVis);
		switch (k)
		{
		case Key::UP: case Key::DOWN:
		{
			const int to = friends::step(frRows, frSel, k == Key::UP ? -1 : 1);
			if (to == frSel) { if (k == Key::UP && frTop > 0) { frTop = 0; return MOVED; } return NONE; }
			frSel = to;
			frKeep();
			return MOVED;
		}
		case Key::L: case Key::R: case Key::LEFT: case Key::RIGHT:
		{
			if (n <= vis) return NONE;
			const int d = k == Key::L || k == Key::LEFT ? -vis : vis;
			int to = std::max(0, std::min(n - 1, frSel + d));
			if (!friends::pickable(frRows[to])) { const int a = friends::step(frRows, to, d > 0 ? 1 : -1); to = a != to ? a : friends::step(frRows, to, d > 0 ? -1 : 1); }
			if (to == frSel) return NONE;
			frSel = to;
			frTop = std::max(0, std::min(std::max(0, n - vis), frTop + d));
			frKeep();
			return MOVED;
		}
		case Key::A: return frActivate(t);
		case Key::X:
			if (steamUser.empty() || frJob.running()) return NONE;
			frRefresh();
			return MOVED;
		case Key::B: case Key::START: case Key::OTHER:
			if (steamQrShown()) { steamCancel(); return MOVED; }	// (the code up: B stops that sign-in first)
			closeFriendsWindow(t);
			return CLOSED;
		default: return NONE;
		}
	}

	// the panel's place in the settings' units (as it stands once open; the slide is drawn on top of this)
	void Settings::frWinRect(float& x, float& y, float& w, float& h) const
	{
		float ax, ay, aw, ah;
		rnds::screenArea(be, s, ax, ay, aw, ah);
		w = std::min(600.0f, aw - 80);
		h = std::min(420.0f, ah - 64);
		x = ax + (aw - w) / 2;
		y = ay + (ah - h) / 2 + 8;
	}

	// a touch on the top screen while the window is open (device px of the canvas): a drag scrolls the list, a tap picks
	// a row (on the picked one: opens it), a tap outside the panel closes the window. phase: 0 down, 1 move, 2 up
	Settings::Result Settings::touchFriendsWindow(int phase, float px, float py, double t)
	{
		if (!frWin || frWinCloseAt >= 0) return NONE;
		now = t;
		const float x = px / s, y = py / s;
		if (phase == 0) { frDown = true; frDownX = x; frDownY = y; frDownTop = frTop; frDragged = false; return NONE; }
		if (!frDown) return NONE;
		const int n = (int)frRows.size(), vis = std::max(1, frVis);
		if (phase == 1)
		{
			const float dy = frDownY - y;
			if (!frDragged && std::fabs(dy) < 12) return NONE;
			frDragged = true;
			const int to = std::max(0, std::min(std::max(0, n - vis), frDownTop + (int)std::lround(dy / W_PITCH)));
			if (to == frTop) return NONE;
			frTop = to;
			// (the picked row kept on screen: the nearest pickable one inside)
			if (frSel < frTop || frSel >= frTop + vis)
			{
				int r = frSel < frTop ? frTop : std::min(n - 1, frTop + vis - 1);
				if (!friends::pickable(frRows[r])) r = friends::step(frRows, r, frSel < frTop ? 1 : -1);
				frSel = r;
			}
			return MOVED;
		}
		frDown = false;
		if (frDragged) return NONE;
		float wx, wy, ww, wh;
		frWinRect(wx, wy, ww, wh);
		if (x < wx || x >= wx + ww || y < wy || y >= wy + wh) { closeFriendsWindow(t); return CLOSED; }
		const float ly = wy + W_HEAD;
		if (y < ly || y >= ly + vis * W_PITCH || steamQrShown()) return NONE;
		const int r = frTop + (int)((y - ly) / W_PITCH);
		if (r >= n || !friends::pickable(frRows[r])) return NONE;
		if (r == frSel) return frActivate(t);
		frSel = r;
		return MOVED;
	}

	// an avatar's texture (the steam tool's file, decoded once); null: none, or not readable
	rnds::TexPtr Settings::frAvatar(const std::string& file)
	{
		if (file.empty()) return nullptr;
		auto it = frTex.find(file);
		if (it != frTex.end()) return it->second;
		if (frTex.size() > 48) frTex.clear();	// (a long list scrolled through: only what is on screen kept)
		rnds::Bitmap b = rnds::decodeFile(file);
		rnds::TexPtr t = b.empty() ? nullptr : be->upload(b, true);
		frTex[file] = t;
		return t;
	}

	// a square badge: a letter on a colour (the platform's, or a friend's initial while there is no avatar)
	void Settings::frBadge(const std::string& letter, uint32_t rgb, float x, float y, float size, float a)
	{
		be->fill(std::round(X(x)), std::round(X(y)), std::round(X(size)), std::round(X(size)), Color::hex(rgb, a));
		AsNamed named(*this);
		const float fs = size * 0.5f;
		const float w = text(letter, true, fs, 0, 0, Color::hex(0xffffff), false, 0, true);
		text(letter, true, fs, x + (size - w) / 2, y + (size - fs) / 2 - fs * 0.12f, Color::hex(0xffffff, a));
	}

	void Settings::frPicture(const friends::Friend& f, float x, float y, float size, float a)
	{
		if (rnds::TexPtr t = frAvatar(f.avatar))
			be->draw(t, std::round(X(x)), std::round(X(y)), std::round(X(size)), std::round(X(size)), Color(1, 1, 1, (f.online() ? 1.0f : 0.6f) * a));
		else
		{
			// (the first letter of the name, a whole UTF-8 character)
			size_t len = 1;
			const unsigned char c0 = f.name.empty() ? 'x' : (unsigned char)f.name[0];
			if (c0 >= 0xf0) len = 4; else if (c0 >= 0xe0) len = 3; else if (c0 >= 0xc0) len = 2;
			std::string l = f.name.substr(0, len);
			if (l.size() == 1) l[0] = (char)toupper((unsigned char)l[0]);
			frBadge(l, f.online() ? 0x3d5a80 : 0x3a3a3a, x, y, size, a);
		}
		// the state's dot at the picture's corner
		const float d = std::max(9.0f, size * 0.28f);
		be->fill(std::round(X(x + size - d + 2)), std::round(X(y + size - d + 2)), std::round(X(d)), std::round(X(d)), Color::hex(0x000000, a));
		be->fill(std::round(X(x + size - d + 4)), std::round(X(y + size - d + 4)), std::round(X(d - 4)), std::round(X(d - 4)), Color::hex(dotOf(f), a));
	}

	// a row of the window: x, y its top left, w its width; on: the one picked
	void Settings::frWinRow(const SPal& p, const friends::Row& r, float x, float y, float w, bool on, float a)
	{
		const Color ink = withA(p.ink, a), sub = withA(p.muted, a), acc = withA(p.accent, a);
		if (r.kind == friends::HEADER)
		{
			text(r.text, true, 15, x + 12, y + W_ROW - 22, acc);
			be->fill(X(x + 12), X(y + W_ROW - 1), X(w - 24), std::max(1.0f, X(0.5f)), withA(p.line, a));
			return;
		}
		if (r.kind == friends::NOTE)
		{
			textFit(r.text, false, 15, x + 12, y + 15, w - 24, sub, false);
			return;
		}
		if (on)
		{
			be->fill(std::round(X(x)), std::round(X(y)), std::round(X(w)), std::round(X(W_ROW)), withA(p.accent, 0.16f * a));
			be->fill(std::round(X(x)), std::round(X(y)), std::round(X(3)), std::round(X(W_ROW)), acc);
		}
		const float bs = 36, by = y + (W_ROW - bs) / 2, tx = x + 14 + bs + 12, right = x + w - 14;
		if (r.kind == friends::DISCORD)
		{
			frBadge("D", 0x5865f2, x + 14, by, bs, a);
			text(lang::tr("Discord"), true, 17, tx, y + 5, ink);
			textFit(discordInstalled() ? lang::tr("Discord friends: open Discord") : lang::tr("Get the Discord app (Legcord) and open it"), false, 13, tx, y + 27, right - tx, sub, false);
			return;
		}
		if (r.kind == friends::SIGNIN)
		{
			frBadge("S", 0x1b2838, x + 14, by, bs, a);
			text(lang::tr("Sign in to Steam"), true, 17, tx, y + 5, ink);
			const bool refused = !steamUser.empty() && steamPid <= 0 && steamKind != 2;
			const std::string s = steamPid > 0 ? lang::tr("Signing in...") : steamKind == 2 && !steamLine.empty() ? steamLine
				: refused ? lang::tr("Steam no longer takes this handheld's sign-in: sign in again")
				: lang::tr("With the Steam app on your phone: nothing to type");
			textFit(s, false, 13, tx, y + 27, right - tx, steamKind == 2 && steamPid <= 0 ? acc : sub, false);
			return;
		}
		const friends::Friend& f = frList[r.index];
		frPicture(f, x + 14, by, bs, a);
		AsNamed named(*this);	// (a name and a game as Steam has them; the state's words were translated as made)
		const std::string plat = "Steam";
		const float pw = text(plat, false, 12, 0, 0, sub, false, 0, true);
		text(plat, false, 12, right - pw, y + 7, sub);
		textFit(f.name, true, 17, tx, y + 5, right - pw - 12 - tx, ink, on);
		textFit(friends::activity(f, nowSecs()), false, 13, tx, y + 27, right - tx, !f.game.empty() ? acc : sub, false);
	}

	// the Steam app's code inside the window (the sign-in started from it), the steps beside it
	void Settings::frWinQr(const SPal& p, float x, float y, float w, float h, float a)
	{
		const int N = (int)steamQrRows.size();
		const float card = std::min(h - 16, 220.0f), cx = x + 16, cy = y + (h - card) / 2;
		be->fill(std::round(X(cx)), std::round(X(cy)), std::round(X(card)), std::round(X(card)), Color::hex(0xf4f1e8, a));
		if (N > 0)
		{
			const int pad = std::max(4, (int)std::lround(X(10)));
			const int k = std::max(1, ((int)std::floor(X(card)) - 2 * pad) / N);
			const float ox = std::round(X(cx)) + (std::floor(X(card)) - k * N) / 2, oy = std::round(X(cy)) + (std::floor(X(card)) - k * N) / 2;
			for (int r = 0; r < N; r++)
				for (int c = 0; c < N;)
				{
					if (steamQrRows[r][c] != '1') { c++; continue; }
					int e = c;
					while (e < N && steamQrRows[r][e] == '1') e++;
					be->fill(ox + c * k, oy + r * k, (float)((e - c) * k), (float)k, Color::hex(0x000000, a));
					c = e;
				}
		}
		const float sx = cx + card + 20, sw = x + w - 16 - sx;
		if (N == 0) { wrapped(lang::tr("Asking Steam for a code..."), 16, sx, cy + 8, sw, 2, withA(p.muted, a)); return; }
		const char* steps[] = { "1. Open the Steam app on your phone", "2. Tap the shield (Steam Guard)", "3. Scan this code and approve" };
		for (int i = 0; i < 3; i++) wrapped(lang::tr(steps[i]), 16, sx, cy + 8 + i * 46, sw, 2, withA(p.ink, a));
		wrapped(lang::tr("The code changes by itself every half minute. B stops."), 14, sx, cy + 8 + 3 * 46 + 6, sw, 3, withA(p.muted, a));
	}

	void Settings::drawFriendsWindow(double t)
	{
		if (!frWin) return;
		const float a = frWinShown(t);
		if (a <= 0) return;
		SPal p = pal(light);
		float ax, ay, aw, ah;
		rnds::screenArea(be, s, ax, ay, aw, ah);
		// the menu dimmed behind it
		be->fill(std::round(X(ax)), std::round(X(ay)), std::round(X(aw)), std::round(X(ah)), Color::hex(0x000000, 0.6f * a));
		float x, y, w, h;
		frWinRect(x, y, w, h);
		y += (1 - a) * 18;	// (it rises into place as it fades in, and sinks as it goes)
		// the panel: a warm dark surface, a lit top line and a hairline round it (Thor OLED's material, flat)
		be->fill(std::round(X(x - 1)), std::round(X(y - 1)), std::round(X(w + 2)), std::round(X(h + 2)), Color::hex(0xffffff, 0.10f * a));
		be->fill(std::round(X(x)), std::round(X(y)), std::round(X(w)), std::round(X(h)), Color::hex(0x161410, a));
		be->fill(std::round(X(x)), std::round(X(y)), std::round(X(w)), std::max(1.0f, std::round(X(1))), Color::hex(0xffffff, 0.16f * a));
		frVis = std::max(1, (int)std::floor((h - W_HEAD - W_FOOT) / W_PITCH));
		const int n = (int)frRows.size();
		frTop = std::max(0, std::min(frTop, std::max(0, n - frVis)));
		{
		AsNamed named(*this);	// (each line below was translated as it was made, or is Steam's)
		text(lang::tr("Friends"), true, 24, x + 18, y + 16, withA(p.ink, a));
		const std::string right = frJob.running() ? lang::tr("Updating...") : !steamUser.empty() ? fill(lang::tr("{n} online"), "{n}", std::to_string(friends::onlineCount(frList))) : "";
		const float rw = text(right, false, 15, 0, 0, p.muted, false, 0, true);
		text(right, false, 15, x + w - 18 - rw, y + 22, withA(p.muted, a));
		be->fill(X(x + 12), X(y + W_HEAD - 6), X(w - 24), std::max(1.0f, X(0.5f)), withA(p.line, a));
		const float ly = y + W_HEAD;
		if (steamQrShown()) frWinQr(p, x, ly, w, frVis * W_PITCH, a);
		else
		{
			for (int r = frTop; r < n && r < frTop + frVis; r++) frWinRow(p, frRows[r], x + 8, ly + (r - frTop) * W_PITCH, w - 24, r == frSel, a);
			// where the rows are in the list: a thin bar at the right edge, when there are more than fit
			if (n > frVis)
			{
				const float th = frVis * W_PITCH - (W_PITCH - W_ROW);
				const float kh = std::max(14.0f, th * frVis / n), ky = ly + (th - kh) * frTop / std::max(1, n - frVis);
				be->fill(X(x + w - 10), X(ly), X(3), X(th), withA(p.line, a));
				be->fill(X(x + w - 10), X(ky), X(3), X(kh), withA(p.accent, a));
			}
		}
		// the foot: when the list is from, and the buttons
		std::string foot;
		const bool failed = frLine.compare(0, 6, "failed") == 0;
		if (frMtime > 0) foot = fill(failed ? lang::tr("Couldn't reach Steam: the list from {time}") : lang::tr("Updated {time}"), "{time}", clockOf(frMtime));
		const std::string keys = steamQrShown() ? lang::tr("B Stop") : lang::tr("A Open   X Refresh   B Close");
		const float kw = text(keys, false, 13, 0, 0, p.muted, false, 0, true);
		text(keys, false, 13, x + w - 18 - kw, y + h - 30, withA(p.muted, a));
		textFit(foot, false, 13, x + 18, y + h - 30, std::max(10.0f, w - 54 - kw), withA(failed ? p.accent : p.muted, a), false);
		}
	}
}
