// The Friends page's data (src/friends.cpp): friends.tsv read, the rows grouped Online / Offline with the sign-in and
// Discord rows, the words for each state, picking that skips the headers. tests/run.sh runs it.
#include "friends.h"
#include <cstdio>
#include <sstream>

using namespace banana::friends;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

int main()
{
	const long long now = 1763600000;
	std::istringstream in(
		"1\tonline\tamy\t/a.jpg\t1145360\tHades\t\n"
		"2\taway\tAway Al\t\t\t\t\n"
		"3\tweird\tOdd State\t\t\t\t\n"
		"4\toffline\tbob\t\t570\tDota 2\t1763589200\n"
		"\toffline\tno id\t\t\t\t\n"
		"5\toffline\t\t\t\t\t\n"
		"6\toffline\tcarl\r\n"
		"7\tbusy\ttabs\tin\tname\n");
	std::vector<Friend> fs = parse(in);
	CHECK(fs.size() == 6, "parsed %zu, not 6", fs.size());
	if (fs.size() != 6) return 1;
	CHECK(fs[0].game == "Hades" && fs[0].app == "1145360" && fs[0].avatar == "/a.jpg", "amy: %s %s %s", fs[0].game.c_str(), fs[0].app.c_str(), fs[0].avatar.c_str());
	CHECK(fs[2].state == "online", "an unknown state isn't online: %s", fs[2].state.c_str());
	CHECK(fs[3].game.empty() && fs[3].lastSeen == 1763589200, "an offline friend's game kept, or last seen lost");
	CHECK(fs[4].name == "carl" && fs[4].state == "offline", "a short line with CR: '%s' %s", fs[4].name.c_str(), fs[4].state.c_str());
	CHECK(onlineCount(fs) == 4, "online %d, not 4", onlineCount(fs));

	CHECK(activity(fs[0], now) == "Playing Hades", "%s", activity(fs[0], now).c_str());
	CHECK(activity(fs[1], now) == "Away", "%s", activity(fs[1], now).c_str());
	CHECK(activity(fs[2], now) == "Online", "%s", activity(fs[2], now).c_str());
	CHECK(activity(fs[3], now) == "Last online 3 h ago", "%s", activity(fs[3], now).c_str());
	CHECK(activity(fs[4], now) == "Offline", "%s", activity(fs[4], now).c_str());
	CHECK(activity(fs[5], now) == "Busy", "%s", activity(fs[5], now).c_str());
	CHECK(ago(now - 10, now) == "just now" && ago(now - 300, now) == "5 min ago" && ago(now - 2 * 86400 - 5, now) == "2 d ago", "ago");
	Friend future = fs[3]; future.lastSeen = now + 100;
	CHECK(activity(future, now) == "Offline", "a last-seen time in the future: %s", activity(future, now).c_str());

	// rows: Discord, then the groups
	std::vector<Row> r = rows(fs, true, true, true);
	std::string shape;
	for (const Row& x : r) shape += x.kind == DISCORD ? "D" : x.kind == SIGNIN ? "S" : x.kind == HEADER ? "H" : x.kind == NOTE ? "N" : "f";
	CHECK(shape == "DHffffHff", "rows %s", shape.c_str());
	CHECK(r[1].text == "Online (4)" && r[6].text == "Offline (2)", "headers '%s' '%s'", r[1].text.c_str(), r[6].text.c_str());
	CHECK(r[7].index == 3 && r[8].index == 4, "offline rows' friends %d %d", r[7].index, r[8].index);
	CHECK(step(r, 0, 1) == 2, "down from Discord skips the header: %d", step(r, 0, 1));
	CHECK(step(r, 5, 1) == 7, "down past the Offline header: %d", step(r, 5, 1));
	CHECK(step(r, 8, 1) == 8 && step(r, 0, -1) == 0, "the ends don't move");
	CHECK(firstPickable(r) == 0, "first pickable %d", firstPickable(r));

	// not signed in: Discord and the sign-in only
	r = rows(fs, true, false, true);
	CHECK(r.size() == 2 && r[1].kind == SIGNIN, "signed out: %zu rows", r.size());
	// no Discord launcher, nothing loaded yet / an empty list
	r = rows({}, false, true, false);
	CHECK(r.size() == 1 && r[0].kind == NOTE && r[0].text == "Loading your Steam friends...", "loading: %s", r.empty() ? "" : r[0].text.c_str());
	CHECK(firstPickable(r) == 0 && step(r, 0, 1) == 0, "nothing to pick");
	r = rows({}, false, true, true);
	CHECK(r.size() == 1 && r[0].text == "No Steam friends yet.", "empty");
	r = rows({}, false, true, true, "Couldn't reach Steam.");
	CHECK(r.size() == 1 && r[0].text == "Couldn't reach Steam.", "an empty list after a failed ask: %s", r.empty() ? "" : r[0].text.c_str());
	// everyone offline: a note under Online (0)
	std::vector<Friend> off = { fs[3], fs[4] };
	r = rows(off, false, true, true);
	shape.clear();
	for (const Row& x : r) shape += x.kind == HEADER ? "H" : x.kind == NOTE ? "N" : "f";
	CHECK(shape == "HNHff", "all offline: %s", shape.c_str());

	// a missing file
	long long mt = -1;
	CHECK(load("/nonexistent/friends.tsv", &mt).empty() && mt == 0, "a missing file");
	if (!fails) fprintf(stderr, "friends-test: all checks passed\n");
	return fails ? 1 : 0;
}
