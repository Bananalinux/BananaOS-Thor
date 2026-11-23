#include "screens.h"
#include "settings.h"
#include <cstdlib>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	std::string backlightTool()
	{
		const char* lx = getenv("BANANA_LIBEXEC");
		const std::string t = std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/backlight";
		return access(t.c_str(), X_OK) == 0 ? t : "";
	}

	bool backlightRun(const std::string& a1, const std::string& a2, const std::string& a3)
	{
		const std::string t = backlightTool();
		if (t.empty()) return false;
		pid_t p = fork();
		if (p == 0)
		{
			execl(t.c_str(), t.c_str(), a1.c_str(), a2.empty() ? nullptr : a2.c_str(), a3.empty() ? nullptr : a3.c_str(), (char*)nullptr);
			_exit(127);
		}
		int st = 0;
		return p > 0 && waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) == 0;
	}

	void applyMenuScreens(const std::string& dataDir)
	{
		const std::string v = getConfValue(dataDir + "/settings.conf", "screens", "both");
		if (v == "top") { backlightRun("off", "1"); return; }
		const char* r = getenv("BANANA_RUN");
		const std::string mark = std::string(r && *r ? r : "/run/banana") + "/backlight-off-1";
		if (access(mark.c_str(), F_OK) == 0) backlightRun("on", "1");
	}
}
