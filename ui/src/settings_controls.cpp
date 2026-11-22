// banana-ui: Settings > System > Controls, the controller test (docs/THOR-VS-ANDROID.md, C1). Both sticks as dots in
// their circles, the triggers' travel as bars, every button lit while it is held, and a finger on either touchscreen
// as a dot on that screen. All of it raw, as the kernel sends it (input.h's PadView): what a game sees, not what the
// menu makes of it. Every button is being tested, so none of them leaves the page by itself: B three times in a row
// does. The calibration that would follow this page (centre, range and dead zone written to the device) isn't here yet.
#include "settings.h"
#include "settings_draw.h"
#include "input.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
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

	void Settings::openControls()
	{
		mOpen = true;
		wizard = false;
		inGroups = false;
		armed = -1;
		message.clear();
		page = CONTROLS;
		ctlBack = 0;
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
		// (every button lights; only B three times running leaves)
		if (k != Key::B) { ctlBack = 0; return MOVED; }
		if (++ctlBack < 3) return MOVED;
		closeControls();
		return MOVED;
	}

	bool Settings::controlsPoll()
	{
		if (page != CONTROLS || inputPad().serial == ctlSerial) return false;
		ctlSerial = inputPad().serial;
		return true;
	}

	std::string Settings::controlsState() const
	{
		const PadView& v = inputPad();
		std::string r = page == CONTROLS ? "open" : "closed";
		char b[64];
		for (int a = 0; a < PadView::AXES; a++) if (v.has[a]) { snprintf(b, sizeof b, " a%d=%d", a, v.axis[a]); r += b; }
		for (auto& c : CTL_KEYS) if (v.key[c.code] || (c.alt && v.key[c.alt])) r += std::string(" ") + c.name;
		for (int s = 0; s < 2; s++) if (v.touch[s].down) { snprintf(b, sizeof b, " touch%d", s); r += b; }
		return r + " back=" + std::to_string(ctlBack);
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
		wrapped("Move the sticks, pull the triggers and press every button: each lights up as the pad reports it, the "
			"numbers are what games get. Touch either screen to see the finger. Press B three times in a row to go back.",
			20, 50, 196, 540, 7, p.muted);
		if (ctlBack > 0) text(ctlBack == 1 ? "B twice more to go back" : "B once more to go back", true, 20, 50, 400, p.accent);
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
