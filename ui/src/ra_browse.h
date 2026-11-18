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
		int total = 0, earned = 0;			// achievements
		int points = 0, pointsEarned = 0;
		struct Badge { std::string path; bool earned = false; std::string title; };
		std::vector<Badge> badges;			// the earned (newest first), then the locked (in the set's order)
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
