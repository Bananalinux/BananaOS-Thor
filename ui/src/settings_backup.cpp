// Backups (usr/libexec/banana/backup, the AYN Thor): the newest one restored from Settings (A twice, then the menu
// starts again with what came back), and the weekly backup the menu makes at its start when one is due.
#include "settings.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	// a word for sh -c: the backup's name comes from a file name on the card, which anyone with the card can choose
	static std::string q(const std::string& x)
	{
		std::string r = "'";
		for (char c : x) { if (c == '\'') r += "'\\''"; else r += c; }
		return r + "'";
	}

	static std::string backupTool()
	{
		const char* lx = getenv("BANANA_LIBEXEC");
		return std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/backup";
	}

	// the newest backup's file name and its time (the name's date: backup-YYYYmmdd-HHMMSS.tar), or "" when there is none
	std::string Settings::newestBackup(long long* when) const
	{
		std::string out;
		if (FILE* p = popen((q(backupTool()) + " list 2>/dev/null").c_str(), "r"))
		{
			char b[512];
			if (fgets(b, sizeof b, p)) out = b;
			pclose(p);
		}
		out = out.substr(0, out.find('\t'));
		while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
		if (when)
		{
			*when = 0;
			struct tm t = {};
			if (out.size() >= 22 && sscanf(out.c_str(), "backup-%4d%2d%2d-%2d%2d%2d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) == 6)
			{
				t.tm_year -= 1900; t.tm_mon -= 1; t.tm_isdst = -1;
				*when = (long long)mktime(&t);
			}
		}
		return out;
	}

	bool Settings::restoreBackup()
	{
		const std::string f = newestBackup(nullptr);
		if (f.empty()) { toast("No backup on the card", "Back up now makes one.", 0xffb340, 2, 3000); return false; }
		const bool ok = system((q(backupTool()) + " restore " + q(f) + " >/dev/null 2>&1").c_str()) == 0;
		if (log) log(std::string("backup restore ") + f + (ok ? ": done" : ": failed"));
		if (!ok) { toast("The backup couldn't be restored", f, 0xffb340, 2, 4000); return false; }
		// (the settings and saves on the card are the backup's now: the menu starts again to read them; init brings it back)
		if (!getenv("BANANA_SAFE_NORESTART")) kill(getpid(), SIGINT);
		return true;
	}

	// settings.conf's backup_weekly = on: a backup when the newest is a week old or there is none (once, at the start)
	bool Settings::backupDue()
	{
		std::string on;
		{
			FILE* f = fopen((data + "/settings.conf").c_str(), "r");
			char b[256];
			while (f && fgets(b, sizeof b, f))
			{
				std::string l = b;
				size_t a = l.find_first_not_of(" \t");
				if (a == std::string::npos || l.compare(a, 13, "backup_weekly") != 0) continue;
				size_t eq = l.find('=');
				if (eq == std::string::npos) continue;
				on = l.substr(eq + 1);
				on.erase(0, on.find_first_not_of(" \t"));
				on = on.substr(0, on.find_first_of(" \t\r\n"));
			}
			if (f) fclose(f);
		}
		if (on != "on") return false;
		long long when = 0;
		const std::string f = newestBackup(&when);
		long long now = (long long)time(nullptr);
		if (const char* e = getenv("BANANA_NOW")) now = atoll(e);
		if (!f.empty() && now - when < 7 * 86400) return false;
		pid_t p = fork();
		if (p == 0)
		{
			if (fork() == 0) { setsid(); const std::string t = backupTool(); execl(t.c_str(), t.c_str(), "make", (char*)nullptr); _exit(127); }
			_exit(0);
		}
		if (p > 0) waitpid(p, nullptr, 0);
		if (log) log("backup: the weekly one started");
		return true;
	}

	// Moonlight's PC: the address typed, then run-moonlight pair in the background (it keeps the address, shows the PIN
	// and the result in notices)
	Settings::Result Settings::moonlightPair()
	{
		mlEntry = false;
		entryHelp.clear();
		std::string a = pw;
		a.erase(0, a.find_first_not_of(" "));
		while (!a.empty() && a.back() == ' ') a.pop_back();
		pw.clear();
		page = entryBack;
		if (a.empty()) return MOVED;
		const char* lx = getenv("BANANA_LIBEXEC");
		const std::string tool = std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/run-moonlight";
		pid_t p = fork();
		if (p == 0)
		{
			if (fork() == 0) { setsid(); execl(tool.c_str(), tool.c_str(), "pair", a.c_str(), (char*)nullptr); _exit(127); }
			_exit(0);
		}
		if (p > 0) waitpid(p, nullptr, 0);
		if (log) log("moonlight pair " + a);
		toast("Pairing with " + a, "A notice shows the PIN to type in Sunshine.", 0x6ad07a, 1, 4000);
		return MOVED;
	}

	// the first boot of a card that has a backup (a card set up again, or its files copied back): a notice saying
	// Settings can put it back, so a reset doesn't lose saves the owner kept
	bool Settings::backupOffer()
	{
		const std::string f = newestBackup(nullptr);
		if (f.empty()) return false;
		const char* lx = getenv("BANANA_LIBEXEC");
		const std::string tool = std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/notify";
		if (system((q(tool) + " --icon save 'A backup is on the card' " + q("Settings > System > Restore the last backup puts your settings and saves back (" + f + ").") + " >/dev/null 2>&1").c_str()) != 0) {}
		if (log) log("backup: offered " + f);
		return true;
	}
}
