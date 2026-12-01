#pragma once
// banana-ui's layout themes: a menu drawn entirely from a theme's JSON. The theme describes each screen of each view
// (home, library, launch) as a tree of elements (rect, text, image, group, list) whose every property can be a value,
// an expression or a text template over the menu's hooks: the systems, the games, the selection and its eased scroll,
// the clock, the battery, the time since the last move... The engine only supplies the data, the input and the
// drawing; how anything looks and moves is the theme's. docs/THEMES.md describes the format.
#include "expr.h"
#include "json.h"
#include "menu.h"
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <vector>

namespace banana
{
	// a user theme's JSON file with a "screens" member (theme.cpp's pathFor): a layout theme
	bool isLayoutTheme(const std::string& path);

	class LayoutMenu : public Menu
	{
	public:
		// path: the theme's .json; fontDirs: where the built-in fonts are (rnds' Pixelify Sans, Banana's Inter)
		LayoutMenu(rnds::Source* src, rnds::Backend* be, const std::string& path, float scale,
			const std::string& pixelFonts, const std::string& interFonts);
		~LayoutMenu();
		void setHome(int sys) override;
		void setLibrary(int sys, int game) override;
		void dataChanged() override;
		void trim() override;
		void quiet() override;
		View view() const override { return mView; }
		int systemIndex() const override { return mSys; }
		int gameIndex() const override { return mGame; }
		bool press(Button b) override;
		bool touch(int screen, float x, float y, bool down) override;
		bool touchMove(int screen, float x, float y) override;
		void touchCancel() override { mDown = false; swiped = 0; }
		void update(double nowMs) override;
		void render() override;
		bool renderVideoFrame() override;
		// the theme's screens.<name>.<top|bottom> drawn into the screen being drawn now (the host's other screens: the
		// settings' status bar and glow, under the settings' own drawing); false when the theme has none for it
		bool renderChrome(const std::string& name, int screen);
		int nextWake() const override;
		bool workOnce() override;
		void finishWork() override { while (workOnce()) {} }
		void setNotifiers(std::function<void()> queued, std::function<void()> finished) override { mQueued = queued; mFinished = finished; }
		bool animating() const override;
		bool setSaver(bool on) override;
		bool input(double t) override;
		float idleDim(int screen, double t) const override;
		int idleDimWake(double t) const override;
		// the ms since the last input at t (E10's hook "idle")
		double idleFor(double t) const;
		// the headless renderer's time: the clock stands still between update()s (nextWake's frame pacing and idle wake
		// are then exact in its simulated ms); the main loop's runs on between them
		void freezeClock(bool on);
		void setLog(std::function<void(const std::string&)> log) override;
		bool ownLocking() const override { return true; }	// (the jobs share only the queue, under jm)
		// what was wrong with the theme (shown on the top screen with "debug": true, and logged)
		const std::vector<std::string>& errors() const { return mErrors; }
		// the theme's "home": "tabs" on an AYN Thor: system tabs over the games, no home view (the library's Apps collection
		// goes with it: Library::setTabsHome)
		bool tabsHome() const;
		// The game launch animation's hand-over (main.cpp's LaunchFx): a "box3d" element's box as the last frame drew it
		// (the selected game's case on the Thor OLED's top screen): the screen, where (the backend's units, before its
		// stage), its picture, and what it was made from (the cover, the case's shape, the pose, the element's size in
		// px). false: no box drawn last frame (a game with no art, a theme with no box3d element, a box still being made)
		struct DrawnBox
		{
			int screen = -1;
			float x = 0, y = 0, w = 0, h = 0;
			rnds::TexPtr tex;
			std::string src, shape, system;
			float yaw = 22, pitch = 5, light = 1;
			int boxW = 0, boxH = 0;
			std::string title, font;	// (its spine's print: box3d.h's BoxPrint)
			float turn = 0, scale = 0;	// a sway's pose: turned turn degrees more than yaw, made at scale px a mm (0, 0: the box itself)
		};
		bool drawnBox(DrawnBox& out) const;
		// the launch animation on (main.cpp plays it after the theme's own launch): the theme's "launchFx" hook 1, and
		// its launch shortened to "launchFxMs" (the press alone; the theme leaves the case in place for the animation),
		// every cue of it played at its end
		void setLaunchFx(bool on);
		bool launchFx() const;
		// the launch's last frame drawn again (its view, the press done; after the launch the library's own frame is
		// another: its arrival plays from the press), with the box3d elements (drawnBox then has them) or without them
		void renderLaunchEnd(bool withBox);
		// the pictures it keeps, for the headless "mem" op: the fitted pictures, boxes, texts and held ones (count, MB)
		std::string memReport() const;
		std::string takeRequest() override { std::string r; r.swap(mRequest); return r; }

		struct Node;
		struct Impl;
	private:
		std::unique_ptr<Impl> d;
		rnds::Source* src;
		rnds::Backend* be;
		View mView = rnds::UI::HOME;
		int mSys = 0, mGame = 0;
		bool mDown = false;
		float downX = 0, downY = 0;
		int downScreen = 0;
		// a swipe along the bottom screen's shelf: where the finger was when the selection last moved, how many games it
		// moved, and when the finger went down (a quick flick moves one)
		float swipeX = 0;
		int swiped = 0;
		double downAt = 0;
		// a drag up or down a list on the bottom screen (the owner, 2026-12-01: "smoothly scroll with touch"): the axis it
		// took (0 not yet, 1 across, 2 up and down, 3 not on a list), the list's row height and step under the finger,
		// the cursor when it began, and its last two samples (y, ms) for a flick's speed
		int dragAxis = 0, dragStep = 1, dragBase = 0;
		float dragRowH = 0, dragY0 = 0, dragY1 = 0;
		double dragT0 = 0, dragT1 = 0;
		bool dragRows(float y, int extra);	// the cursor where the finger has the list (and extra rows on): true if it moved
		std::string mRequest;	// (takeRequest's)
		// an action the host does (open:<id>, settings, search, quick; a tap's start and select are settings and search):
		// kept for takeRequest, true; false for any other
		bool request(const std::string& act);
		std::function<void()> mQueued, mFinished;
		std::function<void(const std::string&)> mLog;
		std::vector<std::string> mErrors;
		mutable std::mutex jm;
	};
}
