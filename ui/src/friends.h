#pragma once
// The Friends page's data (settings_friends.cpp draws it): the Steam friends list the steam tool keeps
// (usr/libexec/banana/steam friends: pc/steam/friends.tsv, a friend a line), read and turned into the page's rows, and
// the words for each friend's state. No drawing and no network here (tests/friends-test.cpp runs it on the PC).
#include <istream>
#include <string>
#include <vector>

namespace banana::friends
{
	struct Friend
	{
		std::string id, state, name, avatar, app, game;	// state: online busy away snooze trade play offline
		long long lastSeen = 0;							// unix time, 0 not known
		std::string platform = "steam";
		bool online() const { return state != "offline"; }
	};

	// friends.tsv's lines: <steamid> TAB <state> TAB <name> TAB <avatar file> TAB <app id> TAB <game> TAB <last seen>.
	// A line without an id or a name is skipped; a state the page doesn't know counts as online. Kept in the file's
	// order (the tool writes them online first, by name)
	std::vector<Friend> parse(std::istream& in);
	// the file read (empty: none, or nothing in it); mtime: when it was written (0: no file)
	std::vector<Friend> load(const std::string& path, long long* mtime = nullptr);
	int onlineCount(const std::vector<Friend>& fs);

	// a friend's second line, translated: "Playing <game>", "Away", "Last online 3 h ago", "Offline"
	std::string activity(const Friend& f, long long now);
	// how long ago, translated: "just now", "5 min ago", "3 h ago", "2 d ago"
	std::string ago(long long then, long long now);

	// the page's rows, top to bottom: Discord's, then (no Steam account) the sign-in, else "Online (n)", its friends,
	// "Offline (n)", its friends; a note row when there is nothing to list. Headers and notes can't be picked
	enum Kind { DISCORD, SIGNIN, HEADER, FRIEND, NOTE };
	struct Row { Kind kind; int index = -1; std::string text; };	// index: the friend's; text: a header's or note's (translated)
	// discord: the Discord row is there; signedIn: a Steam account on the handheld; loaded: the list was read at least
	// once (else "Loading..."); empty: the note for an empty list when the last ask failed (else "No Steam friends yet.")
	std::vector<Row> rows(const std::vector<Friend>& fs, bool discord, bool signedIn, bool loaded, const std::string& empty = "");
	bool pickable(const Row& r);
	// the next pickable row from `from` in direction dir (+1/-1), not wrapping; from itself when there is none
	int step(const std::vector<Row>& rs, int from, int dir);
	int firstPickable(const std::vector<Row>& rs);
}
