#pragma once
// banana-ui: the screens' backlights as the menu asks for them, through usr/libexec/banana/backlight (BANANA_LIBEXEC:
// another libexec, the tests' stand-in), so a level pushed for a while (a game's profile, the battery saver:
// backlight push/pop) and the owner's never fight.
#include <string>

namespace banana
{
	// the backlight tool when it is there (else "": the caller does it the old way)
	std::string backlightTool();
	// backlight <args...> waited for (a few ms: a shell script writing sysfs); false when there is no tool or it failed
	bool backlightRun(const std::string& a1, const std::string& a2 = "", const std::string& a3 = "");
	// Display & sound > Screens in the menu (settings.conf screens: both, top): top only darkens the bottom screen
	// (backlight off 1, which keeps its level), both lights it again where it was darkened (its mark in BANANA_RUN)
	void applyMenuScreens(const std::string& dataDir);
}
