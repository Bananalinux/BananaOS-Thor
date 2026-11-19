#pragma once
// banana-ui: the programs that run in the background beside the menu and its games (the AYN Thor: Discord through
// Legcord while a game is played). The apps tool (usr/libexec/banana/apps) starts each one in a systemd scope of its
// own and moves its windows through sway; this side reads its list and hands it the quick menu's Show / Hide / Close.
// The list is the tool's (the scopes' control groups and $RUN/apps), so it is the same after the menu starts again.
#include "wifi.h"
#include <string>
#include <vector>

namespace banana::apps
{
	struct App
	{
		std::string id, name, icon;
		std::string where;	// top, bottom (shown there), hidden (on the banana-hidden workspace), starting (no window yet), none
		int procs = 0;
		bool operator==(const App& o) const { return id == o.id && name == o.name && icon == o.icon && where == o.where && procs == o.procs; }
	};

	// the tool (BANANA_APPS: a test's stand-in; else /usr/libexec/banana/apps)
	std::string tool();
	// "apps list"'s lines (id TAB name TAB icon TAB where TAB processes); a line it can't read is left out
	std::vector<App> parse(const std::string& out);
	// the screens an app is shown on in a list: 1 the top, 2 the bottom
	int shownMask(const std::vector<App>& list);
	// the screens the menu must leave to the apps (Display::appOver: its window there not made full screen again): both
	// while any app runs and isn't hidden - shown, behind the menu, or with its window still on its way - else none
	int activeMask(const std::vector<App>& list);
	// a system's background id (the unit's name takes it: lower case letters, digits, dashes)
	std::string idOf(const std::string& system);
	// the tool's command lines (shell-quoted)
	std::string startCmd(const std::string& id, const std::string& name, const std::string& icon, const std::string& screen, const std::string& command);
	std::string showCmd(const std::string& id, const std::string& screen);
	std::string hideCmd(const std::string& id);
	std::string closeCmd(const std::string& id);
	// a command in the background, not waited for (a double fork: nothing left to reap)
	void spawn(const std::string& command);

	// the list, read again in the background (the tool takes some tens of ms: sway's tree): every 2 s while something
	// runs, else only when asked (soon: after a start or an action)
	class Poller
	{
	public:
		// true when the list changed. sync: the tool waited for (the headless tests)
		bool tick(double now, bool sync = false);
		void soon(double now, double inMs = 0) { if (next < 0 || now + inMs < next) next = now + inMs; }
		const std::vector<App>& list() const { return apps; }
		bool read() const { return seen; }	// read at least once
	private:
		wifi::Job job;
		std::vector<App> apps;
		double next = 0;	// (now at the start: what runs from before a restart)
		bool seen = false;
	};
}
