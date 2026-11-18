// banana-ui: RetroAchievements while browsing (the AYN Thor's top screen: the selected game's achievements). A game
// file is identified the way RetroAchievements' own client does it (rcheevos' hash: the whole file's MD5 for Game Boy /
// Color / Advance, NES without its header, SNES without a copier header, the DS's header + ARM9 + ARM7 + icon), looked
// up in the console's list of hashes (API_GetGameList, kept a week), and the account's progress in that game read from
// the web API (API_GetGameInfoAndUserProgress, with the account's Web API key: accounts.conf's ra_user / ra_webkey).
// Never a game session: nothing is reported as played. Everything on one worker thread, newest request first; the
// answers and the badges kept under <data>/ra/. Without a web key, nothing is asked and nothing shown.
#pragma once
#include <string>
#include <map>
#include <utility>
#include <vector>

namespace banana
{
	struct RaGame
	{
		enum State { NONE, WORKING, NO_SET, OK } state = NONE;	// NO_SET: no achievements for this file (or unknown)
		int gameId = 0;
		bool offline = false;				// NO_SET because the server couldn't be asked and nothing was kept
		int total = 0, earned = 0;			// achievements
		int points = 0, pointsEarned = 0;
		struct Badge { std::string path; bool earned = false; std::string title; };
		std::vector<Badge> badges;			// the earned (newest first), then the locked (in the set's order)
	};

	// a game's whole list (the Achievements page), from the server's answer as the menu keeps it
	struct RaItem
	{
		std::string badge, title, desc, date;	// date: when it was unlocked, the server's "YYYY-MM-DD hh:mm:ss" ("" locked)
		int order = 0, points = 0;
		bool earned = false, hardcore = false;
	};
	struct RaList
	{
		RaGame::State state = RaGame::NONE;
		bool offline = false;				// (as RaGame's)
		int gameId = 0;
		std::string title;
		std::vector<RaItem> items;			// the unlocked, newest first; then the locked, in the set's order
		int earned = 0, points = 0, pointsEarned = 0;
		long long savedAt = 0;				// when that answer was kept (the cache file's time), 0 unknown
	};

	namespace ra
	{
		// <data> (accounts.conf there; the cache in <data>/ra); call again after the account changes
		void configure(const std::string& dataDir);
		bool enabled();
		// the game at `path` (a system's id: "gba", "nds", ...): what is known now; asks the worker for the rest
		RaGame lookup(const std::string& path, const std::string& systemId);
		// something new arrived since the last call (the menu draws again)
		bool changed();
		// a count that goes up with everything that arrives (a game's answer, a badge): for a reader besides the menu's
		// changed() (the Achievements page)
		unsigned generation();
		// the game's whole list as the menu keeps it (no network here: lookup's worker asks the server, this reads its
		// answer from <data>/ra); state WORKING until the worker has the game
		RaList list(const std::string& path, const std::string& systemId);
		// the server's answer (API_GetGameInfoAndUserProgress) as a list, in RaList's order; no items for no answer
		RaList parseList(const std::string& json);
		// a badge's picture on the card ("" when it isn't there yet: then it is fetched, newest asked first, on a thread
		// of its own, and generation() goes up when it lands; coming: whether it is still on its way, false once a
		// fetch failed - asked again after a minute); never blocks
		std::string badge(const std::string& name, bool earned, bool* coming = nullptr);
		// the console RetroAchievements numbers a system as, 0 for none it knows
		int consoleOf(const std::string& systemId);
		// rcheevos' hash of a file for that console ("" when it can't be made)
		std::string hashFile(const std::string& path, int console);
		// a game's name as names are matched when a file's hash isn't known (letters and digits, no tags, no "the")
		std::string normName(const std::string& name);
		// a console's game titles (id, title) as names a file is matched by, normName'd: the whole title; each of a
		// shared set's "A | B"; and, when no other title gives the same, the main title before a ':' and the part after
		// it ("Flower, Sun, and Rain: Murder and Mystery in Paradise", "999: Nine Hours, ..."). Hacks (~Hack~ ...),
		// homebrew and subsets left out
		std::map<std::string, int> nameIndex(const std::vector<std::pair<int, std::string>>& titles);
	}
}
