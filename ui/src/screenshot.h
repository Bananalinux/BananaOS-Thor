#pragma once
// banana-ui: screenshots of both screens as one picture, laid out as on the handheld: the top screen above the bottom
// one, each centred, true black around and between them. The menu's own picture comes from its canvases; a game's
// from the panels' scanout buffers (Display::grabScreen, kms.cpp; grim under sway). Kept as PNGs on the card under
// screenshots/<system>/ (screenshots/ alone in the menu with no game).
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

namespace banana
{
	class Display;
	class SoftBackend;

	// one screen's picture: rows of 0xXXRRGGBB words (stride words apart), w x h as the buffer is, and rot the clockwise
	// degrees (0, 90, 180, 270) the upright picture is turned by in the buffer (PanelFit's rot: a panel mounted turned)
	struct ShotSrc
	{
		const uint32_t* px = nullptr;
		int w = 0, h = 0, stride = 0, rot = 0;
		int uprightW() const { return rot == 90 || rot == 270 ? h : w; }
		int uprightH() const { return rot == 90 || rot == 270 ? w : h; }
	};

	// the two screens in one picture (W x H, opaque 0xffRRGGBB rows): top above bottom, each upright and centred, gap
	// rows of black between. A screen with no pixels is left out (its place black, at 0 x 0)
	std::vector<uint32_t> composeShot(const ShotSrc& top, const ShotSrc& bottom, int gap, int& W, int& H);

	// the file for a screenshot taken at t: <root>/screenshots/<system>/<game>-YYYYMMDD-HHMMSS.png (the game's file name
	// without its extension; "menu-..." with no game, then no system folder either). A name taken gets -2, -3...
	// Folders are made. "" when they can't be
	std::string shotPath(const std::string& root, const std::string& system, const std::string& rom, time_t t);

	// the picture as a PNG; false when it couldn't be written
	bool writeShot(const std::string& path, const std::vector<uint32_t>& px, int W, int H);

	// both screens now, saved: the menu's canvases, or what a game on a lease shows (grabbed from the display when
	// overGame and disp can). On the card that holds roms (its folder's parent: /data for /data/roms, /storage for
	// ROCKNIX's /storage/roms). system and rom name the game (running, or the one selected). The message for the notice
	// ("Screenshot saved" ...), and the file in path ("" when nothing was saved)
	std::string takeScreenshot(Display* disp, SoftBackend& be, bool overGame, const std::string& roms, const std::string& system,
		const std::string& rom, std::string& path);
}
