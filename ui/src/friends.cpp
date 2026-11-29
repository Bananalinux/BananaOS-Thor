// banana-ui: the Friends page's data (friends.h)
#include "friends.h"
#include "lang.h"
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

namespace banana::friends
{
	namespace
	{
		std::string fill(std::string t, const std::string& key, const std::string& v)
		{
			if (size_t at = t.find(key); at != std::string::npos) t.replace(at, key.size(), v);
			return t;
		}
		std::vector<std::string> split(const std::string& line)
		{
			std::vector<std::string> out;
			size_t a = 0;
			for (;;)
			{
				size_t b = line.find('\t', a);
				out.push_back(line.substr(a, b == std::string::npos ? std::string::npos : b - a));
				if (b == std::string::npos) break;
				a = b + 1;
			}
			return out;
		}
	}

	std::vector<Friend> parse(std::istream& in)
	{
		static const char* const known[] = { "online", "busy", "away", "snooze", "trade", "play", "offline" };
		std::vector<Friend> out;
		std::string line;
		while (std::getline(in, line))
		{
			if (!line.empty() && line.back() == '\r') line.pop_back();
			std::vector<std::string> c = split(line);
			if (c.size() < 3 || c[0].empty() || c[2].empty()) continue;
			c.resize(7);
			Friend f;
			f.id = c[0]; f.state = "online"; f.name = c[2]; f.avatar = c[3]; f.app = c[4]; f.game = c[5];
			for (const char* k : known) if (c[1] == k) f.state = k;
			f.lastSeen = atoll(c[6].c_str());
			if (!f.online()) f.game.clear();	// (an offline friend plays nothing)
			out.push_back(std::move(f));
		}
		return out;
	}

	std::vector<Friend> load(const std::string& path, long long* mtime)
	{
		struct stat st;
		if (mtime) *mtime = stat(path.c_str(), &st) == 0 ? (long long)st.st_mtime : 0;
		std::ifstream f(path);
		if (!f) return {};
		return parse(f);
	}

	int onlineCount(const std::vector<Friend>& fs)
	{
		int n = 0;
		for (const Friend& f : fs) n += f.online();
		return n;
	}

	std::string ago(long long then, long long now)
	{
		const long long d = now - then;
		if (d < 60) return lang::tr("just now");
		if (d < 3600) return fill(lang::tr("{n} min ago"), "{n}", std::to_string(d / 60));
		if (d < 86400) return fill(lang::tr("{n} h ago"), "{n}", std::to_string(d / 3600));
		return fill(lang::tr("{n} d ago"), "{n}", std::to_string(d / 86400));
	}

	std::string activity(const Friend& f, long long now)
	{
		if (f.online() && !f.game.empty()) return fill(lang::tr("Playing {game}"), "{game}", f.game);
		if (f.state == "busy") return lang::tr("Busy");
		if (f.state == "away") return lang::tr("Away");
		if (f.state == "snooze") return lang::tr("Snooze");
		if (f.state == "trade") return lang::tr("Looking to trade");
		if (f.state == "play") return lang::tr("Looking to play");
		if (f.online()) return lang::tr("Online");
		if (f.lastSeen > 0 && f.lastSeen <= now) return fill(lang::tr("Last online {when}"), "{when}", ago(f.lastSeen, now));
		return lang::tr("Offline");
	}

	std::vector<Row> rows(const std::vector<Friend>& fs, bool discord, bool signedIn, bool loaded, const std::string& empty)
	{
		std::vector<Row> r;
		if (discord) r.push_back({ DISCORD, -1, "" });
		if (!signedIn)
		{
			r.push_back({ SIGNIN, -1, "" });
			return r;
		}
		if (fs.empty())
		{
			r.push_back({ NOTE, -1, loaded ? (empty.empty() ? lang::tr("No Steam friends yet.") : empty) : lang::tr("Loading your Steam friends...") });
			return r;
		}
		const int on = onlineCount(fs), off = (int)fs.size() - on;
		r.push_back({ HEADER, -1, fill(lang::tr("Online ({n})"), "{n}", std::to_string(on)) });
		for (int i = 0; i < (int)fs.size(); i++) if (fs[i].online()) r.push_back({ FRIEND, i, "" });
		if (!on) r.push_back({ NOTE, -1, lang::tr("Nobody is online.") });
		if (off)
		{
			r.push_back({ HEADER, -1, fill(lang::tr("Offline ({n})"), "{n}", std::to_string(off)) });
			for (int i = 0; i < (int)fs.size(); i++) if (!fs[i].online()) r.push_back({ FRIEND, i, "" });
		}
		return r;
	}

	bool pickable(const Row& r) { return r.kind == DISCORD || r.kind == SIGNIN || r.kind == FRIEND; }

	int step(const std::vector<Row>& rs, int from, int dir)
	{
		for (int i = from + dir; i >= 0 && i < (int)rs.size(); i += dir)
			if (pickable(rs[i])) return i;
		return from;
	}

	int firstPickable(const std::vector<Row>& rs)
	{
		for (int i = 0; i < (int)rs.size(); i++) if (pickable(rs[i])) return i;
		return 0;
	}
}
