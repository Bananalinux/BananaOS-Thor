#include "settings.h"
#include "settings_draw.h"
#include "lang.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

// banana-ui: three of the Banana UX system's components on the settings screen (docs/design/ENGINE-CHANGES.md):
// - E7, the choice list: a choice row's choices as a sheet of radio rows on the bottom screen, the one set marked, the
//   one picked described on the top screen (A sets it, B leaves it as it was; LEFT/RIGHT on the row still step in place)
// - E9 item 2, the toast: one line in a capsule over the foot of the top screen for what just happened (connected,
//   saved, a download finished, a failure with "X Details")
// - E9 item 3, the Wi-Fi password: masked, X shows it (renderKeyboard and pressKeyboard ask entrySecret)
namespace banana
{
	using rnds::Color;

	// ---- E7: the choice list ------------------------------------------------------------------------------------------
	bool Settings::choiceList(const Item& it) const
	{
		if (it.kind != Item::CHOICE || it.values.size() < 2 || it.names.size() != it.values.size()) return false;
		// (Language and Theme have lists of their own; a switch flips)
		if (it.key == "language" || it.key == "theme") return false;
		const bool toggle = it.values.size() == 2 && ((it.values[0] == "on" && it.values[1] == "off") || (it.values[0] == "off" && it.values[1] == "on"));
		return !toggle;
	}

	void Settings::openChoicePick(int row)
	{
		if (row < 0 || row >= (int)items.size() || !choiceList(items[row])) return;
		const Item& it = items[row];
		sel = row;
		armed = -1;
		choiceRow = row;
		choicePick = std::max(0, std::min((int)it.names.size() - 1, it.at));
		const int vis = listRows(), n = (int)it.names.size();
		choiceTop = std::max(0, std::min(choicePick - vis / 2, n - vis));
	}

	std::string Settings::choiceState() const
	{
		if (choicePick < 0 || choiceRow < 0 || choiceRow >= (int)items.size()) return "";
		const Item& it = items[choiceRow];
		auto name = [&](int i) { return i >= 0 && i < (int)it.names.size() ? it.names[i] : std::string("?"); };
		return " choices=" + it.key + ":" + name(choicePick) + "/" + name(it.at);
	}

	Settings::Result Settings::pressChoicePick(Key k)
	{
		if (choiceRow < 0 || choiceRow >= (int)items.size()) { choicePick = -1; return MOVED; }
		const Item& it = items[choiceRow];
		const int n = (int)it.names.size(), vis = listRows();
		switch (k)
		{
		case Key::UP: case Key::DOWN: case Key::L: case Key::R:
		{
			// (no wrap: the ends stay put, as the language list's)
			const int step = k == Key::UP ? -1 : k == Key::DOWN ? 1 : k == Key::L ? -vis : vis;
			const int to = std::max(0, std::min(n - 1, choicePick + step));
			if (to == choicePick) return NONE;
			choicePick = to;
			if (choicePick < choiceTop) choiceTop = choicePick;
			if (choicePick >= choiceTop + vis) choiceTop = choicePick - vis + 1;
			return MOVED;
		}
		case Key::A:
		{
			// the row set to it, as LEFT/RIGHT set it (its own checks: 4x asked first, a theme's colours...)
			const int took = choicePick, row = choiceRow;
			choicePick = -1;
			sel = row;
			if (took == items[row].at) return MOVED;
			const Result r = change(took - items[row].at);
			return r == NONE ? MOVED : r;
		}
		case Key::B: case Key::LEFT: choicePick = -1; return MOVED;	// (nothing changed)
		case Key::START: choicePick = -1; mOpen = false; return CLOSED;
		default: return NONE;
		}
	}

	Settings::Result Settings::touchChoicePick(float cx, float cy)
	{
		(void)cx;
		if (choiceRow < 0 || choiceRow >= (int)items.size()) { choicePick = -1; return MOVED; }
		const int n = (int)items[choiceRow].names.size(), vis = listRows();
		const Measures m = measures();
		// a swipe up or down: a page of choices
		if (std::fabs(cy - downY) > 40 && n > vis)
		{
			choiceTop = std::max(0, std::min(n - vis, choiceTop + (cy < downY ? vis : -vis)));
			choicePick = std::max(choiceTop, std::min(choicePick, choiceTop + vis - 1));
			return MOVED;
		}
		// a choice: one tap takes it (the chips, B Back and A OK: Settings::touch, by what was drawn)
		for (int r = 0; r < vis && choiceTop + r < n; r++)
		{
			const float ry = m.rowY + r * m.rowPitch;
			if (downY < ry || downY > ry + m.rowH) continue;
			choicePick = choiceTop + r;
			return pressChoicePick(Key::A);
		}
		return NONE;
	}

	// the top screen's card of the choices (the screen layout, beside the help: E4's preview of a choice): every choice,
	// the one picked raised with the accent's bar, the one set ticked
	void Settings::choiceBoard(const Item& it, int pick)
	{
		const int n = (int)it.names.size();
		struct Still { StageShift& s; float was; ~Still() { s.bodyDy = was; } } still{ shift, shift.bodyDy };	// (its place is the screen's)
		shift.bodyDy = 0;
		const float x = HELP_X + px(900), y0 = px(232), w = px(700), rowH = px(72), z = px(34);
		const int vis = std::min(n, 9);
		const int first = std::max(0, std::min(pick - vis / 2, n - vis));
		mpaint("card", x - px(28), y0 - px(28), w + px(56), vis * rowH + px(56));
		for (int i = first; i < first + vis; i++)
		{
			const float y = y0 + (i - first) * rowH, ty = y + (rowH - z * 1.22f) / 2;
			const bool on = i == pick, set = i == it.at;
			if (on)
			{
				mpaint("raised", x - px(12), y + px(2), w + px(24), rowH - px(4));
				mpaint("thumb", x - px(12), y + px(12), px(6), rowH - px(24));
			}
			const float gw = px(32);
			textWith(it.names[i], set ? IM : IR, set ? "|im" : "|ir", z, x + px(8), ty, on || set ? mcol("ink") : mcol("ink2"));
			if (set) glyph("check", 32, x + w - gw, y + (rowH - gw) / 2, mcol("ring"));
		}
	}

	// the sheet: on the top screen the row (its name, what it is for) and what the picked choice does; on the bottom the
	// choices as radio rows, the one set marked by the accent's bar (and a tick), B Back and A OK
	void Settings::renderChoicePick()
	{
		if (choiceRow < 0 || choiceRow >= (int)items.size() || !choiceList(items[choiceRow])) { choicePick = -1; renderPage(); return; }
		const Item& it = items[choiceRow];
		const int n = (int)it.names.size(), vis = listRows();
		choicePick = std::max(0, std::min(n - 1, choicePick));
		SPal p = pal(light);

		// ---- top: the row, and the picked choice's help ----
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon(it.icon, 50, HEAD_ICON_Y, 3);
		const bool crumbs = material() && lay();
		if (crumbs) { text("Settings", true, 17, 170, HEAD_SECTION_Y, p.muted, true, 1.4f); text(it.section, true, 22, 170, HEAD_VALUE_Y, p.muted); }
		else text(it.section, true, 17, 170, HEAD_SECTION_Y, p.muted, true, 1.4f);
		textFit(it.label, true, 30, 170, HEAD_LABEL_Y, 420, p.ink, true);
		if (!crumbs) textFit(it.names[choicePick], true, 22, 170, HEAD_VALUE_Y, 420, p.accent, true);
		const std::string help = helpOf(choiceRow);
		const std::string hint = choicePick < (int)it.hints.size() ? it.hints[choicePick] : "";
		if (crumbs) helpWide = px(772);	// (the board beside it)
		if (!hint.empty())
		{
			helpText(help, HELP_TOP, HINT_TOP - 12, p.muted);
			helpText(hint, HINT_TOP, HELP_BOTTOM, p.ink);
		}
		else helpText(help, HELP_TOP, HELP_BOTTOM, p.muted);
		helpWide = 0;
		if (crumbs) choiceBoard(it, choicePick);
		be->endScreen();

		// ---- bottom: the choices ----
		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		box("bubble", false, 18, 14, 604, 54);
		const std::string count = std::to_string(choicePick + 1) + " / " + std::to_string(n);
		const float cw = text(count, true, 17, 0, 0, p.muted, false, 0, true);
		text(count, true, 17, 602 - cw, 31, p.muted);
		textFit(it.label, true, 22, 38, 28, 602 - cw - 24 - 38, p.ink, false);
		const Measures m = measures();
		for (int r = 0; r < vis && choiceTop + r < n; r++)
		{
			const int v = choiceTop + r;
			const float y = m.rowY + r * m.rowPitch, h = m.rowH;
			const bool on = v == choicePick, set = v == it.at;
			box(on ? "pick" : "slot", on, 18, y, 604, h);
			hitAdd(18, y, 604, h, Key::NONE, false);
			if (material())
			{
				// a radio row: the ring, ticked for the one set (with the accent's bar), the choice's name
				const float g = px(32), gx = 18 + px(32), z = px(34), ty = y + (h - z * 1.2f) / 2;
				if (set) mpaint("thumb", 18 + px(10), y + px(20), px(6), h - px(40));
				glyph(set ? "check" : "ring", 32, gx, y + (h - g) / 2, set ? mcol("ring") : mcol("dim"));
				textFit(it.names[v], true, z / 0.92f, gx + g + px(24), ty, 602 - (gx + g + px(24)), p.ink, on);
				continue;
			}
			// (the classic looks: the accent's bar and the name in the accent for the one set)
			if (set) be->fill(std::round(X(26)), std::round(X(y + 12)), std::round(X(5)), std::round(X(h - 24)), on ? p.onPick : p.accent);
			textFit(it.names[v], true, 22, 42, y + (h - 22) / 2 - 2, 560, on ? p.onPick : set ? p.accent : p.ink, on);
		}
		const float bw = faceWidth("B", "Back");
		face("B", "Back", 18, bw);
		const float aw = faceWidth("A", "OK");
		face("A", "OK", 622 - aw, aw);
		be->endScreen();
	}

	// ---- E9 item 2: the toast -------------------------------------------------------------------------------------------
	static constexpr double SAY_IN = 160, SAY_OUT = 200;

	void Settings::say(Tone tone, const std::string& line, const std::string& details)
	{
		sayTone = tone;
		sayLine = line;
		sayMore = details;
		saySince = now;
		sayHold = 2400;
		sayDetails = false;
		static const char* const T[] = { "good", "warning", "critical" };
		if (log) log(std::string("toast: ") + T[tone] + ": " + line + (details.empty() ? "" : " (X Details: " + details + ")"));
	}

	float Settings::sayFade(double t, float* rise) const
	{
		if (rise) *rise = 0;
		const double d = t - saySince;
		if (sayLine.empty() || d < 0 || d >= SAY_IN + sayHold + SAY_OUT) return 0;
		// (E11: Reduced motion: shown and gone as cuts, over the same time)
		if (rnds::reducedMotion) return d < SAY_IN + sayHold ? 1 : 0;
		if (d < SAY_IN)
		{
			// (in: eased out, rising the last 16 dp)
			const float k = (float)(d / SAY_IN), e = 1 - (1 - k) * (1 - k);
			if (rise) *rise = 1 - e;
			return e;
		}
		if (d < SAY_IN + sayHold) return 1;
		return (float)(1 - (d - SAY_IN - sayHold) / SAY_OUT);
	}

	bool Settings::saying(double t) const { return sayFade(t) > 0; }

	std::string Settings::sayState() const
	{
		if (!saying(now)) return "none";
		static const char* const T[] = { "good", "warning", "critical" };
		return std::string(T[sayTone]) + "|" + sayLine + "|" + sayMore + (sayDetails ? "|details" : "");
	}

	// the capsule: centred over the foot of the top screen, s2 with a hairline, the tone's dot, the line, and "X Details"
	// when there is more to read
	void Settings::drawSay(double t)
	{
		float rise = 0;
		const float a = sayFade(t, &rise);
		if (a <= 0 || sayDetails) return;
		SPal p = pal(light);
		Color tc;
		static const char* const NAME[] = { "good", "warning", "critical" };
		static const uint32_t DARK[] = { 0x3dd68c, 0xffb020, 0xff6b6b }, LIGHT[] = { 0x0f7a4a, 0x9a5800, 0xc42b2b };
		if (!rnds::themeColor(NAME[sayTone], tc)) tc = Color::hex((light ? LIGHT : DARK)[sayTone]);
		struct Keep { StageShift& s; float dy, fa; ~Keep() { s.bodyDy = dy; s.fa = fa; } } keep{ shift, shift.bodyDy, shift.fa };
		shift.bodyDy = 0;	// (the screen's own place, not moved with the page's body)
		shift.fa = a;
		const bool m = material();
		const float h = px(96), z = m ? px(34) : 20, dot = px(16), pad = px(36), gap = px(20);
		const float lineW = std::min(px(1300), m ? textWith(sayLine, IR, "|ir", z, 0, 0, p.ink, false, 0, true) : text(sayLine, false, z, 0, 0, p.ink, false, 0, true));
		const bool more = !sayMore.empty();
		const float kw = more ? (m ? keycapWidth("X") : text("X", true, 18, 0, 0, p.ink, false, 0, true)) : 0;
		const float dw = more ? text("Details", true, m ? px(30) / 0.92f : 18, 0, 0, p.ink, false, 0, true) : 0;
		const float extra = more ? gap * 2 + kw + px(12) + dw : 0;
		const float w = pad + dot + gap + lineW + extra + pad, x = std::round(320 - w / 2);
		const float y = 480 - px(56) - h + px(16) * rise;
		if (m) mpaint("pill", x, y, w, h);
		else box("osd", false, x, y, w, h);
		const float dx = x + pad, dy = y + (h - dot) / 2;
		char hex[16];
		snprintf(hex, sizeof hex, "%02x%02x%02x", (int)std::lround(tc.r * 255), (int)std::lround(tc.g * 255), (int)std::lround(tc.b * 255));
		mpaint(std::string("cap#") + hex, dx, dy, dot, dot);
		const Color ink = m ? p.ink : Color::hex(0xf1ede2);	// (the classic looks' osd is dark in both)
		const float lx = dx + dot + gap;
		if (m) textWith(sayLine, IR, "|ir", z, lx, y + (h - z * 1.2f) / 2, ink);
		else textFit(sayLine, false, z, lx, y + (h - z) / 2 - 2, lineW, ink, false);
		if (!more) return;
		const float kx = lx + lineW + gap * 2;
		if (m) keycap("X", kx, y + (h - px(48)) / 2, 0);
		else text("X", true, 18, kx, y + (h - 18) / 2 - 2, p.accent);
		const float dz = m ? px(30) / 0.92f : 18;
		text("Details", true, dz, kx + kw + px(12), y + (h - dz * 1.18f) / 2, ink);
	}

	// X on a toast with details: the details on a page of their own (the line as its title), B or A back
	Settings::Result Settings::pressSayDetails(Key k)
	{
		switch (k)
		{
		case Key::A: case Key::B: case Key::X: sayDetails = false; saySince = -1e18; return MOVED;	// (the toast is read: gone)
		case Key::START: sayDetails = false; saySince = -1e18; mOpen = false; return CLOSED;
		default: return NONE;
		}
	}

	void Settings::renderSayDetails()
	{
		SPal p = pal(light);
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon("gear", 50, HEAD_ICON_Y, 3);
		text("Details", true, 17, 170, HEAD_SECTION_Y, p.muted, true, 1.4f);
		{
			AsNamed named(*this, false);
			textFit(sayLine, true, 30, 170, HEAD_LABEL_Y, 420, p.ink, true);
		}
		helpText(sayMore, HELP_TOP, HELP_BOTTOM, p.ink);
		be->endScreen();
		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		box("bubble", false, 18, 14, 604, 54);
		textFit(sayLine, true, 22, 38, 28, 564, p.ink, false);
		wrapped(sayMore, 20, 38, 96, 564, 12, p.ink);
		const float bw = faceWidth("B", "Back");
		face("B", "Back", 18, bw);
		be->endScreen();
	}

	// ---- E9 item 3: the Wi-Fi password, masked -------------------------------------------------------------------------
	bool Settings::entrySecret() const { return page == KEYBOARD && entry == ENTRY_WIFI; }
}
