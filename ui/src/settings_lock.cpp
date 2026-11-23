// The lock (the AYN Thor): a sequence of buttons, kept by usr/libexec/banana/lock as a salted hash on the card. Asked
// for when the menu starts (openLock(true): B and Start don't leave it); Settings > System > Lock sets, changes or
// removes it (the current one asked first). Up to 8 presses of the pad's buttons and directions; Start enters them.
#include "settings.h"
#include "settings_draw.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sys/wait.h>

namespace banana
{
	using rnds::Color;

	// the tool, told where the card's banana folder is (the menu's --data: the same on the handheld, a test's elsewhere)
	static std::string lockTool(const std::string& data)
	{
		const char* lx = getenv("BANANA_LIBEXEC");
		std::string q = "'";
		for (char c : data) { if (c == '\'') q += "'\\''"; else q += c; }
		return "BANANA_DATA=" + q + "' " + std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/lock";
	}

	// the tool with the sequence on its stdin; its exit status
	static int lockRun(const std::string& data, const std::string& verb, const std::string& seq)
	{
		FILE* p = popen((lockTool(data) + " " + verb + " >/dev/null 2>&1").c_str(), "w");
		if (!p) return -1;
		fprintf(p, "%s\n", seq.c_str());
		int st = pclose(p);
		return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
	}

	bool Settings::lockSet()
	{
		FILE* p = popen((lockTool(data) + " status 2>/dev/null").c_str(), "r");
		if (!p) return false;
		char b[16] = "";
		if (!fgets(b, sizeof b, p)) b[0] = 0;
		pclose(p);
		return std::string(b).compare(0, 2, "on") == 0;
	}

	void Settings::openLock(bool atStart)
	{
		lkSeq.clear(); lkFirst.clear(); lkMsg.clear();
		lkMode = atStart ? 0 : lockSet() ? 1 : 2;
		lkHeld = atStart;
		mOpen = true; wizard = false; inGroups = false; armed = -1;
		page = LOCK;
		if (log) log(std::string("lock open: ") + (lkMode == 0 ? "unlock" : lkMode == 1 ? "current" : "new"));
	}

	Settings::Result Settings::pressLock(Key k)
	{
		static const struct { Key k; const char* n; } NAMES[] = { { Key::A, "a" }, { Key::B, "b" }, { Key::X, "x" }, { Key::Y, "y" },
			{ Key::UP, "up" }, { Key::DOWN, "down" }, { Key::LEFT, "left" }, { Key::RIGHT, "right" }, { Key::L, "l" }, { Key::R, "r" } };
		if (k == Key::SELECT)
		{
			// (Select: start again; at the start of the menu it is the only way out of a wrong sequence, so it never leaves)
			if (lkSeq.empty() && lkMode == 4) { lkChild = false; page = LIST; mOpen = false; return CLOSED; }	// (Settings asked for: back to the menu)
			if (lkSeq.empty() && lkMode != 0) { page = LIST; return MOVED; }
			lkSeq.clear(); lkMsg.clear();
			return MOVED;
		}
		if (k == Key::START)
		{
			std::string s;
			for (auto& x : lkSeq) s += (s.empty() ? "" : " ") + x;
			lkSeq.clear();
			if (lkMode == 0 || lkMode == 1 || lkMode == 4)
			{
				// (after the third wrong one in a row, each try waits: 5 s, then twice as long, a minute at most; 4 presses
				// of 10 buttons are 10 000 sequences, which a child would otherwise go through in an afternoon)
				timespec ts;
				clock_gettime(CLOCK_MONOTONIC, &ts);
				const double t = ts.tv_sec + ts.tv_nsec / 1e9;
				if (t < lkWaitUntil)
				{
					if (log) log("lock: too soon");
					lkMsg = "Wait " + std::to_string((int)(lkWaitUntil - t) + 1) + " s, then try again.";
					return MOVED;
				}
				if (lockRun(data, "check", s) == 0)
				{
					lkWrong = 0; lkWaitUntil = 0;
					if (log) log("lock: right");
					if (lkMode == 0) { lkHeld = false; page = LIST; mOpen = false; return CLOSED; }
					if (lkMode == 4) { lkChild = false; lkPassed = true; page = lkBack; lkMsg.clear(); return MOVED; }	// (a child's handheld: Settings, now)
					lkMode = 2; lkMsg.clear();
					return MOVED;
				}
				if (log) log("lock: wrong");
				lkMsg = "That isn't it. Try again.";
				if (++lkWrong >= 3)
				{
					const int wait = std::min(60, 5 << std::min(4, lkWrong - 3));
					lkWaitUntil = t + wait;
					lkMsg = "That isn't it. Try again in " + std::to_string(wait) + " s.";
				}
				return MOVED;
			}
			if (lkMode == 2)
			{
				if (s.empty())
				{
					lockRun(data, "set", "");
					if (log) log("lock removed");
					toast("The lock is off", "The menu starts without asking.", 0x6ad07a, 1, 3000);
					page = LIST;
					return MOVED;
				}
				if (std::count(s.begin(), s.end(), ' ') < 3) { lkMsg = "At least 4 presses."; return MOVED; }
				lkFirst = s; lkMode = 3; lkMsg.clear();
				return MOVED;
			}
			if (s != lkFirst) { lkMode = 2; lkFirst.clear(); lkMsg = "The two weren't the same. Once more."; return MOVED; }
			const bool ok = lockRun(data, "set", s) == 0;
			if (log) log(ok ? "lock set" : "lock not set");
			toast(ok ? "The lock is on" : "The lock couldn't be saved", ok ? "Asked for when the menu starts." : "", ok ? 0x6ad07a : 0xffb340, 1, 3000);
			page = LIST;
			return MOVED;
		}
		for (auto& x : NAMES)
			if (x.k == k)
			{
				if (lkSeq.size() < 8) lkSeq.push_back(x.n);
				lkMsg.clear();
				return MOVED;
			}
		return NONE;
	}

	void Settings::renderLock()
	{
		SPal p = pal(light);
		static const char* TITLE[] = { "Locked", "The current lock", "A new lock", "The new lock again", "Settings are locked" };
		static const char* HELP[] = {
			"Press the lock's buttons, then Start.",
			"Press the lock's buttons, then Start, to change it.",
			"Press 4 to 8 buttons or directions, then Start. Start alone removes the lock.",
			"Press the same buttons again, then Start.",
			"A child's handheld: Settings ask for the lock. Press its buttons, then Start; Select goes back to the games." };
		be->beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		icon("gear", 50, 56, 3);
		text("Lock", true, 17, 170, 62, p.muted, true, 1.4f);
		text(TITLE[lkMode], true, 30, 170, 88, p.ink);
		wrapped(lkMsg.empty() ? HELP[lkMode] : lkMsg, 22, 50, 210, 540, 3, lkMsg.empty() ? p.muted : p.accent);
		wrapped("The lock guards the menu, not the card: any computer reads the card.", 18, 50, 340, 540, 2, p.muted);
		be->endScreen();

		be->beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		for (int i = 0; i < 8; i++)
		{
			const bool on = i < (int)lkSeq.size();
			box(on ? "pick" : "slot", on, 52 + i * 70, 200, 56, 56);
		}
		float sw = faceWidth("SELECT", lkMode != 0 && lkSeq.empty() ? "Back" : "Again");
		face("SELECT", lkMode != 0 && lkSeq.empty() ? "Back" : "Again", 18, sw);
		float aw = faceWidth("START", "Enter");
		face("START", "Enter", 622 - aw, aw);
		be->endScreen();
	}

	// a sleep since the last look: CLOCK_BOOTTIME goes on through a suspend, CLOCK_MONOTONIC doesn't, so their gap grows
	// by the time asleep (both routes: bananad's suspend on BananaOS's image, ROCKNIX's own). 20 s or more counts.
	// BANANA_SLEPT (a test): its value is added to the gap once
	bool Settings::slept()
	{
		static double gap0 = 0;
		static bool looked = false;	// (not gap0's sign: the two clocks can read a hair apart, the gap a little below 0)
		timespec b, m;
		clock_gettime(CLOCK_BOOTTIME, &b);
		clock_gettime(CLOCK_MONOTONIC, &m);
		double gap = (b.tv_sec - m.tv_sec) + (b.tv_nsec - m.tv_nsec) / 1e9;
		static bool faked = false;
		if (const char* f = getenv("BANANA_SLEPT")) if (!faked && looked) { faked = true; gap += atof(f); }
		if (!looked) { looked = true; gap0 = gap; return false; }
		const bool was = gap - gap0 >= 20;
		gap0 = gap;
		return was;
	}

	bool Settings::lockAfterWake(bool woke)
	{
		if (woke && lkSkipWoke) woke = false;	// (that sleep's lock was asked over the game already)
		lkSkipWoke = false;
		const bool s = slept();
		if (!(woke || s) || lkHeld || !lockSet()) return false;
		openLock(true);
		if (log) log("lock: asked after a sleep");
		return true;
	}

	// a child's handheld (settings.conf child = on, with a lock set): Settings' list asks for the lock first; Select
	// goes back to the games. Called at the end of open()
	void Settings::childGate()
	{
		lkChild = false;
		if (getConfValue(data + "/settings.conf", "child", "off") != "on" || !lockSet()) return;
		lkSeq.clear(); lkFirst.clear(); lkMsg.clear();
		lkMode = 4;
		lkChild = true;
		lkBack = page == LOCK ? LIST : page;	// (the page asked for, opened after the lock)
		page = LOCK;
		if (log) log("lock: Settings asked for on a child's handheld");
	}

	// any way Settings opens (the list, Files' and Bshare's tiles, a page named by the launch file) on a child's
	// handheld asks for the lock once per opening; the quick menu is the child's (brightness, volume, the game's
	// options). The setting is looked at once every 2 s at most
	void Settings::childCheck()
	{
		if (!lkSeen) { lkSeen = true; lkPassed = false; }
		if (lkChild || lkPassed || lkHeld || page == QUICK || page == LOCK) return;
		timespec ts;
		clock_gettime(CLOCK_MONOTONIC, &ts);
		const double t = ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
		if (t - lkChildLooked >= 2000)
		{
			lkChildLooked = t;
			lkChildOn = getConfValue(data + "/settings.conf", "child", "off") == "on" && lockSet();
		}
		if (lkChildOn) childGate();
	}

	// a sleep while a game ran (the game-wait loops look every pass): with a lock set, it is asked at once, and the
	// caller holds the game under the menu (homeMenu) until it is answered; bananad's wake signal, still waiting in
	// the menu's pipe, isn't taken for another sleep afterwards
	bool Settings::gameLockDue() { return gameSleepAction(false) != 0; }

	// what a game-wait loop does after a sleep with a lock set: 1 hold the game under the menu (homeMenu), which shows
	// the lock; 2 end the game, when it has the screens on a virtual terminal of its own (BananaDS's): the menu can't
	// draw there, and Home leaves such a game to itself (main.cpp's homeWait), so the lock can't be shown over it; a
	// game left running, or only frozen with nothing on the screens, would be played by whoever woke the handheld, or
	// hang it. Ended (SIGTERM, its saves written) it gives the screens back, and the lock asked here is the first thing
	// the menu shows. 0: nothing (no sleep, no lock, or the lock already asked)
	int Settings::gameSleepAction(bool otherVt)
	{
		if (!slept() || lkHeld || !lockSet()) return 0;
		openLock(true);
		lkSkipWoke = true;
		if (log) log(otherVt ? "lock: asked after a sleep during a game on its own VT: the game ends" : "lock: asked after a sleep during a game");
		return otherVt ? 2 : 1;
	}
}
