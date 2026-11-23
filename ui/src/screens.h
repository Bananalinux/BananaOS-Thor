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
	bool backlightRun(const std::string& a1, const std::string& a2 = "", const std::string& a3 = "", const std::string& a4 = "");
	// Display & sound > Screens in the menu (settings.conf screens: both, top): top only darkens the bottom screen
	// (backlight off 1, which keeps its level), both lights it again where it was darkened (its mark in BANANA_RUN)
	void applyMenuScreens(const std::string& dataDir);
	// a monitor on a DisplayPort connector, as sysfs says (sysRoot: /sys, BANANA_SYS's in the tests): any
	// <sysRoot>/class/drm/card*-DP-*/status "connected"
	bool dpConnected(const std::string& sysRoot);
	// docked (a monitor showing the top screen) or not: kept as runDir/docked (bananad's no idle sleep while docked
	// reads it), and the handheld's screens as Display & sound > Handheld screens when docked says (docked_screens:
	// on, dim (10% for as long, backlight push/pop "docked"), off (both dark, backlight off/on))
	void applyDocked(bool docked, const std::string& dataDir, const std::string& runDir);
	// A11: a picture of your own behind each screen of the Thor's themes (Display & sound > Top / Bottom wallpaper,
	// settings.conf wallpaper_top / wallpaper_bottom: a file of banana/wallpapers on the card, the data folder's
	// wallpapers). The layout's hooks wall.top and wall.bottom read these paths ("" none); loadWallpapers sets them
	extern std::string wallpaperPath[2];
	// Night light during a game (the menu's game loops, every second at most): the tints at this moment to the display
	// (Display::retintGame); true when the menu's own screen must be drawn again
	bool gameNightTick(class Display& disp, const std::string& dataDir);
	void loadWallpapers(const std::string& dataDir);
}
