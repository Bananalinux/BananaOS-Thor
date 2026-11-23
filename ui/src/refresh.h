#pragma once
// banana-ui: the top screen's refresh rate (Settings > Display & sound > Top screen refresh, settings.conf
// refresh_top: auto, 60, 120). The AYN Thor's top panel has 120 and 60 Hz modes at 1080x1920; the bottom one 60 only.
// The menu's own mode on KMS: of the connector's modes the one of the chosen mode's size whose refresh is nearest.
#include <string>
#include <vector>

namespace banana
{
	struct ModeRate { int w = 0, h = 0, hz = 0; };	// a mode's size and its refresh (drmModeModeInfo's vrefresh)
	// the index in modes of the one of size w x h nearest to want Hz (the first of equals), -1 when none has that size
	// or want is 0
	int pickRefresh(const std::vector<ModeRate>& modes, int w, int h, int want);
	// the mode for want Hz now (0: the panel's own, autoAt), of the size w x h: the menu's check while it runs
	int chooseRefresh(const std::vector<ModeRate>& modes, int autoAt, int w, int h, int want);
	// the refresh settings.conf asks of the top screen (dataDir's, else BANANA_DATA's, else /data/banana's): 0 for auto
	int refreshWanted(const std::string& dataDir = "");
	// Display & sound > Games on the monitor when docked (settings.conf games_on_monitor: on, off; the same file)
	bool gamesOnMonitor(const std::string& dataDir = "");
}
