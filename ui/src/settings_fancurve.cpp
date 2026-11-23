// banana-ui: Settings > Sleep & power > Fan, lights & speed > Fan curve (the AYN Thor). Android's custom fan curve,
// with its safety said where it is set: five points (degrees -> fan %), moved with the pad or put where the bottom
// screen is tapped; the temperature the fan follows (the processor, the graphics, the hottest zone or their mean); the
// temperature and the fan's speed now (sysstat, once a second). The last point is always 100 %, at or under the
// ceiling, and from the ceiling the fan runs at full speed whatever the curve says: the page draws that as a band it
// won't let a point into. Kept as fan_curve and fan_ref in settings.conf, "fan = custom"; usr/libexec/banana/handheld
// does the work (its fan loop on BananaOS's own image, the same safety rules: system/tests/fan-curve-test.sh).
#include "settings.h"
#include "settings_draw.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	using rnds::Color;

	// handheld in the background, not waited for (ROCKNIX's fan service restarts)
	static void fanSpawn(const std::string& tool, const char* arg)
	{
		pid_t p = fork();
		if (p == 0)
		{
			if (fork() == 0) { setsid(); execl(tool.c_str(), tool.c_str(), "fan", arg, (char*)nullptr); _exit(127); }
			_exit(0);
		}
		if (p > 0) waitpid(p, nullptr, 0);
	}

	// the graph on the bottom screen: 30-90 degrees across, 0-100 % up
	static const float FG_X = 64, FG_Y = 74, FG_W = 536, FG_H = 300;
	static const int FG_T0 = 30, FG_T1 = 90, FAN_CEIL = 85;
	static const char* const FAN_REFS[] = { "mean", "cpu", "gpu", "hottest" };
	static const char* const FAN_REF_NAMES[] = { "Processor and graphics", "The processor", "The graphics", "The hottest part" };
	static const int FAN_DEF[5][2] = { { 45, 0 }, { 55, 25 }, { 65, 45 }, { 75, 70 }, { 85, 100 } };

	static float fgX(float t) { return FG_X + (t - FG_T0) * FG_W / (FG_T1 - FG_T0); }
	static float fgY(float p) { return FG_Y + FG_H - p * FG_H / 100; }

	// the points kept in order and safe: each at least a degree past the one before, the last 100 % at the ceiling or under
	void Settings::fanSafe()
	{
		for (int i = 0; i < 5; i++)
		{
			fanT[i] = std::max(FG_T0 + i, std::min(FAN_CEIL - (4 - i), fanT[i]));
			if (i > 0 && fanT[i] <= fanT[i - 1]) fanT[i] = fanT[i - 1] + 1;
			fanP[i] = std::max(0, std::min(100, fanP[i]));
		}
		fanP[4] = 100;
	}

	void Settings::openFanCurve()
	{
		mOpen = true;
		wizard = false;
		inGroups = false;
		armed = -1;
		message.clear();
		page = FANCURVE;
		fanSel = 0;
		fanStatAt = 0;
		fanStats.clear();
		for (int i = 0; i < 5; i++) { fanT[i] = FAN_DEF[i][0]; fanP[i] = FAN_DEF[i][1]; }
		// the kept curve, "t:p,t:p,...": five points, else the default
		const std::string conf = data + "/settings.conf";
		std::string c = getConfValue(conf, "fan_curve", "");
		std::vector<std::pair<int, int>> pts;
		std::stringstream ss(c);
		for (std::string w; std::getline(ss, w, ',');)
			if (size_t k = w.find(':'); k != std::string::npos) pts.push_back({ atoi(w.c_str()), atoi(w.c_str() + k + 1) });
		std::sort(pts.begin(), pts.end());
		if (pts.size() == 5) for (int i = 0; i < 5; i++) { fanT[i] = pts[i].first; fanP[i] = pts[i].second; }
		fanSafe();
		const std::string r = getConfValue(conf, "fan_ref", "mean");
		fanRef = 0;
		for (int i = 0; i < 4; i++) if (r == FAN_REFS[i]) fanRef = i;
		fanChanged = false;
	}

	std::string Settings::fanCurveText() const
	{
		std::string c;
		for (int i = 0; i < 5; i++) c += (i ? "," : "") + std::to_string(fanT[i]) + ":" + std::to_string(fanP[i]);
		return c;
	}

	std::string Settings::fanCurveState() const
	{
		if (page != FANCURVE || !mOpen) return "closed";
		return "curve=" + fanCurveText() + " sel=" + std::to_string(fanSel) + " ref=" + FAN_REFS[fanRef];
	}

	// leaving: the curve kept and the fan on it (handheld fan custom), only when something changed
	void Settings::fanCurveDone()
	{
		if (!fanChanged) return;
		const std::string conf = data + "/settings.conf";
		setConfValue(conf, "fan_curve", fanCurveText());
		setConfValue(conf, "fan_ref", FAN_REFS[fanRef]);
		setConfValue(conf, "fan", "custom");
		for (auto& it : items) if (it.key == "fan") load(it);
		const char* lx = getenv("BANANA_LIBEXEC");
		const char* hh = getenv("BANANA_HANDHELD");
		const std::string tool = hh && *hh ? hh : std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/handheld";
		fanSpawn(tool, "custom");
		fanChanged = false;
	}

	Settings::Result Settings::pressFanCurve(Key k)
	{
		auto changed = [&]() { fanSafe(); fanChanged = true; return MOVED; };
		switch (k)
		{
		case Key::LEFT: if (fanSel > 0) { fanSel--; return MOVED; } return NONE;
		case Key::RIGHT: if (fanSel < 4) { fanSel++; return MOVED; } return NONE;
		case Key::UP: if (fanSel == 4) return NONE; fanP[fanSel] = std::min(100, fanP[fanSel] / 5 * 5 + 5); return changed();
		case Key::DOWN: if (fanSel == 4) return NONE; fanP[fanSel] = std::max(0, (fanP[fanSel] + 4) / 5 * 5 - 5); return changed();
		case Key::L: fanT[fanSel]--; return changed();
		case Key::R: fanT[fanSel]++; return changed();
		case Key::X: fanRef = (fanRef + 1) % 4; fanChanged = true; return MOVED;
		case Key::Y: for (int i = 0; i < 5; i++) { fanT[i] = FAN_DEF[i][0]; fanP[i] = FAN_DEF[i][1]; } return changed();
		case Key::A: case Key::B: fanCurveDone(); page = LIST; message.clear(); return MOVED;
		case Key::START: fanCurveDone(); page = LIST; mOpen = false; return CLOSED;
		default: return NONE;
		}
	}

	// a tap: on a point picks it; elsewhere in the graph moves the picked point there; the chips below are X, Y and A
	Settings::Result Settings::touchFanCurve(float x, float y)
	{
		if (y >= 418 && y <= 466) return pressFanCurve(x < 220 ? Key::X : x < 420 ? Key::Y : Key::A);
		if (x < FG_X - 20 || x > FG_X + FG_W + 20 || y < FG_Y - 20 || y > FG_Y + FG_H + 20) return NONE;
		for (int i = 0; i < 5; i++)
			if (std::fabs(x - fgX((float)fanT[i])) <= 18 && std::fabs(y - fgY((float)fanP[i])) <= 18) { fanSel = i; return MOVED; }
		fanT[fanSel] = (int)std::lround(FG_T0 + (x - FG_X) * (FG_T1 - FG_T0) / FG_W);
		if (fanSel != 4) fanP[fanSel] = (int)std::lround((FG_Y + FG_H - y) * 100 / FG_H / 5) * 5;
		fanSafe();
		fanChanged = true;
		return MOVED;
	}

	// the temperature and the fan now: sysstat's lines once a second (BANANA_SYSSTAT: the tests' stand-in)
	bool Settings::fanPoll(double t)
	{
		if (page != FANCURVE || !mOpen) return false;
		if (fanStatAt > 0 && t - fanStatAt < 1000) return false;
		fanStatAt = t;
		const char* e = getenv("BANANA_SYSSTAT");
		const std::string tool = e && *e ? e : "/usr/libexec/banana/sysstat";
		std::map<std::string, std::string> got;
		if (FILE* f = popen(("'" + tool + "' 2>/dev/null").c_str(), "r"))
		{
			char ln[160];
			while (fgets(ln, sizeof ln, f))
			{
				std::string l = ln;
				while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
				const size_t eq = l.find('=');
				if (eq != std::string::npos && eq > 0) got[l.substr(0, eq)] = l.substr(eq + 1);
			}
			pclose(f);
		}
		const bool changed = got != fanStats;
		fanStats.swap(got);
		return changed;
	}
	int Settings::fanWake(double t) const { return page == FANCURVE && mOpen ? std::max(0, (int)(fanStatAt + 1000 - t) + 1) : -1; }

	void Settings::renderFanCurve()
	{
		SPal p = pal(light);
		auto stat = [&](const char* k) -> int { auto it = fanStats.find(k); return it == fanStats.end() || it->second.empty() ? -1 : atoi(it->second.c_str()); };
		const int cpu = stat("cpu_c"), gpu = stat("gpu_c"), pct = stat("fan_pct"), rpm = stat("fan_rpm");
		// the temperature the fan follows now (the mean is sysstat's two hottest zones' mean: near enough to show)
		int ref = -1;
		if (fanRef == 1) ref = cpu;
		else if (fanRef == 2) ref = gpu;
		else if (cpu >= 0 && gpu >= 0) ref = fanRef == 3 ? std::max(cpu, gpu) : (cpu + gpu) / 2;
		else ref = std::max(cpu, gpu);

		// ---- the top screen: what the fan does now, the point picked, the rules ----
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		text("Fan curve", true, 17, 50, 46, p.muted, true, 1.4f);
		char big[96];
		if (ref >= 0) snprintf(big, sizeof big, "%d \xc2\xb0" "C", ref); else snprintf(big, sizeof big, "--");
		text(big, true, 44, 50, 72, p.ink);
		std::string now = FAN_REF_NAMES[fanRef];
		if (pct >= 0) now += " \xc2\xb7 fan " + std::to_string(pct) + " %";
		if (rpm > 0) now += " (" + std::to_string(rpm) + " rpm)";
		text(fit(now, true, 22, 540), true, 22, 50, 134, p.accent);
		char pt[96];
		snprintf(pt, sizeof pt, "Point %d: %d \xc2\xb0" "C, fan %d %%", fanSel + 1, fanT[fanSel], fanP[fanSel]);
		text(pt, true, 22, 50, 186, p.ink);
		wrapped(fanSel == 4 ? "The last point is always 100 %. From 85 \xc2\xb0" "C the fan runs at full speed, whatever the curve says."
			: "Left and right pick a point; up and down its speed; L and R its temperature. Or tap the graph: a point picks it, "
			  "anywhere else moves it there. Below the first point the fan is off; from 85 \xc2\xb0" "C it is always at full speed.", 19, 50, 226, 540, 6, p.muted);
		be->endScreen();

		// ---- the bottom screen: the graph ----
		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		box("bubble", false, 18, 14, 604, 44);
		text("Follows: " + std::string(FAN_REF_NAMES[fanRef]), true, 20, 38, 24, p.ink);
		// the grid every 10 degrees and 25 %, the scale under it
		for (int t = FG_T0; t <= FG_T1; t += 10)
		{
			be->fill(X(fgX((float)t)), X(FG_Y), X(1), X(FG_H), p.line);
			char l[8]; snprintf(l, sizeof l, "%d", t);
			const float w = text(l, false, 14, 0, 0, p.muted, false, 0, true);
			text(l, false, 14, fgX((float)t) - w / 2, FG_Y + FG_H + 6, p.muted);
		}
		for (int q = 0; q <= 100; q += 25)
		{
			be->fill(X(FG_X), X(fgY((float)q)), X(FG_W), X(1), p.line);
			char l[8]; snprintf(l, sizeof l, "%d%%", q);
			const float w = text(l, false, 14, 0, 0, p.muted, false, 0, true);
			text(l, false, 14, FG_X - 8 - w, fgY((float)q) - 8, p.muted);
		}
		// the ceiling: full speed from there, no point past it
		be->fill(X(fgX((float)FAN_CEIL)), X(FG_Y), X(fgX((float)FG_T1) - fgX((float)FAN_CEIL)), X(FG_H), p.shade45);
		be->fill(X(fgX((float)FAN_CEIL) - 1), X(FG_Y), X(3), X(FG_H), p.accent);
		text("full from 85\xc2\xb0", false, 14, fgX((float)FAN_CEIL) - 100, FG_Y + 4, p.accent);
		// the curve: off up to the first point, straight lines between them, full from the last
		auto seg = [&](float t0, float p0, float t1, float p1, const Color& c)
		{
			const float x0 = fgX(t0), y0 = fgY(p0), x1 = fgX(t1), y1 = fgY(p1);
			const int n = std::max(1, (int)std::ceil(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0)) / 2));
			for (int i = 0; i <= n; i++)
			{
				const float x = x0 + (x1 - x0) * i / n, y = y0 + (y1 - y0) * i / n;
				be->fill(X(x - 1.5f), X(y - 1.5f), X(3), X(3), c);
			}
		};
		seg((float)FG_T0, 0, (float)fanT[0], 0, p.ink);
		for (int i = 0; i < 4; i++) seg((float)fanT[i], (float)fanP[i], (float)fanT[i + 1], (float)fanP[i + 1], p.ink);
		seg((float)fanT[4], 100, (float)FG_T1, 100, p.ink);
		// now: the temperature followed, and the fan's speed there
		if (ref >= FG_T0 && ref <= FG_T1)
		{
			be->fill(X(fgX((float)ref) - 1), X(FG_Y), X(2), X(FG_H), p.muted);
			if (pct >= 0) be->fill(X(fgX((float)ref) - 5), X(fgY((float)pct) - 5), X(10), X(10), p.muted);
		}
		// the points (the picked one larger, in the accent)
		for (int i = 0; i < 5; i++)
		{
			const bool on = i == fanSel;
			const float r = on ? 9 : 6;
			be->fill(X(fgX((float)fanT[i]) - r), X(fgY((float)fanP[i]) - r), X(2 * r), X(2 * r), on ? p.accent : p.ink);
		}
		const float a = faceWidth("X", "Follows"), b = faceWidth("Y", "Default"), c = faceWidth("A", "Done");
		face("X", "Follows", 18, a);
		face("Y", "Default", 320 - b / 2, b);
		face("A", "Done", 622 - c, c);
		be->endScreen();
	}
}
