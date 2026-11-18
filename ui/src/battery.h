#pragma once
// The battery page's numbers (Settings > Sleep & power > Battery, the AYN Thor under ROCKNIX): `handheld battery`'s
// lines read into a Reading, and the time left worked out from a minute of them, so the page shows a steady number
// rather than each reading's. Header only: parsing and arithmetic, no files read here.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace banana
{
namespace battery
{
	// one answer of `handheld battery` (usr/libexec/banana/handheld): what it left out stays unset (-1, "")
	struct Reading
	{
		std::string status, health, charger;	// status: the kernel's (Charging, Discharging, Full, Not charging)
		int percent = -1, soh = -1, cycles = -1, limit = -1;
		bool havePower = false, limitWritable = false;
		long powerMw = 0;			// into the battery; out of it negative
		long tteS = -1;				// the kernel's own time to empty, seconds
		long energyMwh = -1;		// what is left in it
		std::vector<std::pair<int, std::string>> controllers;	// a paired controller's percent and name
		bool valid() const { return percent >= 0; }
		bool discharging() const { return status == "Discharging"; }
	};

	inline Reading parse(const std::string& text)
	{
		Reading r;
		size_t at = 0;
		while (at < text.size())
		{
			size_t nl = text.find('\n', at);
			std::string ln = text.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
			at = nl == std::string::npos ? text.size() : nl + 1;
			while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back();
			const size_t eq = ln.find('=');
			if (eq == std::string::npos || eq == 0) continue;
			const std::string k = ln.substr(0, eq), v = ln.substr(eq + 1);
			const long n = atol(v.c_str());
			if (k == "status") r.status = v;
			else if (k == "capacity") r.percent = (int)std::max(0L, std::min(100L, n));
			else if (k == "power_mw") { r.powerMw = n; r.havePower = true; }
			else if (k == "health") r.health = v;
			else if (k == "soh" && n > 0) r.soh = (int)n;
			else if (k == "cycles" && n > 0) r.cycles = (int)n;
			else if (k == "tte_s" && n > 0) r.tteS = n;
			else if (k == "energy_mwh" && n > 0) r.energyMwh = n;
			else if (k == "limit") r.limit = (int)n;
			else if (k == "limit_w") r.limitWritable = v == "1";
			else if (k == "charger") r.charger = v;
			else if (k == "controller")
			{
				const size_t sp = v.find(' ');
				r.controllers.push_back({ atoi(v.c_str()), sp == std::string::npos ? std::string() : v.substr(sp + 1) });
			}
		}
		return r;
	}

	// the last minute of readings while the battery empties (cleared when it stops emptying, or after a gap: the page
	// left and come back to later); the power shown is the last 10 s's mean, while charging too
	struct Estimator
	{
		static constexpr double WINDOW = 60000, SETTLE = 10000, RECENT = 10000, GAP = 15000;	// ms
		struct Sample { double t; long mw, tte, mwh; bool dis; };
		std::deque<Sample> w;

		void add(double t, const Reading& r)
		{
			if (!w.empty() && (t - w.back().t > GAP || w.back().dis != r.discharging())) w.clear();
			w.push_back({ t, r.havePower ? r.powerMw : 0, r.tteS, r.energyMwh, r.discharging() });
			while (t - w.front().t > WINDOW) w.pop_front();
		}
		void clear() { w.clear(); }
		// the power's mean over the last 10 s, in W (as a magnitude: the status says which way); < 0 none
		double watts() const
		{
			if (w.empty()) return -1;
			double s = 0; int n = 0;
			for (auto it = w.rbegin(); it != w.rend() && w.back().t - it->t <= RECENT; ++it) { s += std::labs(it->mw); n++; }
			return n ? s / n / 1000.0 : -1;
		}
		// seconds left: the kernel's estimate's mean over the window where every reading had one, else what is left
		// over the window's mean power; -1 not yet (under 10 s of readings), -2 not known (or not emptying)
		long secondsLeft() const
		{
			if (w.empty() || !w.back().dis) return -2;
			if (w.back().t - w.front().t < SETTLE) return -1;
			double tte = 0, mw = 0; bool allTte = true;
			for (auto& s : w) { allTte &= s.tte > 0; tte += s.tte; mw += std::labs(s.mw); }
			if (allTte) return (long)(tte / w.size() + 0.5);
			mw /= w.size();
			if (w.back().mwh > 0 && mw >= 1) return (long)(w.back().mwh / mw * 3600.0 + 0.5);
			return -2;
		}
	};

	// "About 2 h 15 min" (to 5 minutes over an hour, to the minute under it), "About 45 min"
	inline std::string duration(long s)
	{
		long m = (s + 30) / 60;
		if (m >= 60) m = (m + 2) / 5 * 5;
		char b[48];
		if (m < 60) snprintf(b, sizeof b, "About %ld min", std::max(1L, m));
		else if (m % 60 == 0) snprintf(b, sizeof b, "About %ld h", m / 60);
		else snprintf(b, sizeof b, "About %ld h %ld min", m / 60, m % 60);
		return b;
	}
}
}
