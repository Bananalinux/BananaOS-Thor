// Notices (docs/THOR-VS-ANDROID.md D1): short messages any tool posts with usr/libexec/banana/notify, one file each in
// $BANANA_RUN/notices. The menu takes them once a second (Center::check), keeps them in banana/notices.log on the card
// (the newest last, 100 at most) and shows each for 4 s on the top screen, one after the other; with "Do not disturb"
// (settings.conf notices_dnd = on) they go into the list only. While a game plays the menu doesn't look, so they wait
// in the folder and come when the menu is back.
#pragma once
#include <deque>
#include <string>
#include <vector>

namespace notices
{
	struct Notice { long long time = 0; std::string icon, title, text; bool game = false; };

	std::string spoolDir();									// $BANANA_RUN/notices
	std::vector<Notice> take(bool onlyGame = false);		// the posted ones, oldest first, removed from the folder (onlyGame: --game's alone, the rest left)
	void append(const std::string& data, const std::vector<Notice>& n);	// into banana/notices.log, 100 kept
	std::vector<Notice> list(const std::string& data);		// the list, newest first
	void clear(const std::string& data);

	// the menu's side: what is on the top screen now
	struct Center
	{
		Notice cur;
		std::deque<Notice> queue;
		double until = 0, lookedAt = -1e9;
		bool showing(double now) const { return until > now; }
		bool hide(double now) { bool was = showing(now); until = 0; queue.clear(); return was; }
		// once a second at most: the new ones taken, kept, and the next shown; true when one came into view. held: the
		// ones that came, not shown (Do not disturb), for the log
		bool check(const std::string& data, double now, std::vector<Notice>* came = nullptr);
		int pending() const { return (int)queue.size(); }
	};
}
