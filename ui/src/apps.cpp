// banana-ui: the background apps' list and commands (apps.h)
#include "apps.h"
#include <cerrno>
#include <cstdlib>
#include <sys/wait.h>
#include <unistd.h>

namespace banana::apps
{
	std::string tool()
	{
		const char* e = getenv("BANANA_APPS");
		return e && *e ? e : "/usr/libexec/banana/apps";
	}

	static std::string quote(const std::string& s)
	{
		std::string r = "'";
		for (char c : s) { if (c == '\'') r += "'\\''"; else r += c; }
		return r + "'";
	}

	std::vector<App> parse(const std::string& out)
	{
		std::vector<App> r;
		size_t at = 0;
		while (at < out.size())
		{
			size_t nl = out.find('\n', at);
			if (nl == std::string::npos) nl = out.size();
			std::string line = out.substr(at, nl - at);
			at = nl + 1;
			while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
			std::vector<std::string> f;
			size_t p = 0;
			for (;;)
			{
				const size_t t = line.find('\t', p);
				f.push_back(line.substr(p, t == std::string::npos ? std::string::npos : t - p));
				if (t == std::string::npos) break;
				p = t + 1;
			}
			if (f.size() < 4 || f[0].empty()) continue;
			App a;
			a.id = f[0];
			a.name = f[1].empty() ? f[0] : f[1];
			a.icon = f[2];
			a.where = f[3];
			a.procs = f.size() > 4 ? atoi(f[4].c_str()) : 0;
			r.push_back(a);
		}
		return r;
	}

	int shownMask(const std::vector<App>& list)
	{
		int m = 0;
		for (const App& a : list) m |= a.where == "top" ? 1 : a.where == "bottom" ? 2 : 0;
		return m;
	}

	int activeMask(const std::vector<App>& list)
	{
		for (const App& a : list) if (a.where != "hidden" && a.where != "closing") return 3;
		return 0;
	}

	std::string idOf(const std::string& system)
	{
		std::string r;
		for (char c : system)
		{
			const char l = c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
			r += (l >= 'a' && l <= 'z') || (l >= '0' && l <= '9') || l == '-' ? l : '-';
		}
		return r.empty() ? "app" : r;
	}

	std::string startCmd(const std::string& id, const std::string& name, const std::string& icon, const std::string& screen, const std::string& command)
	{
		return quote(tool()) + " start " + quote(id) + " " + quote(name) + " " + quote(icon) + " " + quote(screen) + " " + quote(command);
	}
	std::string showCmd(const std::string& id, const std::string& screen) { return quote(tool()) + " show " + quote(id) + " " + quote(screen); }
	std::string hideCmd(const std::string& id) { return quote(tool()) + " hide " + quote(id); }
	std::string closeCmd(const std::string& id) { return quote(tool()) + " close " + quote(id); }

	void spawn(const std::string& command)
	{
		const pid_t p = fork();
		if (p == 0)
		{
			if (fork() == 0)
			{
				setsid();
				execl("/bin/sh", "sh", "-c", (command + " </dev/null >/dev/null 2>&1").c_str(), (char*)nullptr);
				_exit(127);
			}
			_exit(0);
		}
		if (p > 0) while (waitpid(p, nullptr, 0) < 0 && errno == EINTR) {}
	}

	bool Poller::tick(double now, bool sync)
	{
		bool changed = false;
		std::string out;
		if (job.take(out))
		{
			std::vector<App> got = parse(out);
			changed = got != apps || !seen;
			apps.swap(got);
			seen = true;
			// (every 2 s while something runs: it can end or close its window by itself; else when asked)
			if (!apps.empty() && (next < 0 || next > now + 2000)) next = now + 2000;
			// (a window on its way: looked for every half second, the menu goes quiet as soon as it is up)
			for (const App& a : apps) if (a.where == "starting" && (next < 0 || next > now + 500)) next = now + 500;
		}
		if (job.running() || next < 0 || now < next) return changed;
		next = -1;
		job.start(tool() + " list 2>/dev/null", sync);
		if (sync) changed |= tick(now, false);
		return changed;
	}
}
