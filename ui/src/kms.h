#pragma once
#include "presentfull.h"
#include <vector>
// banana-ui: both panels through KMS, with no compositor and no GPU. Each panel gets two dumb scanout buffers;
// present() copies the part that changed into the hidden one and flips to it on the next vblank.
#include <cstdint>
#include <string>
#include "colors.h"
#include "damage.h"
#include "panelfit.h"
#include "nightlight.h"

namespace banana
{
	class Display
	{
	public:
		~Display() { close(); }
		// the first DRM device with two connected panels of top's connector type; top is the connector shown as the
		// top screen ("DSI-2" on the handheld; "Virtual-2" on QEMU's virtio GPU, see tools/qemu-boot.sh)
		bool open(const std::string& top, std::string& err);
		// the boot's early light-up (banana-ui --panels-on, from rcS's first lines): both panels powered up while the
		// rest of the boot runs; the master given up as soon as the modesets are queued, so the menu's own open() takes the
		// display over at once (the panels lit, no second power-up) whenever it comes
		bool handOver = false;
		void close();
		bool isOpen() const { return fd >= 0; }
		// the canvas both screens are drawn on: the panels' size on the RG DS; on panels that differ (the AYN Thor) a 4:3
		// canvas each panel shows fitted (panelfit.h)
		int width() const { return W; }
		int height() const { return H; }
		// a touch at (px, py) of screen s's panel, in the canvas's px; false in the black bars around it
		bool panelToCanvas(int s, float px, float py, float& x, float& y) const { return p[s].fit.toCanvas(px, py, x, y); }
		// a touch as a fraction of its touchscreen's range (panelfit.h's touchToCanvas)
		bool touchToCanvas(int s, float nx, float ny, bool wide, float& x, float& y) const { return p[s].fit.touchToCanvas(nx, ny, wide, x, y); }
		bool fitted() const { return !p[0].fit.identity() || !p[1].fit.identity(); }
		// a screen whose touches a compositor turns (panelfit.h's touchTurn: sway's output transform)
		bool touchTurned() const { return p[0].fit.touchTurn > 0 || p[1].fit.touchTurn > 0; }
		int touchTurn(int s) const { return p[s & 1].fit.touchTurn; }
		// each screen's own canvas (the composed rows present() takes): the panel upright when its shape isn't the menu's
		// (the AYN Thor's 1920x1080 and 1240x1080; the menu's 4:3 is staged in it, soft.h's setScreens), else
		// width() x height(). BANANA_STAGE=fit: the 4:3 canvas on every screen, fitted with black bars instead
		int screenWidth(int s) const { return CW[s] ? CW[s] : W; }
		int screenHeight(int s) const { return CH[s] ? CH[s] : H; }
		// the screens are a compositor's windows (SDL2: Wayland under sway, on ROCKNIX; kms_sdl.cpp), not the panels
		bool compositor() const { return sdl; }
		// (a compositor's windows) a lease made after holdWindows() leaves the leased screens' windows up until
		// releaseWindows(): the game launch animation's last part goes on over the game's start, its windows coming up
		// over the menu's when it is ready. Nothing changes on the panels (KMS: a lease takes its screens at once)
		void holdWindows() { holdWin = sdl; }
		void releaseWindows();
		// a monitor on the USB-C port showing the top screen (BananaOS's own image, KMS; BANANA_EXTERNAL=off: never)
		bool external() const { return ext != nullptr; }
		// a monitor plugged in or out while the menu runs (connected: screens.h's dpConnected, looked at every few
		// seconds): opened or closed; true when that changed (the caller draws the top screen in full again)
		bool checkExternal(bool connected);
		// a window was uncovered or resized (SDL): the menu draws everything again; true once per event
		bool takeExposed() { bool e = exposed; exposed = false; return e; }
		// SDL rather than KMS for this run (BANANA_DISPLAY, WAYLAND_DISPLAY; false without SDL=1)
		static bool wantSdl();
		int panelWidth(int s) const { return p[s].fit.panelW() ? p[s].fit.panelW() : W; }
		int panelHeight(int s) const { return p[s].fit.panelH() ? p[s].fit.panelH() : H; }
		int pollFd() const { return fd; }
		bool flipPending() const { return pending > 0; }
		bool masterAtOpen = false;	// the master was had at open() (else another program still held it after the wait)
		int failedFlips = 0, failedSets = 0;	// page flips refused, and of those not put up by a modeset either (no master)
		// the composed screens (rows of width() words) and what changed on each since the last present
		bool present(const uint32_t* const screens[2], const Damage dmg[2]);
		// Night light (nightlight.h): screen s's picture tinted as present() copies it out (none: no pass at all). A
		// change needs the whole screen presented again (the caller invalidates its canvas). tintPasses: the screens
		// tinted so far (the tests: none while it is off)
		void setTint(int s, NightTint t) { if (s == 0 || s == 1) tint[s] = t; }
		NightTint tintOf(int s) const { return tint[s & 1]; }
		// OLED care: both screens' pictures moved by (dx, dy) pixels (0 or 1) as they go out; a change needs the whole
		// screens presented again, as a tint's
		void setShift(int dx, int dy) { shiftX = dx; shiftY = dy; }
		bool shiftIs(int dx, int dy) const { return shiftX == dx && shiftY == dy; }
		// (Night light and the colour filter in a game on a lease of this device: the tint as the CRTC's colour matrix,
		// set as the panel is leased or given back and taken off when the menu draws there again; unverified on the
		// Thor's DPU, and nothing where the CRTC has no CTM. A game under sway or given the device has none of it)
		void gameTint(int s, bool on);
		// while a game holds a lease (the menu's game loops): the tints the clock asks for now; a leased screen's goes
		// to its CRTC's matrix at once, the menu's own screen (the game panel) is tinted as it is drawn. true when the
		// menu's own screen's tint changed (the caller draws it in full again)
		bool retintGame(const NightTint t[2]);
		// the tint the software pass gives a screen: none where its CRTC has it as its colour matrix already (ctmOn)
		static NightTint softTint(const NightTint& t, bool ctmOn) { return ctmOn ? NightTint() : t; }
		bool ctmOn[2] = { false, false };
		// the CRTC a game on screen s draws on: the monitor's when the top screen's game was lent it, else the panel's
		static uint32_t crtcFor(int s, bool extGame, uint32_t extCrtc, uint32_t panelCrtc) { return s == 0 && extGame && extCrtc ? extCrtc : panelCrtc; }
		bool extGame = false;
		// the top panel's refresh asked for now (refresh_top, or the battery saver's refresh-ask: refresh.h) put up while
		// the menu runs, not only at open; true when the mode changed (the caller draws the top screen in full again)
		bool refreshCheck();
		bool ctmOff(uint32_t crtc);	// (a CRTC's colour matrix taken off, where it has one set)
		uint8_t topAuto[68];	// (the top panel's mode before the refresh's choice)
		bool topAutoSet = false;	// (the top screen's game is on the monitor: lease)
		long long tintPasses = 0;
		void handleEvents();	// the flip events from pollFd()
		// after a resume or a lost master: show the current buffers again
		void restore();
		// after a game: the panels the menu owns (not a leased one) blacked at once, both buffers zeroed, the first
		// modeset up, front and pending reset. Whatever a game left on a panel (its last frame, a panel whose flip was
		// refused on the way back) is gone before the menu draws over it, so the launcher never shows stale game UI.
		void blank();
		// screen s's panel (its connector, CRTC and primary plane) leased to a program that draws on it itself (a
		// RetroArch game while the menu keeps the other panel for the game panel): the lease's fd, which is that
		// program's DRM device, or -1. present() and restore() leave the screen alone until close().
		int lease(int s);
		int leasedScreen() const { return leased; }
		// both panels leased to one program (a game that takes both, on a handheld with a Home button: the menu keeps
		// the display device, so it can come back over the game without the game ending). The lease's fd, or -1.
		int leaseBoth();
		// the menu over a leased program that is stopped (SIGSTOP): the screens in mask (bit 0 the top, bit 1 the
		// bottom) drawn by present() again, what the program had on them remembered; giveBack() puts that back, for
		// the program to go on from. Nothing but a page flip either way: no mode is set, no process starts.
		bool borrow(int mask);
		// the bottom screen's sheet: the menu on a plane of its own over the bottom panel, while the program that has
		// both panels goes on drawing under it (the Thor button's quick menu over a running game: nothing stops, the
		// top screen is never touched). leaseBoth() keeps one overlay plane out of the lease for it. sheetOpen(): false
		// when there is no such plane (the caller stops the game and borrows the panel instead). While it is open,
		// present() draws screen 1 on the sheet; sheetAt() slides it: shown 0 below the panel, 1 fully up, past 1 a
		// little above its place (a bounce's overshoot: the sheet's top rows off the panel's top edge).
		bool sheetOpen();
		void sheetAt(float shown);
		void sheetClose();
		bool sheetUp() const { return sheetOn; }
		// (a compositor's windows, kms_sdl.cpp: the sheet is a window of the menu's over the game's bottom one, raised
		// over it, and the menu composes the slide itself. What the game had on that output is put under it: false when
		// there is no picture of it (no grim), and under is left as it was)
		bool sheetUnder(std::vector<uint32_t>& under);
		void giveBack();
		int borrowed() const { return borrowMask; }
		// the screens a background app (apps.h: Discord) is shown on over the menu (1 the top, 2 the bottom): under a
		// compositor the menu's window there is left behind the app's, not made fullscreen again by the windows' check
		void appOver(int mask) { appMask = mask; }
		// the menu's own window on screen s raised over a background app's (full screen and focused): the quick menu's sheet
		// on the bottom screen while Discord is shown there. A compositor's windows only; the app comes back with its tool
		void raiseOver(int s);
		// the next presents to the compositor's windows whole (presentfull.h): the menu awake again from under an app
		void presentWhole() { for (auto& f : sdlWhole) f.soon(); }
		// the display controller's interrupt storm (VOP2 POST_BUF_EMPTY, a panel's scanout underflowing ~100k times a
		// second, seen after RetroArch's leased panel was given back): measured over 200 ms, and when it storms both
		// CRTCs are switched off and on again, the one thing that ends it. The rate after, or -1 when it was calm.
		long stormCheck();
		// the interrupts so far, for a cheap look every few seconds (-1: unknown)
		static long long vopIrqCount();
		// the screen colours' table (colors.h): on c.screen's CRTC (GAMMA_LUT), and none on the other (the display
		// controller has one table); neutral values: none on either. "" when it took, else what the kernel said
		std::string setColors(const ScreenColors& c);
		// a screenshot of what a program on a lease shows on screen s (its CRTC's scanout buffer; under a compositor,
		// grim's picture of the output): rows of 0xXXRRGGBB in out, w x h as the buffer is, rot the panel's mounting
		// (PanelFit's). False with why empty when the screen is the menu's own (its canvas is the picture); false with why
		// when the game's buffer can't be read (tiled or compressed, a format other than 32-bit RGB, no access)
		bool grabScreen(int s, std::vector<uint32_t>& out, int& w, int& h, int& rot, std::string& why);

	private:
		NightTint tint[2];
		int shiftX = 0, shiftY = 0;
		// (an external display: a monitor or TV on the USB-C port's DisplayPort, found at open(), shows the top screen's
		// picture fitted; one buffer, no flips: openExternal, kms.cpp)
		struct Ext;
		Ext* ext = nullptr;
		void openExternal(const std::string& panelType);
		void closeExternal();
		std::string panelType;	// (the panels' connector type, "DSI": what an external display isn't)
		std::vector<uint32_t> tinted[2];	// (the tinted copies present() hands on: their damaged parts are current)
		bool presentRaw(const uint32_t* const screens[2], const Damage dmg[2]);
		struct Buf { uint32_t handle = 0, fb = 0, pitch = 0; uint64_t size = 0; uint8_t* map = nullptr; };
		struct Panel { uint32_t conn = 0, crtc = 0; uint8_t mode[68]; Buf buf[2]; int front = 0; Damage missed[2]; PanelFit fit; };
		int fd = -1, W = 0, H = 0, pending = 0, leased = -1;	// (leased: 0 or 1 that screen, 2 both)
		int borrowMask = 0;			// the leased screens the menu draws on for now (borrow)
		int appMask = 0;			// (appOver)
		uint32_t theirFb[2] = { 0, 0 };	// what the lease's program showed there
		bool theirOff[2] = { false, false };	// (it had the panel off: a PC game's bottom screen)
		// (and the planes it had lit over its picture, an overlay or a cursor: off while the menu is over it, back after)
		struct TheirPlane { uint32_t plane, crtc, fb; int32_t x, y; uint32_t w, h, sx, sy, sw, sh; };
		std::vector<TheirPlane> theirPlanes;
		bool theirs(int s) const { return (leased == 2 || leased == s) && !(borrowMask & (1 << s)); }
		uint32_t sheetPlane = 0;	// (the overlay plane kept out of leaseBoth's lease)
		bool sheetOn = false, sheetDrawn = false;
		float sheetShown = 0;
		Buf sheetBuf[2];
		int sheetFront = 0;
		bool sheetPlace();
		int lightWaiting = 0;	// lightBoth's flips still to come (a member: an event late past its wait lands here)
		Panel p[2];
		bool makeBuf(Buf& b, int w, int h);
		bool sdl = false, exposed = false;
		int CW[2] = { 0, 0 }, CH[2] = { 0, 0 };
		// the screens' canvases for panels (or windows) of upright size uw x uh each (screenWidth)
		void screensFor(const int uw[2], const int uh[2]);
		void* sdlWin[2] = { nullptr, nullptr };
		PresentFull sdlWhole[2];	// (a new surface, or one owed whole presents: the whole screen handed over)
		bool holdWin = false;
		int heldWin = 0;	// (the windows a lease left up: bit 0 the top, bit 1 the bottom)
		int sdlTimer = -1;
		// (a compositor's window has no flip event: a present is a flip pending until the next refresh's time, sdlDue, so
		// the menu draws at the output's rate as on the panels, not as fast as it can; sdlPeriod from the top output's mode)
		int64_t sdlDue = 0, sdlPeriod = 16666667;
		bool sdlVsync = true;
		int sdlPaced = 0;	// (the screen whose output's refresh paces the presents: the slowest one's)	// (presents wait for the outputs' refreshes: BANANA_SDL_VSYNC=0 turns it off)
		void sdlArm(int64_t at);
		bool openSdl(const std::string& top, std::string& err);
		void sdlTouchTurns();	// (kms_sdl.cpp: each screen's touch turn, from sway's outputs)
		void closeSdl();
		bool presentSdl(const uint32_t* const screens[2], const Damage dmg[2]);
		void handleSdl();
		void blankSdl();
		int leaseSdl(int s);
		// the Thor button under a compositor (kms_sdl.cpp): leaseBoth() closes both windows and the game is a client on
		// both outputs; borrow() opens the menu's windows again over the game's (sway: fullscreen and focused, the game's
		// window that was fullscreen there remembered), giveBack() closes them and makes the game's fullscreen and focused
		// again; sheetOpen() opens the bottom window alone over a running game's
		int sdlIdx[2] = { 0, 1 };
		std::string sdlOut[2];
		int sdlRect[2][2] = { { 0, 0 }, { 0, 0 } };	// (each output's place in the compositor's layout)
		long theirCon[2] = { 0, 0 }, theirFocus = 0;	// (sway's container ids: the game's windows, and the focused one)
		bool theirFs[2] = { false, false };
		bool sdlSheet = false;
		bool sdlWindow(int s, std::string& err);
		void sdlRaise(int s);
		void sdlRemember(int s);
		void sdlRestore(int mask);
		int leaseBothSdl();
		bool borrowSdl(int mask);
		void giveBackSdl();
		bool sheetOpenSdl();
		void sheetCloseSdl();
		bool lightBoth();
		void freeBuf(Buf& b);
	};
}
