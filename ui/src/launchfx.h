#pragma once
// The game launch animation (Display & sound > Launch animation; a layout theme with a "box3d" element and a
// "launchFxMs" launch: Thor OLED). After the plate's press the game's case, where the top screen showed it, turns to
// face you and comes forward while everything else goes dark; it opens (a keep case's or a jewel case's lid swings
// open on its spine; a cardboard box's cartridge rises out of its top), the cartridge or disc lifts out towards you
// with a light sweeping across it, then falls away into the screen, a point of light that flares into a line, and the
// game starts on black. The bottom screen sinks into black under it and catches the flare. ~1 s.
//
// Nothing is rendered in 3D while it plays: the case's poses, its inside and the cartridge / disc are made ahead
// (prepareLaunch: box3d / cart3d, on a thread of their own while the selection rests), and every frame is 2D work on
// those pictures (scaled, mixed, the lid's perspective warp), shared out over the frame's threads (Pool).
// Everything is worked out from the time alone (the headless "shot" draws the same frames the panels show).
#include "../rnds/RndsRaster.h"
#include "damage.h"
#include <atomic>
#include <cstdint>
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace banana
{
	// a picture as the screens hold it (premultiplied 0xAARRGGBB), with the point it is placed by (its anchor, px)
	// and its size in the world (px a millimetre)
	struct FxSprite
	{
		int w = 0, h = 0;
		std::vector<uint32_t> px;
		float ax = 0, ay = 0, scale = 1;
		bool empty() const { return w <= 0 || h <= 0; }
		size_t bytes() const { return px.capacity() * 4; }
	};
	// a straight-alpha RGBA bitmap as an FxSprite (anchored in its middle)
	FxSprite fxSprite(const rnds::Bitmap& b);

	// what the case on the screen was made from (LayoutMenu::DrawnBox, plus the game's system and the screen's size)
	struct LaunchSource
	{
		std::string src, shape, system;
		float yaw = 22, pitch = 5, light = 1;
		int boxW = 0, boxH = 0;			// the element's box (px): the layout's picture was made to fit it
		std::string title, font;		// the spine's print (box3d.h's BoxPrint)
		// the picture on the screen: a box3d sway's pose, turned turn degrees more than yaw and made at scale px a mm
		// (0, 0: the box itself). Not in launchKey: the pictures made ahead are the same for every pose
		float turn = 0, scale = 0;
		int screenW = 1920, screenH = 1080;
	};
	// the pictures it plays with, made ahead
	struct LaunchArt
	{
		std::string key;
		enum Kind { FLAT = -1, CASE = 0, JEWEL = 1, CARD = 2 } kind = FLAT;	// FLAT: no 3D case (a ready-made render): the picture itself
		FxSprite poses[3];		// turned 14, 6 and 0 degrees, at the forward size (anchor: the box's centre)
		float startScale = 0, startAx = 0, startAy = 0;	// the layout's own picture: its px a mm and the box's centre in it
		float lidX0 = 0, lidX1 = 0;	// the front-on pose's front, left (the spine's hinge) to right, in its px
		FxSprite tray;			// the opened case's inside (anchor: the box's centre)
		uint32_t lidBack = 0;	// the lid's inside
		FxSprite item;			// the cartridge or the disc at its largest (anchor its middle; scale its px a mm)
		bool disc = false;
		float itemX = 0, itemY = 0;	// where it rests: mm from the box's centre (right, down)
		float itemMm = 0;		// its height (a disc: its diameter) in mm
		float boxH = 0, boxWmm = 0, boxDmm = 0;	// the box's height, width and depth in mm
		float startYaw = 22;	// the layout's picture's turn (degrees)
		int artW = 0, artH = 0;	// (the cover's size)
		double ms = 0;			// how long the making took
		size_t bytes() const;
	};
	std::string launchKey(const LaunchSource& s);
	// the pictures for a case (null: its cover can't be read). cancel: given up between pictures when set
	std::shared_ptr<LaunchArt> prepareLaunch(const LaunchSource& s, const std::atomic<bool>* cancel = nullptr);
	// its start (startScale, startAx, startAy, startYaw) set for the picture on the screen now (a sway's pose: s.turn,
	// s.scale), as the launch begins
	void launchStart(LaunchArt& a, const LaunchSource& s);

	// the pictures for the case on the screen, made on a thread of their own once the selection has rested there, so
	// a press finds them ready (the press is never held up for long: take() waits only so much)
	class LaunchPrep
	{
	public:
		~LaunchPrep();
		// the case on the screen now: made once it has stayed restMs (another one being made is given up)
		void see(const LaunchSource& s, double nowMs, double restMs = 250);
		// the pictures for s: the ready ones, else waited for up to waitMs (started now when nothing was making them);
		// null when not ready in time (a negative wait: until they are)
		std::shared_ptr<LaunchArt> take(const LaunchSource& s, double waitMs);
		// what was made let go (a game's start: its memory is the game's)
		void drop();
		bool busy() const { return job.valid(); }
	private:
		std::string seen, jobKey;
		double seenAt = -1;
		std::shared_ptr<LaunchArt> art;
		std::future<std::shared_ptr<LaunchArt>> job;
		std::shared_ptr<std::atomic<bool>> cancel;
		void poll(bool wait = false);
		void start(const LaunchSource& s);
	};

	class LaunchFx
	{
	public:
		// cs: the screen the case is on; under: both screens as they were, without the case (each its own size: sw x sh);
		// start: the case's own picture as drawn (sx, sy, sw0: its place and width on the screen, px); art: made ahead
		// (null, or FLAT: the picture itself comes forward and falls in); accent: 0xRRGGBB
		void begin(int cs, const std::vector<uint32_t>* under, const int sw[2], const int sh[2], FxSprite start,
			float sx, float sy, float sw0, std::shared_ptr<const LaunchArt> art, uint32_t accent);
		// the frame at t ms into both screens (sw x sh words each). Once a screen has gone black only what the last frame
		// drew on it is cleared: the screens must hold the last frame's pixels (redrawAll() when something else drew on
		// them); changed: each screen's part this frame changed
		void frame(double t, uint32_t* const screens[2], Damage* changed = nullptr);
		void redrawAll() { blackLast[0] = blackLast[1] = false; }
		double end() const { return tEnd; }
		// from when the game may start under it (its last part, the flight into the screen and the flare)
		double gameAt() const { return tInto; }
		const char* kindName() const;
		bool active() const { return on; }
		void stop() { on = false; under[0].clear(); under[1].clear(); start = FxSprite(); art.reset(); }

	private:
		bool on = false;
		int cs = 0, W[2] = { 0, 0 }, H[2] = { 0, 0 };
		std::vector<uint32_t> under[2];
		FxSprite start;
		std::shared_ptr<const LaunchArt> art;
		uint32_t accent = 0xf2b632;
		float c0x = 0, c0y = 0, s0 = 1;		// the case at the start: its centre on the screen, its px a mm there
		float ctx = 0, cty = 0, sF = 1;		// in front: the screen's middle, the poses' px a mm
		bool blackLast[2] = { false, false };
		Damage drewLast[2];
		double tTurn = 300, tOpen = 300, tLift = 520, tInto = 760, tFlash = 920, tEnd = 1020;
	};
}
