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
	// a screen's tint: each channel's multiplier in 256ths (256 256 256: none)
	struct NightTint
	{
		uint16_t r = 256, g = 256, b = 256;
		bool none() const { return r == 256 && g == 256 && b == 256; }
		bool operator==(const NightTint& o) const { return r == o.r && g == o.g && b == o.b; }
		bool operator!=(const NightTint& o) const { return !(*this == o); }
	};

	struct NightLight
	{
		// settings.conf's night_light (off, on, clock), night_from / night_to ("HH:MM"), night_warmth (low, medium,
		// high), night_screens (both, top, bottom)
		std::string mode = "off", from = "21:00", to = "07:00", warmth = "medium", screens = "both";
		// read again when the file changed (its time); true when it did
		bool load(const std::string& conf);
		// how far on at local time t: 0 off, 1 fully, between while it fades (whole minutes: one step a minute)
		float strength(time_t t) const;
		// screen s's tint at t
		NightTint tint(int screen, time_t t) const;
	private:
		long long seen = -1;
	};

	// the rectangle [x0, x1) x [y0, y1) of src (rows of stride words, 0xXXRRGGBB) tinted into the same place of dst
	void applyTint(const uint32_t* src, uint32_t* dst, int stride, int x0, int y0, int x1, int y1, NightTint t);

	// the time Night light goes by: BANANA_NOW's (the tests' fixed clock), else now
	time_t nightNow();
}
