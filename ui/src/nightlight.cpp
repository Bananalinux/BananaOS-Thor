#include "nightlight.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sys/stat.h>

namespace banana
{
	namespace
	{
		// "HH:MM" as minutes of the day; def when it isn't one
		int minutes(const std::string& s, int def)
		{
			int h = 0, m = 0;
			if (sscanf(s.c_str(), "%d:%d", &h, &m) != 2 || h < 0 || h > 23 || m < 0 || m > 59) return def;
			return h * 60 + m;
		}
		const int FADE = 10;	// minutes of fading at each end
	}

	bool NightLight::load(const std::string& conf)
	{
		struct stat st;
		const long long t = stat(conf.c_str(), &st) == 0 ? (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec + st.st_size : 0;
		if (t == seen) return false;
		seen = t;
		NightLight n;
		std::ifstream f(conf);
		std::string l;
		while (std::getline(f, l))
		{
			const size_t eq = l.find('=');
			if (l.empty() || l[0] == '#' || eq == std::string::npos) continue;
			auto trim = [](std::string s) { s.erase(0, s.find_first_not_of(" \t")); s.erase(s.find_last_not_of(" \t\r") + 1); return s; };
			const std::string k = trim(l.substr(0, eq)), v = trim(l.substr(eq + 1));
			if (k == "night_light") n.mode = v;
			else if (k == "night_from") n.from = v;
			else if (k == "night_to") n.to = v;
			else if (k == "night_warmth") n.warmth = v;
			else if (k == "night_screens") n.screens = v;
		}
		const bool changed = n.mode != mode || n.from != from || n.to != to || n.warmth != warmth || n.screens != screens;
		mode = n.mode; from = n.from; to = n.to; warmth = n.warmth; screens = n.screens;
		return changed;
	}

	float NightLight::strength(time_t t) const
	{
		if (mode == "on") return 1;
		if (mode != "clock") return 0;
		struct tm tm;
		localtime_r(&t, &tm);
		const int now = tm.tm_hour * 60 + tm.tm_min, a = minutes(from, 21 * 60), b = minutes(to, 7 * 60);
		const int len = (b - a + 1440) % 1440;	// (from 21:00 to 07:00 goes over midnight)
		if (len == 0) return 0;
		const int in = (now - a + 1440) % 1440;	// minutes since it came on
		if (in >= len) return 0;
		const int left = len - in;		// minutes until it goes off
		const int edge = std::min(in + 1, left);	// (the first minute already a step in)
		return std::min(1.0f, (float)edge / FADE);
	}

	NightTint NightLight::tint(int screen, time_t t) const
	{
		NightTint r;
		if ((screens == "top" && screen != 0) || (screens == "bottom" && screen != 1)) return r;
		const float k = strength(t);
		if (k <= 0) return r;
		// the warmth's green and blue at full strength (red stays): a candle's colour at most, the menu still readable
		const float g = warmth == "low" ? 0.92f : warmth == "high" ? 0.74f : 0.84f;
		const float b = warmth == "low" ? 0.78f : warmth == "high" ? 0.42f : 0.60f;
		r.g = (uint16_t)(256 - (int)((256 - 256 * g) * k + 0.5f));
		r.b = (uint16_t)(256 - (int)((256 - 256 * b) * k + 0.5f));
		return r;
	}

	void applyTint(const uint32_t* src, uint32_t* dst, int stride, int x0, int y0, int x1, int y1, NightTint t)
	{
		for (int y = y0; y < y1; y++)
		{
			const uint32_t* s = src + (size_t)y * stride;
			uint32_t* d = dst + (size_t)y * stride;
			for (int x = x0; x < x1; x++)
			{
				const uint32_t v = s[x];
				d[x] = (v & 0xff000000u) | (((v >> 16 & 255) * t.r >> 8) << 16) | (((v >> 8 & 255) * t.g >> 8) << 8) | ((v & 255) * t.b >> 8);
			}
		}
	}

	time_t nightNow()
	{
		if (const char* n = getenv("BANANA_NOW")) if (*n) return (time_t)atoll(n);
		return time(nullptr);
	}
}
