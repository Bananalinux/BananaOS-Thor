#include "nightlight.h"
#include <algorithm>
#include <cmath>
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
			else if (k == "color_filter") n.filter = v;
			else if (k == "oled_shift") n.shift = v;
		}
		const bool changed = n.mode != mode || n.from != from || n.to != to || n.warmth != warmth || n.screens != screens || n.filter != filter || n.shift != shift;
		mode = n.mode; from = n.from; to = n.to; warmth = n.warmth; screens = n.screens; filter = n.filter; shift = n.shift;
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

	NightTint NightLight::filterOf(const std::string& name)
	{
		NightTint r;
		// (in the picture's own sRGB values, not linear light: an approximation, cheap enough for every frame)
		static const float L[3] = { 0.299f, 0.587f, 0.114f };	// (luma)
		float m[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
		if (name == "grey") for (int i = 0; i < 9; i++) m[i] = L[i % 3];
		else if (name == "vivid") { const float s = 1.3f; for (int i = 0; i < 9; i++) m[i] = (1 - s) * L[i % 3] + (i % 4 == 0 ? s : 0); }
		else if (name == "protan" || name == "deutan" || name == "tritan")
		{
			// daltonising: what the eye misses (the picture less its simulation, Machado, Oliveira & Fernandes 2009 at
			// full severity) moved into the channels it still tells apart (Fidaner et al.'s shift): M = I + D (I - S)
			static const float P[9] = { 0.152286f, 1.052583f, -0.204868f, 0.114503f, 0.786281f, 0.099216f, -0.003882f, -0.048116f, 1.051998f };
			static const float De[9] = { 0.367322f, 0.860646f, -0.227968f, 0.280085f, 0.672501f, 0.047413f, -0.011820f, 0.042940f, 0.968881f };
			static const float T[9] = { 1.255528f, -0.076749f, -0.178779f, -0.078411f, 0.930809f, 0.147602f, 0.004733f, 0.691367f, 0.303900f };
			static const float D[9] = { 0, 0, 0, 0.7f, 1, 0, 0.7f, 0, 1 };
			const float* S = name == "protan" ? P : name == "deutan" ? De : T;
			float e[9];
			for (int i = 0; i < 9; i++) e[i] = (i % 4 == 0 ? 1.0f : 0.0f) - S[i];
			for (int i = 0; i < 3; i++)
				for (int j = 0; j < 3; j++)
				{
					float v = 0;
					for (int k = 0; k < 3; k++) v += D[i * 3 + k] * e[k * 3 + j];
					m[i * 3 + j] = (i == j ? 1.0f : 0.0f) + v;
				}
		}
		else return r;
		r.mat = true;
		for (int i = 0; i < 9; i++) r.m[i] = (int16_t)std::lround(m[i] * 256);
		return r;
	}

	NightTint NightLight::tint(int screen, time_t t) const
	{
		NightTint r = filterOf(filter);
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
		if (t.mat)
		{
			// the filter's matrix, then the warmth, each channel kept in 0..255
			const int k[3] = { t.r, t.g, t.b };
			for (int y = y0; y < y1; y++)
			{
				const uint32_t* s = src + (size_t)y * stride;
				uint32_t* d = dst + (size_t)y * stride;
				for (int x = x0; x < x1; x++)
				{
					const uint32_t v = s[x];
					const int c[3] = { (int)(v >> 16 & 255), (int)(v >> 8 & 255), (int)(v & 255) };
					uint32_t o = v & 0xff000000u;
					for (int i = 0; i < 3; i++)
					{
						int w = (t.m[i * 3] * c[0] + t.m[i * 3 + 1] * c[1] + t.m[i * 3 + 2] * c[2]) >> 8;
						w = w < 0 ? 0 : w > 255 ? 255 : w;
						o |= (uint32_t)(w * k[i] >> 8) << (16 - 8 * i);
					}
					d[x] = o;
				}
			}
			return;
		}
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

	void NightLight::shiftAt(time_t t, int& dx, int& dy) const
	{
		dx = dy = 0;
		if (shift != "on") return;
		static const int X[4] = { 0, 1, 1, 0 }, Y[4] = { 0, 0, 1, 1 };
		const int k = (int)((t / 180) % 4);
		dx = X[k]; dy = Y[k];
	}

	void shiftTint(const uint32_t* src, uint32_t* dst, int w, int h, int x0, int y0, int x1, int y1, int dx, int dy, NightTint t,
		int& ox0, int& oy0, int& ox1, int& oy1)
	{
		ox0 = std::max(0, x0 + dx); oy0 = std::max(0, y0 + dy);
		ox1 = std::min(w, x1 + dx); oy1 = std::min(h, y1 + dy);
		if (x0 <= 0 && y0 <= 0 && x1 >= w && y1 >= h)
		{
			// the whole screen: the uncovered strips black, and they count as changed
			for (int y = 0; y < dy && y < h; y++) std::fill(dst + (size_t)y * w, dst + (size_t)(y + 1) * w, 0xff000000u);
			for (int y = 0; y < h; y++) for (int x = 0; x < dx && x < w; x++) dst[(size_t)y * w + x] = 0xff000000u;
			ox0 = 0; oy0 = 0; ox1 = w; oy1 = h;
		}
		if (ox0 >= ox1 || oy0 >= oy1) return;
		if (t.none())
		{
			for (int y = std::max(oy0, dy); y < oy1; y++)
				std::copy(src + (size_t)(y - dy) * w + std::max(ox0, dx) - dx, src + (size_t)(y - dy) * w + ox1 - dx, dst + (size_t)y * w + std::max(ox0, dx));
			return;
		}
		// (tinted row by row at its new place: applyTint on a one-row window with the source offset)
		for (int y = std::max(oy0, dy); y < oy1; y++)
			applyTint(src + (size_t)(y - dy) * w - dx, dst + (size_t)y * w, 0, std::max(ox0, dx), 0, ox1, 1, t);
	}

	void ctmOf(const NightTint& t, uint64_t out[9])
	{
		const int k[3] = { t.r, t.g, t.b };
		for (int i = 0; i < 9; i++)
		{
			const double v = (double)k[i / 3] / 256.0 * (double)t.m[i] / 256.0;
			const uint64_t mag = (uint64_t)std::llround(std::fabs(v) * 4294967296.0);
			out[i] = mag | (v < 0 ? 1ULL << 63 : 0);
		}
	}

	time_t nightNow()
	{
		if (const char* n = getenv("BANANA_NOW")) if (*n) return (time_t)atoll(n);
		return time(nullptr);
	}
}
