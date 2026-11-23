// Notices: the posted files taken, the list on the card, what shows on the top screen (notices.h)
#include "notices.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <unistd.h>

namespace notices
{
	static const size_t KEEP = 100;

	std::string spoolDir()
	{
		const char* r = getenv("BANANA_RUN");
		return std::string(r && *r ? r : "/run/banana") + "/notices";
	}

	static std::string logPath(const std::string& data) { return data + "/notices.log"; }

	std::vector<Notice> take(bool onlyGame)
	{
		std::vector<std::string> names;
		const std::string d = spoolDir();
		if (DIR* dir = opendir(d.c_str()))
		{
			while (dirent* e = readdir(dir))
			{
				std::string n = e->d_name;
				if (n.size() > 2 && n.compare(n.size() - 2, 2, ".n") == 0) names.push_back(n);
			}
			closedir(dir);
		}
		std::sort(names.begin(), names.end());	// (the time first in each name, zero-padded: oldest first)
		std::vector<Notice> out;
		for (const std::string& n : names)
		{
			std::ifstream f(d + "/" + n);
			Notice x;
			std::string l;
			while (std::getline(f, l))
			{
				size_t eq = l.find('=');
				if (eq == std::string::npos) continue;
				std::string k = l.substr(0, eq), v = l.substr(eq + 1);
				if (k == "time") x.time = atoll(v.c_str());
				else if (k == "icon") x.icon = v;
				else if (k == "game") x.game = v == "1";
				else if (k == "title") x.title = v;
				else if (k == "text") x.text = v;
			}
			if (onlyGame && !x.game) continue;	// (left for the menu's own look, when it is back)
			unlink((d + "/" + n).c_str());
			if (!x.title.empty()) out.push_back(x);
		}
		return out;
	}

	// the log's lines: time <tab> icon <tab> game <tab> title <tab> text, oldest first
	static std::vector<Notice> readLog(const std::string& data)
	{
		std::vector<Notice> v;
		std::ifstream f(logPath(data));
		std::string l;
		while (std::getline(f, l))
		{
			std::vector<std::string> c;
			std::stringstream s(l);
			std::string x;
			while (std::getline(s, x, '\t')) c.push_back(x);
			if (c.size() < 4 || c[3].empty()) continue;
			Notice n;
			n.time = atoll(c[0].c_str()); n.icon = c[1]; n.game = c[2] == "1"; n.title = c[3]; n.text = c.size() > 4 ? c[4] : "";
			v.push_back(n);
		}
		return v;
	}

	void append(const std::string& data, const std::vector<Notice>& add)
	{
		if (add.empty()) return;
		std::vector<Notice> v = readLog(data);
		v.insert(v.end(), add.begin(), add.end());
		if (v.size() > KEEP) v.erase(v.begin(), v.end() - KEEP);
		const std::string p = logPath(data), tmp = p + ".new";
		{
			std::ofstream f(tmp);
			for (const Notice& n : v) f << n.time << '\t' << n.icon << '\t' << (n.game ? 1 : 0) << '\t' << n.title << '\t' << n.text << '\n';
			if (!f) { unlink(tmp.c_str()); return; }
		}
		rename(tmp.c_str(), p.c_str());
	}

	std::vector<Notice> list(const std::string& data)
	{
		std::vector<Notice> v = readLog(data);
		std::reverse(v.begin(), v.end());
		return v;
	}

	void clear(const std::string& data) { unlink(logPath(data).c_str()); }

	// settings.conf's notices_dnd (read at each look: Settings writes it, the menu doesn't cache it)
	static bool doNotDisturb(const std::string& data)
	{
		std::ifstream f(data + "/settings.conf");
		std::string l, v;
		while (std::getline(f, l))
		{
			size_t a = l.find_first_not_of(" \t");
			if (a == std::string::npos || l.compare(a, 11, "notices_dnd") != 0) continue;
			size_t eq = l.find('=', a);
			if (eq == std::string::npos) continue;
			size_t b = l.find_first_not_of(" \t", eq + 1), e = l.find_last_not_of(" \t\r");
			v = b == std::string::npos ? "" : l.substr(b, e - b + 1);
		}
		return v == "on";
	}

	bool Center::check(const std::string& data, double now, std::vector<Notice>* came)
	{
		if (now - lookedAt >= 1000)
		{
			lookedAt = now;
			std::vector<Notice> n = take();
			if (!n.empty())
			{
				append(data, n);
				if (came) *came = n;
				if (!doNotDisturb(data))
					for (const Notice& x : n) queue.push_back(x);
			}
		}
		if (showing(now) || queue.empty()) return false;
		cur = queue.front();
		queue.pop_front();
		until = now + 4000;
		return true;
	}
}
