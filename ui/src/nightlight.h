#pragma once
// banana-ui: Night light (Settings > Display & sound > Night light). The menu's picture made warmer as it goes to the
// panels: a per-channel multiply in Display::present's copy (kms.cpp), so it works on KMS and under sway alike and
// costs nothing while it is off (no pass at all). Off, on, or by the clock (from, to), fading in and out over ten
// minutes at the ends; each screen can be left out.
#include <cstdint>
#include <ctime>
#include <string>

namespace banana
{
	// a screen's tint: each channel's multiplier in 256ths (256 256 256: none), after a colour filter's 3x3 matrix
	// (mat: one is set; m in 256ths, rows red, green, blue out)
	struct NightTint
	{
		uint16_t r = 256, g = 256, b = 256;
		bool mat = false;
		int16_t m[9] = { 256, 0, 0, 0, 256, 0, 0, 0, 256 };
		bool none() const { return r == 256 && g == 256 && b == 256 && !mat; }
		bool operator==(const NightTint& o) const
		{
			if (r != o.r || g != o.g || b != o.b || mat != o.mat) return false;
			for (int i = 0; i < 9; i++) if (m[i] != o.m[i]) return false;
			return true;
		}
		bool operator!=(const NightTint& o) const { return !(*this == o); }
	};

	struct NightLight
	{
		// settings.conf's night_light (off, on, clock), night_from / night_to ("HH:MM"), night_warmth (low, medium,
		// high), night_screens (both, top, bottom)
		std::string mode = "off", from = "21:00", to = "07:00", warmth = "medium", screens = "both";
		// and the colour filter of Display & sound > Colour filter (color_filter: off, grey, protan, deutan, tritan,
		// vivid), on both screens whatever the time
		std::string filter = "off";
		// OLED care (oled_shift: on, off): the whole picture a pixel off its place, moving round four places, one every
		// three minutes, so the status bar's still edges don't stay on the same pixels
		std::string shift = "off";
		void shiftAt(time_t t, int& dx, int& dy) const;
		// read again when the file changed (its time); true when it did
		bool load(const std::string& conf);
		// how far on at local time t: 0 off, 1 fully, between while it fades (whole minutes: one step a minute)
		float strength(time_t t) const;
		// screen s's tint at t (with the colour filter)
		NightTint tint(int screen, time_t t) const;
		// a colour filter's matrix (none for off or one this doesn't know)
		static NightTint filterOf(const std::string& name);
	private:
		long long seen = -1;
	};

	// the rectangle [x0, x1) x [y0, y1) of src (rows of stride words, 0xXXRRGGBB) tinted into the same place of dst
	void applyTint(const uint32_t* src, uint32_t* dst, int stride, int x0, int y0, int x1, int y1, NightTint t);

	// the same, the picture moved by (dx, dy) (0 or 1) as it is copied: the rectangle d of src lands at d + (dx, dy)
	// in dst, clipped, and that is what returns (the place that changed); a whole-screen d also blacks the strips
	// the move uncovers
	void shiftTint(const uint32_t* src, uint32_t* dst, int w, int h, int x0, int y0, int x1, int y1, int dx, int dy, NightTint t,
		int& ox0, int& oy0, int& ox1, int& oy1);

	// the tint as a display's colour matrix (DRM's CTM: S31.32 sign-magnitude, rows red, green, blue out): the
	// warmth times the filter's matrix
	void ctmOf(const NightTint& t, uint64_t out[9]);

	// the time Night light goes by: BANANA_NOW's (the tests' fixed clock), else now
	time_t nightNow();
}
