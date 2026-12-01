// banana-ui: Banana's frontend. ROCKNIXDS Pixel's engine (ui/rnds, imported unchanged) drawn in software straight
// onto the RG DS's two panels: no EmulationStation, no compositor, no GPU. It sleeps in poll() until a button, a
// finished picture or an animation step needs a frame, and gives the panels, the input devices and the sound device
// away completely while a game runs.
//
//   banana-ui [--assets DIR] [--systems FILE] [--roms DIR] [--data DIR]
//   banana-ui --headless OUTPREFIX --script "home 0; wait 2400; shot home" [--size 640x480] ...   (renders PNGs)
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "../third_party/stb_image.h"
#include "fonts.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image_write.h"

#include "screenshot.h"
#include "nightlight.h"
#include "screens.h"
#include "saver.h"
#include "screenrec.h"
#include "../rnds/RndsUI.h"
#include "input.h"
#include "home_own.h"
#include <linux/input.h>
#include "sheet.h"
#include "kms.h"
#include "cores.h"
#include "pool.h"
#include "themesync.h"
#include "library.h"
#include "soft.h"
#include <malloc.h>
#include "splash.h"
#include "arrival.h"
#include "lang.h"
#include "settings.h"
#include "notices.h"
#include "complink.h"
#include "nds/overlay.h"
#include "nds/pages_page.h"
#include "nds/session.h"
#include "gba/host.h"
#include "nds/rom.h"
#include "nds/romfile.h"
#include "nds/guide.h"
#include "recorder.h"
#include "settings_defaults.h"
#include "theme.h"
#include "vkbd.h"
#include "colors.h"
#include "zip.h"
#include "sound.h"
#include "menu.h"
#include "carts.h"
#include "layout.h"
#include "launchfx.h"
#include "ra_browse.h"
#include "nas.h"
#include "apps.h"
#ifdef __ANDROID__
#include "android_host.h"	// (the launcher app around the core: android/launcher)
#endif

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdarg>
#include <cmath>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <fcntl.h>
#include <fstream>
#include <functional>
#include <future>
#include <list>
#include <sys/stat.h>
#include <map>
#include <memory>
#include <mutex>
#include <poll.h>
#include <sstream>
#include <sys/eventfd.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#ifndef SYS_pidfd_open
#define SYS_pidfd_open 434	// (the toolchain's headers predate it; the handhelds' kernel has it)
#endif
#include <sys/inotify.h>
#include <set>
#include <sys/socket.h>
#include <linux/netlink.h>
#include <sys/wait.h>
#include <thread>
#include <time.h>
#include <unistd.h>
#include <vector>

using namespace banana;

static double nowMs()
{
	timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void logf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void logf(const char* fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	fprintf(stderr, "banana-ui: ");
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
	va_end(ap);
}

static rnds::Bitmap stbLoad(const std::string& path)
{
	rnds::Bitmap b;
	int w, h, n;
	unsigned char* p = stbi_load(path.c_str(), &w, &h, &n, 4);
	if (!p) return b;
	b.w = w; b.h = h;
	b.px.assign(p, p + (size_t)w * h * 4);
	stbi_image_free(p);
	return b;
}

// The last pictures decoded, kept a little: one box art makes several pictures, each its own job (Pixel's cartridge
// and cover, Carts' cartridge in the row, lifted and on the top screen), and decoding the PNG was most of each job's
// time. A file is known by its path, size and time (art scraped again is read again); a picture another worker is
// decoding is waited for, not decoded twice
typedef std::shared_ptr<const rnds::Bitmap> DecodedPic;
struct Decoded { std::string key; std::shared_future<DecodedPic> pic; size_t bytes; };
static std::mutex decodedLock;
static std::list<Decoded> decoded;		// the newest first
static size_t decodedBytes = 0;
static const size_t DECODED_BUDGET = 12u << 20;	// a dozen covers or so (a 500x450 one is 0.9 MB)

// (a game is starting: the memory is the game's)
static void forgetDecoded()
{
	std::lock_guard<std::mutex> l(decodedLock);
	decoded.clear();
	decodedBytes = 0;
}

// a game is starting: what the menu can make again goes (the decoded pictures, the menu's drawn ones; the memory is the
// game's). The headless "trim" op runs the same
// The memory the allocator holds free given back to the system (malloc_trim): glibc keeps what is freed in its arenas
// for later, and the menu's pictures come and go - 40-140 MB of the menu's on the AYN Thor were free memory held so
// (2026-11-18). Returns how long it took (ms). (A fixed mmap threshold gave them back as they were freed, but cost
// 5-10% more time making pictures and drawing: every picture's buffers mapped and faulted in anew)
static double heapTrim()
{
	const double t0 = nowMs();
	malloc_trim(0);
	return nowMs() - t0;
}

static void letGoForGame(Menu& ui)
{
	forgetDecoded();
	ui.trim();
	const double ms = heapTrim();
	logf("let go for the game (the heap trimmed in %.1f ms)", ms);
}

static rnds::Bitmap stbDecode(const std::string& path)
{
	struct stat st;
	if (stat(path.c_str(), &st) != 0) return rnds::Bitmap();
	std::string key = path + '\0' + std::to_string((long long)st.st_size) + ':' + std::to_string((long long)st.st_mtime) + '.' +
		std::to_string((long)st.st_mtim.tv_nsec);
	auto same = [&](const Decoded& e) { return e.key == key; };
	std::shared_future<DecodedPic> pic;
	std::promise<DecodedPic> mine;
	bool decode = false;
	{
		std::lock_guard<std::mutex> l(decodedLock);
		auto it = std::find_if(decoded.begin(), decoded.end(), same);
		if (it != decoded.end())
		{
			decoded.splice(decoded.begin(), decoded, it);
			pic = it->pic;
		}
		else
		{
			pic = mine.get_future().share();
			decoded.push_front(Decoded{ key, pic, 0 });
			decode = true;
		}
	}
	if (decode)
	{
		auto b = std::make_shared<const rnds::Bitmap>(stbLoad(path));
		mine.set_value(b);
		std::lock_guard<std::mutex> l(decodedLock);
		auto it = std::find_if(decoded.begin(), decoded.end(), same);
		if (it != decoded.end()) { it->bytes = b->px.size(); decodedBytes += it->bytes; }
		while (decodedBytes > DECODED_BUDGET && decoded.size() > 1) { decodedBytes -= decoded.back().bytes; decoded.pop_back(); }
	}
	return *pic.get();
}

// a picture's size from its header (stbi_info reads the first few KB, no decoding): the game list's cover frame is
// drawn at the picture's fitted size while the picture itself is still being decoded
static bool stbSize(const std::string& path, int& w, int& h)
{
	int n;
	return stbi_info(path.c_str(), &w, &h, &n) != 0;
}

// settings.conf: key = value lines, the image's defaults under the card's own (settings_defaults.cpp)

static std::string shellQuote(const std::string& s)
{
	std::string r = "'";
	for (char c : s) { if (c == '\'') r += "'\\''"; else r += c; }
	return r + "'";
}

static std::string replaceAll(std::string s, const std::string& from, const std::string& to);

// a background system's entry (systems.conf background = yes: Discord) started through the apps tool (apps.h) instead
// of as a game: its run line in banana-app-<id>.scope, not waited for, the menu staying up; the screen it comes up on
// the last one picked for it in the quick menu's Running list (settings.conf app_screen.<id>, the top by default).
// "" for a game
static std::string backgroundStart(const banana::SystemDef& sd, const banana::Game& g, const std::string& data)
{
	if (!sd.background) return "";
	const std::string id = banana::apps::idOf(sd.id);
	std::string scr = getConfValue(data + "/settings.conf", "app_screen." + id, "top");
	if (scr != "bottom") scr = "top";
	const std::string run = "export BANANA_ROM=" + shellQuote(g.path) + " BANANA_SYSTEM=" + shellQuote(sd.id) + "; " +
		replaceAll(replaceAll(sd.run, "%ROM%", shellQuote(g.path)), "%SYSTEM%", shellQuote(sd.id));
	return banana::apps::startCmd(id, g.title.empty() ? sd.name : g.title, g.box, scr, run);
}

// the menu covered by a background app (apps.h: Discord shown on a screen over it, no page of the menu's up - the quick
// menu draws): it goes quiet as when the handheld sleeps (no video, no screensaver, nothing drawn, the idle timers not
// counting: the owner saw the screensaver and the game's video run behind Discord's keyboard) and wakes as after a
// sleep when the app is hidden or closed. step: +1 it just became covered, -1 uncovered, 0 the same
struct MenuCover
{
	bool on = false;
	int step(bool covered) { if (covered == on) return 0; on = covered; return on ? 1 : -1; }
};
static bool menuCovered(bool appsOn, bool homeOn, bool pageOpen, const std::vector<banana::apps::App>& l)
{
	return appsOn && !homeOn && !pageOpen && banana::apps::shownMask(l) != 0;
}

// The game hooks (usr/libexec/banana/game-hook, which runs each file of game.d): told when a game starts and ends, and
// when the Home button holds it under the menu and lets it go on, so a feature that follows a game (its profile put
// back, a remapper stopped, notices kept for later) is a file of its own there and not a line here. Waited for: the
// hooks are quick by their rule. (BANANA_LIBEXEC: another libexec, the tests' stand-in.)
static void gameHook(const char* what, const std::string& system_, const std::string& rom)
{
	const char* lx = getenv("BANANA_LIBEXEC");
	const std::string tool = std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/game-hook";
	if (access(tool.c_str(), X_OK) != 0) return;
	if (system((shellQuote(tool) + " " + what + " " + shellQuote(system_) + " " + shellQuote(rom) + " >/dev/null 2>&1").c_str()) != 0) {}
}

// a system whose games ROCKNIX runs (as its frontend: its run line through run-rocknix), by its id, for the game page's
// emulator and options rows; "" for the rest
static std::string rocknixSystem(const banana::SystemDef& sys)
{
	return getenv("BANANA_ROCKNIX") && sys.run.find("run-rocknix") != std::string::npos ? sys.id : "";
}

// the emulator a ROCKNIX game runs in (its run line's --emulator=/--core=, as the game page's choice turns them:
// rocknix-options resolve), "" for the rest
static std::string rocknixEmulator(const banana::SystemDef& sys, const std::string& rom)
{
	if (rocknixSystem(sys).empty()) return "";
	auto arg = [&](const char* k) {
		size_t a = sys.run.find(k);
		if (a == std::string::npos) return std::string();
		a += strlen(k);
		return sys.run.substr(a, sys.run.find(' ', a) - a);
	};
	std::string emu = arg("--emulator="), core = arg("--core=");
	const char* o = getenv("BANANA_ROCKNIX_OPTIONS");
	const std::string tool = o && *o ? o : "/usr/libexec/banana/rocknix-options";
	if (FILE* f = popen((shellQuote(tool) + " resolve " + shellQuote(sys.id) + " " + shellQuote(rom.substr(rom.rfind('/') + 1)) + " " +
		shellQuote(emu) + " " + shellQuote(core) + " 2>/dev/null").c_str(), "r"))
	{
		char buf[256] = "";
		if (fgets(buf, sizeof buf, f) && buf[0] && buf[0] != ' ') emu = std::string(buf, strcspn(buf, " \n"));
		pclose(f);
	}
	return emu;
}

static std::string replaceAll(std::string s, const std::string& from, const std::string& to)
{
	for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, from.size(), to);
	return s;
}

// ---- the Source with a few host settings on top -------------------------------------------------------------------
// a game's own page (X on a game in the library; Settings' game page) for game g of the current shelf
static void openGamePage(banana::Settings& st, Library& lib, int g)
{
	const std::string& path = lib.gameAt(g).path;
	const std::string key = lib.gameKey(g);
	const auto t = lib.gameTitles(key);
	const std::string rx = rocknixSystem(lib.systemOf(g));
	st.openGame(lib.gameAt(g).title, path.substr(path.rfind('/') + 1), lib.systemOf(g).id == "nds" && rx.empty(), key, t.name, t.sort, path,
		lib.gameAt(g).scraped, rx, lib.systemOf(g).id);
}

struct Host : Library
{
	using Library::Library;
	bool motion = true;
	bool topMotion() override { return motion; }
	std::string batteryShown = "icon";		// "icon", or "text": the percentage too
	std::string batteryMode() override { return batteryShown; }
};

// ---- the workers that decode and fit pictures off the main thread -----------------------------------------------
// A few threads (one fewer than the cores, at most three), so scrolling through a big library keeps up with its
// pictures; niced, so the frames' thread is never the one kept waiting for a core
struct Worker
{
	std::shared_ptr<Menu> ui;	// (shared: a menu doing its own locking is kept alive by the job running without uiLock)
	std::mutex uiLock, wlock;
	std::condition_variable cv;
	bool stop = false;
	uint64_t kicks = 0;		// jobs queued: each thread works until the queue is empty once it sees a new one
	int wakeFd = -1;		// eventfd: a job finished, the main loop has something to upload
	std::vector<std::thread> th;

	void start(std::shared_ptr<Menu> u)
	{
		ui = u;
		wakeFd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
		ui->setNotifiers([this] { kick(); }, [this] { uint64_t one = 1; if (write(wakeFd, &one, 8) < 0) {} });
		int n = std::max(1, std::min(3, (int)std::thread::hardware_concurrency() - 1));
		for (int i = 0; i < n; i++) th.emplace_back([this] { run(); });
	}
	// a new UI (the theme changed): called with uiLock held
	void attach(std::shared_ptr<Menu> u)
	{
		ui = u;
		ui->setNotifiers([this] { kick(); }, [this] { uint64_t one = 1; if (write(wakeFd, &one, 8) < 0) {} });
	}
	void kick()
	{
		{ std::lock_guard<std::mutex> l(wlock); kicks++; }
		cv.notify_all();
	}
	void run()
	{
		// (on the slow cores where the chip has them, out of the frames' way: cores.h)
		banana::cores::workerThread();
		setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), banana::cores::split().slow.empty() ? 5 : 10);
		uint64_t seen = 0;
		for (;;)
		{
			{
				std::unique_lock<std::mutex> l(wlock);
				cv.wait(l, [&] { return stop || kicks != seen; });
				if (stop) return;
				seen = kicks;
			}
			for (;;)
			{
				{ std::lock_guard<std::mutex> l(wlock); if (stop) return; }
				std::shared_ptr<Menu> u;
				bool more;
				{
					std::unique_lock<std::mutex> l(uiLock);
					u = ui;
					// a menu that guards its own state (both do: their jobs only share the queue) works without the
					// lock the frames need; one that didn't would work with it
					if (u->ownLocking()) l.unlock();
					banana::cores::workerThread();	// (its cores for this picture: cores.h)
					more = u->workOnce();
				}
				if (!more) break;
			}
		}
	}
	void finish()
	{
		{ std::lock_guard<std::mutex> l(wlock); stop = true; }
		cv.notify_all();
		for (auto& t : th) if (t.joinable()) t.join();
		if (wakeFd >= 0) close(wakeFd);
	}
};

// ---- signals: a self-pipe ---------------------------------------------------------------------------------------
static int sigPipe[2] = { -1, -1 };
static void onSignal(int sig)
{
	char c = (char)sig;
	int e = errno;
	if (write(sigPipe[1], &c, 1) < 0) {}
	errno = e;
}

struct Options
{
	std::string assets = "/usr/share/banana/rnds", splash = "/usr/share/banana/splash", banana = "/usr/share/banana/banana";
	std::string systems = "/etc/banana/systems.conf", roms = "/data/roms", data = "/data/banana";
	std::string top = "DSI-2", touch = "fe5e0000.i2c";
	std::string headless, script;
	std::string theme;		// --theme FILE: that theme's .json instead of the settings' (a theme being made)
	int w = 640, h = 480;
	int sw[2] = { 0, 0 }, sh[2] = { 0, 0 };	// --screens: each screen's own size (headless)
};

static std::string envOr(const char* name, const std::string& def)
{
	const char* v = getenv(name);
	return v && *v ? v : def;
}

// ---- held buttons repeat, like a list in any frontend -----------------------------------------------------------
struct Repeat
{
	Key key = Key::NONE;
	double since = 0, last = 0;
	bool due(double now)
	{
		if (key == Key::NONE) return false;
		double held = now - since, gap = held > 1500 ? 60 : 120;
		if (held < 400 || now - last < gap) return false;
		last = now;
		return true;
	}
	int wait(double now) const
	{
		if (key == Key::NONE) return -1;
		double held = now - since;
		if (held < 400) return (int)std::ceil(400 - held);
		double gap = held > 1500 ? 60 : 120;
		return (int)std::max(0.0, std::ceil(last + gap - now));
	}
};

static bool uiButton(Key k, rnds::UI::Button& b)
{
	switch (k)
	{
	case Key::LEFT: b = rnds::UI::LEFT; return true;
	case Key::RIGHT: b = rnds::UI::RIGHT; return true;
	case Key::UP: b = rnds::UI::UP; return true;
	case Key::DOWN: b = rnds::UI::DOWN; return true;
	case Key::A: b = rnds::UI::A; return true;
	case Key::B: b = rnds::UI::B; return true;
	case Key::X: b = rnds::UI::X; return true;
	case Key::Y: b = rnds::UI::Y; return true;
	case Key::L: b = rnds::UI::L; return true;
	case Key::R: b = rnds::UI::R; return true;
	default: return false;
	}
}

static const char* soundOf(Key k, rnds::UI::View before, rnds::UI::View after)
{
	switch (k)
	{
	case Key::LEFT: case Key::RIGHT: case Key::UP: case Key::DOWN: case Key::L: case Key::R: return "scroll";
	case Key::A: return after == rnds::UI::LAUNCH && before != rnds::UI::LAUNCH ? "ready" : "select";
	case Key::B: return "back";
	case Key::Y: return "fav";
	case Key::X: return "select";
	default: return nullptr;
	}
}

// a tile whose run is "banana:<page>" is one of the menu's own pages (systems.conf's [files]), not a program: A or X
// on it opens the page at once, with no cartridge going in, and a launch of its entry (by touch, or the Carts and
// layout themes' own start of an app) does the same. The page's name, or "" for a program
// (the PC games shelf opens its hub where the image has one: openPage says no where it hasn't, and the shelf opens)
static std::string internalPage(const SystemDef& sd) { return sd.run.compare(0, 7, "banana:") == 0 ? sd.run.substr(7) : sd.id == "pc" ? "pcgames" : ""; }

// a PC game's entry that can start (its "exe =" line: on the card, its program known): it starts as any game does,
// not through the PC games page - on the Thor's Steam tab every A on a game opened that page, and its Play opened it
// again (the owner's DUSK, 2026-11-23). One without (a Steam game not downloaded yet) still opens the page, its download
static bool pcPlayable(const std::string& path)
{
	if (path.size() < 3 || strcasecmp(path.c_str() + path.size() - 3, ".pc") != 0) return false;
	std::ifstream f(path);
	for (std::string l; std::getline(f, l);)
	{
		const size_t k = l.find_first_not_of(" \t");
		if (k == std::string::npos || l.compare(k, 3, "exe") != 0) continue;
		const size_t eq = l.find('=', k + 3);
		if (eq != std::string::npos && l.find_first_not_of(" \t\r", eq + 1) != std::string::npos && l.find_first_not_of(" \t", k + 3) == eq) return true;
	}
	return false;
}
// the page a launch of game g opens ("" to start it)
static std::string launchPage(Host& lib, int g)
{
	std::string page = internalPage(lib.systemOf(g));
	if (page == "pcgames" && pcPlayable(lib.gameAt(g).path)) page.clear();
	return page;
}

// opens that page on the settings screen; false for a name no page has
static bool openPage(Settings& st, const std::string& page)
{
	if (page == "files") { st.openFiles(); return true; }
	if (page == "bshare") { st.openBshare(); return true; }
	// the quick menu (the Home button held while a game runs): the screens' brightness, the volume, the game's
	// performance mode, the fan and the stick lights (settings_quick.cpp), on the bottom screen
	if (page == "quick") { st.openQuick(); return true; }
	if (page == "pcgames") { if (!st.pcHub()) return false; st.openPcGames(); return true; }
	// (stream A: its pages opened by name)
	// (stream B: its pages opened by name)
	if (page == "fancurve") { st.openFanCurve(); return true; }
	if (page == "battery") { if (!Settings::batteryPage()) return false; st.openBattery(); return true; }
	// (stream C: its pages opened by name)
	if (page == "controls") { st.openControls(); return true; }
	// (stream D: its pages opened by name)
	if (page == "notices") { st.openNotices(); return true; }
	if (page == "datetime") { st.openDateTime(); return true; }
	if (page == "storage") { st.openStorage(); return true; }
	return false;
}

// the theme's "friends": the Steam friends online in the steam tool's list, -1 with no list (not signed in), -2 with no
// Friends page on this handheld. The list's file looked at once in a while (its time; read only when that changed)
static bool friendsCount(const Settings& st, double now, bool force = false)
{
	static double next = 0;
	static long long seen = -1;
	if (!force && now < next) return false;
	next = now + 5000;
	const int was = rnds::friendsOnline;
	if (!st.friendsAvailable()) rnds::friendsOnline = -2;
	else
	{
		struct stat sb;
		const std::string f = Settings::friendsFile();
		const long long mt = stat(f.c_str(), &sb) == 0 ? (long long)sb.st_mtime : 0;
		if (mt == seen && !force) return false;
		seen = mt;
		rnds::friendsOnline = mt ? banana::friends::onlineCount(banana::friends::load(f)) : -1;
	}
	return rnds::friendsOnline != was;
}

// what a theme's tap or button asked of the host (Menu::takeRequest, E15: the dock's app shortcuts), done: "open:<id>"
// as A on that system's home tile (its own page: Files, Bshare, PC games; else its shelf), "settings", "search" (the
// keyboard, as SELECT), "quick" (the quick menu). What was done, for the log ("" nothing asked). variant: the theme, for
// Settings' look ("" as it is)
template <class U> static std::string uiRequest(U& ui, Settings& st, Host& lib, const std::string& variant)
{
	const std::string rq = ui.takeRequest();
	if (rq.empty()) return "";
	ui.touchCancel();
	if (!variant.empty()) st.setVariant(variant);
	if (rq == "settings") { st.open(); return "settings open"; }
	if (rq == "search") { st.openSearch(lib.searchQuery()); return "search open"; }
	if (rq == "quick") return openPage(st, "quick") ? "quick open" : "quick: none";
	if (rq.compare(0, 5, "open:") == 0)
	{
		const std::string id = rq.substr(5);
		for (int i = 0; i < lib.systemCount(); i++)
		{
			if (lib.shelf(i).def.id != id) continue;
			const std::string pg = internalPage(lib.shelf(i).def);
			if (!pg.empty() && openPage(st, pg)) return pg + " open";
			ui.setHome(i);
			ui.press(rnds::UI::A);
			return id + " opened";
		}
		return id + ": not on the shelf";
	}
	return rq + ": not a request";
}

// a favourite starred or unstarred: once the shelf shows, the Favorites collection and the favourite systems are put
// right, and the cursor stays on the system it was on
template <class U> static bool rearrange(Host& lib, U& ui)
{
	if (!lib.favouritesChanged() || ui.view() != rnds::UI::HOME) return false;
	int at = ui.systemIndex();
	std::string id = at >= 0 && at < lib.systemCount() ? lib.shelf(at).def.id : "";
	lib.arrange();
	int to = 0;
	for (int i = 0; i < lib.systemCount(); i++)
		if (lib.shelf(i).def.id == id) to = i;
	ui.dataChanged();
	ui.setHome(to);
	return true;
}

// ---- games copied onto the card while the menu runs (file sharing) ------------------------------------------------
// inotify on the ROM folders; the library is read again once the copying has been quiet for 2 s, and only while the
// menu shows its home screen (a game list under the cursor isn't reshuffled)
struct RomWatch
{
	int fd = -1;
	double due = 0;
	std::map<int, std::string> dirOf;	// each watch's folder
	static constexpr uint32_t EVENTS = IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_CLOSE_WRITE;
	void add(const std::string& d)
	{
		int wd = inotify_add_watch(fd, d.c_str(), EVENTS);
		if (wd >= 0) dirOf[wd] = d;
	}
	void watch(const std::vector<std::string>& dirs)
	{
		if (fd < 0) fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
		if (fd < 0) return;
		for (auto& d : dirs) add(d);	// a folder that isn't there yet is caught by its parent's watch, then added here
	}
	void read(double now)
	{
		alignas(inotify_event) char buf[4096];
		bool any = false;
		for (ssize_t n; (n = ::read(fd, buf, sizeof buf)) > 0;)
		{
			any = true;
			// a folder made or moved in (a game folder copied over file sharing): watched at once, so the games
			// copied into it afterwards are seen too (the rescan 2 s after the folder came may find it still empty)
			for (char* p = buf; p < buf + n;)
			{
				auto* e = (inotify_event*)p;
				auto it = dirOf.find(e->wd);
				if (it != dirOf.end())
				{
					changed.insert(it->second);
				}
				if ((e->mask & IN_ISDIR) && (e->mask & (IN_CREATE | IN_MOVED_TO)) && e->len && it != dirOf.end() && e->name[0] != '.')
					add(it->second + "/" + e->name);
				// what started a new wait, in the log (the owner saw "Looking for games" after every game and
				// nothing here showed why)
				if (due == 0 && !logged && it != dirOf.end())
				{
					logf("games folder changed: %s/%s (mask 0x%x)", it->second.c_str(), e->len ? e->name : "", e->mask);
					logged = true;
				}
				p += sizeof(inotify_event) + e->len;
			}
		}
		if (any) due = now + 2000;
	}
	bool logged = false;	// this wait's first change logged
	std::set<std::string> changed;	// the folders changed since the last rescan (systems.conf's "changed" commands)
	// systems.conf's "changed" commands: in the background, detached from the menu
	static void run(const std::vector<std::string>& cmds, const char* why)
	{
		for (auto& cmd : cmds)
		{
			logf("%s: %s", why, cmd.c_str());
			if (system(("( " + cmd + " ) </dev/null >/dev/null 2>&1 &").c_str()) != 0) {}
		}
	}
};

// ---- boot timing: seconds since the kernel started, for logs/boot.txt (rcS gathers /run/banana/boot-times) ------
static void bootMark(const char* what)
{
	timespec t;
	clock_gettime(CLOCK_BOOTTIME, &t);
	double s = t.tv_sec + t.tv_nsec / 1e9;
	logf("%s at %.2f s after the kernel started", what, s);
	if (FILE* f = fopen("/run/banana/boot-times", "a")) { fprintf(f, "%-28s %6.2f s\n", what, s); fclose(f); }
}

// ---- the low-battery notice ---------------------------------------------------------------------------------------
// At 20% (the LED turns red), 10% and 5% (it blinks), on the battery: a notice over the top panel for 8 s, which any
// button hides. Each step once, until the charger has been on; a step passed during a game shows when the menu is
// back. bananad does the shutting down (battery_shutdown_percent); this only says it is coming.
struct LowBattery
{
	int shownStep = 101, percent = -1;
	double until = 0;
	std::string title, body;

	bool showing(double now) const { return until > now; }
	// true when the notice came or went
	bool check(const Library::Power& p, int shutdownAt, double now)
	{
		if (p.percent < 0) return false;
		if (p.charging)
		{
			shownStep = 101;
			return hide(now);
		}
		int step = p.percent <= 5 ? 5 : p.percent <= 10 ? 10 : p.percent <= 20 ? 20 : 0;
		if (!step || step >= shownStep) return false;
		shownStep = step;
		percent = p.percent;
		until = now + 8000;
		std::string off = std::to_string(shutdownAt) + "%";
		if (step == 5)
		{
			title = "Battery nearly empty: " + std::to_string(percent) + "%";
			body = "Save your game now. At " + off + " Banana closes it and shuts down.";
		}
		else
		{
			title = "Battery low: " + std::to_string(percent) + "%";
			body = step == 10 ? "Plug in the charger soon. At " + off + " Banana closes the game and shuts down."
				: "Time to find the charger.";
		}
		return true;
	}
	bool hide(double now)
	{
		bool was = showing(now);
		until = 0;
		return was;
	}
};

// the battery empty where the menu itself shuts the handheld down (ROCKNIX, BANANA_ROCKNIX: no bananad there, and its
// own powerstate only warns): as bananad does, two readings in a row at or under battery_shutdown_percent while
// discharging (one is a load spike), a minute apart on the device; never on the charger, nor plugged in and full
struct BatteryEmpty
{
	int low = 0;
	bool fired = false;
	double next = 0;	// (the device's loops: the next reading)
	// one reading: true once, when it is time to shut down
	bool reading(const Library::Power& p, int shutdownAt)
	{
		if (fired) return false;
		low = p.discharging && p.percent >= 0 && p.percent <= shutdownAt ? low + 1 : 0;
		return fired = low >= 2;
	}
};

// The menu's idle dim and sleep as ROCKNIX's frontend (no bananad: Settings > Sleep & power's Dim when idle and Sleep
// when idle, settings.conf idle_dim_minutes / idle_sleep_minutes, 0 or unset off). Counted while the menu itself is up
// with no press or touch; not in a game (its own loop) nor over a paused one (Home): ROCKNIX's wake thaws every frozen
// process, the paused game's too. The dim is the backlight tool's (dim 30 / undim: the user's level untouched), the
// sleep handheld sleep-now (ROCKNIX's power-key sleep), the screens back up before it. Once asleep it doesn't ask
// again until a press (another sleep-now would be ROCKNIX's power toggle: a wake)
struct MenuIdle
{
	enum Act { NONE, DIM, UNDIM, SLEEP };
	double dimMs = 0, sleepMs = 0, last = 0;
	bool dimmed = false, slept = false;
	void configure(double dimMin, double sleepMin, double now)
	{
		dimMs = std::max(0.0, dimMin) * 60000; sleepMs = std::max(0.0, sleepMin) * 60000; last = now; slept = false;
	}
	bool dimFirst() const { return dimMs > 0 && (sleepMs <= 0 || dimMs < sleepMs); }
	Act activity(double now)
	{
		last = now; slept = false;
		if (dimmed) { dimmed = false; return UNDIM; }
		return NONE;
	}
	Act tick(double now)
	{
		if (slept) return NONE;
		if (sleepMs > 0 && now - last >= sleepMs) { slept = true; return SLEEP; }
		if (dimFirst() && !dimmed && now - last >= dimMs) { dimmed = true; return DIM; }
		return NONE;
	}
	// ms until tick() has work; -1 none
	int wake(double now) const
	{
		if (slept) return -1;
		double due = sleepMs > 0 ? last + sleepMs : -1;
		if (dimFirst() && !dimmed) due = due < 0 ? last + dimMs : std::min(due, last + dimMs);
		return due < 0 ? -1 : std::max(1, (int)(due - now + 1));
	}
};
// a program with its arguments, no shell; waited for, or left in the background (setsid, not a child of the menu's)
static void runArgv(const std::vector<std::string>& argv, bool wait)
{
	pid_t p = fork();
	if (p == 0)
	{
		if (!wait && fork() != 0) _exit(0);
		if (!wait) setsid();
		int nul = open("/dev/null", O_RDWR);
		if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
		std::vector<char*> a;
		for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
		a.push_back(nullptr);
		execv(a[0], a.data());
		_exit(127);
	}
	if (p > 0) while (waitpid(p, nullptr, 0) < 0 && errno == EINTR) {}
}
static std::string toolPath(const char* env, const char* def)
{
	const char* e = getenv(env);	// (the tests' stand-ins)
	return e && *e ? e : def;
}
static void idleConfigure(MenuIdle& m, const std::string& data, double now)
{
	auto minutes = [&](const char* k) { return atof(getConfValue(data + "/settings.conf", k, getConfValue("/etc/banana/settings.conf", k, "0")).c_str()); };
	if (getenv("BANANA_ROCKNIX")) m.configure(minutes("idle_dim_minutes"), minutes("idle_sleep_minutes"), now);
	else m.configure(0, 0, now);	// (the RG DS and BananaOS's own Thor image: bananad's timers)
}
// what tick() or activity() asked for, done; own(): the menu changed the brightness itself (no level card for it)
static void idleDo(MenuIdle& m, MenuIdle::Act a, const std::function<void()>& own)
{
	if (a == MenuIdle::NONE) return;
	const std::string bl = toolPath("BANANA_BACKLIGHT_TOOL", "/usr/libexec/banana/backlight");
	if (a == MenuIdle::DIM) { own(); runArgv({ bl, "dim", "30" }, true); logf("idle: dim (%.0f s untouched)", m.dimMs / 1000); return; }
	if (a == MenuIdle::UNDIM || (a == MenuIdle::SLEEP && m.dimmed))
	{
		m.dimmed = false;
		own(); runArgv({ bl, "undim" }, true); logf("idle: undim");
	}
	if (a == MenuIdle::SLEEP)
	{
		runArgv({ toolPath("BANANA_HANDHELD", "/usr/libexec/banana/handheld"), "sleep-now" }, false);
		logf("idle: sleep (%.0f s untouched)", m.sleepMs / 1000);
	}
}

// Bshare's news (its helper's files, settings_bshare.cpp): a device asking to send, a transfer done or declined;
// shown as the battery's notice is (the banner at the top, 4 s, any press hides it), looked at once a second
struct BshareNotice
{
	std::string title, body;
	int sign = 1;			// Settings::banner's
	uint32_t accent = 0x6ad07a;
	double until = 0, lookedAt = -1e9;
	std::string bsReq, bsRecv = "?", bsSend = "?";	// the request, receive and send, as last read ("?": not yet)
	bool showing(double now) const { return until > now; }
	bool hide(double now) { bool was = showing(now); until = 0; return was; }
	void show(const std::string& t, const std::string& b, int sg, uint32_t acc, double now)
	{
		title = t; body = b; sign = sg; accent = acc; until = now + 4000;
	}
	// true when a new one came
	bool check(double now)
	{
		if (now - lookedAt < 1000) return false;
		lookedAt = now;
		bool came = false;
		const char* run = getenv("BSHARE_RUN");
		std::string dir = run && *run ? run : "/run/banana";
		auto read = [&](const char* n) { std::ifstream f(dir + "/" + n); std::stringstream s; s << f.rdbuf(); return s.str(); };
		auto cols = [](const std::string& l) { std::vector<std::string> c; std::stringstream s(l); std::string x; while (std::getline(s, x, '\t')) c.push_back(x); return c; };
		std::string req = read("bshare-request");
		if (req != bsReq)
		{
			std::string from, n;
			std::stringstream in(req);
			std::string l;
			while (std::getline(in, l)) { auto c = cols(l); if (c.size() >= 2 && c[0] == "from") from = c[1]; if (c.size() >= 2 && c[0] == "files") n = c[1]; }
			if (!req.empty()) { show(from + " wants to send " + n + (n == "1" ? " file" : " files"), "Open Bshare to accept.", 3, 0x4a9bff, now); came = true; }
			bsReq = req;
		}
		std::string rc = read("bshare-receive");
		if (rc != bsRecv)
		{
			auto c = cols(rc.substr(0, rc.find('\n')));
			if (bsRecv != "?" && c.size() >= 7 && (c[0] == "done" || c[0] == "partly"))
			{
				show("Received " + c[2] + (c[2] == "1" ? " file" : " files") + " from " + c[1],
					c[6] == "received" ? "In banana/received." : c[6] == "games" || c[6] == "both" ? "Games went into their system's folder." : "In " + c[6] + ".", 1, 0x6fdc87, now);
				came = true;
			}
			bsRecv = rc;
		}
		std::string sc = read("bshare-send");
		if (sc != bsSend)
		{
			auto c = cols(sc.substr(0, sc.find('\n')));
			if (bsSend != "?" && c.size() >= 4 && c[0] == "done") { show("Sent " + c[3] + (c[3] == "1" ? " file" : " files") + " to " + c[1], "", 1, 0x6fdc87, now); came = true; }
			if (bsSend != "?" && c.size() >= 2 && c[0] == "declined") { show(c[1] + " said no", "Nothing was sent.", 2, 0xffb340, now); came = true; }
			bsSend = sc;
		}
		return came;
	}
};

// Files' downloads and unpackings (banana-fetch's runner, settings_servers.cpp): a job finished, said whatever the menu
// shows, as Bshare's news is (the banner at the top, 4 s, any press hides it). The runner says so in
// /run/banana/fetch.finished, which the launch watch hears; the finished jobs not seen yet are counted (the first look
// only notes the ones there already: a job finished before the menu started isn't news)
// what the system has to tell the user once, as a banner over the top screen: an update that didn't start and was rolled
// back (banana-slot's banana/updates/.rolled-back: "<new version> <new slot> <old version> <old slot>"), a PC game that ran
// out of memory or was short of it (pc-memory's /run/banana/pc-memory.state: "oom <game> <MB used at the peak>" or
// "pressure <game> <MB available> <full avg10>"). Each file is read and removed: said once. Looked at every 5 s at most
struct SystemNotice
{
	std::string title, body;
	int sign = 3;
	uint32_t accent = 0xffb020;
	double until = 0, lookedAt = -1e9;
	bool showing(double now) const { return until > now; }
	bool hide(double now) { bool was = showing(now); until = 0; return was; }
	static bool readLine(const std::string& path, std::string& line)
	{
		std::ifstream f(path);
		return f && std::getline(f, line) && !line.empty();
	}
	// true when there is something new to say (now showing)
	bool check(const std::string& data, const std::string& run, double now, bool force = false)
	{
		if (!force && now - lookedAt < 5000) return false;
		lookedAt = now;
		std::string line;
		const std::string rb = data + "/updates/.rolled-back";
		if (readLine(rb, line))
		{
			std::istringstream ls(line);
			std::string nv, ns, ov, os;
			ls >> nv >> ns >> ov >> os;
			// (said once; kept as the last one for Settings > System > Update's line, which names it until a newer one)
			if (rename(rb.c_str(), (data + "/updates/last-rollback").c_str()) != 0) unlink(rb.c_str());
			if (!nv.empty() && !ov.empty())
			{
				char b[256];
				title = "The update didn't start";
				snprintf(b, sizeof b, "Banana %s didn't start, so the handheld went back to %s.", nv.c_str(), ov.c_str());
				body = b;
				sign = 3; accent = 0xffb020; until = now + 10000;
				return true;
			}
		}
		const std::string pm = run + "/pc-memory.state";
		if (readLine(pm, line))
		{
			unlink(pm.c_str());
			// (the game's name may have spaces: the first word is the kind, the last one or two are numbers)
			std::istringstream ls(line);
			std::vector<std::string> w;
			for (std::string x; ls >> x; ) w.push_back(x);
			const bool oom = !w.empty() && w[0] == "oom" && w.size() >= 3, pressure = !w.empty() && w[0] == "pressure" && w.size() >= 4;
			if (!oom && !pressure) return false;
			std::string game;
			for (size_t i = 1; i + (oom ? 1 : 2) < w.size(); i++) game += (game.empty() ? "" : " ") + w[i];
			char b[256];
			if (oom)
			{
				const double gb = atof(w.back().c_str()) / 1024;
				snprintf(b, sizeof b, "%s ran out of memory", game.c_str());
				title = b;
				snprintf(b, sizeof b, "It used about %.1f GB, all the handheld had, and was stopped.", gb);
				body = b;
				sign = 2; accent = 0xff6b6b;
			}
			else
			{
				snprintf(b, sizeof b, "%s was short of memory", game.c_str());
				title = b;
				body = "It slowed down while the memory ran out. A lighter preset in its sheet can help.";
				sign = 3; accent = 0xffb020;
			}
			until = now + 10000;
			return true;
		}
		return false;
	}
};

struct FetchNotice
{
	std::string title, body;
	int sign = 1;
	uint32_t accent = 0x6ad07a;
	double until = 0;
	std::set<std::string> seen;
	bool looked = false;
	bool showing(double now) const { return until > now; }
	bool hide(double now) { bool was = showing(now); until = 0; return was; }
	// true when a job finished since the last look
	bool check(const std::string& data, double now)
	{
		std::vector<std::string> done = fetch::finishedJobs(fetch::Paths::fromEnv(data).jobs());
		bool first = !looked;
		looked = true;
		fetch::Status st;
		int jobs = 0, unpacks = 0;
		std::string name;
		for (auto& f : done)
		{
			if (!seen.insert(f).second || first) continue;
			fetch::Job j;
			if (!fetch::readJob(f, j)) continue;
			fetch::Status s = fetch::summary(j, fetch::readOutcomes(f + ".done"));
			st.downloaded += s.downloaded;
			st.unpacked += s.unpacked;
			st.packed += s.packed;
			st.failed += s.failed;
			name = j.title;
			jobs++;
			if (j.server.empty()) unpacks++;
		}
		if (!jobs) return false;
		std::string what;
		auto part = [&](int n, const char* word) { if (n > 0) what += (what.empty() ? "" : ", ") + std::to_string(n) + " " + word; };
		part(st.downloaded, "downloaded");
		part(st.unpacked, "unpacked");
		part(st.packed, "left packed");
		part(st.failed, "failed");
		std::string kind = unpacks == jobs ? "Unpacked" : "Downloaded";
		title = (jobs > 1 ? std::to_string(jobs) + " jobs done" : name) + (st.failed ? ": not all of it" : "");
		body = (what.empty() ? "Nothing new" : what) + ". In Files.";
		// (an unpacking's title says it already: "Unpack Delta.zip")
		if (!st.failed && jobs == 1) title = unpacks ? "Unpacked" + (name.compare(0, 7, "Unpack ") == 0 ? name.substr(6) : ": " + name) : kind + ": " + name;
		sign = st.failed ? 2 : 1;
		accent = st.failed ? 0xffb340 : 0x6fdc87;
		until = now + 4000;
		return true;
	}
};

static int shutdownPercent(const std::string& data)
{
	return atoi(getConfValue(data + "/bananad.conf", "battery_shutdown_percent",
		getConfValue("/etc/banana/bananad.conf", "battery_shutdown_percent", "3")).c_str());
}

// a game in the library by its path, launched as A on it in its own system's shelf would (false: not in the library)
static bool launchPath(Host& lib, const std::string& want)
{
	for (int s = 0; s < lib.systemCount(); s++)
		for (int i = 0; i < (int)lib.shelf(s).games.size(); i++)
			if (lib.shelf(s).games[i].path == want && !lib.shelf(s).favorites) { lib.openLibrary(s); lib.launch(i); return true; }
	return false;
}

// Settings > Sleep & power > Power off after sleeping: bananad saved the game's resume state and shut the handheld
// down, naming the game in banana/resume-boot ("rom=", "emulator=" lines). It starts again once, at this boot: the
// marker goes first (a game that fails at once isn't started at every boot), and once (/run/banana/resume-once) names
// it for its launcher, which loads the resume state then, Quick resume on or off. (once null: the headless test.)
// A game on the second SD card isn't in the library yet at boot (bananad's sd2 mounts it beside the menu's start: QA
// #8, back on the home row): it is kept in later and tried again after each new read of the games, for 30 s or until
// a press (the menu is someone's by then).
struct ResumeLater
{
	std::string rom, emu;
	double until = 0;	// (0: nothing waiting)
	double next = 0;	// the next look for its file
};

static bool resumeLaunch(Host& lib, const std::string& rom, const std::string& emu, const char* once)
{
	if (once) std::ofstream(once) << rom << "\n";
	if (launchPath(lib, rom)) { logf("resume after power-off: %s (%s)", rom.c_str(), emu.c_str()); return true; }
	if (once) unlink(once);
	return false;
}

static void resumeAfterPoweroff(Host& lib, const std::string& data, const char* once, ResumeLater* later = nullptr, double now = 0)
{
	const std::string path = data + "/resume-boot";
	std::string rom, emu, ln;
	{
		std::ifstream f(path);
		if (!f) return;
		while (std::getline(f, ln))
		{
			if (ln.compare(0, 4, "rom=") == 0) rom = ln.substr(4);
			else if (ln.compare(0, 9, "emulator=") == 0) emu = ln.substr(9);
		}
	}
	unlink(path.c_str());
	sync();
	if (rom.empty() || resumeLaunch(lib, rom, emu, once)) return;
	if (later && rom.compare(0, 9, "/run/sd2/") == 0)
	{
		*later = { rom, emu, now + 30000 };
		logf("resume after power-off: %s is on the second SD card, waiting for its games", rom.c_str());
	}
	else logf("resume after power-off: no game at %s", rom.c_str());
}

// a game found again by the shelf it was started from and its file, and that shelf made the current one: its place
// there, or -1 when it is gone. A running game is known by these and not by its index: the Home button's menu over it
// opens other shelves and reads the card again (a collection that went meanwhile, a search: its own system's shelf)
static int findGame(Host& lib, const std::string& shelfId, const std::string& path)
{
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < lib.systemCount(); i++)
		{
			const auto& sh = lib.shelf(i);
			if (pass == 0 ? sh.def.id != shelfId : sh.favorites) continue;
			for (size_t g = 0; g < sh.games.size(); g++)
				if (sh.games[g].path == path) { lib.openLibrary(i); return (int)g; }
		}
	return -1;
}

// ---- the card read again when its games changed -------------------------------------------------------------------
// where that may happen: the home screen; on the Thor's tabs home, whose home is a system's games (the LIBRARY view),
// there too - it was never read again there until the menu restarted (stress sweep, 2026-11-19)
static bool rescanView(const Library& lib, const Menu& ui)
{
	return ui.view() == rnds::UI::HOME || (lib.tabsHome() && ui.view() == rnds::UI::LIBRARY);
}
// the card read again, the menu where it was: the same system; in the tabs home's list the same game (by its file:
// a game copied in before it moves it down the list)
static void rescanKeep(Library& lib, Menu& ui)
{
	const bool inList = ui.view() == rnds::UI::LIBRARY;
	std::string id = lib.systemCount() ? lib.shelf(ui.systemIndex()).def.id : "";
	std::string picked;
	if (inList && lib.systemCount())
	{
		const auto& sh = lib.shelf(ui.systemIndex());
		int gi = ui.gameIndex();
		if (gi >= 0 && gi < (int)sh.games.size()) picked = sh.games[gi].path;
	}
	lib.scan();
	int at = 0;
	for (int i = 0; i < lib.systemCount(); i++) if (lib.shelf(i).def.id == id) at = i;
	ui.dataChanged();
	if (inList && lib.systemCount())
	{
		int g = 0;
		const auto& sh = lib.shelf(at);
		for (int i = 0; i < (int)sh.games.size(); i++) if (sh.games[i].path == picked) g = i;
		ui.setLibrary(at, g);
	}
	else ui.setHome(at);
}

// ---- headless: the same UI rendered to PNGs, for tests and screenshots ------------------------------------------
// a game deleted on its page (Settings::DELETED): the card read again, back in the same system's list on the game
// after it (the home row when that list is now empty), and what went in the log
template <class U> static void afterDelete(Host& lib, U& ui, const std::vector<std::string>& gone)
{
	std::string id = lib.systemCount() ? lib.shelf(ui.systemIndex()).def.id : "";
	int g = ui.gameIndex();
	for (auto& f : gone) logf("deleted %s", f.c_str());
	lib.scan();
	ui.dataChanged();
	for (int i = 0; i < lib.systemCount(); i++)
		if (lib.shelf(i).def.id == id)
		{
			int n = lib.openLibrary(i) >= 0 ? lib.gameCount() : 0;
			if (n > 0) { ui.setLibrary(i, std::min(std::max(0, g), n - 1)); logf("deleted: %s's list again, %d games", id.c_str(), n); return; }
			ui.setHome(i);
			logf("deleted: %s's last game, the home row", id.c_str());
			return;
		}
	ui.setHome(0);
}

// the games with a cover, of all the games on the shelves (each once: a favourite is in its system too), for the setup's
// Box art slide
static std::pair<int, int> artCount(Host& lib)
{
	std::set<std::string> all, have;
	for (int i = 0; i < lib.systemCount(); i++)
		for (auto& g : lib.shelf(i).games) { all.insert(g.path); if (!g.box.empty()) have.insert(g.path); }
	return { (int)have.size(), (int)all.size() };
}

// the systems for Settings > Display & sound > Shown systems (id, name), from systems.conf
static std::vector<std::pair<std::string, std::string>> shelfSystems(const Host& lib)
{
	std::vector<std::pair<std::string, std::string>> r;
	for (auto& d : lib.systemDefs()) r.push_back({ d.id, d.name });
	return r;
}

// a change in Shown systems (Settings::SHELVES): the home row read again, on the same system when it is still there
template <class U> static void afterShelves(Host& lib, U& ui)
{
	std::string id = lib.systemCount() ? lib.shelf(ui.systemIndex()).def.id : "";
	lib.scan();
	ui.dataChanged();
	int at = 0;
	for (int i = 0; i < lib.systemCount(); i++) if (lib.shelf(i).def.id == id) at = i;
	ui.setHome(at);
	logf("shown systems: %d on the home row", lib.systemCount());
}

// the recorder: the menu's screen when it changes (home, a system's library, a game being started)
template <class U> static void recordView(U& ui, Host& lib)
{
	static int lastView = -1, lastSys = -1;
	int v = (int)ui.view(), sys = ui.systemIndex();
	if (v == lastView && (v != rnds::UI::LIBRARY || sys == lastSys)) return;
	lastView = v; lastSys = sys;
	std::string name = sys >= 0 && sys < lib.systemCount() ? lib.shelf(sys).def.name : std::string("?");
	if (v == rnds::UI::HOME) recordEvent("menu", "home");
	else if (v == rnds::UI::LIBRARY) recordEvent("menu", "library: %s", name.c_str());
	else if (ui.gameIndex() >= 0) recordEvent("menu", "starting: %s (%s)", lib.gameAt(ui.gameIndex()).title.c_str(), name.c_str());
}

// the headless test's BananaDS (ndsoverlay below): the companion overlay's presenter in a child process, by bovl.h alone
// as BananaDS's compoverlay.cpp does it: it waits for the icon, opens, takes the first picture, drags a finger over the
// page and takes the next one by its changed part, then a tap on the page's own Back to game must ask for the close.
// The pictures: <out>ndsoverlay-{icon,open,drag}.png. 0 when everything held
static int ndsPresenterTest(const std::string& file, const std::string& out, bool pages = false)
{
	auto fail = [](const char* why) { fprintf(stderr, "ndsoverlay presenter: FAIL %s\n", why); return 1; };
	bovl_shm* s = nullptr;
	if (bovl_attach(file.c_str(), &s) != 0) return fail("no file");
	bovl_presenter_ready(s, 1);
	const int W = (int)s->width, H = (int)s->height;
	auto wait = [](const std::function<bool()>& f, int ms) { for (int i = 0; i < ms / 5; i++) { if (f()) return true; usleep(5000); } return f(); };
	auto png = [&](const std::string& name, const uint16_t* px, int w, int h, int stride)
	{
		std::vector<uint8_t> rgb((size_t)w * h * 3);
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++)
			{
				const uint16_t v = px[(size_t)y * stride + x];
				uint8_t* d = &rgb[((size_t)y * w + x) * 3];
				d[0] = (uint8_t)((v >> 11) << 3 | (v >> 13)); d[1] = (uint8_t)(((v >> 5) & 63) << 2 | ((v >> 9) & 3)); d[2] = (uint8_t)((v & 31) << 3 | ((v >> 2) & 7));
			}
		stbi_write_png((out + name).c_str(), w, h, 3, rgb.data(), w * 3);
	};
	// the icon (over mid-grey, as on a game)
	static bovl_icon ic;
	uint32_t iseq = 0;
	if (!wait([&] { return bovl_icon_read(s, &iseq, &ic) == 1 && ic.on; }, 3000)) return fail("no icon");
	if (!ic.w || !ic.h || (!pages && ic.badge != 2) || ic.corner != BOVL_CORNER_TR) return fail("the icon's fields");
	{
		// a tap counts 4 mm past the plate (the picture's inner sides hold the badge's 9 px of the look past it): the panels
		// are 81 mm (640 px) and 87 mm (1024 px) wide
		const double mm = (ic.slop + std::lround(9 * H / 480.0)) / (W / (W >= 1024 ? 87.0 : 81.0));
		if (mm < 3.9) { fprintf(stderr, "ndsoverlay presenter: slop %u px = %.1f mm past the plate\n", ic.slop, mm); return fail("the icon's tap area is too small"); }
	}
	{
		std::vector<uint16_t> g(ic.w * ic.h);
		for (size_t i = 0; i < g.size(); i++)
		{
			const uint32_t p = ic.px[i], a = p >> 24, k = 255 - a;
			const uint32_t r = ((p >> 16) & 255) + 0x80 * k / 255, gg = ((p >> 8) & 255) + 0x80 * k / 255, b = (p & 255) + 0x80 * k / 255;
			g[i] = (uint16_t)((r >> 3) << 11 | (gg >> 2) << 5 | (b >> 3));
		}
		png("ndsoverlay-icon.png", g.data(), (int)ic.w, (int)ic.h, (int)ic.w);
	}
	const bovl_rect icon{ W - (int)ic.margin - (int)ic.w, (int)ic.margin, (int)ic.w, (int)ic.h };
	bovl_set_rects(s, icon, bovl_rect{ 0, 0, W, H });
	// open: the first picture made for this opening
	std::vector<uint16_t> pic((size_t)W * H, 0);
	uint64_t has = 0;
	bovl_set_open(s, 1);
	const uint32_t seq = bovl_open_seq(s);
	bovl_slot h;
	auto take = [&](uint32_t wantSeq) -> bool
	{
		const int k = bovl_claim(s, has, &h);
		if (k < 0) return false;
		const bool ok = h.open_seq == wantSeq;
		if (ok)
		{
			const bovl_rect c = bovl_changed(s, has, h.frame);
			const uint16_t* src = bovl_pixels(s, (uint32_t)k);
			for (int y = c.y; y < c.y + c.h; y++) memcpy(&pic[(size_t)y * W + c.x], &src[(size_t)y * (s->stride / 2) + c.x], (size_t)c.w * 2);
			has = h.frame;
		}
		bovl_release(s);
		return ok;
	};
	if (!wait([&] { return take(seq); }, 3000)) return fail("no picture after opening");
	png("ndsoverlay-open.png", pic.data(), W, H, W);
	size_t lit = 0;
	for (uint16_t v : pic) lit += v != 0;
	if (lit < pic.size() / 2) return fail("the picture is mostly black");
	if (pages)	// (the companion's pages: the picture is the check; Back to game in the icon's place is BananaDS's own)
	{
		bovl_set_open(s, 0);
		usleep(100000);
		bovl_detach(s);
		fprintf(stderr, "ndsoverlay presenter: pages: icon %ux%u badge %u, %d px lit\n", ic.w, ic.h, ic.badge, (int)lit);
		return 0;
	}
	const std::vector<uint16_t> opened = pic;
	// a finger down and dragged: the page draws a dot under it; the next picture comes by its changed part
	const uint32_t ms = 1000;
	bovl_touch_push(s, BOVL_TOUCH_DOWN, W / 6, H * 3 / 4, ms);
	bovl_touch_push(s, BOVL_TOUCH_MOVE, W / 5, H * 3 / 4, ms + 16);
	bovl_touch_push(s, BOVL_TOUCH_MOVE, W / 4, H * 3 / 4, ms + 32);
	const uint64_t before = has;
	if (!wait([&] { take(seq); return has > before && pic[(size_t)(H * 3 / 4) * W + W / 4] != opened[(size_t)(H * 3 / 4) * W + W / 4]; }, 3000))
		return fail("no dot under the finger");
	png("ndsoverlay-drag.png", pic.data(), W, H, W);
	if (memcmp(pic.data(), opened.data(), (size_t)W * 2 * (H / 8))) return fail("the drag changed the page's title too");	// (the counters below it change)
	bovl_touch_push(s, BOVL_TOUCH_UP, W / 4, H * 3 / 4, ms + 48);
	// the page's Back to game, left of the icon (BananaDS takes the icon's own place itself): the painter asks to close
	const int bx = icon.x - (int)(40 * H / 480.0f), by = icon.y + (int)(20 * H / 480.0f);
	bovl_touch_push(s, BOVL_TOUCH_DOWN, bx, by, ms + 100);
	bovl_touch_push(s, BOVL_TOUCH_UP, bx, by, ms + 150);
	uint32_t want = 1;
	if (!wait([&] { return bovl_take_request(s, &want) && want == 0; }, 3000)) return fail("Back to game didn't ask to close");
	bovl_set_open(s, 0);
	usleep(100000);
	bovl_detach(s);
	fprintf(stderr, "ndsoverlay presenter: icon %ux%u, pictures %llu, %d px lit\n", ic.w, ic.h, (unsigned long long)has, (int)lit);
	return 0;
}

// ---- the theme's transitions ("transitions": "fade"; and any screen of another shape than the canvas, where the
// iris's circle would be drawn on the canvas, not the screens): smooth eased fades between whole screens, at their
// own sizes. The frames are worked out here (the headless "trans" op draws them too); the loops are by the iris's
// the Home button's game's control group (the cgroup v2 freezer, homeMenu's gameFreeze): banana-game beside the menu in
// its own group. On BananaOS that is the hierarchy's root (rcS mounts it on /sys/fs/cgroup, and the menu is in no group of
// its own): /sys/fs/cgroup/banana-game. Under systemd (ROCKNIX: bananasway.service, Delegate=yes) it is the unit's
// group's child, e.g. /sys/fs/cgroup/system.slice/bananasway.service/banana-game, which systemd leaves to the unit; and
// where the v2 hierarchy is mounted elsewhere (systemd's hybrid layout, /sys/fs/cgroup/unified) it is under that mount.
// BANANA_GAME_CG names it outright. No v2 hierarchy: the old path, which fails, and the game is stopped by signals
static std::string gameCgroup()
{
	if (const char* e = getenv("BANANA_GAME_CG")) if (*e) return e;
	std::string mnt;
	{
		std::ifstream m("/proc/self/mounts");
		std::string dev, at, type, rest;
		while (m >> dev >> at >> type && std::getline(m, rest))
			if (type == "cgroup2" && (mnt.empty() || at == "/sys/fs/cgroup")) mnt = at;
	}
	std::string own;
	{
		std::ifstream c("/proc/self/cgroup");
		for (std::string l; std::getline(c, l);)
			if (l.compare(0, 3, "0::") == 0) own = l.substr(3);
	}
	if (mnt.empty()) return "/sys/fs/cgroup/banana-game";
	if (own.empty() || own == "/") return mnt + "/banana-game";
	return mnt + own + "/banana-game";
}

// the Home button's key codes (hw.conf HW_HOME_KEY, comma-separated; the pad's BTN_MODE when it names none)
static std::vector<int> homeKeyCodes()
{
	return parseHomeKeys(getConfValue("/etc/banana/hw.conf", "HW_HOME_KEY", "316"));
}

static bool fadeTransitions(SoftBackend& be) { return be.staged(0) || be.staged(1) || rnds::themeFiles.transitions == "fade"; }

// Settings > Display & sound > Motion and Text size (E11) for the whole engine: Reduced makes every fade, the iris, the
// quick menu's slide, the arrival and the screensaver's movement cuts (and the layout hook "motion" 0); Large the
// engine's text x1.15 (the layout hook "textScale"). Returns whether the motion is full (the source's topMotion)
static bool applyMotionText(std::map<std::string, std::string>& settings)
{
	rnds::reducedMotion = settings["motion"] == "reduced";
	rnds::textScale = settings["text_size"] == "large" ? rnds::TEXT_LARGE : 1;
	return !rnds::reducedMotion;
}

static void grabScreens(SoftBackend& be, std::vector<uint32_t>* pic)
{
	for (int sc = 0; sc < 2; sc++) pic[sc].assign(be.pixels(sc), be.pixels(sc) + (size_t)be.screenWidth(sc) * be.screenHeight(sc));
}

// The game launch animation (launchfx.h): what the case the layout drew last frame was made from. false: nothing to
// play it with (the setting off, a theme without it, no case drawn: a game with no art, a box still being made)
static bool launchSource(Menu& ui, SoftBackend& be, LaunchSource& src, LayoutMenu::DrawnBox* box = nullptr)
{
	auto* lm = dynamic_cast<LayoutMenu*>(&ui);
	LayoutMenu::DrawnBox db;
	if (!lm || !lm->launchFx() || !lm->drawnBox(db)) return false;
	src.src = db.src; src.shape = db.shape; src.system = db.system;
	src.yaw = db.yaw; src.pitch = db.pitch; src.light = db.light;
	src.boxW = db.boxW; src.boxH = db.boxH;
	src.turn = db.turn; src.scale = db.scale; src.title = db.title; src.font = db.font;
	src.screenW = be.screenWidth(db.screen); src.screenH = be.screenHeight(db.screen);
	if (box) *box = db;
	return true;
}

// the animation's start, once the theme's launch (the plate's press) is over: the case taken from where it stands,
// the frame under it drawn again without it, and the pictures made ahead (waited for up to waitMs, < 0 until they
// are; not ready: the case's own picture comes forward and falls in). false (why): none to play
static bool launchBegin(Menu& ui, SoftBackend& be, LaunchPrep& prep, LaunchFx& fx, double now, double waitMs, std::string& why)
{
	auto* lm = dynamic_cast<LayoutMenu*>(&ui);
	if (!lm) { why = "not a layout theme"; return false; }
	// (the frame on the panels: the launch's last, the plate pressed; drawn again for where its case is)
	ui.update(now);
	be.invalidate();
	lm->renderLaunchEnd(true);
	LaunchSource src;
	LayoutMenu::DrawnBox db;
	if (!launchSource(ui, be, src, &db)) { why = "no case on the screens"; return false; }
	auto* st = dynamic_cast<SoftTex*>(db.tex.get());
	if (!st || st->px.size() != (size_t)st->w * st->h || db.screen < 0 || db.screen > 1) { why = "the case's picture isn't one"; return false; }
	const double t0 = nowMs();
	std::shared_ptr<LaunchArt> art = prep.take(src, waitMs);
	const double waited = nowMs() - t0;
	if (art) launchStart(*art, src);	// (from the pose the box is drawn in: its sway's)
	// the same frame without the case: what the rest fades out from
	be.invalidate();
	lm->renderLaunchEnd(false);
	std::vector<uint32_t> under[2];
	grabScreens(be, under);
	FxSprite start;
	start.w = st->w; start.h = st->h; start.px = st->px;
	float x = db.x, y = db.y, w = db.w, h = db.h;
	be.toScreen(db.screen, x, y, w, h);
	const int sw[2] = { be.screenWidth(0), be.screenWidth(1) }, sh[2] = { be.screenHeight(0), be.screenHeight(1) };
	fx.begin(db.screen, under, sw, sh, std::move(start), x, y, w, art, rnds::accent.base & 0xffffff);
	logf("launchfx: start: %s (%s, %s), its pictures %s (made in %.0f ms, waited %.0f ms, %.1f MB), %.0f ms", fx.kindName(), src.shape.c_str(),
		src.system.c_str(), art ? "ready" : "not ready: the flat way", art ? art->ms : 0.0, waited, art ? art->bytes() / 1048576.0 : 0.0, fx.end());
	return true;
}

static inline uint32_t lerpPx(uint32_t a, uint32_t b, uint32_t k)	// k 0..256 of b
{
	uint32_t rb = ((a & 0xff00ffu) * (256 - k) + (b & 0xff00ffu) * k) >> 8;
	uint32_t g = ((a & 0x00ff00u) * (256 - k) + (b & 0x00ff00u) * k) >> 8;
	return 0xff000000u | (rb & 0xff00ffu) | (g & 0x00ff00u);
}

static inline float easeInOutF(float t) { t = std::min(1.0f, std::max(0.0f, t)); return t < 0.5f ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3.0f) / 2; }

// both screens t (0..1) of the way from a to b (null: black)
static void mixScreens(SoftBackend& be, const std::vector<uint32_t>* a, const std::vector<uint32_t>* b, float t)
{
	const uint32_t k = (uint32_t)std::lround(std::min(1.0f, std::max(0.0f, t)) * 256);
	for (int sc = 0; sc < 2; sc++)
	{
		const size_t n = (size_t)be.screenWidth(sc) * be.screenHeight(sc);
		uint32_t* d = be.screenPixels(sc);
		const uint32_t* pa = a && a[sc].size() == n ? a[sc].data() : nullptr;
		const uint32_t* pb = b && b[sc].size() == n ? b[sc].data() : nullptr;
		for (size_t i = 0; i < n; i++) d[i] = lerpPx(pa ? pa[i] : 0xff000000u, pb ? pb[i] : 0xff000000u, k);
	}
}

// the first boot's arrival in the fades' look, the setup's opening: the boot animation's last frame goes dark, a ring
// of the accent opens from the middle of the top screen and the banana springs out of it, "BananaOS" is written in
// under it from left to right, a line of the accent grows under the name, and on the bottom screen the words that say
// what comes next rise in. It holds, lifts and fades, and the setup comes in after it. Everything is worked out from
// the time alone (the headless "trans arrival" draws the same frames); nothing in it loops.
static constexpr double ARRIVAL_DARK = 260, ARRIVAL_LOGO = 220, ARRIVAL_WORD = 820, ARRIVAL_LINE = 1300, ARRIVAL_TAG = 1500,
	ARRIVAL_STILL = 2100, ARRIVAL_HOLD = 3300, ARRIVAL_END = 3800;
struct IntroSprite { int w = 0, h = 0; std::vector<uint32_t> px; };	// (ARGB, straight alpha)
struct Intro
{
	IntroSprite logo, word, tag, sub;
	uint32_t accent = 0xf2b632;
	bool loaded = false;
};
// what a card drew on the top screen, cut to its lit box: light on black, its brightness its alpha
static IntroSprite introCut(const std::vector<uint32_t>& pic, int W, int H, int y0, int y1)
{
	IntroSprite sp;
	int x0 = W, x1 = -1, top = H, bot = -1;
	y0 = std::max(0, y0); y1 = std::min(H, y1);
	for (int y = y0; y < y1; y++)
		for (int x = 0; x < W; x++)
			if (pic[(size_t)y * W + x] & 0xf0f0f0u) { x0 = std::min(x0, x); x1 = std::max(x1, x); top = std::min(top, y); bot = std::max(bot, y); }
	if (x1 < x0) return sp;
	sp.w = x1 - x0 + 1; sp.h = bot - top + 1;
	sp.px.resize((size_t)sp.w * sp.h);
	for (int y = 0; y < sp.h; y++)
		for (int x = 0; x < sp.w; x++)
		{
			const uint32_t c = pic[(size_t)(top + y) * W + x0 + x];
			const uint32_t m = std::max((c >> 16) & 255, std::max((c >> 8) & 255, c & 255));
			// (the colour at full strength, the brightness as the alpha: it mixes over anything)
			auto full = [&](uint32_t v) { return m ? std::min(255u, v * 255 / m) : 0u; };
			sp.px[(size_t)y * sp.w + x] = (m << 24) | (full((c >> 16) & 255) << 16) | (full((c >> 8) & 255) << 8) | full(c & 255);
		}
	return sp;
}
static void introLoad(Intro& in, SoftBackend& be, Settings& sv, const std::string& logoPng)
{
	if (in.loaded) return;
	in.loaded = true;
	in.accent = rnds::accent.base & 0xffffff;
	const int W = be.screenWidth(0), H = be.screenHeight(0);
	std::vector<uint32_t> pic[2];
	sv.renderCard("BananaOS", "", 200, 46);
	grabScreens(be, pic);
	in.word = introCut(pic[0], W, H, 0, H);
	sv.renderCard("Welcome", "Let's get you set up", 190, 30);
	grabScreens(be, pic);
	// (the card's two lines: the gap between them found by its dark rows)
	{
		std::vector<bool> lit(H, false);
		for (int y = 0; y < H; y++) for (int x = 0; x < W && !lit[y]; x++) if (pic[0][(size_t)y * W + x] & 0xf0f0f0u) lit[y] = true;
		int first = 0; while (first < H && !lit[first]) first++;
		int gap = first; while (gap < H && lit[gap]) gap++;
		in.tag = introCut(pic[0], W, H, first, gap);
		in.sub = introCut(pic[0], W, H, gap, H);
	}
	const rnds::Bitmap b = rnds::decodeFile(logoPng);
	if (!b.empty() && !b.alpha)
	{
		in.logo.w = b.w; in.logo.h = b.h; in.logo.px.resize((size_t)b.w * b.h);
		for (size_t i = 0; i < in.logo.px.size(); i++)
			in.logo.px[i] = ((uint32_t)b.px[i * 4 + 3] << 24) | ((uint32_t)b.px[i * 4] << 16) | ((uint32_t)b.px[i * 4 + 1] << 8) | b.px[i * 4 + 2];
	}
	be.invalidate();
}
// a sprite onto a screen: its middle at (cx, cy), scaled (nearest: the banana is pixel art), at strength k (0..1), and
// only what is left of wipeX (a soft edge of `soft` px: the name written in)
static void introDraw(uint32_t* d, int W, int H, const IntroSprite& sp, float cx, float cy, float scale, float k, float wipeX = 1e9f, float soft = 1)
{
	if (sp.px.empty() || k <= 0 || scale <= 0) return;
	const float w = sp.w * scale, h = sp.h * scale, x0 = cx - w / 2, y0 = cy - h / 2;
	const int ax = std::max(0, (int)std::floor(x0)), bx = std::min(W, (int)std::ceil(x0 + w)), ay = std::max(0, (int)std::floor(y0)), by = std::min(H, (int)std::ceil(y0 + h));
	for (int y = ay; y < by; y++)
	{
		const int sy = std::min(sp.h - 1, std::max(0, (int)((y + 0.5f - y0) / scale)));
		for (int x = ax; x < bx; x++)
		{
			float kk = k;
			if (x > wipeX - soft) { kk *= std::max(0.0f, (wipeX - x) / soft); if (kk <= 0) break; }
			const int sx = std::min(sp.w - 1, std::max(0, (int)((x + 0.5f - x0) / scale)));
			const uint32_t c = sp.px[(size_t)sy * sp.w + sx];
			const uint32_t a = (uint32_t)((c >> 24) * kk * 256 / 255);
			if (a) { uint32_t& o = d[(size_t)y * W + x]; o = lerpPx(o, c, std::min(256u, a)); }
		}
	}
}
static inline float easeOutF(float t) { t = std::min(1.0f, std::max(0.0f, t)); return 1 - (1 - t) * (1 - t) * (1 - t); }
static void arrivalFrame(SoftBackend& be, const std::vector<uint32_t>* boot, const Intro& in, double t)
{
	// the way out: everything lifts a little and goes dark
	const float out = t <= ARRIVAL_HOLD ? 0 : easeInOutF((float)((t - ARRIVAL_HOLD) / (ARRIVAL_END - ARRIVAL_HOLD)));
	for (int sc = 0; sc < 2; sc++)
	{
		const int W = be.screenWidth(sc), H = be.screenHeight(sc);
		const size_t n = (size_t)W * H;
		uint32_t* d = be.screenPixels(sc);
		// the boot animation's last frame, going dark
		const uint32_t kb = (uint32_t)std::lround((1 - easeInOutF((float)(t / ARRIVAL_DARK))) * 256);
		if (kb && boot[sc].size() == n) for (size_t i = 0; i < n; i++) d[i] = lerpPx(0xff000000u, boot[sc][i], kb);
		else std::fill(d, d + n, 0xff000000u);
		const float lift = -out * H * 0.035f, vis = 1 - out;
		if (sc == 0)
		{
			const float cx = W / 2.0f, cy = H * 0.40f + lift;
			const float big = std::max(1.0f, std::round(H * 0.28f / std::max(1, in.logo.h)));	// (whole pixels of the banana's)
			// the ring: opens from the middle and thins out as it goes
			const float rt = (float)((t - ARRIVAL_LOGO + 60) / 760);
			if (rt > 0 && rt < 1)
			{
				const float r = easeOutF(rt) * H * 0.46f, th = std::max(2.0f, H * 0.012f * (1 - rt)), ka = (1 - rt) * (1 - rt) * 0.85f * vis;
				const int y0 = std::max(0, (int)(cy - r - th - 2)), y1 = std::min(H, (int)(cy + r + th + 2));
				const uint32_t ac = 0xff000000u | in.accent;
				for (int y = y0; y < y1; y++)
				{
					const float dy = y + 0.5f - cy, span2 = (r + th + 1) * (r + th + 1) - dy * dy;
					if (span2 <= 0) continue;
					const float span = std::sqrt(span2);
					const int xa = std::max(0, (int)(cx - span)), xb = std::min(W, (int)(cx + span) + 1);
					for (int x = xa; x < xb; x++)
					{
						const float dd = std::fabs(std::hypot(x + 0.5f - cx, dy) - r);
						if (dd >= th) continue;
						const float c = std::min(1.0f, th - dd) * ka;
						uint32_t& o = d[(size_t)y * W + x];
						o = lerpPx(o, ac, (uint32_t)(c * 256));
					}
				}
			}
			// the banana: springs out past its size and settles, then floats a hair
			const float lt = (float)((t - ARRIVAL_LOGO) / 620);
			if (lt > 0)
			{
				const float a = 8.5f * std::min(1.0f, lt);
				const float spring = lt >= 1 ? 1 : 1 - std::exp(-a) * std::cos(a * 1.25f);
				const float bob = t > ARRIVAL_STILL ? 0 : std::sin((float)(t - ARRIVAL_LOGO) / 420.0f) * H * 0.004f * (float)std::min(1.0, (ARRIVAL_STILL - t) / 400);
				introDraw(d, W, H, in.logo, cx, cy + bob, big * (0.35f + 0.65f * spring), std::min(1.0f, lt * 4) * vis);
			}
			// the name, written in from the left as it rises
			const float wt = (float)((t - ARRIVAL_WORD) / 560);
			const float wy = H * 0.40f + big * in.logo.h / 2 + H * 0.09f + lift;
			if (wt > 0)
			{
				const float e = easeOutF(wt), left = cx - in.word.w, soft = in.word.w * 0.36f;
				introDraw(d, W, H, in.word, cx, wy + (1 - e) * H * 0.02f, 2, vis, wt >= 1 ? 1e9f : left + (in.word.w * 2 + soft) * e, soft);
			}
			// the line under it, from its middle outwards
			const float gt = (float)((t - ARRIVAL_LINE) / 520);
			if (gt > 0)
			{
				const float half = easeOutF(gt) * in.word.w, ly = wy + in.word.h + H * 0.03f, lh = std::max(2.0f, std::round(H * 0.004f));
				const uint32_t ac = 0xff000000u | in.accent, ka = (uint32_t)(vis * 256);
				for (int y = std::max(0, (int)ly); y < std::min(H, (int)(ly + lh)); y++)
					for (int x = std::max(0, (int)(cx - half)); x < std::min(W, (int)(cx + half)); x++) { uint32_t& o = d[(size_t)y * W + x]; o = lerpPx(o, ac, ka); }
			}
		}
		else
		{
			// the bottom screen: what comes next, one line after the other
			const float cx = W / 2.0f, cy = H * 0.46f + lift;
			const float a = easeOutF((float)((t - ARRIVAL_TAG) / 520)), b = easeOutF((float)((t - ARRIVAL_TAG - 180) / 520));
			if (a > 0) introDraw(d, W, H, in.tag, cx, cy + (1 - a) * H * 0.03f, 2, a * vis);
			if (b > 0) introDraw(d, W, H, in.sub, cx, cy + in.tag.h + H * 0.06f + (1 - b) * H * 0.03f, 2, b * vis);
		}
	}
}

// a touch (a fraction of its touchscreen's range, input.cpp) to the menu's canvas: through the screen's panel fit
// (panel: the display's, Display::touchToCanvas; the headless evtouch's own), then, on a staged screen (soft.h), the
// stage. The device's openInput and the headless evtouch go through this same chain
static bool touchToMenu(const std::function<bool(int, float, float, bool, float&, float&)>& panel, const SoftBackend& be,
	int s, float nx, float ny, bool wide, float& x, float& y)
{
	// the panel's point on the screen's canvas, then (a staged screen) on the menu's
	float cx, cy;
	if (!panel(s, nx, ny, wide, cx, cy)) return false;
	if (!be.staged(s)) { x = cx; y = cy; return true; }
	// (a theme that lays its pages out on the whole screen: a touch outside the canvas counts too)
	return be.screenToCanvas(s, cx, cy, x, y) || rnds::themeFiles.setLayout == "screen";
}

static int runHeadless(const Options& o, Host& lib, const std::string& variant, const std::string& theme)
{
	SoftBackend be(o.w, o.h);
	if (o.sw[0] > 0) be.setScreens(o.sw[0], o.sh[0], o.sw[1], o.sh[1]);	// (--screens: the AYN Thor's shapes)
	std::string layout = themePath(theme);
	std::unique_ptr<Menu> uiPtr(theme == "carts" ? (Menu*)new CartMenu(&lib, &be, o.banana + "/fonts", o.h / 480.0f)
		: isLayoutTheme(layout) ? (Menu*)new LayoutMenu(&lib, &be, layout, o.h / 480.0f, o.assets + "/fonts", o.banana + "/fonts")
		: new RndsMenu(&lib, &be, o.assets, o.h / 480.0f, variant));
	Menu& ui = *uiPtr;
	// (the Thor's tabs home: the library's Apps collection with it)
	if (auto* lm = dynamic_cast<LayoutMenu*>(&ui)) { lib.setTabsHome(lm->tabsHome()); ui.dataChanged(); lm->freezeClock(true); }
	// the game launch animation (Display & sound > Launch animation): played as on the panels, its frames drawn by "shot"
	// at the script's clock ("wait" moves it); A or B skips it; the game's launch is logged at its end
	if (auto* lm = dynamic_cast<LayoutMenu*>(&ui)) lm->setLaunchFx(readSettings(o.data)["launch_animation"] == "on");
	LaunchPrep fxPrep;
	LaunchFx fx;
	double fxAt = 0;
	int fxGame = -1;
	bool fxDone = false;	// (it ended: the game's launch next)
	double fxWait = -1;		// (how long a launch waits for the animation's pictures: until they are; "fxwait <ms>")
	banana::ra::configure(o.data);	// (RetroAchievements while browsing: with the account's web key)
	logf("menu: tabs home %s", lib.tabsHome() ? "on" : "off");
	double now = 100000;
	std::stringstream ss(o.script);
	std::string cmd;
	std::string markShelf, markPath;	// (the script's mark)
	auto settle = [&] { ui.update(now); ui.finishWork(); ui.update(now); };
	auto save = [&](int s, const std::string& path)
	{
		const int w = be.screenWidth(s), h = be.screenHeight(s);
		std::vector<uint8_t> rgb((size_t)w * h * 3);
		const uint32_t* p = be.pixels(s);
		std::vector<uint32_t> nlt; { NightLight nl; nl.load(o.data + "/settings.conf"); const NightTint nt = nl.tint(s, nightNow()); if (!nt.none()) { nlt.resize((size_t)w * h); applyTint(p, nlt.data(), w, 0, 0, w, h, nt); p = nlt.data(); logf("night light: screen %d tinted (%d %d %d)", s, nt.r, nt.g, nt.b); } int sx, sy, a, b2, c, d; nl.shiftAt(nightNow(), sx, sy); if (sx || sy) { std::vector<uint32_t> mv((size_t)w * h); shiftTint(p, mv.data(), w, h, 0, 0, w, h, sx, sy, NightTint(), a, b2, c, d); nlt.swap(mv); p = nlt.data(); logf("oled care: screen %d moved %d %d", s, sx, sy); } }	// (stream A: Night light, as Display::present tints)
		for (size_t i = 0; i < (size_t)w * h; i++) { rgb[i * 3] = (p[i] >> 16) & 255; rgb[i * 3 + 1] = (p[i] >> 8) & 255; rgb[i * 3 + 2] = p[i] & 255; }
		return stbi_write_png(path.c_str(), w, h, 3, rgb.data(), w * 3) != 0;
	};
	ui.setHome(0);
	Settings::useSystemsList(o.systems);
	Settings settings(&be, o.assets, o.data, o.h / 480.0f, variant);
	settings.chrome = [&ui](int sc) { if (auto* lm = dynamic_cast<LayoutMenu*>(&ui)) lm->renderChrome("settings", sc); };
	applyMenuScreens(o.data);	// (stream A: Screens in the menu, as the menu's start does it)
	loadWallpapers(o.data);	// (stream A: your own pictures behind the Thor's screens)
	settings.screenshot = [&] { std::string pth; const std::string m = takeScreenshot(nullptr, be, false, o.roms, "", "", pth); logf("screenshot: %s: %s", m.c_str(), pth.c_str()); };	// (stream A: the quick menu's tile)
	// (Settings drawn as the main loop draws it: dimmed for the theme when untouched, E10)
	auto settingsRender = [&] { for (int s = 0; s < 2; s++) be.dim[s] = ui.idleDim(s, now); settings.render(); be.dim[0] = be.dim[1] = 1; };
	settings.thumbArgs = "--assets " + shellQuote(o.assets) + " --splash " + shellQuote(o.splash) + " --banana " + shellQuote(o.banana) +
		" --systems " + shellQuote(o.systems) + " --roms " + shellQuote(o.roms);
	settings.setSystems(shelfSystems(lib));
	settings.setSync(true);
	settings.filesAsync = getenv("BANANA_FILES_ASYNC") != nullptr;	// (Files' job page and Stop: the sleep and filesdone ops)
	settings.setLibraryPaths(o.systems, o.roms);
	settings.log = [](const std::string& m) { logf("%s", m.c_str()); };
	settings.searchCount = [&](const std::string& q) { return lib.countMatches(q); };
	settings.artCount = [&] { return artCount(lib); };
	// (the quick menu's Running tile: the Thor under sway, a stand-in tool here: BANANA_APPS)
	banana::apps::Poller appPoll;
	const bool appsOn = getenv("BANANA_APPS") && [] { const char* b = getenv("BANANA_BOARD"); return b && std::string(b) == "thor"; }();
	if (appsOn) settings.appPoll = &appPoll;
	MenuCover cover;
	LowBattery low;
	BatteryEmpty empty;
	MenuIdle idle;
	const std::function<void()> ownLevel = [&] { settings.ownLevelChanged(); };
	FetchNotice fetchNotice;
	fetchNotice.check(o.data, now);	// (the jobs finished before: not news)
	notices::Center noticeCenter;	// (the "notices" verb looks, as the device's loop does once a second)
	SystemNotice sysNotice;
	int looking = 0;	// "looking 1|2|0": the games-being-read pop-up as the device shows it (a change waiting, the second card)
	be.overlay = [&](int screen)
	{
		if (screen == 0) settings.drawFriendsWindow(now);
		if (screen == 0 && low.showing(now)) settings.notice(low.title, low.body, low.percent);
		else if (screen == 0 && fetchNotice.showing(now)) settings.banner(fetchNotice.title, fetchNotice.body, fetchNotice.sign, fetchNotice.accent);
		else if (screen == 0 && noticeCenter.showing(now)) settings.noticeBanner(noticeCenter.cur.title, noticeCenter.cur.text, noticeCenter.cur.icon);
		else if (screen == 0 && sysNotice.showing(now)) settings.banner(sysNotice.title, sysNotice.body, sysNotice.sign, sysNotice.accent);
		else if (screen == 0 && looking) settings.popup(looking == 2 ? "Reading the second SD card" : "Looking for games",
			looking == 2 ? "Its games join the list in a moment" : "The game list is updated in a moment");
		else if (screen == 0) settings.drawToast(now);	// (Settings' toasts, as the device draws them: E9)
	};
	// a script's system: its place on the shelf ("2"), or its id ("nds")
	auto shelfArg = [&](const std::string& w) -> int
	{
		if (w.empty()) return 0;
		if (std::isdigit((unsigned char)w[0]) || w[0] == '-') return std::atoi(w.c_str());
		for (int i = 0; i < lib.systemCount(); i++) if (lib.shelf(i).def.id == w) return i;
		logf("script: no system %s on the shelf", w.c_str());
		return -1;
	};
	while (std::getline(ss, cmd, ';'))
	{
		std::stringstream cs(cmd);
		std::string op;
		cs >> op;
		friendsCount(settings, now, true);
		ui.update(now);
		if (appsOn) appPoll.tick(now, true);
		// (a background app shown over the menu: quiet, as the device's loop makes it - MenuCover)
		switch (cover.step(menuCovered(appsOn, false, settings.isOpen(), appPoll.list())))
		{
		case 1: ui.setSaver(false); ui.quiet(); logf("cover: on (quiet)"); break;
		case -1: be.invalidate(); idleDo(idle, idle.activity(now), ownLevel); logf("cover: off"); break;
		}
		// home <system>: the home row on that system, by its place or its id ("home nds": E6's Home and Favorites tabs
		// move the places on a tabs home; -1 an id not on the shelf)
		if (op == "home") { std::string w; cs >> w; ui.setHome(shelfArg(w)); }
		// running: the Running list as the quick menu has it (the apps tool asked again first)
		// appmask: the screens an app is shown on (the menu covered, its input the app's) and the screens the menu leaves
		// to the apps (Display::appOver: its windows there not made full screen again - an app behind it or on its way too)
		// damage: what the next frame hands each screen (x0 y0 x1 y1, the canvas's damage taken: nothing after it)
		else if (op == "damage")
		{
			const Damage d0 = be.takeDamage(0), d1 = be.takeDamage(1);
			logf("damage: top %d %d %d %d bottom %d %d %d %d", d0.x0, d0.y0, d0.x1, d0.y1, d1.x0, d1.y0, d1.x1, d1.y1);
		}
		else if (op == "appmask") { if (appsOn) { appPoll.soon(now); appPoll.tick(now, true); } logf("appmask: shown %d active %d", banana::apps::shownMask(appPoll.list()), banana::apps::activeMask(appPoll.list())); }
		else if (op == "running") { if (appsOn) { appPoll.soon(now); appPoll.tick(now, true); } settings.update(now); logf("running: %s", settings.runningState().c_str()); }
		else if (op == "homeid")
		{
			// homeid <system id>: the shelf on that system's tile (one whose place depends on the card's games)
			std::string id; cs >> id;
			int at = -1;
			for (int i = 0; i < lib.systemCount(); i++) if (lib.shelf(i).def.id == id) at = i;
			if (at < 0) { logf("homeid %s: not on the shelf", id.c_str()); return 2; }
			ui.setHome(at);
			logf("homeid %s: tile %d", id.c_str(), at);
		}
		else if (op == "lib") { std::string w; int g = 0; cs >> w >> g; const int s = shelfArg(w); lib.openLibrary(s); ui.setLibrary(s, g); }	// (lib <system> <game>: as home's)
		else if (op == "wait") { double ms = 0; cs >> ms; now += ms; }
		// saver on|off: the screensaver's screens (what the main loop shows after screensaver_seconds untouched)
		else if (op == "saver") { std::string v; cs >> v; logf("saver %s: %s", v.c_str(), ui.setSaver(v == "on") ? "shown" : "no saver screens"); }
		// mark: the game the menu is on as one running (its shelf and its file, what a launch keeps); findgame: found
		// again as the Home menu does, the menu put on it; rescan: the card read again meanwhile
		else if (op == "mark")
		{
			const auto& sh = lib.shelf(ui.systemIndex());
			markShelf = sh.def.id;
			markPath = ui.gameIndex() >= 0 && ui.gameIndex() < (int)sh.games.size() ? sh.games[ui.gameIndex()].path : "";
			logf("mark: shelf %s, %s", markShelf.c_str(), markPath.c_str());
		}
		else if (op == "findgame")
		{
			const int at = findGame(lib, markShelf, markPath);
			if (at >= 0) ui.setLibrary(lib.currentShelf(), at);
			else ui.setHome(0);
			if (at < 0) logf("findgame: gone");
			else logf("findgame: shelf %s, game %d, %s", lib.shelf(lib.currentShelf()).def.id.c_str(), at, lib.shelf(lib.currentShelf()).games[at].path.c_str());
		}
		else if (op == "rescan") { lib.scan(); ui.dataChanged(); logf("rescan: %d shelves", lib.systemCount()); }
		// cardchanged: as the main loop does when the card's games changed (its watcher isn't run here): read again
		// where the menu may be, else left for later
		else if (op == "cardchanged")
		{
			if (rescanView(lib, ui)) { rescanKeep(lib, ui); logf("the games on the card changed: %d systems", lib.systemCount()); }
			else logf("cardchanged: not read here (view %d)", (int)ui.view());
		}
		// sleep <ms>: as wait, but the time really passes (a helper process working meanwhile: the update download)
		else if (op == "sleep") { double ms = 0; cs >> ms; usleep((useconds_t)(ms * 1000)); now += ms; settings.update(now); }
		else if (op == "upstate") { settings.update(now); logf("upstate: %s", settings.updateState().c_str()); }
		// type <text>: typed on the open keyboard at once (the rest of the command, spaces too; never logged)
		else if (op == "type") { std::string t; std::getline(cs >> std::ws, t); settings.typeText(t); }
		else if (op == "resumeboot") { ResumeLater later; resumeAfterPoweroff(lib, o.data, nullptr, &later, now); }	// as at boot after Power off after sleeping
		// filesdone: real time until Files' job on its thread (BANANA_FILES_ASYNC) is over, 30 s at most; the update
		// after this command tells its outcome
		else if (op == "filesdone") { for (int i = 0; i < 3000 && settings.filesWorking(); i++) usleep(10000); }
		// fetchdone: banana-fetch's runner said a job finished (fetch.finished), as the device's loop hears of it
		else if (op == "sysnotice") { if (sysNotice.check(o.data, settings.runPath(), now, true)) logf("notice: %s: %s", sysNotice.title.c_str(), sysNotice.body.c_str()); else logf("notice: none"); }	// sysnotice: a rollback's or a PC game's memory, as the menu shows it
		else if (op == "fetchdone") { if (fetchNotice.check(o.data, now)) { logf("notice: %s: %s", fetchNotice.title.c_str(), fetchNotice.body.c_str()); settings.offerSd2Roms(); } }
		else if (op == "online") { cs >> lib.testOnline; be.invalidate(); }	// online <0|1>: Wi-Fi connected or not, from now on
		else if (op == "powerread") { lib.testPower.percent = -1; Library::Power p = lib.power(); logf("powerread: %d %s", p.percent, p.charging ? "charging" : p.discharging ? "discharging" : "idle"); }	// (the power supplies as read: BANANA_POWER_SUPPLY)
		else if (op == "battery")
		{
			// battery <percent> [charging]: what /sys would say from now on
			std::string ch;
			cs >> lib.testPower.percent >> ch;
			lib.testPower.charging = ch == "charging";
			lib.testPower.discharging = ch.empty() || ch == "discharging";	// ("idle": plugged in and full, neither)
			if (low.check(lib.power(), shutdownPercent(o.data), now)) logf("battery %d%%: notice %s", lib.testPower.percent, low.showing(now) ? low.title.c_str() : "hidden");
			if (getenv("BANANA_ROCKNIX") && empty.reading(lib.power(), shutdownPercent(o.data)))
				logf("battery empty: %d%% twice in a row, shutting down", lib.testPower.percent);	// (the device's: batteryEmptyTick)
		}
		// the idle timers (MenuIdle, as the device's loop runs them): idleconf reads Settings' rows, idle <ms> lets that
		// much time pass untouched, idleinput is a press
		else if (op == "idleconf") { idleConfigure(idle, o.data, now); logf("idleconf: dim %.0f s, sleep %.0f s", idle.dimMs / 1000, idle.sleepMs / 1000); }
		else if (op == "idle") { double ms = 0; cs >> ms; now += ms; if (cover.on) idle.last = now; else idleDo(idle, idle.tick(now), ownLevel); }
		else if (op == "idleinput") idleDo(idle, idle.activity(now), ownLevel);
		else if (op == "looking") { cs >> looking; ui.update(now); ui.render(); logf("looking %d", looking); }
		else if (op == "press")
		{
			std::string b; cs >> b;
			// R3 (the right stick pressed): the Friends window on the main menu, closed again with it; the window's
			// buttons while it is open
			if (b == "r3" || settings.friendsWindowOpen())
			{
				static const std::map<std::string, Key> wk = { { "left", Key::LEFT }, { "right", Key::RIGHT }, { "up", Key::UP }, { "down", Key::DOWN },
					{ "a", Key::A }, { "b", Key::B }, { "x", Key::X }, { "y", Key::Y }, { "l", Key::L }, { "r", Key::R }, { "start", Key::START }, { "select", Key::SELECT }, { "r3", Key::OTHER } };
				if (settings.friendsWindowOpen())
				{
					auto k = wk.find(b);
					logf("press %s: friends window result %d", b.c_str(), k == wk.end() ? -1 : (int)settings.pressFriendsWindow(k->second, now));
					if (std::string f; settings.takeShelfLaunch(f)) logf("launch from Settings: %s", f.c_str());
				}
				else if (!settings.isOpen() && settings.friendsAvailable() && (ui.view() == rnds::UI::HOME || ui.view() == rnds::UI::LIBRARY))
				{
					{ settings.setVariant(theme); settings.openFriendsWindow(now); }
					logf("press r3: friends window open");
				}
				else logf("press r3: nothing");
				continue;
			}
			static const std::map<std::string, Key> keys = { { "left", Key::LEFT }, { "right", Key::RIGHT }, { "up", Key::UP }, { "down", Key::DOWN },
				{ "a", Key::A }, { "b", Key::B }, { "x", Key::X }, { "y", Key::Y }, { "l", Key::L }, { "r", Key::R }, { "start", Key::START }, { "select", Key::SELECT } };
			rnds::UI::Button btn;
			auto it = keys.find(b);
			if (it == keys.end()) { logf("unknown button %s", b.c_str()); return 2; }
			if (fx.active())
			{
				// (the launch animation's: A or B ends it and the game starts; the rest do nothing)
				if (it->second == Key::A || it->second == Key::B)
				{
					logf("launchfx: skipped at %.0f ms", now - fxAt);
					fx.stop();
					fxDone = true;
				}
				else logf("press %s: the launch animation plays", b.c_str());
				continue;
			}
			inputTick();	// (stream C: as the menu's own loop does, Menu ticks when on)
			if (ui.input(now)) logf("press %s: the idle dim lifted", b.c_str());	// (E10: any input, whatever it does)
			if (low.hide(now)) logf("press %s: notice hidden", b.c_str());
			if (!settings.isOpen() && it->second == Key::SELECT) { settings.openSearch(lib.searchQuery()); logf("press select: search open"); continue; }
			if (!settings.isOpen() && it->second == Key::X && ui.view() == rnds::UI::LIBRARY && ui.gameIndex() >= 0)
			{
				openGamePage(settings, lib, ui.gameIndex());
				logf("press x: game page for %s", lib.gameAt(ui.gameIndex()).path.c_str());
				continue;
			}
			if (!settings.isOpen() && (it->second == Key::A || it->second == Key::X) && ui.view() == rnds::UI::HOME && ui.systemIndex() >= 0 &&
				ui.systemIndex() < lib.systemCount() && openPage(settings, internalPage(lib.shelf(ui.systemIndex()).def)))
			{
				logf("press %s: %s open", b.c_str(), lib.shelf(ui.systemIndex()).def.run.c_str());
				continue;
			}
			if (settings.isOpen() || it->second == Key::START)
			{
				if (!settings.isOpen()) { settings.open(); recordEvent("settings", "open"); logf("press %s: settings open", b.c_str()); continue; }
				int r = (int)settings.press(it->second);
				if (r == Settings::TITLES)
				{
					int sys = ui.systemIndex(), g = ui.gameIndex();
					std::string path = g >= 0 && g < lib.gameCount() ? lib.gameAt(g).path : "";
					lib.setGameTitles(settings.gameKey, settings.gameName, settings.gameSort);
					ui.dataChanged();
					for (int i = 0; i < lib.gameCount(); i++) if (lib.gameAt(i).path == path) { ui.setLibrary(sys, i); break; }
					logf("titles %s: \"%s\" / \"%s\"", settings.gameKey.c_str(), settings.gameName.c_str(), settings.gameSort.c_str());
				}
				if (r == Settings::DELETED) afterDelete(lib, ui, settings.deletedFiles);
				if (r == Settings::SHELVES) afterShelves(lib, ui);
				if (r == Settings::SEARCH)
				{
					lib.setSearch(settings.searchText);
					ui.dataChanged();
					int sh = lib.searchShelf();
					if (sh >= 0) { lib.openLibrary(sh); ui.setLibrary(sh, 0); }
					else ui.setHome(0);
					logf("search \"%s\": shelf %d, %d games", settings.searchText.c_str(), sh, sh >= 0 ? (int)lib.shelf(sh).games.size() : -1);
				}
				logf("press %s: settings %s", b.c_str(), settings.isOpen() ? ("result " + std::to_string(r)).c_str() : "closed");
				// (a file Settings asked the menu to start as from its shelf: named, not started here)
				if (std::string f; settings.takeShelfLaunch(f)) logf("launch from Settings: %s", f.c_str());
				if (settings.takeSetupFinished()) logf("setup finished: the welcome");
				if (!settings.isOpen()) recordEvent("settings", "closed");
				continue;
			}
			if (!uiButton(it->second, btn)) { logf("unknown button %s", b.c_str()); return 2; }
			bool used = ui.press(btn);
			const std::string rq = uiRequest(ui, settings, lib, "");
			if (!rq.empty()) logf("press %s: %s", b.c_str(), rq.c_str());
			recordView(ui, lib);
			logf("press %s: %s, view %d sys %d game %d", b.c_str(), used ? "used" : "unused", (int)ui.view(), ui.systemIndex(), ui.gameIndex());
		}
		else if (op == "setup") { settings.setup(); logf("setup open"); }
		// setupagain: the setup as from Settings > System; setupat <slide>: the boot's, back on a slide (setup-step)
		else if (op == "setupneeded") logf("setupneeded: %d", Settings::setupNeeded(o.data) ? 1 : 0);
		else if (op == "quick") { std::string rom; std::getline(cs >> std::ws, rom); if (!rom.empty()) settings.gameRom(rom); openPage(settings, "quick"); logf("quick open"); }	// quick [rom]: the quick menu
		// (stream A: its script verbs, each "else if (op == ...) { ... }")
		else if (op == "record") { static ScreenRec rec; std::string w; cs >> w; if (w == "start") { std::string pth, why; logf("record: %s", rec.start(o.roms, be.screenWidth(0), be.screenHeight(0), be.screenWidth(1), be.screenHeight(1), pth, why) ? pth.c_str() : why.c_str()); } else if (w == "frame") { settle(); ui.render(); rec.offer(be.pixels(0), be.pixels(1), nowMs()); } else { const long n = rec.stop(); logf("record: stopped, %ld frames, %dx%d, %s", n, rec.width(), rec.height(), rec.ok() ? "saved" : "failed"); } }	// record start|frame|stop: the screens' recording (screenrec.h)
		else if (op == "filesat") { std::string d; std::getline(cs >> std::ws, d); settings.openFilesAt(d); logf("filesat %s", d.c_str()); }	// filesat <folder>: Files open there
		else if (op == "quicktile") { std::string k; cs >> k; logf("quicktile %s: %s", k.c_str(), settings.quickSelect(k) ? "selected" : "no such tile"); }	// quicktile <name>: the quick menu's tile as quickstate names it
		else if (op == "docked") { int v = 0; cs >> v; const char* rd = getenv("BANANA_RUN"); const char* sy = getenv("BANANA_SYS"); applyDocked(v != 0, o.data, rd && *rd ? rd : "/run/banana"); logf("docked %d (a monitor %s)", v, dpConnected(sy && *sy ? sy : "/sys") ? "connected" : "not connected"); }	// docked 0|1: as the main loop does when a monitor comes or goes
		else if (op == "screenshot") { std::string sy, rm; cs >> sy; std::getline(cs >> std::ws, rm); if (settings.isOpen()) settings.render(); else { settle(); ui.render(); } std::string pth; const std::string m = takeScreenshot(nullptr, be, false, o.roms, sy == "-" ? "" : sy, rm, pth); logf("screenshot: %s: %s", m.c_str(), pth.c_str()); }	// screenshot [system [rom]]: both screens in one picture (screenshot.h)
		// (stream B: its script verbs, each "else if (op == ...) { ... }")
		else if (op == "batterypage") { const bool ok = openPage(settings, "battery"); logf("batterypage %s: %s", ok ? "open" : "none", settings.batteryState().c_str()); }	// Sleep & power > Battery
		else if (op == "gameprofile") { std::string rom; std::getline(cs >> std::ws, rom); settings.openGameProfile(rom, rom.substr(rom.rfind('/') + 1)); logf("gameprofile: %s", settings.gameProfileState().c_str()); }	// a game's profile page
		else if (op == "togglestrip") { toggleMonitorStrip(); settings.gameUpdate(now); logf("togglestrip: %s", settings.stripOn() ? "on" : "off"); }	// the Home combination's function
		else if (op == "stripstate") { settings.gameUpdate(now); logf("stripstate: %s %s", settings.stripOn() ? "on" : "off", settings.stripText().c_str()); }
		else if (op == "gamesys") { std::string sy, rm; cs >> sy; std::getline(cs >> std::ws, rm); settings.gameRunning(sy); if (!rm.empty()) settings.gameRom(rm); logf("gamesys %s %s", sy.c_str(), rm.c_str()); }	// gamesys <rocknix system> [rom]: the game under the menu, as homeMenu says it
		else if (op == "azstate") logf("azstate: %s", settings.azState().c_str());	// the 3DS screen page (settings_azahar.cpp)
		else if (op == "profilestate") logf("profilestate: %s", settings.gameProfileState().c_str());
		else if (op == "fanstate") logf("fanstate: %s", settings.fanCurveState().c_str());	// the fan curve's page
		else if (op == "batterystate") logf("batterystate: %s", settings.batteryState().c_str());
		// (stream C: its script verbs, each "else if (op == ...) { ... }")
		else if (op == "controls") { openPage(settings, "controls"); logf("controls open"); }	// the controller test (settings_controls.cpp)
		else if (op == "controlsstate") logf("controlsstate: %s", settings.controlsState().c_str());
		else if (op == "padaxis") { int c = -1, v = 0, lo = 0, hi = 0; cs >> c >> v >> lo >> hi; const int a = PadView::slot(c); if (a >= 0) { PadView& p = inputPad(); p.axis[a] = v; if (hi > lo) { p.lo[a] = lo; p.hi[a] = hi; p.has[a] = true; } p.serial++; } }	// padaxis <code> <value> [lo hi]: a pad's axis, raw
		else if (op == "homecombo") { int c = 0; cs >> c; banana::HomeTap t; std::vector<int> hk = { 316 }; t.codes = &hk; InputEvent e; e.type = InputEvent::PRESS; e.code = 316; t.event(e, 1); e.code = c; t.event(e, 2); const std::string a = settings.homeShortcut(t.takeCombo()); const HomeRoute r = homeRoute(a); logf("homecombo %d: %s%s", c, a.empty() ? "-" : a.c_str(), r == HomeRoute::MENU || r == HomeRoute::STRIP ? " (the menu's)" : r == HomeRoute::PIPE ? " (the emulator's)" : ""); if (r == HomeRoute::STRIP) { toggleMonitorStrip(); settings.gameUpdate(now); logf("homecombo: the monitor strip %s", settings.stripOn() ? "on" : "off"); } if (r == HomeRoute::TOOL) { const char* lx = getenv("BANANA_LIBEXEC"); if (system((shellQuote(std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/home-shortcut") + " " + shellQuote(a)).c_str()) != 0) {} } }	// homecombo <code>: Home and that button, its shortcut run (waited for)
		else if (op == "confirmstate") logf("confirmstate: %s south=%s", getenv("BANANA_CONFIRM") ? getenv("BANANA_CONFIRM") : "-", inputKey(BTN_SOUTH) == Key::A ? "A" : "B");	// the menu's confirm button now
		else if (op == "tickstate") logf("tickstate: %u", inputTicks());	// Menu ticks played (or tried, with no motor)
		else if (op == "remap") { std::string sy, rom; cs >> sy; std::getline(cs >> std::ws, rom); settings.remapGame(sy, rom); if (!settings.isOpen()) settings.open(); settings.openRemap(); logf("remap open"); }	// remap [<system> [rom]]: the Remap page, over that game
		else if (op == "remapstate") logf("remapstate: %s", settings.remapState().c_str());
		else if (op == "typeback") settings.typeBack();	// typeback: a keyboard's Backspace in a text field
		else if (op == "padkey") { int c = -1, v = 0; cs >> c >> v; if (c >= 0 && c < 0x300) { inputPad().key[c] = v != 0; inputPad().serial++; } }	// padkey <code> <0|1>: a key held or let go, raw
		// (stream D: its script verbs, each "else if (op == ...) { ... }")
		else if (op == "notices")	// notices: a look at the posted ones, as the device's loop's (the time moved on a second)
		{
			std::vector<notices::Notice> came;
			noticeCenter.lookedAt = -1e9;
			bool shown = noticeCenter.check(o.data, now, &came);
			for (auto& n : came) logf("notice came: %s: %s", n.title.c_str(), n.text.c_str());
			logf("notices: %s, %d waiting", shown ? ("showing " + noticeCenter.cur.title).c_str() : noticeCenter.showing(now) ? "still showing" : "none showing", noticeCenter.pending());
		}
		else if (op == "noticeshide") { noticeCenter.hide(now); logf("notices hidden"); }
		else if (op == "noticespage") { openPage(settings, "notices"); }
		else if (op == "datetimepage") { openPage(settings, "datetime"); logf("datetime open"); }
		else if (op == "storagepage") { openPage(settings, "storage"); }
		else if (op == "lockstart") { if (settings.lockSet()) settings.openLock(true); logf("lock at start: %s", settings.isOpen() ? "asked" : "none"); }
		else if (op == "lockpage") { settings.openLock(false); }
		else if (op == "gamelockdue") logf("gamelockdue: %s", settings.gameLockDue() ? "held" : "no");
		else if (op == "gamesleep") { int vt = 0; cs >> vt; const int a = settings.gameSleepAction(vt != 0); logf("gamesleep: %s", a == 1 ? "hold" : a == 2 ? "end" : "nothing"); }	// gamesleep <1: the game on its own VT>	// (a game-wait loop's look; BANANA_SLEPT fakes the sleep)
		else if (op == "panelupdate") logf("panelupdate: %d", settings.gameUpdate(now) ? 1 : 0);	// a pass of the game panel's loop
		else if (op == "backupoffer") logf("backupoffer: %s", settings.backupOffer() ? "said" : "none");
		else if (op == "backupdue") logf("backupdue: %s", settings.backupDue() ? "started" : "not due");
		else if (op == "lookwake") logf("lookwake: %s", settings.lockAfterWake(false) ? "locked" : "no lock asked");	// (BANANA_SLEPT fakes the sleep)
		else if (op == "lockstate") logf("lockstate: held=%d open=%d", settings.locked() ? 1 : 0, settings.isOpen() ? 1 : 0);
		else if (op == "rowkey") { std::string k; cs >> k; logf("rowkey %s: %s", k.c_str(), settings.selectKey(k) ? "selected" : "no such row"); }
		else if (op == "pcgames") { const bool ok = openPage(settings, "pcgames"); logf("pcgames %s", ok ? "open" : "no hub"); }	// the PC games hub
		else if (op == "pcstate") logf("pcstate: %s", settings.pcState().c_str());
		// the Friends window (as the friends icon's tap or R3 opens it)
		else if (op == "friends") { const bool ok = !settings.isOpen() && settings.friendsAvailable(); if (ok) { settings.setVariant(theme); settings.openFriendsWindow(now); } logf("friends %s", ok ? "open" : "no window"); }
		// friendsstate [ms]: the Friends window's state (real time until the steam tool has answered, up to ms; default 0)
		else if (op == "friendsstate")
		{
			int ms = 0; cs >> ms;
			for (int i = 0; i < ms / 10 && settings.friendsState().find(" line=") == std::string::npos; i++) { usleep(10000); settings.friendsWindowTick(now); }
			settings.friendsWindowTick(now);
			logf("friendsstate: %s", settings.friendsState().c_str());
		}
		// drag <screen> <x> <y0> <y1>: a finger down at y0, moved to y1 in four steps, up (px of a 640x480 panel)
		else if (op == "drag")
		{
			int scr = 0; float x = 0, y0 = 0, y1 = 0;
			cs >> scr >> x >> y0 >> y1;
			const float k = o.h / 480.0f;
			if (scr == 0 && settings.friendsWindowOpen())
			{
				settings.touchFriendsWindow(0, x * k, y0 * k, now);
				for (int i = 1; i <= 4; i++) settings.touchFriendsWindow(1, x * k, (y0 + (y1 - y0) * i / 4) * k, now);
				logf("drag: friends window result %d", (int)settings.touchFriendsWindow(2, x * k, y1 * k, now));
			}
		}
		else if (op == "quickstate") logf("quickstate: %s", settings.quickState().c_str());
		// gameperf <system's perf, - for none> <rom file name>: the mode the game would start in (banana-perf's)
		else if (op == "gameperf") { std::string sp, rom; cs >> sp; std::getline(cs >> std::ws, rom); logf("gameperf: %s %s", settings.playPerf(rom, sp == "-" ? "" : sp).c_str(), rom.c_str()); }
		else if (op == "rows") { std::string sec; std::getline(cs >> std::ws, sec); logf("rows %s: %s", sec.c_str(), settings.sectionRows(sec).c_str()); }	// rows <section>: a page's rows
		else if (op == "rowstate") logf("rowstate: %s", settings.rowState().c_str());	// rowstate: Settings' selected row
		else if (op == "toaststate") { settings.update(now); logf("toaststate: %s", settings.sayState().c_str()); }	// the toast up (E9)
		else if (op == "say")
		{
			// say <good|warning|critical> <line>[|<details>]: a toast, as an event in Settings shows one (E9)
			std::string tone, rest;
			cs >> tone;
			std::getline(cs >> std::ws, rest);
			const size_t bar = rest.find('|');
			settings.update(now);
			settings.say(tone == "critical" ? Settings::TONE_CRITICAL : tone == "warning" ? Settings::TONE_WARNING : Settings::TONE_GOOD,
				rest.substr(0, bar), bar == std::string::npos ? "" : rest.substr(bar + 1));
		}
		else if (op == "paused") { std::getline(cs >> std::ws, rnds::pausedGame); be.invalidate(); }	// paused [title]: a game behind the menu
		else if (op == "osdown") logf("osdown: %s", settings.ownLevelChange() ? "yes" : "no");	// osdown: the menu changed a level itself just now
		else if (op == "section") { std::string sec; std::getline(cs >> std::ws, sec); if (!settings.isOpen()) settings.open(); settings.openSection(sec); logf("section %s open", sec.c_str()); }	// section <name>: a settings page
		else if (op == "setupstate") { settings.update(now); logf("setupstate: %s", settings.setupState().c_str()); }
		else if (op == "setupagain") { settings.setup(false); logf("setup open (again)"); }
		else if (op == "setupat") { std::string at; cs >> at; settings.setup(true, at); logf("setup open at %s", at.c_str()); }
		else if (op == "card")
		{
			// card <name> <text...>: the Welcome card at the setup's end
			std::string name, t; cs >> name; std::getline(cs >> std::ws, t);
			settings.renderCard(t, settings.ownerName(), 196, 30);
			if (!save(0, o.headless + name + "-top.png") || !save(1, o.headless + name + "-bot.png")) return 1;
			logf("card %s", name.c_str());
		}
		else if (op == "arrival" || op == "arrivalbench")
		{
			// arrival <name> <ms>: the first boot's arrival at that time (from the boot animation's last frame);
			// arrivalbench: every frame of it 16.7 ms apart, the drawing timed (run it on a handheld for its CPU)
			static Arrival ar;
			static bool loaded = false;
			if (!loaded)
			{
				Splash sp;
				if (!sp.load(o.splash, o.banana + "/banana-48.png", variant, o.w, o.h, fonts::rnds(o.assets, fonts::LOGO)) || !ar.load(o.splash, o.w, o.h)) { logf("no splash assets in %s", o.splash.c_str()); return 1; }
				sp.draw(be.canvas(0), be.canvas(1), Splash::INTRO_END, true);
				ar.setStart(be.pixels(0), be.pixels(1));
				settings.renderCard("Welcome to", "", 174, 26);
				ar.setCaption(be.pixels(0));
				ar.onCue = [](const std::string& c) { logf("arrival cue %s", c.c_str()); };
				loaded = true;
			}
			if (op == "arrival")
			{
				std::string name; double t = 0;
				cs >> name >> t;
				ar.draw(be.canvas(0), be.canvas(1), t);
				if (!save(0, o.headless + name + "-top.png") || !save(1, o.headless + name + "-bot.png")) return 1;
				logf("arrival %s at %.0f ms", name.c_str(), t);
			}
			else
			{
				// per phase: the zoom and rumble, the burst, the flight, the glow, the card
				const double ends[] = { Arrival::RUMBLE_END, Arrival::LOCK, Arrival::FOLLOW_END, Arrival::WHITE, Arrival::END };
				const char* names[] = { "zoom", "burst", "follow", "glow", "card" };
				double sum[5] = {}, worst[5] = {};
				int cnt[5] = {}, over = 0;
				for (double t = 0; t < Arrival::END; t += 1000.0 / 60)
				{
					int ph = 0;
					while (ph < 4 && t >= ends[ph]) ph++;
					if (ar.still(t)) continue;
					double t0 = nowMs();
					ar.draw(be.canvas(0), be.canvas(1), t);
					double d = nowMs() - t0;
					sum[ph] += d; worst[ph] = std::max(worst[ph], d); cnt[ph]++;
					if (d > 12) over++;
				}
				for (int i = 0; i < 5; i++)
					logf("arrivalbench %s: %d frames, %.2f ms average, %.2f worst", names[i], cnt[i], cnt[i] ? sum[i] / cnt[i] : 0, worst[i]);
				logf("arrivalbench: %d frames over 12 ms", over);
			}
		}
		// helpcheck: every Settings row's help (and a game page's) laid out as the top panel would: fits or OVERFLOW
		else if (op == "helpcheck") { int n = settings.helpCheck([&](const std::string& l) { logf("%s", l.c_str()); }); logf("helpcheck: %d texts", n); }
		// search <text>: the search keyboard open with that text typed (START then searches)
		else if (op == "search") { std::string t; std::getline(cs, t); size_t b = t.find_first_not_of(' '); settings.openSearch(b == std::string::npos ? "" : t.substr(b)); logf("search open: \"%s\"", t.c_str()); }
		else if (op == "inkon")
		{
			// inkon <rrggbb>: the text on that accent (Text on accent's mode) and its second line, with their contrast
			std::string h; cs >> h;
			uint32_t bg = (uint32_t)strtoul(h.c_str(), nullptr, 16), ink = rnds::inkOn(bg), sub = rnds::subInkOn(bg);
			logf("inkon %06x: ink %06x (%.1f:1), sub %06x (%.1f:1)", bg, ink, rnds::contrastRatio(ink, bg), sub, rnds::contrastRatio(sub, bg));
		}
		else if (op == "romicon")
		{
			// romicon <path>: the DS ROM's own icon (from a .nds or a .zip), and a pixel from its middle
			std::string path;
			std::getline(cs >> std::ws, path);
			rnds::Bitmap b = rnds::romIcon(path);
			if (b.empty()) logf("romicon %s: none", path.c_str());
			else
			{
				const uint8_t* px = &b.px[(16 * b.w + 16) * 4];
				logf("romicon %s: %dx%d, middle #%02x%02x%02x", path.c_str(), b.w, b.h, px[0], px[1], px[2]);
			}
		}
		else if (op == "frame")
		{
			// frame: the screens drawn once, as the device draws them after a press (no picture: many in a row are cheap)
			if (settings.isOpen()) { settings.update(now); settings.update(now); settingsRender(); }
			else { settle(); ui.render(); }
		}
		else if (op == "trim") { letGoForGame(ui); logf("trim"); }	// trim: what a game's start lets go of
		else if (op == "heaptrim") logf("heaptrim: %.1f ms", heapTrim());	// heaptrim: the menu at rest gives the heap's free memory back
		// wakein: the ms until the next frame the main loop would draw untouched (-1: none), as it works it out
		else if (op == "wakein")
		{
			int w = settings.isOpen() ? (settings.animating() ? 0 : settings.nextWake(now)) : (ui.animating() ? 0 : ui.nextWake());
			const int dw = settings.isOpen() ? ui.idleDimWake(now) : -1;
			if (dw >= 0 && (w < 0 || dw < w)) w = dw;
			logf("wakein %d", w);
		}
		// idlebench MS: MS ms untouched, as the main loop paces it: a frame only when the menu (or Settings, its idle dim)
		// asks for one, none in between (the minute's redraw aside). Logs the frames by time from the start, in runs
		// (frames under 100 ms apart), and the idle time of the first
		else if (op == "idlebench")
		{
			double ms = 0; cs >> ms;
			const double t0 = now, end = now + ms;
			auto* lm = dynamic_cast<LayoutMenu*>(&ui);
			int frames = 0, changed = 0;
			double firstIdle = -1, runAt = -1, runLast = -1;
			int runN = 0;
			std::string runs;
			// (the screens as they are first, not counted: what the last command left)
			if (settings.isOpen()) { settings.update(now); settingsRender(); }
			else { settle(); ui.render(); }
			auto flush = [&] { if (runN) { char b[64]; snprintf(b, sizeof b, "%s%.0f-%.0f ms (%d)", runs.empty() ? "" : ", ", runAt - t0, runLast - t0, runN); runs += b; } runN = 0; };
			for (int guard = 0; guard < 100000; guard++)
			{
				int w;
				if (settings.isOpen())
				{
					settings.update(now);
					w = settings.animating() ? 0 : settings.nextWake(now);
					const int dw = ui.idleDimWake(now);
					if (dw >= 0 && (w < 0 || dw < w)) w = dw;
				}
				else { ui.update(now); ui.finishWork(); w = ui.animating() ? 0 : ui.nextWake(); }
				if (w < 0) break;
				const double at = now + (w > 0 ? w : 1000.0 / 60);	// (a frame due now: the next refresh)
				if (at > end) break;
				now = at;
				const int skipped = be.skipped;
				if (settings.isOpen()) { settings.update(now); settingsRender(); }
				else { ui.update(now); ui.render(); }
				frames++;
				changed += 2 - (be.skipped - skipped);
				if (firstIdle < 0 && lm) firstIdle = lm->idleFor(now);
				if (runN && now - runLast >= 100) flush();
				if (!runN) runAt = now;
				runLast = now; runN++;
			}
			flush();
			now = end;
			logf("idlebench: %d frames in %.0f ms untouched (%d screens changed), the first at idle %.0f ms: %s", frames, ms, changed, firstIdle, runs.empty() ? "none" : runs.c_str());
		}
		else if (op == "mem")
		{
			// mem: what the process holds now (RSS) and the texture caches' shares of it (the menu's, the settings')
			std::ifstream st("/proc/self/status");
			std::string ln, rss;
			auto kb = [](const std::string& l) { return std::to_string(atol(l.c_str() + l.find(':') + 1) / 1024) + " MB"; };
			std::string hwm, anon;
			while (std::getline(st, ln))
			{
				if (ln.compare(0, 6, "VmRSS:") == 0) rss = ln.substr(6);
				else if (ln.compare(0, 6, "VmHWM:") == 0) hwm = kb(ln);
				else if (ln.compare(0, 8, "RssAnon:") == 0) anon = kb(ln);
			}
			// (the heap: in use, free in its arenas - kept by the allocator, counted in RSS once touched - and mapped on its own)
			struct mallinfo2 mi = mallinfo2();
			auto mb = [](double b) { return b / 1048576; };
			logf("mem: HWM %s, anon %s; heap %.1f MB used, %.1f MB free in arenas, %.1f MB mapped; textures %d, %.1f MB pictures, %.1f MB scaled samples, %.1f MB rows; backend buffers %.1f MB%s%s",
				hwm.c_str(), anon.c_str(), mb((double)mi.uordblks), mb((double)mi.fordblks), mb((double)mi.hblkhd), texMem.count.load(), mb((double)texMem.pixels.load()),
				mb((double)texMem.samples.load()), mb((double)texMem.rows.load()), mb((double)be.bufferBytes()),
				dynamic_cast<LayoutMenu*>(&ui) ? "; layout " : "", dynamic_cast<LayoutMenu*>(&ui) ? dynamic_cast<LayoutMenu*>(&ui)->memReport().c_str() : "");
			Settings::CacheStats ss = settings.cacheStats();
			char sc[96];
			snprintf(sc, sizeof sc, "; settings cache %zu entries, %.1f MB of a %.1f MB budget", ss.entries, ss.bytes / 1048576.0, ss.budget / 1048576.0);
			if (auto* rm = dynamic_cast<RndsMenu*>(&ui))
			{
				rnds::UI::CacheStats cs = rm->engine().cacheStats();
				logf("mem: RSS%s; texture cache %zu entries, %.1f MB of a %.1f MB budget%s", rss.c_str(), cs.entries, cs.bytes / 1048576.0, cs.budget / 1048576.0, sc);
			}
			else logf("mem: RSS%s%s", rss.c_str(), sc);
		}
		else if (op == "touch")
		{
			// touch <screen> <x> <y>: a tap, in px of a 640x480 panel
			int scr = 1; float x = 0, y = 0;
			cs >> scr >> x >> y;
			float k = o.h / 480.0f;
			ui.input(now);	// (E10)
			if (settings.friendsWindowOpen())
			{
				if (scr == 0) { settings.touchFriendsWindow(0, x * k, y * k, now); logf("touch %.0f %.0f: friends window result %d", x, y, (int)settings.touchFriendsWindow(2, x * k, y * k, now)); }
				else { settings.closeFriendsWindow(now); logf("touch %.0f %.0f: friends window closed (the bottom screen)", x, y); }
				if (std::string f; settings.takeShelfLaunch(f)) logf("launch from Settings: %s", f.c_str());
			}
			else if (settings.isOpen() && scr == 1)
			{
				// (the frame the finger sees drawn first, as the device has it after every event: its chips are the
				// touch targets, Settings::hitChip)
				settings.update(now); settings.render();
				settings.touch(x * k, y * k, true);
				logf("touch %.0f %.0f: settings result %d", x, y, (int)settings.touch(x * k, y * k, false));
				if (settings.takeSetupFinished()) logf("setup finished: the welcome");
			}
			else
			{
				ui.touch(scr, x * k, y * k, true);
				logf("touch %.0f %.0f: %s", x, y, ui.touch(scr, x * k, y * k, false) ? "used" : "unused");
				const std::string rq = uiRequest(ui, settings, lib, "");
				if (!rq.empty()) logf("touch %.0f %.0f: %s", x, y, rq.c_str());
			}
		}
		else if (op == "shelves")
		{
			// shelves: the shelves in order, "id(games)", and which go into the Apps tab ("+apps")
			std::string r;
			for (int i = 0; i < lib.systemCount(); i++) r += " " + lib.shelf(i).def.id + "(" + std::to_string(lib.shelf(i).games.size()) + ")";
			logf("shelves:%s", r.c_str());
		}
		else if (op == "gameinfo")
		{
			// gameinfo: the selected game's info as the theme gets it (title, plays, last played, play time)
			const rnds::GameInfo gi = lib.game(ui.gameIndex());
			logf("gameinfo: %s | plays %s | last %s | time %s", gi.title.c_str(), gi.plays.c_str(), gi.last.c_str(), gi.time.c_str());
		}
		else if (op == "where") logf("where: view %d sys %d game %d", (int)ui.view(), ui.systemIndex(), ui.gameIndex());	// where the menu's selection is
		// picked: the shown system's id and the picked game's file (the tests' check that a list kept its game)
		else if (op == "picked")
		{
			const int si = ui.systemIndex(), gi = ui.gameIndex();
			const bool ok = si >= 0 && si < lib.systemCount() && gi >= 0 && gi < (int)lib.shelf(si).games.size();
			logf("picked: %s %s", si >= 0 && si < lib.systemCount() ? lib.shelf(si).def.id.c_str() : "-", ok ? lib.shelf(si).games[gi].path.c_str() : "-");
		}
		// vdrag <screen> <x> <y0> <y1> <ms>: a finger down at y0, moved to y1 in steps of 16 ms over ms, then up (px of a
		// 640x480 panel): the list follows it as it moves, a quick one flicks on (LayoutMenu::touchMove, dragRows)
		else if (op == "vdrag")
		{
			int scr = 1; float x = 0, y0 = 0, y1 = 0, ms = 200;
			cs >> scr >> x >> y0 >> y1 >> ms;
			const float k = o.h / 480.0f;
			ui.touch(scr, x * k, y0 * k, true);
			const int n = std::max(1, (int)(ms / 16));
			int moves = 0;
			for (int i = 1; i <= n; i++) { now += 16; ui.update(now); moves += ui.touchMove(scr, x * k, (y0 + (y1 - y0) * i / n) * k) ? 1 : 0; }
			const int during = ui.view() == rnds::UI::HOME ? ui.systemIndex() : ui.gameIndex();
			const bool used = ui.touch(scr, x * k, y1 * k, false);
			logf("vdrag %.0f to %.0f in %.0f ms: %d moves, at %d while held, %s, view %d sys %d game %d", y0, y1, ms, moves, during,
				used ? "used" : "unused", (int)ui.view(), ui.systemIndex(), ui.gameIndex());
		}
		else if (op == "evtouch")
		{
			// evtouch <rawX> <rawY>: a tap on the bottom touchscreen as its kernel sends it (type-B evdev events: down, then
			// up at the same place), read by the real reader (input.cpp, through BANANA_INPUT_FIFO) with the touchscreen's
			// own range (BANANA_EVTOUCH_RANGE=<maxX>x<maxY>, the AYN Thor's bottom 1239x1079; default the bottom screen's),
			// and mapped by the device's chain (touchToMenu) as on ROCKNIX: each screen a compositor's window of its own
			// size (kms_sdl.cpp). The frame the finger sees must be drawn first ("frame")
			int rx = 0, ry = 0;
			cs >> rx >> ry;
			ui.input(now);	// (E10)
			char range[32];
			snprintf(range, sizeof range, "%dx%d", be.screenWidth(1) - 1, be.screenHeight(1) - 1);
			if (const char* r = getenv("BANANA_EVTOUCH_RANGE")) snprintf(range, sizeof range, "%s", r);
			const std::string fifo = o.headless + "evtouch.fifo";
			unlink(fifo.c_str());
			mkfifo(fifo.c_str(), 0600);
			// (the caller's own FIFO, if any, put back after)
			const char* keep[2] = { getenv("BANANA_INPUT_FIFO"), getenv("BANANA_INPUT_FIFO_TOUCH") };
			const std::string kept[2] = { keep[0] ? keep[0] : "", keep[1] ? keep[1] : "" };
			const bool had[2] = { keep[0] != nullptr, keep[1] != nullptr };
			setenv("BANANA_INPUT_FIFO", fifo.c_str(), 1);
			setenv("BANANA_INPUT_FIFO_TOUCH", range, 1);
			// (sway's output transforms, as kms_sdl.cpp reads them from get_outputs: here BANANA_TOUCH_TRANSFORM's, the
			// device's override - ROCKNIX's Thor: 90,90)
			PanelFit pf[2];
			int turn[2] = { 0, 0 };
			touchTransforms(turn);
			for (int s = 0; s < 2; s++) { pf[s].set(be.screenWidth(s), be.screenHeight(s), be.screenWidth(s), be.screenHeight(s), 0); pf[s].touchTurn = turn[s]; }
			std::vector<InputEvent> got;
			{
				Input in;
				in.open("", be.width(), be.height());
				if (turn[0] || turn[1] || be.staged(0) || be.staged(1))
					in.mapTouch([&pf, &be](int s, float nx, float ny, bool wide, float& x, float& y)
					{
						return touchToMenu([&pf](int s1, float nx1, float ny1, bool w1, float& cx, float& cy) { return pf[s1 & 1].touchToCanvas(nx1, ny1, w1, cx, cy); },
							be, s, nx, ny, wide, x, y);
					});
				std::vector<input_event> q;
				auto ev = [&](int t, int c, int v) { input_event e = {}; e.type = t; e.code = c; e.value = v; q.push_back(e); };
				ev(EV_ABS, ABS_MT_SLOT, 0); ev(EV_ABS, ABS_MT_TRACKING_ID, 1); ev(EV_ABS, ABS_MT_POSITION_X, rx); ev(EV_ABS, ABS_MT_POSITION_Y, ry);
				ev(EV_KEY, BTN_TOUCH, 1); ev(EV_ABS, ABS_X, rx); ev(EV_ABS, ABS_Y, ry); ev(EV_SYN, SYN_REPORT, 0);
				ev(EV_ABS, ABS_MT_TRACKING_ID, -1); ev(EV_KEY, BTN_TOUCH, 0); ev(EV_SYN, SYN_REPORT, 0);
				const int w = ::open(fifo.c_str(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
				if (w >= 0) { (void)!write(w, q.data(), q.size() * sizeof(input_event)); ::close(w); }
				int fds[8], n = in.fds(fds, 8);
				for (int i = 0; i < n; i++) in.read(fds[i], [&](const InputEvent& e) { got.push_back(e); });
			}
			const char* names[2] = { "BANANA_INPUT_FIFO", "BANANA_INPUT_FIFO_TOUCH" };
			for (int k = 0; k < 2; k++) { if (had[k]) setenv(names[k], kept[k].c_str(), 1); else unsetenv(names[k]); }
			unlink(fifo.c_str());
			float cx = -1, cy = -1;
			bool used = false, down = false;
			for (const InputEvent& e : got)
			{
				if (e.type == InputEvent::TOUCH_DOWN) { down = true; cx = e.x; cy = e.y; ui.touch(e.screen, e.x, e.y, true); }
				else if (e.type == InputEvent::TOUCH_UP) used = ui.touch(e.screen, e.x, e.y, false);
			}
			if (!down) logf("evtouch %d %d: no touch reached the menu", rx, ry);
			else logf("evtouch %d %d: canvas %.0f %.0f, %s, view %d sys %d game %d", rx, ry, cx, cy, used ? "used" : "unused",
				(int)ui.view(), ui.systemIndex(), ui.gameIndex());
			const std::string rq = uiRequest(ui, settings, lib, "");
			if (!rq.empty()) logf("evtouch %d %d: %s", rx, ry, rq.c_str());
		}
		else if (op == "hswipe")
		{
			// hswipe <screen> <x0> <x1> <y> <ms>: a finger down at x0, moved to x1 in steps of 16 ms over ms, then up (px of
			// a 640x480 panel)
			int scr = 1; float x0 = 0, x1 = 0, y = 0, ms = 200;
			cs >> scr >> x0 >> x1 >> y >> ms;
			const float k = o.h / 480.0f;
			ui.touch(scr, x0 * k, y * k, true);
			const int n = std::max(1, (int)(ms / 16));
			int moves = 0;
			for (int i = 1; i <= n; i++) { now += 16; ui.update(now); moves += ui.touchMove(scr, (x0 + (x1 - x0) * i / n) * k, y * k) ? 1 : 0; }
			const bool used = ui.touch(scr, x1 * k, y * k, false);
			logf("hswipe %.0f to %.0f: %d moves, %s, view %d game %d", x0, x1, moves, used ? "used" : "unused", (int)ui.view(), ui.gameIndex());
		}
		else if (op == "gamepanel")
		{
			// gamepanel <screen> <rom>: the game panel for a RetroArch game on the other screen, with the Pokémon
			// companion and its pages when the ROM is a game it knows (its tables read before going on), as gamePanel
			// runs them for a real game
			int scr = 1; std::string rom;
			cs >> scr;
			std::getline(cs >> std::ws, rom);
			static pkmn::Companion comp;
			static std::unique_ptr<gba::Host> host;
			settings.gbaRelease();
			host.reset();
			bool pk = comp.open(rom);
			for (int i = 0; pk && i < 300 && !comp.tables(); i++) usleep(10000);
			settings.companion = pk ? &comp : nullptr;
			if (pk)
			{
				mkdir((o.headless + "gba-state").c_str(), 0755);
				host = std::make_unique<gba::Host>(comp, o.headless + "gba-state", false);
			}
			static VirtualKeyboard testVkbd;	// (tests: the panel's Keys tile without a /dev/uinput device)
			settings.gameKeyboard(getenv("BANANA_TEST_VKBD") ? &testVkbd : nullptr);
			settings.gameHome = getenv("BANANA_HOME_KEY") != nullptr;
			settings.gameOpen("Pokemon Test", "Game Boy Advance", scr, true);
			settings.gbaAttach(host.get());
			logf("gamepanel %s: companion %s", rom.c_str(), pk ? comp.game()->name : "none");
		}
		else if (op == "pokefeed")
		{
			// pokefeed <file>: the companion's requests, then the file as RetroArch's answers to them; a read the file has
			// no answer for (the save's, which the pages ask for) answered with zeros: nothing there
			std::string path;
			std::getline(cs >> std::ws, path);
			if (!settings.companion) { logf("pokefeed: no companion"); return 2; }
			std::string r = settings.companion->requests(now);
			std::ifstream f(path);
			std::stringstream b;
			b << f.rdbuf();
			std::string d = b.str();
			std::istringstream asked(r);
			for (std::string line; std::getline(asked, line);)
			{
				std::istringstream w(line);
				std::string cmd, addr; int len = 0;
				if (!(w >> cmd >> addr >> len) || cmd != "READ_CORE_MEMORY" || d.find("READ_CORE_MEMORY " + addr + " ") != std::string::npos) continue;
				d += "READ_CORE_MEMORY " + addr;
				for (int i = 0; i < len; i++) d += " 00";
				d += "\n";
			}
			settings.companion->feed(d.data(), d.size());
			settings.gameUpdate(now);
			const pkmn::Snapshot& sn = settings.companion->snapshot();
			logf("pokefeed %s: asked %d, party %zu, battle %d, foes %zu, view %s", path.c_str(), (int)std::count(r.begin(), r.end(), '\n'),
				sn.party.size(), (int)sn.inBattle, sn.foes.size(), settings.gamePanelView().c_str());
		}
		else if (op == "gcpanel")
		{
			// gcpanel <screen> <definitions folder> <rom>: the game panel with the game companion (gamecomp.h) when a
			// definition there matches the ROM
			int scr = 1; std::string dir, rom;
			cs >> scr >> dir;
			std::getline(cs >> std::ws, rom);
			static gcomp::Engine gc;
			bool on = gc.open(rom, dir);
			settings.companion = nullptr;
			settings.gameComp = on ? &gc : nullptr;
			settings.gameOpen("Companion Test", "Game Boy Advance", scr, true);
			logf("gcpanel %s: companion %s", rom.c_str(), on ? gc.game()->title.c_str() : "none");
		}
		else if (op == "gstates")
		{
			// gstates <dir>: the game panel's save states for <dir>/test.gba, states in <dir> (before gamepanel)
			std::string dir;
			std::getline(cs >> std::ws, dir);
			settings.gameRom(dir + "/test.gba", dir);
			logf("gstates %s", dir.c_str());
		}
		else if (op == "ndsoverlay")
		{
			// ndsoverlay [rom]: the DS companion's overlay (nds/overlay.h) end to end, as on the handheld: this process
			// paints in runWhileGame while a child plays BananaDS's part (ndsPresenterTest); the game's end is the child's.
			// Without a ROM the overlay's test page; with one of the nine games the companion's pages with its ROM data
			std::string romPath;
			std::getline(cs >> std::ws, romPath);
			const std::string f = o.headless + "companion-overlay.shm";
			nds::setAssets(o.assets);
			nds::Overlay ov;
			if (!ov.create(o.w, o.h, f)) { logf("ndsoverlay: no file"); return 2; }
			std::unique_ptr<nds::OverlayPage> page;
			if (romPath.empty()) page = nds::makeTestPage(ov);
			else
			{
				std::string err;
				auto r = nds::loadRom(romPath, o.headless + "nds-cache", &err);
				if (!r) { logf("ndsoverlay: %s: %s", romPath.c_str(), err.c_str()); return 2; }
				auto pp = std::make_unique<nds::PagesPage>(ov, o.assets, variant == "light");
				nds::PageData d;
				d.rom = r;
				pp->setData(d);
				page = std::move(pp);
				logf("ndsoverlay: %s", r->game.title.c_str());
			}
			fflush(nullptr);
			pid_t pid = fork();
			if (pid == 0) _exit(ndsPresenterTest(f, o.headless, !romPath.empty()));
			int status = 0;
			nds::runWhileGame(ov, *page, pid, status);
			const bool ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
			logf("ndsoverlay: the presenter %s; %llu pictures sent (%.0f KB)", ok ? "passed" : "FAILED", (unsigned long long)ov.framesSent,
				ov.bytesSent / 1024.0);
			ov.close();
			if (!ok || access(f.c_str(), F_OK) == 0) return 1;
		}
		else if (op == "rablock")
		{
			// rablock <file>: an emulator's RetroAchievements block (bcomp.h) from "key value" lines - state N, game N,
			// rp text, near id percent measured title..., unlock id title... - through a producer in this process
			std::string path;
			std::getline(cs >> std::ws, path);
			static CompLink link;
			static bcomp_producer prod;
			if (!link.open())
			{
				link.create(o.headless + "companion.shm");
				bcomp_attach(&prod, (o.headless + "companion.shm").c_str());
				bcomp_publish(&prod);
			}
			std::ifstream f(path);
			std::string ln;
			bcomp_ra_begin(&prod);
			bcomp_ra& ra = prod.shm->ra;
			int nn = 0;
			while (std::getline(f, ln))
			{
				std::istringstream ls(ln);
				std::string k;
				ls >> k;
				if (k == "state") ls >> ra.state;
				else if (k == "game") ls >> ra.game_id;
				else if (k == "rp") { std::string v; std::getline(ls >> std::ws, v); snprintf(ra.rp, sizeof ra.rp, "%s", v.c_str()); }
				else if (k == "near" && nn < BCOMP_RA_NEAR)
				{
					bcomp_ra_near& n = ra.near_[nn++];
					std::string m, t;
					ls >> n.id >> n.percent >> m;
					std::getline(ls >> std::ws, t);
					snprintf(n.measured, sizeof n.measured, "%s", m.c_str());
					snprintf(n.title, sizeof n.title, "%s", t.c_str());
				}
				else if (k == "unlock") { uint32_t id = 0; std::string t; ls >> id; std::getline(ls >> std::ws, t); bcomp_ra_push(&prod, BCOMP_EV_UNLOCK, id, "", t.c_str()); }
			}
			bcomp_ra_end(&prod);
			settings.link = &link;
			settings.gameUpdate(now);
			logf("rablock %s: state %u rp '%s' near %d", path.c_str(), ra.state, ra.rp, nn);
		}
		else if (op == "gcaudit")
		{
			// gcaudit <definitions folder>: every definition's pages drawn once (nothing read): what may want a look
			std::string dir;
			std::getline(cs >> std::ws, dir);
			std::istringstream idx(gcomp::makeIndex(dir));
			std::string ln;
			int n = 0, issues = 0;
			while (std::getline(idx, ln))
			{
				if (ln.empty() || ln[0] == '#') continue;
				std::string why;
				auto d = gcomp::loadDef(dir + "/" + ln.substr(0, ln.find('\t')), &why);
				if (!d) { logf("gcaudit %s: %s", ln.c_str(), why.c_str()); issues++; continue; }
				static gcomp::Engine gc;
				gc.openDef(d);
				gc.requests(0);
				settings.companion = nullptr;
				settings.gameComp = &gc;
				settings.gameOpen(d->title, "Game Boy Advance", 1, true);
				issues += settings.gcAudit([&](const std::string& l) { logf("gcaudit %s", l.c_str()); });
				settings.gameClose();
				settings.gameComp = nullptr;
				n++;
			}
			logf("gcaudit: %d definitions, %d to look at", n, issues);
		}
		else if (op == "gcfeed")
		{
			// gcfeed <file>: the game companion's requests (logged), then the file as RetroArch's answers ("-": none)
			std::string path;
			std::getline(cs >> std::ws, path);
			if (!settings.gameComp) { logf("gcfeed: no companion"); return 2; }
			std::string r = settings.gameComp->requests(now + 1e9);	// (always due)
			std::string d;
			if (path != "-") { std::ifstream f(path); std::stringstream b; b << f.rdbuf(); d = b.str(); }
			settings.gameComp->feed(d.data(), d.size());
			settings.gameUpdate(now);
			std::string one = r;
			std::replace(one.begin(), one.end(), '\n', ';');
			logf("gcfeed %s: asked %d (%s) seen %d", path.c_str(), settings.gameComp->reads(), one.c_str(), (int)settings.gameComp->snapshot().seen);
		}
		else if (op == "gbutton")
		{
			// gbutton <f|back|l2|r2|l3|r3>: that button pressed while the game runs (F: the menu; a Companion button
			// switches between the menu and the companion)
			std::string b;
			cs >> b;
			const int code = b == "f" ? BTN_MODE : b == "back" ? BTN_Z : b == "l2" ? BTN_TL2 : b == "r2" ? BTN_TR2 : b == "l3" ? BTN_THUMBL : b == "r3" ? BTN_THUMBR : 0;
			const bool changed = settings.gameButton(code, now);
			logf("gbutton %s: %s view %s", b.c_str(), changed ? "switched" : "nothing", settings.gamePanelView().c_str());
		}
		else if (op == "settle") settings.settle();	// settle: the rows' and tiles' glide at rest (a still picture of the picked row)
		else if (op == "gdown")
		{
			// gdown <x> <y>: a finger put down on the game panel and held (px of a 640x480 panel): the pressed tile's look
			float x = 0, y = 0;
			cs >> x >> y;
			settings.gameTouch(x * o.h / 480.0f, y * o.h / 480.0f, true);
		}
		else if (op == "gtouch")
		{
			// gtouch <x> <y>: a tap on the game panel, in px of a 640x480 panel
			float x = 0, y = 0;
			cs >> x >> y;
			float k = o.h / 480.0f;
			settings.gameTouch(x * k, y * k, true);
			const Settings::GameAction act = settings.gameTouch(x * k, y * k, false);
			settings.gameUpdate(now);
			logf("gtouch %.0f %.0f: action %d keys %d view %s", x, y, (int)act, settings.gameKeysOpen() ? 1 : 0, settings.gamePanelView().c_str());
		}
		else if (op == "gbahost")
		{
			// gbahost: waits (up to 10 s) for the GBA companion's ROM data (gamepanel's host)
			if (!settings.companion) { logf("gbahost: no companion"); return 2; }
			for (int i = 0; i < 1000; i++)
			{
				settings.gameUpdate(now);
				if (settings.gbaReady() != 0) break;
				usleep(10000);
			}
			settings.gameUpdate(now);
			logf("gbahost: %s %s view %s", settings.gbaReady() > 0 ? "ready" : settings.gbaReady() < -1 ? "unsupported" : settings.gbaReady() < 0 ? "failed" : "timeout",
				settings.gbaTitle().c_str(), settings.gamePanelView().c_str());
		}
		else if (op == "gshot")
		{
			std::string name; cs >> name;
			settings.gameUpdate(now);
			settings.gameRender();
			if (!save(0, o.headless + name + "-top.png") || !save(1, o.headless + name + "-bot.png")) { logf("can't write %s", name.c_str()); return 1; }
			logf("gshot %s", name.c_str());
		}
		else if (op == "tdown" || op == "tmove" || op == "tup")
		{
			// tdown|tmove|tup <x> <y>: a finger down, moving, lifted on the settings' bottom panel (px of a 640x480 one)
			float x = 0, y = 0;
			cs >> x >> y;
			const float k = o.h / 480.0f;
			if (!settings.isOpen()) { logf("%s: the settings aren't open", op.c_str()); return 2; }
			if (op == "tdown") logf("tdown %.0f %.0f: settings result %d", x, y, (int)settings.touch(x * k, y * k, true));
			else if (op == "tmove") logf("tmove %.0f %.0f: %s", x, y, settings.touchMove(x * k, y * k) ? "moved" : "nothing");
			else logf("tup %.0f %.0f: settings result %d", x, y, (int)settings.touch(x * k, y * k, false));
		}
		else if (op == "swipe")
		{
			// swipe <x1> <y1> <x2> <y2>: a finger down at one point and up at the other, on the settings' bottom panel (or
			// the menu's, Settings closed)
			float x1 = 0, y1 = 0, x2 = 0, y2 = 0;
			cs >> x1 >> y1 >> x2 >> y2;
			float k = o.h / 480.0f;
			if (!settings.isOpen())
			{
				// (the menu's bottom screen: a drag over its list, E3)
				ui.touch(1, x1 * k, y1 * k, true);
				const bool used = ui.touch(1, x2 * k, y2 * k, false);
				logf("swipe %.0f %.0f -> %.0f %.0f: %s, view %d sys %d game %d", x1, y1, x2, y2, used ? "used" : "unused", (int)ui.view(), ui.systemIndex(), ui.gameIndex());
				continue;
			}
			settings.update(now); settings.render();
			settings.touch(x1 * k, y1 * k, true);
			logf("swipe %.0f %.0f -> %.0f %.0f: settings result %d", x1, y1, x2, y2, (int)settings.touch(x2 * k, y2 * k, false));
		}
		else if (op == "shot" && fx.active())
		{
			// the launch animation's frame at the script's clock
			std::string name; cs >> name;
			uint32_t* const scr[2] = { be.screenPixels(0), be.screenPixels(1) };
			const double t0 = nowMs();
			fx.frame(now - fxAt, scr);
			const double t1 = nowMs();
			if (!save(0, o.headless + name + "-top.png") || !save(1, o.headless + name + "-bot.png")) { logf("can't write %s", name.c_str()); return 1; }
			logf("shot %s (launchfx at %.0f ms, frame %.2f ms)", name.c_str(), now - fxAt, t1 - t0);
		}
		else if (op == "fxwait") { cs >> fxWait; logf("fxwait %.0f ms", fxWait); }	// fxwait <ms>: a launch waits that long for its pictures (0: as a press before they are made)
		else if (op == "fxbench" && !fx.active()) logf("fxbench: no launch animation playing");
		else if (op == "fxbench")
		{
			// fxbench: every frame of the launch animation as a 120 Hz panel would show them, timed (the screens left as
			// they were: the script's clock doesn't move)
			std::vector<uint32_t> keep[2];
			grabScreens(be, keep);
			uint32_t* const scr[2] = { be.screenPixels(0), be.screenPixels(1) };
			double sum = 0, worst = 0, worstAt = 0;
			int n = 0;
			for (double t = 0; t < fx.end(); t += 1000.0 / 120, n++)
			{
				const double t0 = nowMs();
				fx.frame(t, scr);
				const double d = nowMs() - t0;
				sum += d;
				if (d > worst) { worst = d; worstAt = t; }
			}
			for (int sc = 0; sc < 2; sc++) std::copy(keep[sc].begin(), keep[sc].end(), be.screenPixels(sc));
			fx.redrawAll();
			logf("fxbench: %d frames, %.2f ms on average, %.2f at worst (at %.0f ms), %d threads", n, n ? sum / n : 0.0, worst, worstAt, Pool::get().threads());
		}
		else if (op == "shot")
		{
			std::string name; cs >> name;
			double t0 = 0, t1 = 0;
			if (settings.isOpen())
			{
				settings.update(now);	// what came back since the last command (a press skips the update below)
				settings.update(now);
				settingsRender();
				t0 = nowMs(); settingsRender(); t1 = nowMs();
			}
			else
			{
				settle(); ui.render(); settle(); ui.render();
				t0 = nowMs();
				ui.render();
				t1 = nowMs();
			}
			if (!save(0, o.headless + name + "-top.png") || !save(1, o.headless + name + "-bot.png")) { logf("can't write %s", name.c_str()); return 1; }
			logf("shot %s (frame %.2f ms, wake %d)", name.c_str(), t1 - t0, ui.nextWake());
		}
		else if (op == "rawframe")
		{
			// rawframe <name> [jobs]: one frame as the device draws it, the picture workers having done only <jobs> of the
			// waiting pictures (default 0): what shows while a new game's box is still being made (shot finishes them all)
			std::string name; int jobs = 0; cs >> name >> jobs;
			ui.update(now);
			for (int i = 0; i < jobs && ui.workOnce(); i++) {}
			ui.update(now);
			ui.render();
			if (!save(0, o.headless + name + "-top.png") || !save(1, o.headless + name + "-bot.png")) { logf("can't write %s", name.c_str()); return 1; }
			logf("rawframe %s", name.c_str());
		}
		else if (op == "splash")
		{
			// splash <name> <ms> [ready]: the boot animation at that time
			std::string name; double t = 0; int ready = 0;
			cs >> name >> t >> ready;
			static Splash sp;
			static bool loaded = false;
			if (!loaded && !(loaded = sp.load(o.splash, o.banana + "/banana-48.png", variant, o.w, o.h, fonts::rnds(o.assets, fonts::LOGO)))) { logf("no splash assets in %s", o.splash.c_str()); return 1; }
			sp.draw(be.canvas(0), be.canvas(1), t, ready != 0);
			if (!save(0, o.headless + name + "-top.png") || !save(1, o.headless + name + "-bot.png")) return 1;
			logf("splash %s at %.0f ms", name.c_str(), t);
		}
		else if (op == "trans")
		{
			// trans <kind> <name> <ms>: a frame of the theme's fades (fadeTransitions): game (black to the menu, a game
			// ended), boot (the boot animation's end to the menu), arrival (the first boot's), outro (the menu to black)
			std::string kind, name; double t = 0;
			cs >> kind >> name >> t;
			std::vector<uint32_t> menu[2], other[2], caption[2];
			settle(); be.invalidate(); ui.render(); grabScreens(be, menu);
			if (kind == "boot" || kind == "arrival")
			{
				Splash sp;
				if (!sp.load(o.splash, o.banana + "/banana-48.png", variant, o.w, o.h, fonts::rnds(o.assets, fonts::LOGO))) { logf("no splash assets in %s", o.splash.c_str()); return 1; }
				sp.draw(be.canvas(0), be.canvas(1), Splash::INTRO_END, true);
				grabScreens(be, other);
			}
			if (kind == "arrival") { static Intro intro; introLoad(intro, be, settings, o.banana + "/banana-48.png"); arrivalFrame(be, other, intro, t); }
			else if (kind == "game") mixScreens(be, nullptr, menu, easeInOutF((float)(t / 220)));
			else if (kind == "boot") mixScreens(be, other, menu, easeInOutF((float)(t / 260)));
			else if (kind == "outro") mixScreens(be, menu, nullptr, easeInOutF((float)(t / 200)));
			else { logf("trans: no %s", kind.c_str()); return 2; }
			if (!save(0, o.headless + name + "-top.png") || !save(1, o.headless + name + "-bot.png")) return 1;
			logf("trans %s %s at %.0f ms (fades %d)", kind.c_str(), name.c_str(), t, fadeTransitions(be) ? 1 : 0);
		}
		else if (op == "outro")
		{
			// outro <name> <ms>: the shutdown animation at that time
			std::string name; double t = 0;
			cs >> name >> t;
			static Splash sp;
			static bool loaded = false;
			if (!loaded && !(loaded = sp.load(o.splash, o.banana + "/banana-48.png", variant, o.w, o.h, fonts::rnds(o.assets, fonts::LOGO)))) { logf("no splash assets in %s", o.splash.c_str()); return 1; }
			sp.onCue = [](const std::string& n) { logf("outro cue %s", n.c_str()); };
			sp.drawOutro(be.canvas(0), be.canvas(1), t);
			if (!save(0, o.headless + name + "-top.png") || !save(1, o.headless + name + "-bot.png")) return 1;
			logf("outro %s at %.0f ms", name.c_str(), t);
		}
		else if (op == "bench")
		{
			// bench N [EVERY BUTTON]: N frames 16.7 ms apart, as the panels would show them: the main thread's time per
			// frame (the engine's and the backend's; the drawing alone after it, then the picture worker's, done between
			// the two here), pressing
			// BUTTON every EVERY frames (scrolling)
			int n = 60, every = 0; std::string bn;
			cs >> n >> every >> bn;
			Key bk = bn == "left" ? Key::LEFT : bn == "up" ? Key::UP : bn == "down" ? Key::DOWN : Key::RIGHT;
			double total = 0, worst = 0, draw = 0, drawWorst = 0, work = 0, workWorst = 0;
			be.skipped = 0;
			be.redrawn = 0;
			be.composeMs = 0;
			std::vector<double> dts;
			for (int i = 0; i < n; i++)
			{
				now += 1000.0 / 60;
				const double comp0 = be.composeMs;
				rnds::UI::Button btn;
				if (every > 0 && i % every == 0 && uiButton(bk, btn)) ui.press(btn);
				double t0 = nowMs();
				ui.update(now);
				double t1 = nowMs();
				ui.finishWork();
				double t2 = nowMs();
				ui.render();
				double t3 = nowMs(), dt = (t1 - t0) + (t3 - t2);
				total += dt; worst = std::max(worst, dt);
				dts.push_back(dt);
				// (BANANA_BENCH_FRAMES=1: each long frame by number, the engine's part and the drawing's)
				static const bool frames = getenv("BANANA_BENCH_FRAMES") != nullptr;
				if (frames && dt > 8) logf("bench frame %d: %.2f ms (engine %.2f, drawing %.2f, composing %.2f)", i, dt, t1 - t0, t3 - t2, be.composeMs - comp0);
				draw += t3 - t2; drawWorst = std::max(drawWorst, t3 - t2);
				work += t2 - t1; workWorst = std::max(workWorst, t2 - t1);
			}
			// (the main thread's time: the worker's runs beside it on the device)
			std::sort(dts.begin(), dts.end());
			double p95 = dts.empty() ? 0 : dts[std::min(dts.size() - 1, (size_t)(dts.size() * 0.95))];
			int over = 0;
			for (double d : dts) over += d > 16.7;
			logf("bench: %d frames, %.2f ms average, %.2f ms p95, %d over 16.7 ms (composing the screens %.2f ms average)", n, n ? total / n : 0, p95, over, n ? be.composeMs / n : 0);
			logf("bench: %d frames, %.2f ms average, %.2f ms worst (drawing %.2f / %.2f; the worker %.2f / %.2f), %d of %d screens unchanged, %.1f%% of pixels drawn again", n, total / n, worst,
				draw / n, drawWorst, work / n, workWorst, be.skipped, 2 * n, 100.0 * be.redrawn / (2.0 * n * be.width() * be.height()));
		}
		else if (op == "achstate")
		{
			// achstate [ms]: the Achievements page's state (real time until the list is there, up to ms; default 0)
			int ms = 0; cs >> ms;
			for (int i = 0; i < ms / 10 && settings.achState().compare(0, 7, "working") == 0; i++) usleep(10000);
			settings.update(now);
			logf("achstate: %s rows=%s", settings.achState().c_str(), settings.achRows().c_str());
		}
		else if (op == "videobench")
		{
			// videobench N: N frames of a playing video background (a theme's "video" element), as the main loop draws
			// them once nothing else moves: woken when the video's next frame is due (real time: the decoder runs on its
			// own thread), a frame that changed nothing followed by a refresh's wait (the loop's quiet refresh). The time
			// per frame that drew (the engine and the backend), the composing alone, and this thread's CPU time per video
			// frame, the wakes that drew nothing included (with BANANA_THREADS=1: all of the drawing).
			// BANANA_VIDEOBENCH_FULL: every frame laid out in full (no LayoutMenu::renderVideoFrame). NAME: the last
			// frame's screens saved as <headless>NAME-top.png / -bot.png, as drawn (no frame drawn for the picture)
			int n = 60;
			std::string keep;
			cs >> n >> keep;
			std::vector<double> dts;
			double compose = 0;
			int drawn = 0, waited = 0, full = 0, idle = 0;
			be.composeMs = 0;
			const uint64_t lf0 = be.layerFrames, lb0 = be.layerBuilds;
			auto cpuMs = [] { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; };
			double cpu = 0, real = nowMs();
			for (int i = 0; drawn < n && i < 20 * n; i++)
			{
				int w = 0;
				while (ui.nextWake() != 0 && w < 400) { usleep(500); w++; }
				waited += w == 400;
				const double r = nowMs();
				now += r - real;
				real = r;
				uint64_t r0 = be.redrawn;
				double c0 = be.composeMs, t0 = nowMs(), u0 = cpuMs();
				ui.update(now);
				if (getenv("BANANA_VIDEOBENCH_FULL") || !ui.renderVideoFrame()) { full++; ui.render(); }	// (as the main loop does)
				double t1 = nowMs();
				cpu += cpuMs() - u0;
				if (be.redrawn != r0) { drawn++; dts.push_back(t1 - t0); compose += be.composeMs - c0; }
				else { idle++; usleep(16667); }
			}
			std::sort(dts.begin(), dts.end());
			double sum = 0;
			for (double d : dts) sum += d;
			const size_t m = dts.size();
			logf("videobench: %d frames drew (%d wakes drew nothing, %d waits timed out), %.2f ms average, %.2f median, %.2f p95 (composing %.2f ms average); "
				"CPU %.2f ms a frame", drawn, idle, waited, m ? sum / m : 0, m ? dts[m / 2] : 0, m ? dts[std::min(m - 1, (size_t)(m * 0.95))] : 0, m ? compose / m : 0,
				m ? cpu / m : 0);
			logf("videobench: %llu frames over the video's layer, %llu layers made, %d laid out in full", (unsigned long long)(be.layerFrames - lf0), (unsigned long long)(be.layerBuilds - lb0), full);
			if (!keep.empty() && (!save(0, o.headless + keep + "-top.png") || !save(1, o.headless + keep + "-bot.png"))) return 1;
		}
		else if (!op.empty()) { logf("unknown command %s", op.c_str()); return 2; }
		if (lib.pendingAchievements() >= 0)
		{
			const int g = lib.pendingAchievements();
			lib.clearAchievements();
			openGamePage(settings, lib, g);
			settings.openAchievements();
			logf("achievements %d: %s", g, settings.achState().c_str());
		}
		if (lib.pendingFriends())
		{
			lib.clearFriends();
			const bool ok = !settings.isOpen() && !settings.friendsWindowOpen() && settings.friendsAvailable();
			if (ok) { settings.setVariant(theme); settings.openFriendsWindow(now); }
			logf("friends tap: %s", ok ? settings.friendsState().c_str() : "not opened");
		}
		if (settings.friendsWindowOpen()) settings.friendsWindowTick(now);
		if (settings.isOpen()) { settings.update(now); settings.update(now); }
		// (Show / Hide in the Running list: the tool's command, run at once here; the device runs it once the sheet is gone)
		if (std::string ac = settings.takeAppCommand(); !ac.empty())
		{
			logf("app command: %s", ac.c_str());
			if (system(ac.c_str()) != 0) logf("app command failed");
		}
		auto launched = [&](int g)
		{
			recordEvent("game", "start: %s (%s)", lib.gameAt(g).title.c_str(), lib.systemOf(g).id.c_str());
			// (a background app: through the apps tool, the menu staying up)
			if (appsOn && lib.gameCount() > g && g >= 0)
				if (std::string bg = backgroundStart(lib.systemOf(g), lib.gameAt(g), o.data); !bg.empty())
				{
					logf("launch %d: background app: %s", g, bg.c_str());
					if (system(bg.c_str()) != 0) logf("launch %d: the apps tool failed", g);
					appPoll.soon(now);
					return;
				}
			// (an internal page's entry first: in a test there is no .app file for it, so no game at g)
			if (openPage(settings, launchPage(lib, g))) { ui.setHome(lib.currentShelf()); logf("launch %d: %s open", g, lib.systemOf(g).run.c_str()); }
			else logf("launch %d: %s (system %s)", g, lib.gameAt(g).path.c_str(), lib.systemOf(g).id.c_str());
		};
		if (fx.active() && now - fxAt >= fx.end()) { logf("launchfx: played (%.0f ms)", fx.end()); fx.stop(); fxDone = true; }
		if (fxDone) { fxDone = false; fxPrep.drop(); launched(fxGame); fxGame = -1; }
		// the launch animation, as the theme's launch (the press) ends: at once, at the script's clock
		auto fxLaunch = [&]
		{
			const int g = lib.pendingLaunch();
			auto* lm = dynamic_cast<LayoutMenu*>(&ui);
			if (g < 0 || fx.active() || !lm || !lm->launchFx() || !launchPage(lib, g).empty()) return false;
			if (appsOn && lib.systemOf(g).background) return false;	// (a background app: no game launch animation)
			lib.clearLaunch();
			// (the frame the panels would show now drawn first, its pictures made: a test's frames are the same every
			// run; and the animation's pictures waited for)
			settle();
			std::string why;
			if (launchBegin(ui, be, fxPrep, fx, now, fxWait, why)) { fxGame = g; fxAt = now; }
			else { logf("launchfx: none (%s): the menu fades", why.c_str()); launched(g); }
			return true;
		};
		if (!fxLaunch() && lib.pendingLaunch() >= 0)
		{
			int g = lib.pendingLaunch();
			lib.clearLaunch();
			launched(g);
		}
		ui.update(now);
		fxLaunch();
		if (rearrange(lib, ui)) logf("shelf: %d systems, cursor on %s", lib.systemCount(), lib.shelf(ui.systemIndex()).def.id.c_str());
	}
	return 0;
}

// a process's start time (/proc/<pid>/stat field 22): the pid file's second word, so a reused pid is not the game
static unsigned long long procStart(pid_t pid)
{
	char path[32], buf[1024];
	snprintf(path, sizeof path, "/proc/%d/stat", (int)pid);
	FILE* f = fopen(path, "r");
	if (!f || !fgets(buf, sizeof buf, f)) { if (f) fclose(f); return 0; }
	fclose(f);
	char* q = strrchr(buf, ')');
	if (!q) return 0;
	q += 2;
	for (int i = 0; i < 19 && *q; i++) { while (*q && *q != ' ') q++; while (*q == ' ') q++; }
	return strtoull(q, nullptr, 10);
}

// a command to the non-blocking game-panel pipe: EAGAIN is retried for 200 ms (a loading game isn't reading yet)
static bool pipeWrite(int fd, const char* p, size_t n)
{
	const double until = nowMs() + 200;
	while (n)
	{
		ssize_t w = write(fd, p, n);
		if (w > 0) { p += w; n -= (size_t)w; continue; }
		if (w == 0) return false;
		if (w < 0 && errno == EINTR) continue;
		if (w < 0 && errno == EAGAIN)
		{
			int left = (int)(until - nowMs());
			if (left > 0)
			{
				pollfd pf = { fd, POLLOUT, 0 };
				int r = poll(&pf, 1, left);
				if (r < 0 && errno == EINTR) continue;
				if (r > 0) continue;
			}
		}
		return false;
	}
	return true;
}

// ---- the boot animation and the hand-over to the menu --------------------------------------------------------
// one frame to the panels, then wait for its flip (or a signal)
static int gUnsent = 0;	// frames present() refused because a flip was still pending (never shown)
// The wait for the flips. A signal (bananad's after a wake, a volume key's) interrupts poll() (EINTR): it used to end the
// wait with the flips still pending, and nothing read their event after that: present() refused every later frame
// ("a flip still pending") and the panels kept one picture until the menu's loop took over (the first boot's arrival
// "froze", 2026-10-27). Now the wait goes on after EINTR, and a frame still waits for an earlier flip before it goes.
static void waitFlips(Display& disp, int sig)
{
	const double until = nowMs() + 250;	// (a flip event never comes: not waited on for good)
	while (disp.flipPending() && nowMs() < until)
	{
		pollfd p[2] = { { disp.pollFd(), POLLIN, 0 }, { sig, POLLIN, 0 } };
		int r = poll(p, sig >= 0 ? 2 : 1, 100);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0 || (sig >= 0 && (p[1].revents & POLLIN))) return;
		if (p[0].revents & POLLIN) disp.handleEvents();
	}
}
static void showFrame(Display& disp, SoftBackend& be, int sig)
{
	if (disp.flipPending()) waitFlips(disp, sig);
	const uint32_t* scr[2] = { be.pixels(0), be.pixels(1) };
	Damage dmg[2] = { be.takeDamage(0), be.takeDamage(1) };
	if (disp.flipPending()) gUnsent++;
	if (!disp.present(scr, dmg)) return;
	waitFlips(disp, sig);
}

// the launch animation on the panels from `from` to `to` ms after t0, a frame each refresh; A or B ends it (true: skipped,
// the screens black). The signals that came meanwhile are handed back to the loop
static bool playLaunchFx(Display& disp, SoftBackend& be, Input& input, LaunchFx& fx, double t0, double from, double to, int sig,
	const std::function<void()>& frameTick)
{
	bool skip = false;
	std::string held;
	int frames = 0;
	double drawSum = 0, drawWorst = 0;
	const double start = nowMs();
	fx.redrawAll();	// (the screens may hold another frame now: the menu's, a game's start)
	for (;;)
	{
		const double t = std::max(from, nowMs() - t0);
		if (t >= to) break;
		pollfd fds[40];
		int in[32], ni = input.fds(in, 32), nf = 0;
		fds[nf++] = { sig, POLLIN, 0 };
		for (int i = 0; i < ni; i++) fds[nf++] = { in[i], POLLIN, 0 };
		if (poll(fds, nf, 0) > 0)
		{
			char c;
			if (fds[0].revents & POLLIN) while (read(sig, &c, 1) == 1) held.push_back(c);
			for (int i = 1; i < nf; i++)
				if (fds[i].revents & POLLIN)
					input.read(fds[i].fd, [&](const InputEvent& ev) { if (ev.type == InputEvent::PRESS && (ev.key == Key::A || ev.key == Key::B)) skip = true; });
		}
		if (skip) break;
		frameTick();
		const double d0 = nowMs();
		uint32_t* const scr[2] = { be.screenPixelsRaw(0), be.screenPixelsRaw(1) };
		Damage changed[2];
		fx.frame(t, scr, changed);
		for (int sc = 0; sc < 2; sc++) be.damage(sc, changed[sc]);
		const double d = nowMs() - d0;
		drawSum += d; drawWorst = std::max(drawWorst, d); frames++;
		showFrame(disp, be, -1);
	}
	if (!held.empty() && write(sigPipe[1], held.data(), held.size()) < 0) {}
	// (its end, or a press: black)
	if (skip || to >= fx.end())
	{
		for (int sc = 0; sc < 2; sc++) std::fill(be.screenPixels(sc), be.screenPixels(sc) + (size_t)be.screenWidth(sc) * be.screenHeight(sc), 0xff000000u);
		showFrame(disp, be, -1);
	}
	logf("launchfx: %.0f-%.0f ms %s in %.0f ms: %d frames, drawn in %.1f ms on average, %.1f at worst", from, to, skip ? "skipped" : "played",
		nowMs() - start, frames, frames ? drawSum / frames : 0.0, drawWorst);
	be.invalidate();
	return skip;
}

static Splash gSplash;

// plays until the intro is over and the menu is ready (with the animation off: only the wait for the menu)
static void playSplash(Display& disp, SoftBackend& be, const Options& o, const std::string& variant, bool on,
	std::atomic<bool>& ready, Sound& sound, int sig)
{
	if (!on || !gSplash.load(o.splash, o.banana + "/banana-48.png", variant, be.width(), be.height(), fonts::rnds(o.assets, fonts::LOGO)))
	{
		while (!ready) usleep(2000);
		return;
	}
	gSplash.onCue = [&sound](const std::string& n) { sound.play(n); };
	double t0 = nowMs();
	for (;;)
	{
		double t = nowMs() - t0;
		bool r = ready;
		if (gSplash.finished(t, r)) break;
		gSplash.draw(be.canvas(0), be.canvas(1), t, r);
		showFrame(disp, be, sig);
		int wait = gSplash.nextFrame(nowMs() - t0, ready);
		if (wait > 16) usleep(std::min(wait, 50) * 1000);	// waiting on the library: look again now and then
	}
}

// The iris: on each panel a circle round its centre, the picture inside it and black outside. Its edge goes in steps
// of the splash's own pixels (2 at 480 lines), as pixel art would draw it; timed by the clock, a frame each refresh.
struct Iris
{
	Display& disp;
	SoftBackend& be;
	int W, H, block;
	size_t n;
	float full;
	// the boot's (the user: the boot animation keeps its length, only the boot itself gets faster); after a game the
	// opening is GAME_OPEN, 3x as fast
	static constexpr double CLOSE = 360, HOLD = 70, OPEN = 450, GAME_OPEN = 150;
	Iris(Display& d, SoftBackend& b) : disp(d), be(b), W(b.width()), H(b.height())
	{
		n = (size_t)W * H;
		block = std::max(1, (int)std::lround(2 * H / 480.0f));
		full = std::sqrt((float)(W * W + H * H)) / 2 + block;	// the corners
	}
	void frame(const std::vector<uint32_t>* src, float r)
	{
		for (int sc = 0; sc < 2; sc++)
		{
			uint32_t* d = be.canvas(sc);
			for (int y0 = 0; y0 < H; y0 += block)
			{
				// the row band's half-width inside the circle, in whole blocks
				float dy = (y0 + block * 0.5f) - H * 0.5f;
				float h2 = r * r - dy * dy;
				int half = h2 > 0 ? (int)(std::sqrt(h2) / block) * block : -1;
				int xa = half < 0 ? W : std::max(0, W / 2 - half), xb = half < 0 ? W : std::min(W, W / 2 + half);
				for (int y = y0; y < std::min(H, y0 + block); y++)
				{
					uint32_t* row = d + (size_t)y * W;
					const uint32_t* sr = src[sc].data() + (size_t)y * W;
					if (xa > 0) std::fill(row, row + xa, 0xff000000u);
					if (xb > xa) std::copy(sr + xa, sr + xb, row + xa);
					if (xb < W) std::fill(row + std::max(xa, xb), row + W, 0xff000000u);
				}
			}
		}
		be.invalidate();
		showFrame(disp, be, -1);
	}
	// the circle closing over a still picture to black: slow at first, faster into the point (no lingering at a small
	// circle)
	void close(const std::vector<uint32_t>* pic, double dur)
	{
		if (rnds::reducedMotion) return;	// (Motion Reduced: what opens next is cut to)
		const double t0 = nowMs();
		for (;;)
		{
			double p = (nowMs() - t0) / dur;
			if (p >= 1) break;
			frame(pic, full * (float)(1 - p * p));
		}
		frame(pic, 0);
	}
	// black until holdUntil, then the circle opening on a still picture: fast at first, settling; the picture is left on
	// the canvas
	void open(const std::vector<uint32_t>* pic, double holdUntil, double dur)
	{
		for (int sc = 0; sc < 2; sc++) std::fill(be.canvas(sc), be.canvas(sc) + n, 0xff000000u);
		be.invalidate();
		while (nowMs() < holdUntil && !rnds::reducedMotion) showFrame(disp, be, -1);
		const double t2 = nowMs();
		for (; !rnds::reducedMotion;)
		{
			double p = (nowMs() - t2) / dur;
			if (p >= 1) break;
			float e = (float)p; e = 1 - (1 - e) * (1 - e) * (1 - e);
			frame(pic, full * e);
		}
		for (int sc = 0; sc < 2; sc++) std::copy(pic[sc].begin(), pic[sc].end(), be.canvas(sc));
		be.invalidate();	// the next frame is drawn in full
	}
	// black for a moment, then the circle opening on the menu. The menu as it will be 300 ms on (before the opening
	// ends, so its clock never goes back), opened on as a still picture: a live menu frame (16-20 ms) each refresh made
	// the opening miss refreshes
	void openOn(Menu& ui, double hold, double dur = OPEN)
	{
		const double t1 = nowMs();
		std::vector<uint32_t> menu[2] = { std::vector<uint32_t>(n), std::vector<uint32_t>(n) };
		ui.update(t1 + 300);
		ui.finishWork();
		be.invalidate();
		ui.render();
		for (int sc = 0; sc < 2; sc++) std::copy(be.canvas(sc), be.canvas(sc) + n, menu[sc].begin());
		open(menu, t1 + hold, dur);
	}
};

static void fadeSteps(Display& disp, SoftBackend& be, const std::vector<uint32_t>* pic, int from, int to, double ms);

// the theme's fade (fadeTransitions): both screens from a to b (null: black) over ms, eased, a frame each refresh; b is
// left on the screens and the next frame is drawn in full
static void crossFade(Display& disp, SoftBackend& be, const std::vector<uint32_t>* a, const std::vector<uint32_t>* b, double ms)
{
	const double t0 = nowMs();
	for (; !rnds::reducedMotion;)	// (Motion Reduced: b at once)
	{
		double p = (nowMs() - t0) / ms;
		if (p >= 1) break;
		mixScreens(be, a, b, easeInOutF((float)p));
		showFrame(disp, be, -1);
	}
	mixScreens(be, a, b, 1);
	showFrame(disp, be, -1);
	be.invalidate();
}

// the menu's first frame as it will be in a moment, drawn now and taken (the screens put back as they were)
static void menuFrame(SoftBackend& be, Menu& ui, std::vector<uint32_t>* pic)
{
	std::vector<uint32_t> was[2];
	grabScreens(be, was);
	ui.update(nowMs() + 100);
	ui.finishWork();
	be.invalidate();
	ui.render();
	grabScreens(be, pic);
	for (int sc = 0; sc < 2; sc++) std::copy(was[sc].begin(), was[sc].end(), be.screenPixels(sc));
}

// The AYN Thor's top screen as the selection moves (its staged 16:9 screen: the RG DS's never): the frame that was up
// stays over the new one and fades out (260 ms, eased), so a new game's picture, cover and words come in under the
// old instead of in place of them. Moving again mid-fade starts from what is on the screen then.
struct TopGhost
{
	static constexpr double MS = 260;
	std::vector<uint32_t> px;
	double at = -1;
	int view = -1, sys = -1, game = -1;
	bool on() const { return at >= 0; }
	// before the menu draws: a new selection keeps what is on the screen now
	void before(SoftBackend& be, Menu& ui, double now)
	{
		const int v = (int)ui.view(), s = ui.systemIndex(), g = ui.gameIndex();
		const bool moved = v == view && (s != sys || g != game) && (ui.view() == rnds::UI::HOME || ui.view() == rnds::UI::LIBRARY);
		view = v; sys = s; game = g;
		if (!moved || !be.staged(0)) return;
		const size_t n = (size_t)be.screenWidth(0) * be.screenHeight(0);
		px.assign(be.pixels(0), be.pixels(0) + n);
		at = now;
	}
	// after: the kept frame over the new one, less of it each frame
	void after(SoftBackend& be, double now)
	{
		if (at < 0) return;
		const double p = (now - at) / MS;
		const size_t n = (size_t)be.screenWidth(0) * be.screenHeight(0);
		if (p >= 1 || px.size() != n) { at = -1; px.clear(); px.shrink_to_fit(); return; }
		const float e = 1 - (1 - (float)p) * (1 - (float)p) * (1 - (float)p);	// (ease out)
		const uint32_t k = (uint32_t)std::lround((1 - e) * 256);	// of the old
		uint32_t* d = be.screenPixels(0);
		const uint32_t* o = px.data();
		const int w = be.screenWidth(0), h = be.screenHeight(0), band = 32;
		banana::Pool::get().run((h + band - 1) / band, [&](int i)
		{
			for (int y = i * band; y < std::min(h, (i + 1) * band); y++)
				for (int x = 0; x < w; x++) { size_t j = (size_t)y * w + x; d[j] = lerpPx(d[j], o[j], k); }
		});
	}
};

// the splash hands over to the menu through the iris: closing over the splash's last frame to black, holding, then
// opening on the menu
static void irisToMenu(Display& disp, SoftBackend& be, Menu& ui)
{
	if (!gSplash.played()) return;
	Iris iris(disp, be);
	if (fadeTransitions(be))
	{
		// the theme's fades (and screens of another shape than the canvas, the AYN Thor's, where the iris would be the
		// canvas's): the boot animation's frame as it is cross-fades into the menu's first
		std::vector<uint32_t> was[2], menu[2];
		grabScreens(be, was);
		menuFrame(be, ui, menu);
		crossFade(disp, be, was, menu, 260);
		return;
	}
	std::vector<uint32_t> was[2] = { std::vector<uint32_t>(be.pixels(0), be.pixels(0) + iris.n), std::vector<uint32_t>(be.pixels(1), be.pixels(1) + iris.n) };
	// the menu's first frame drawn now, before the circle closes (its first draw takes ~130 ms: the glyphs and boxes
	// made; with the splash's last frame still and on screen that wait doesn't show), the splash's put back
	ui.update(nowMs());
	ui.finishWork();
	be.invalidate();
	ui.render();
	for (int sc = 0; sc < 2; sc++) std::copy(was[sc].begin(), was[sc].end(), be.canvas(sc));
	iris.close(was, Iris::CLOSE);
	iris.openOn(ui, Iris::HOLD);
}

// ---- the first boot: the arrival, the setup faded in, and the Welcome into the menu at its end ----------------
static inline uint32_t mulPx(uint32_t p, uint32_t k)
{
	uint32_t rb = (p & 0x00ff00ffu) * k + 0x00800080u;
	rb = ((rb + ((rb >> 8) & 0x00ff00ffu)) >> 8) & 0x00ff00ffu;
	uint32_t g = (p & 0x0000ff00u) * k + 0x00008000u;
	g = ((g + ((g >> 8) & 0x0000ff00u)) >> 8) & 0x0000ff00u;
	return 0xff000000u | rb | g;
}

// a still picture on both panels faded between levels (0 black .. 4 itself), a level a step, in ms: the stepped fade of
// the arrival's (an old console's palette fade)
static void fadeSteps(Display& disp, SoftBackend& be, const std::vector<uint32_t>* pic, int from, int to, double ms)
{
	if (rnds::reducedMotion && from != to) { from = to + (to > from ? -1 : 1); ms = 1; }	// (Motion Reduced: the last step alone, at once: a cut)
	const int steps = std::abs(to - from), dir = to > from ? 1 : -1;
	if (!steps) return;
	const size_t n = (size_t)be.width() * be.height();
	const double t0 = nowMs();
	int shown = from;
	for (;;)
	{
		double p = (nowMs() - t0) / ms;
		int lvl = from + dir * std::min(steps, 1 + (int)(p * steps));
		if (lvl != shown)
		{
			shown = lvl;
			uint32_t k = (uint32_t)std::min(255, lvl * 64);
			for (int sc = 0; sc < 2; sc++)
			{
				uint32_t* d = be.canvas(sc);
				const uint32_t* sp = pic[sc].data();
				if (k >= 255) std::copy(sp, sp + n, d);
				else if (k == 0) std::fill(d, d + n, 0xff000000u);
				else for (size_t i = 0; i < n; i++) d[i] = mulPx(sp[i], k);
			}
			showFrame(disp, be, -1);
		}
		else usleep(2000);
		if (p >= 1 && shown == to) break;
	}
}

static void grab(SoftBackend& be, std::vector<uint32_t>* pic)
{
	const size_t n = (size_t)be.width() * be.height();
	for (int sc = 0; sc < 2; sc++) pic[sc].assign(be.pixels(sc), be.pixels(sc) + n);
}

// The first boot's arrival (arrival.h), from the boot animation's last frame to black. A or START skips to the setup;
// a signal (a shutdown, a wake from sleep) ends it too. Its frame times go to the log.
// the arrival in the theme's fades (arrivalFrame): no pictures needed, any screen shape. A or START skips it (to black);
// a shutdown ends it; the other signals go back in the pipe for the menu's loop
static void playArrivalFade(Display& disp, SoftBackend& be, Input& input, Sound& sound, Settings& sv, int sig, const std::function<void()>& frameTick, const std::string& logoPng)
{
	std::vector<uint32_t> boot[2];
	grabScreens(be, boot);
	Intro intro;
	introLoad(intro, be, sv, logoPng);
	sound.play("ready");
	// (Motion Reduced: its still card at once, held, then cut to black)
	const bool cut = rnds::reducedMotion;
	const double t0 = nowMs() - (cut ? ARRIVAL_STILL : 0);
	bool skip = false, interrupted = false;
	std::string held;
	int frames = 0;
	if (cut) { frameTick(); arrivalFrame(be, boot, intro, ARRIVAL_STILL); showFrame(disp, be, -1); frames++; }
	while (!skip && !interrupted)
	{
		double t = nowMs() - t0;
		if (t >= (cut ? ARRIVAL_HOLD : ARRIVAL_END)) break;
		pollfd fds[40];
		int in[32], ni = input.fds(in, 32), nf = 0;
		fds[nf++] = { sig, POLLIN, 0 };
		for (int i = 0; i < ni; i++) fds[nf++] = { in[i], POLLIN, 0 };
		if (poll(fds, nf, 0) > 0)
		{
			char c;
			if (fds[0].revents & POLLIN)
				while (read(sig, &c, 1) == 1) { held.push_back(c); if (c == SIGTERM || c == SIGINT) interrupted = true; }
			for (int i = 1; i < nf; i++)
				if (fds[i].revents & POLLIN)
					input.read(fds[i].fd, [&](const InputEvent& ev) { if (ev.type == InputEvent::PRESS && (ev.key == Key::A || ev.key == Key::START)) skip = true; });
		}
		if (t > ARRIVAL_STILL && t < ARRIVAL_HOLD) { usleep(4000); continue; }	// (still: nothing to draw)
		frameTick();
		arrivalFrame(be, boot, intro, t);
		showFrame(disp, be, -1);
		frames++;
	}
	if (!held.empty() && write(sigPipe[1], held.data(), held.size()) < 0) {}
	logf("arrival (fades): %s after %.0f ms, %d frames%s", skip ? "skipped" : interrupted ? "interrupted" : "played", nowMs() - t0, frames, cut ? " (motion reduced: its still card)" : "");
	if (skip || interrupted || cut)
	{
		std::vector<uint32_t> pic[2];
		grabScreens(be, pic);
		crossFade(disp, be, pic, nullptr, 200);
	}
	be.invalidate();
}

static void playArrival(Display& disp, SoftBackend& be, const Options& o, Input& input, Sound& sound, Settings& sv, int sig,
	const std::function<void()>& frameTick)
{
	if (fadeTransitions(be)) { playArrivalFade(disp, be, input, sound, sv, sig, frameTick, o.banana + "/banana-48.png"); return; }
	// (Motion Reduced: the pixel arrival is all movement, zooms and bursts: left out, the setup cut to)
	if (rnds::reducedMotion) { logf("arrival: left out (motion reduced)"); return; }
	Arrival a;
	if (!a.load(o.splash, be.width(), be.height())) { logf("arrival: no pictures in %s", o.splash.c_str()); return; }
	a.setStart(be.pixels(0), be.pixels(1));
	sv.renderCard("Welcome to", "", 174, 26);
	a.setCaption(be.pixels(0));
	a.onCue = [&sound](const std::string& c) { sound.play(c == "burst" ? "ready" : "fav"); };
	const double t0 = nowMs();
	const int flips0 = disp.failedFlips, sets0 = disp.failedSets, unsent0 = gUnsent;
	double last = -1, drawSum = 0, drawWorst = 0, gapWorst = 0;
	int frames = 0, moving = 0, missed = 0;
	bool skip = false, interrupted = false;
	std::string held;	// the signals that came meanwhile
	for (;;)
	{
		double t = nowMs() - t0;
		if (t >= Arrival::END) break;
		pollfd fds[40];
		int in[32], ni = input.fds(in, 32), nf = 0;
		fds[nf++] = { sig, POLLIN, 0 };
		for (int i = 0; i < ni; i++) fds[nf++] = { in[i], POLLIN, 0 };
		if (poll(fds, nf, 0) > 0)
		{
			if (fds[0].revents & POLLIN)
			{
				// a shutdown (SIGTERM, SIGINT) ends it; a wake (SIGUSR1: the lid opened, the power button) or a volume key
				// (SIGUSR2) doesn't: the next frame is drawn in full anyway. Each goes back in the pipe for the menu's loop
				char c;
				while (read(sig, &c, 1) == 1)
				{
					held.push_back(c);
					if (c == SIGTERM || c == SIGINT) interrupted = true;
				}
				if (interrupted) break;
				be.invalidate();
			}
			for (int i = 1; i < nf; i++)
				if (fds[i].revents & POLLIN)
					input.read(fds[i].fd, [&](const InputEvent& ev) { if (ev.type == InputEvent::PRESS && (ev.key == Key::A || ev.key == Key::START)) skip = true; });
		}
		if (skip) break;
		if (a.still(t)) { usleep(4000); last = -1; continue; }
		frameTick();	// (the CPU's clock up while it moves, as for the menu's animations)
		double d0 = nowMs();
		a.draw(be.canvas(0), be.canvas(1), t);
		double dd = nowMs() - d0;
		showFrame(disp, be, -1);
		double now = nowMs();
		frames++;
		drawSum += dd; drawWorst = std::max(drawWorst, dd);
		if (t < Arrival::WHITE && last > 0)
		{
			// the moving part: a frame that took more than one and a half refreshes missed one
			double gap = now - last;
			moving++;
			gapWorst = std::max(gapWorst, gap);
			if (gap > 25) missed++;
		}
		last = now;
	}
	if (!held.empty() && write(sigPipe[1], held.data(), held.size()) < 0) {}
	logf("arrival: %s after %.0f ms; %d frames, drawing %.2f ms average, %.2f worst; moving part: %d frames, %d missed a refresh, worst gap %.1f ms; flips refused %d (not shown at all %d), frames not sent (a flip still pending) %d",
		skip ? "skipped" : interrupted ? "interrupted" : "played", nowMs() - t0, frames, frames ? drawSum / frames : 0, drawWorst, moving, missed, gapWorst,
		disp.failedFlips - flips0, disp.failedSets - sets0, gUnsent - unsent0);
	if (skip || interrupted)
	{
		std::vector<uint32_t> pic[2];
		grab(be, pic);
		fadeSteps(disp, be, pic, 4, 0, 240);
	}
}

// the setup's first picture faded in from black (the arrival ends on black; the setup again after a restart starts from
// the boot animation, closed over by the iris first)
static void fadeInSettings(Display& disp, SoftBackend& be, Settings& sv)
{
	be.invalidate();
	sv.update(nowMs());
	sv.render();
	if (fadeTransitions(be))
	{
		std::vector<uint32_t> pic[2];
		grabScreens(be, pic);
		crossFade(disp, be, nullptr, pic, 260);
		return;
	}
	std::vector<uint32_t> pic[2];
	grab(be, pic);
	fadeSteps(disp, be, pic, 0, 4, 400);
	be.invalidate();
}

// the end of the first boot's setup: its last picture fades out, "Welcome" (and the DS's name) fades in and stays a
// moment, then the iris closes over it and opens on the menu, as after the boot animation
static void welcomeToMenu(Display& disp, SoftBackend& be, Menu& ui, Settings& sv, Sound& sound)
{
	std::vector<uint32_t> pic[2], card[2];
	if (fadeTransitions(be))
	{
		// the theme's fades: the setup out, the Welcome card in, held, and the menu in over it
		grabScreens(be, pic);
		crossFade(disp, be, pic, nullptr, 220);
		sv.renderCard("Welcome", sv.ownerName(), 196, 30);
		grabScreens(be, card);
		sound.play("ready");
		crossFade(disp, be, nullptr, card, 300);
		const double hold = nowMs() + 1200;
		std::vector<uint32_t> menu[2];
		menuFrame(be, ui, menu);
		while (nowMs() < hold) usleep(5000);
		crossFade(disp, be, card, menu, 300);
		return;
	}
	grab(be, pic);
	fadeSteps(disp, be, pic, 4, 0, 320);
	usleep(250000);
	sv.renderCard("Welcome", sv.ownerName(), 196, 30);
	grab(be, card);
	sound.play("ready");
	fadeSteps(disp, be, card, 0, 4, 400);
	const double hold = nowMs() + 1400;
	// the menu's first frame drawn meanwhile (as irisToMenu does), the card put back
	ui.update(nowMs());
	ui.finishWork();
	be.invalidate();
	ui.render();
	for (int sc = 0; sc < 2; sc++) std::copy(card[sc].begin(), card[sc].end(), be.canvas(sc));
	while (nowMs() < hold) usleep(5000);
	Iris iris(disp, be);
	iris.close(card, Iris::CLOSE);
	iris.openOn(ui, Iris::HOLD);
}

// The signal that makes PID 1 restart or power off the handheld. BananaOS's busybox init: SIGTERM reboots, SIGUSR2
// powers off. ROCKNIX's (the Thor) is systemd, which takes those as "re-execute" and "dump state": its own are
// SIGRTMIN+5 (reboot.target) and SIGRTMIN+4 (poweroff.target). The menu runs chrooted there (banana-ns, which sets
// SYSTEMD_IGNORE_CHROOT so systemctl works since 2026-11-23); a signal to PID 1 needs nothing of systemctl's. (BANANA_INIT=systemd|busybox stands in for /proc/1/exe in the tests)
static int initSignal(bool reboot)
{
	bool systemd = false;
	if (const char* e = getenv("BANANA_INIT")) systemd = strcmp(e, "systemd") == 0;
	else
	{
		char exe[256];
		const ssize_t n = readlink("/proc/1/exe", exe, sizeof exe - 1);
		if (n > 0) { exe[n] = 0; systemd = strstr(exe, "systemd") != nullptr; }
	}
	const int sig = systemd ? (reboot ? SIGRTMIN + 5 : SIGRTMIN + 4) : (reboot ? SIGTERM : SIGUSR2);
	logf("init: %s, %s by signal %d", systemd ? "systemd" : "busybox", reboot ? "restart" : "power off", sig);
	return sig;
}

// The shutdown: the menu (whatever is on the panels) closes through the iris, opens on the boot animation's last
// frame, and the animation plays backwards to black (Splash::drawOutro). ~1.9 s: rcK gives the menu 3 s to go.
static void playOutro(Display& disp, SoftBackend& be, const Options& o, const std::string& variant, Sound& sound)
{
	Splash sp;
	if (!sp.load(o.splash, o.banana + "/banana-48.png", variant, be.width(), be.height(), fonts::rnds(o.assets, fonts::LOGO))) return;
	sp.onCue = [&sound](const std::string& n) { if (n == "eject") sound.play("back"); };
	Iris iris(disp, be);
	if (fadeTransitions(be))
	{
		// the theme's fades: the menu cross-fades into the shutdown's first frame (the OLED boot's: black)
		std::vector<uint32_t> was[2], first[2];
		grabScreens(be, was);
		sp.drawOutro(be.canvas(0), be.canvas(1), 0);
		grabScreens(be, first);
		crossFade(disp, be, was, first, 200);
	}
	// (screens of another shape than the canvas (the AYN Thor's): their pixels aren't the canvas's, so no iris over
	// them; the OLED boot's shutdown starts from black)
	else if (!be.staged(0) && !be.staged(1))
	{
		std::vector<uint32_t> was[2] = { std::vector<uint32_t>(be.pixels(0), be.pixels(0) + iris.n), std::vector<uint32_t>(be.pixels(1), be.pixels(1) + iris.n) };
		std::vector<uint32_t> first[2] = { std::vector<uint32_t>(iris.n), std::vector<uint32_t>(iris.n) };
		sp.drawOutro(first[0].data(), first[1].data(), 0);
		iris.close(was, 280);
		iris.open(first, nowMs() + Iris::HOLD, 300);
	}
	const double t0 = nowMs();
	for (;;)
	{
		double t = nowMs() - t0;
		sp.drawOutro(be.canvas(0), be.canvas(1), t);
		be.invalidate();
		showFrame(disp, be, -1);
		if (t >= Splash::OUTRO_END) break;
	}
}

// a game ended: the panels come back black (its pictures went with it), and the menu opens through the iris as it
// does after the boot animation
static void irisFromGame(Display& disp, SoftBackend& be, Menu& ui)
{
	if (fadeTransitions(be))
	{
		// the theme's fades (and the AYN Thor's screens, where the iris was drawn on the canvas, not the screens): the
		// menu comes up out of black in 220 ms
		std::vector<uint32_t> menu[2];
		for (int sc = 0; sc < 2; sc++) std::fill(be.screenPixels(sc), be.screenPixels(sc) + (size_t)be.screenWidth(sc) * be.screenHeight(sc), 0xff000000u);
		showFrame(disp, be, -1);
		menuFrame(be, ui, menu);
		crossFade(disp, be, nullptr, menu, 220);
		return;
	}
	Iris iris(disp, be);
	for (int sc = 0; sc < 2; sc++) std::fill(be.canvas(sc), be.canvas(sc) + iris.n, 0xff000000u);
	be.invalidate();
	showFrame(disp, be, -1);
	iris.openOn(ui, 40, Iris::GAME_OPEN);
}

// The CPU's lowest clock raised to the menu's highest (banana-perf ui: schedutil up to 1416 MHz) from a press and while
// frames change the panels, and back 300 ms after the last one. schedutil only ramps up after an animation has started, so its first
// frames were drawn at 408 MHz, three times slower than the refresh allows on the RG DS Plus's 1024x768 panels (a
// scroll showed ~10-15% of its frames late). Starting a game puts it back as well (banana-perf sets the lowest clock).
struct ClockBoost
{
	const char* dir = "/sys/devices/system/cpu/cpufreq/policy0";
	bool on = false;
	double lastFrame = 0;
	std::string low;
	void write(const char* file, const std::string& v) { std::ofstream(std::string(dir) + "/" + file) << v << "\n"; }
	std::string read(const char* file) { std::ifstream f(std::string(dir) + "/" + file); std::string v; f >> v; return v; }
	void frame(double now)
	{
		lastFrame = now;
		if (on) return;
		if (read("scaling_governor") != "schedutil") return;	// a game's profile, or no cpufreq: leave it
		low = read("scaling_min_freq");
		std::string high = read("scaling_max_freq");
		if (low.empty() || high.empty()) return;
		write("scaling_min_freq", high);
		on = true;
	}
	void idle(double now) { if (on && now - lastFrame > 300) release(); }
	void release() { if (on) { write("scaling_min_freq", low); on = false; } }
	int wake(double now) const { return on ? std::max(1, (int)(lastFrame + 301 - now)) : -1; }	// ms until idle() has work
};

// The bottom panel's idle dim, for a RetroArch game running on the top screen (Mode A: its game panel is the bottom
// screen). After bottom_idle_seconds with no touch on the bottom screen (screen 1) and no button, the bottom panel's
// backlight goes down to bottom_dim_percent of its brightness (0: right off) and comes back at the next touch or
// button, in the same event handler, so the panel is lit again before the next frame. The menu and every non-RetroArch
// program keep the bottom screen awake: only runGame() takes ownership, and only when a RetroArch game panel is the
// bottom screen. Only the bottom backlight is written: the game on the top keeps running untouched, and the screen a
// game draws on is never dimmed. The bottom's path comes from bananad (/run/banana/backlight-bottom, from the
// backlight0); while banana-ui manages it, /run/banana/bottom-ui tells bananad's own menu dim (dim_minutes)
// to leave the bottom alone, so the two never fight over it.
struct BottomIdle
{
	std::string path;			// /sys/class/backlight/<bottom>; "" : no bottom panel (QEMU), nothing to do
	std::string data;			// the card's banana/ folder (/data/banana), for the brightness bananad saved
	int max = 0, level = 0;		// its max_brightness and the level to come back to
	double seconds = 0;			// the idle timeout; 0: off
	int percent = 0;			// dimmed to this percent of its brightness; 0: the backlight off
	bool owned = false;			// banana-ui is managing the bottom (the marker is written, the timer armed)
	bool dimmed = false;
	double last = 0;

	static int readInt(const std::string& p)
	{
		std::ifstream f(p);
		int v = 0;
		f >> v;
		return v;
	}
	void write(int v) { std::ofstream f(path + "/brightness"); f << v << "\n"; }
	// the timeout and the dim level from settings.conf, and the bottom's path from bananad (once, at startup)
	void configure(double sec, int pc, const std::string& dataDir)
	{
		data = dataDir;
		seconds = sec;
		percent = pc;
		path.clear(); max = level = 0;
		std::ifstream f("/run/banana/backlight-bottom");
		std::getline(f, path);
		while (!path.empty() && (path.back() == '\n' || path.back() == '\r' || path.back() == ' ')) path.pop_back();
		if (path.rfind("/sys/class/backlight/", 0) != 0) { path.clear(); return; }
		max = readInt(path + "/max_brightness");
		level = readInt(path + "/brightness");
		if (max <= 0) { path.clear(); return; }
	}
	// banana-ui has (or no longer has) the bottom panel to itself: the marker tells bananad, and losing it restores
	void setOwned(bool on, double now)
	{
		if (on && (seconds <= 0 || path.empty())) on = false;
		if (on == owned) return;
		owned = on;
		if (on) { std::ofstream("/run/banana/bottom-ui") << "1\n"; last = now; }
		else { if (dimmed) { write(want()); dimmed = false; } unlink("/run/banana/bottom-ui"); }
	}
	// the level to come back to: the user's brightness as bananad saved it (a brightness key pressed while the bottom
	// was dimmed changed it), else the level read when it dimmed
	int want()
	{
		// banana/backlight is "<top> <bottom>" in thousandths (one number before 0.4.2: both)
		std::ifstream f(data + "/backlight");
		int top = 0, bottom = 0;
		f >> top;
		if (!(f >> bottom)) bottom = top;
		if (bottom >= 50 && bottom <= 1000 && max > 0) return std::max(1, max * bottom / 1000);	// (under 5%: bananad's floor)
		return level;
	}
	// a touch on the panel, an achievement shown on it: the timer restarts, and a dimmed bottom comes back at once
	void activity(double now)
	{
		last = now;
		if (dimmed) { write(want()); dimmed = false; }
	}
	// bananad changed the brightness (F + volume writes every backlight): adopt the level it just set, so the next
	// restore cannot put an older one back
	void adopt(int pct, double now)
	{
		if (max > 0) level = std::max(1, max * std::max(0, std::min(100, pct)) / 100);
		dimmed = false;
		last = now;
	}
	// called from the game panel's loop while a RetroArch game runs (owned); a no-op anywhere else
	void tick(double now)
	{
		if (!owned || dimmed || now - last < seconds * 1000.0) return;
		level = readInt(path + "/brightness");
		// a percent of the brightness it has now, not of the panel's maximum (dimmed to 25% of max, a bottom panel set
		// to 15% got brighter when it "dimmed"); at least 1, so dimmed never reads as off. 0: off
		write(percent <= 0 ? 0 : std::max(1, level * percent / 100));
		dimmed = true;
	}
};

// BANANA_FRAME_STATS=1: a log line for each second the menu presented frames: how many, the gaps between presents in
// refreshes, and the time to draw a frame and to copy it to the panels (for judging the menu's smoothness on a device)
struct FrameStats
{
	bool on = getenv("BANANA_FRAME_STATS") != nullptr;
	double start = 0, last = 0, drawSum = 0, drawMax = 0, copySum = 0, copyMax = 0, lastDraw = 0;
	int frames = 0, draws = 0, gap[4] = {};
	// a press's way to the panels: the kernel's event, the frame it changed drawn (from, to), handed to the panels, and
	// both panels' flips done (the vblank that shows it), one log line a press
	double pressAt = 0, drawFrom = 0, drawTo = 0, presentAt = 0;
	void press(double t)
	{
		if (!on) return;
		if (t <= 0) t = nowMs();
		if (pressAt > 0 && t - pressAt > 1000) pressAt = drawFrom = drawTo = presentAt = 0;	// (one that drew nothing)
		if (pressAt == 0) pressAt = t;
	}
	void draw(double t0, double ms)
	{
		if (!on) return;
		draws++; drawSum += ms; drawMax = std::max(drawMax, ms); lastDraw = ms;
		if (pressAt > 0 && drawFrom == 0) { drawFrom = t0; drawTo = t0 + ms; }
	}
	void flipped(double t)
	{
		if (!on || presentAt == 0) return;
		logf("press: %.1f ms to the panels (read+wait %.1f, draw %.1f, copy+flip wait %.1f)", t - pressAt, drawFrom - pressAt, drawTo - drawFrom, t - drawTo);
		pressAt = drawFrom = drawTo = presentAt = 0;
	}
	void present(double t, double copyMs, bool flipped = true)
	{
		if (!on) return;
		if (drawFrom > 0 && presentAt == 0) { if (flipped) presentAt = t; else pressAt = drawFrom = drawTo = 0; }
		if (last > 0 && t - last < 500) { int g = (int)((t - last) / 16.667 + 0.5); gap[std::min(3, std::max(0, g - 1))]++; }
		// (BANANA_FRAME_TRACE=<file>: each present's time, the gap since the last one and this frame's drawing, a line
		// each - which frame of a scroll came late, not only how many a second)
		static FILE* trace = [] { const char* f = getenv("BANANA_FRAME_TRACE"); return f && *f ? fopen(f, "a") : nullptr; }();
		if (trace) { fprintf(trace, "%.1f %.1f %.1f %.1f\n", t, last > 0 ? t - last : 0.0, drawTo > drawFrom ? drawTo - drawFrom : lastDraw, copyMs); fflush(trace); }
		if (start == 0) start = t;
		last = t;
		frames++; copySum += copyMs; copyMax = std::max(copyMax, copyMs);
		if (t - start >= 1000)
		{
			logf("frames: %d in %.0f ms, gaps 1:%d 2:%d 3:%d 4+:%d refreshes, draw %.1f/%.1f ms, copy %.1f/%.1f ms (avg/max)",
				frames, t - start, gap[0], gap[1], gap[2], gap[3], draws ? drawSum / draws : 0, drawMax, copySum / frames, copyMax);
			double keep[4] = { pressAt, drawFrom, drawTo, presentAt };
			*this = FrameStats();
			pressAt = keep[0]; drawFrom = keep[1]; drawTo = keep[2]; presentAt = keep[3];
		}
	}
};

// the quick menu's sheet sliding up over what is under it on the bottom screen, or down off it, composed here a frame at
// a time (sheet.h's curves: up with a spring past its place, down after a little hop) and handed to the panels; the top
// screen untouched. Both pictures the bottom screen's size
static void slideComposed(Display& disp, const SoftBackend& be, const uint32_t* under, const uint32_t* sheet, int sw, int sh, bool up)
{
	std::vector<uint32_t> frame((size_t)sw * sh);
	const double dur = up ? SHEET_UP_MS : SHEET_DOWN_MS, s0 = nowMs();
	for (;;)
	{
		const double t = rnds::reducedMotion ? 1.0 : std::min(1.0, (nowMs() - s0) / dur);	// (Motion Reduced: no bounce, a cut)
		const float shown = up ? sheetUpAt(t) : sheetDownAt(t);
		for (int i = 0; i < 20 && disp.flipPending(); i++) { pollfd pf = { disp.pollFd(), POLLIN, 0 }; if (poll(&pf, 1, 10) > 0) disp.handleEvents(); }
		sheetFrame(under, sheet, sw, sh, shown, frame.data());
		const uint32_t* scr[2] = { be.pixels(0), frame.data() };
		Damage dmg[2] = { Damage(), Damage{ 0, 0, sw, sh } };
		if (!disp.present(scr, dmg)) usleep(4000);
		if (t >= 1) break;
	}
}

// the buttons and touchscreens; on panels the canvas is fitted to (the AYN Thor, panelfit.h) a touch goes through the
// panel's fit to the canvas
static void openInput(Input& input, const Display& disp, const SoftBackend& be, const std::string& touch)
{
#ifndef __ANDROID__
	// (the Home button read from its device even when it is a key the menu has no use for otherwise: the AYN key's
	// KEY_F24 on its own gpio-keys device)
	if (getConfValue("/etc/banana/hw.conf", "HW_HOME", "") == "yes" || getenv("BANANA_HOME_KEY"))
		for (int c : homeKeyCodes()) inputHomeCode(c);
#endif
	input.open(touch, disp.width(), disp.height());
	for (int s = 0; s < 2; s++) input.turnTouch(s, disp.touchTurn(s));
	if (disp.fitted() || disp.touchTurned() || be.staged(0) || be.staged(1))
		input.mapTouch([&disp, &be](int s, float nx, float ny, bool wide, float& x, float& y)
		{
			return touchToMenu([&disp](int s1, float nx1, float ny1, bool w1, float& cx, float& cy) { return disp.touchToCanvas(s1, nx1, ny1, w1, cx, cy); },
				be, s, nx, ny, wide, x, y);
		});
}

int main(int argc, char** argv)
{
	// (the frame's thread on the fast cores where the chip has two kinds - cores.h; what it starts inherits that, the
	// picture workers move to the slow ones)
	banana::cores::frameThread();
	Options o;
	o.assets = envOr("BANANA_ASSETS", o.assets);
	o.systems = envOr("BANANA_SYSTEMS", o.systems);
	o.roms = envOr("BANANA_ROMS", o.roms);
	o.data = envOr("BANANA_DATA", o.data);
	o.top = envOr("BANANA_TOP", o.top);
	o.touch = envOr("BANANA_TOUCH", o.touch);
	// --panels-on: rcS's first step at the boot (in the background): both panels powered up while the boot mounts the
	// card and starts the menu (on the RG DS Plus that power-up is ~1.2 s, on the RG DS ~0.3 s, and the menu waited for
	// it); the menu's own open then finds them lit. Nothing else read or drawn
	if (argc == 2 && !strcmp(argv[1], "--panels-on"))
	{
		Display early;
		early.handOver = true;
		std::string err;
		return early.open(o.top, err) ? 0 : 1;
	}
	for (int i = 1; i < argc; i++)
	{
		std::string a = argv[i];
		auto next = [&]() -> std::string { if (i + 1 >= argc) { logf("%s needs a value", a.c_str()); exit(2); } return argv[++i]; };
		if (a == "--assets") o.assets = next();
		else if (a == "--splash") o.splash = next();
		else if (a == "--banana") o.banana = next();
		else if (a == "--systems") o.systems = next();
		else if (a == "--roms") o.roms = next();
		else if (a == "--data") o.data = next();
		else if (a == "--headless") o.headless = next();
		else if (a == "--script") o.script = next();
		else if (a == "--theme") o.theme = next();
		else if (a == "--size") { std::string s = next(); if (sscanf(s.c_str(), "%dx%d", &o.w, &o.h) != 2) { logf("bad size"); return 2; } }
		// --screens 1920x1080,1240x1080: each screen its own shape, the --size canvas staged in it (headless)
		else if (a == "--screens") { std::string s = next(); if (sscanf(s.c_str(), "%dx%d,%dx%d", &o.sw[0], &o.sh[0], &o.sw[1], &o.sh[1]) != 4) { logf("bad screens"); return 2; } }
		else { logf("unknown option %s", a.c_str()); return 2; }
	}

	rnds::setDecoder(stbDecode);
	// Creato Display has Latin only: Inter (beside it in banana/fonts) draws what it lacks at the text's size - Cyrillic,
	// arrows, stars - before the CJK pixel fallback (fonts.h)
	if (auto f = rnds::Font::load(o.banana + "/fonts/" + fonts::FALLBACK)) rnds::setScaledFallbackFont(f);
	else logf("fonts: no %s in %s/fonts: Cyrillic and some symbols won't show", fonts::FALLBACK, o.banana.c_str());
	rnds::setSizer(stbSize);
	rnds::setZipReader(readZip);	// the icon of a DS ROM kept in a .zip
	// the card's settings.conf made whole (missing keys added, invalid values put back): first boot and after an update
	normalizeSettings(o.data);
	auto settings = readSettings(o.data);
	if (!o.theme.empty()) settings["theme"] = "file:" + o.theme;	// --theme: the theme being made (headless render)
	// the menu's language (Settings > System > Language): every text laid out goes through its translations; the lines
	// with none stay English and are listed in /run/banana/lang-missing.txt (for the translator's next round)
	const std::string langDir = o.assets + "/../lang";
	if (lang::load(langDir, settings["language"], { "menu", "settings", "systems" }) && lang::active())
	{
		lang::missingLog(envOr("BANANA_LANG_MISSING", "/run/banana/lang-missing.txt"));
		rnds::setTranslator(lang::tr32);
		logf("language: %s (%s), translated by %s", lang::current().name.c_str(), lang::current().code.c_str(), lang::current().by.c_str());
	}
	// the characters Pixelify Sans lacks (CJK) from Fusion Pixel 12px, a pixel font drawn at whole multiples of 12 px;
	// only read for a language that needs it (7 MB). scale: device px per CSS px
	auto cjkFont = [&](float scale)
	{
		if (!lang::active()) return;
		auto f = rnds::Font::load(o.assets + "/fonts/fusion-pixel-12px-proportional-zh_hans.ttf");
		if (f) rnds::setFallbackFont(f, 12, scale);
		else logf("language: no CJK font in %s/fonts", o.assets.c_str());
	};
	// banana/themes on the card, for themes of one's own: the image's README and themes to start from; a copy still as
	// the image gave it follows the image's newer one, one changed on the card stays (themesync.h)
	if (int n = syncThemes(o.data + "/themes", "/usr/share/banana/themes")) logf("themes: %d file%s from the image", n, n == 1 ? "" : "s");
	// the time zone, for the clock and every game started from here (a POSIX rule, see settings.cpp)
	if (!settings["timezone"].empty()) { setenv("TZ", settings["timezone"].c_str(), 1); tzset(); }
	// the palette (a user theme's colours and accent set on the way) and the accent, before anything is drawn: the
	// splash and the menu in it
	rnds::accentTextMode = rnds::accentTextModeOf(settings["accent_text"]);	// the text on the accent: auto, dark or light
	// (the AYN Thor offers only its own themes, thor-*, and Peel, its default (E14): one chosen before that, or set in
	// the file, goes back to Peel)
	{
		std::string bd;
		if (const char* e = getenv("BANANA_BOARD")) bd = e; else { std::ifstream f("/etc/banana/board"); std::getline(f, bd); }
		if (bd == "thor" && !getenv("BANANA_SAFE") && settings["theme"].compare(0, 10, "user:thor-") != 0 && settings["theme"].compare(0, 9, "user:peel") != 0 &&
			settings["theme"].compare(0, 5, "file:") != 0)	// (file: a tool's own theme file - Theme Studio's preview - as asked)	// (a safe start keeps the built-in theme it asked for)
		{
			logf("theme: %s isn't one of the Thor's: Peel", settings["theme"].c_str());
			settings["theme"] = "user:peel";
		}
	}
	std::string themeWhy, variant = applyTheme(settings["theme"], settings["accent"], &themeWhy);
	if (!themeWhy.empty()) logf("theme: %s (dark instead)", themeWhy.c_str());
	if (variant == "carts") variant = "dark";
	// beside the logo: the release stage and the version ("0.3.0-dev" -> "Alpha 0.3.0"; /etc/banana/stage names
	// another stage)
	{
		std::string v, stage = "Alpha";
		if (const char* tv = getenv("BANANA_VERSION")) v = tv;	// (the tests: as Settings' own)
		else std::ifstream("/etc/banana/version") >> v;
		std::ifstream sf("/etc/banana/stage"); std::string st; if (std::getline(sf, st) && !st.empty()) stage = st;
		if (!v.empty()) rnds::brandNote = stage + " " + v.substr(0, v.find('-'));
	}
	// (stream C: the menu's confirm button, settings.conf's confirm_button, on BananaOS's own image too; ROCKNIX's start
	// script exports it already)
	if (!getenv("BANANA_CONFIRM") && settings["confirm_button"] == "bottom") setenv("BANANA_CONFIRM", "south", 1);
	inputTicksOn(settings["vibration_ticks"] == "on");	// (stream C: Settings > System > Menu ticks)
	Host lib(o.systems, o.roms, o.data, o.assets);
	lib.motion = applyMotionText(settings);
	lib.dsCartIcons = settings["ds_cart_art"] == "icon";
	lib.twelveHour = settings["clock"] == "12h";
	lib.batteryShown = settings["battery"] == "percent" ? "text" : "icon";

	if (!o.headless.empty())
	{
		cjkFont(o.h / 480.0f);
		// (the language names in their own script, as on the device: the setup's Language slide, the Language row)
		if (!lang::active() && lang::available(langDir).size() > 1)
			if (auto f = rnds::Font::load(o.assets + "/fonts/fusion-pixel-12px-proportional-zh_hans.ttf")) rnds::setFallbackFont(f, 12, o.h / 480.0f);
		lib.scan();
		return runHeadless(o, lib, variant, settings["theme"]);
	}

	if (pipe2(sigPipe, O_CLOEXEC | O_NONBLOCK)) return 1;
	struct sigaction sa = {};
	sa.sa_handler = onSignal;
	sigaction(SIGTERM, &sa, nullptr);
	sigaction(SIGINT, &sa, nullptr);
	sigaction(SIGUSR1, &sa, nullptr);	// bananad after a resume: draw everything again
	sigaction(SIGUSR2, &sa, nullptr);	// bananad after a volume or brightness key: the level card (/run/banana/osd)
	signal(SIGPIPE, SIG_IGN);

	Display disp;
	std::string err;
	// the panels' drivers may still be probing when init starts us
	for (int tries = 0; !disp.open(o.top, err); tries++)
	{
		if (tries >= 100) { logf("%s", err.c_str()); return 1; }
		usleep(50000);
	}
	SoftBackend be(disp.width(), disp.height());
	// each screen its own shape (the AYN Thor's): the menu's canvas staged in it, its backgrounds over all of it
	be.setScreens(disp.screenWidth(0), disp.screenHeight(0), disp.screenWidth(1), disp.screenHeight(1));
	if (be.staged(0) || be.staged(1))
		logf("screens %dx%d and %dx%d: the %dx%d menu staged in each", be.screenWidth(0), be.screenHeight(0),
			be.screenWidth(1), be.screenHeight(1), be.width(), be.height());
	logf("panels %dx%d%s", disp.width(), disp.height(), disp.masterAtOpen ? "" : " (the display's master still held by another program: taken at the first frame)");
	bootMark("banana-ui: panels open");
	// the screen colours (Settings > Display & sound > Screen colours): the one colour table, on the screen it corrects
	auto applyColors = [&](const char* when)
	{
		ScreenColors c = ScreenColors::load(o.data + "/screen-colors.conf");
		std::string e = disp.setColors(c);
		if (!e.empty()) logf("screen colours (%s): %s", when, e.c_str());
		else if (!c.neutral()) logf("screen colours (%s): the %s screen corrected", when, c.screen == 0 ? "top" : "bottom");
	};
	applyColors("start");
	// the speaker EQ (Settings > Display & sound > Speaker EQ): the profile the speakers' ALSA plugin plays, from
	// settings.conf, before any game starts (/run is empty after a boot)
	if (!speakereq::applySaved(o.data, speakereq::shareDir(o.assets)))
		logf("speaker EQ: %s can't be written", speakereq::livePath().c_str());

	Sound sound(o.assets + "/sounds");
	FrameStats fstat;
	ClockBoost boost;
	sound.enabled = settings["sounds"] != "off";
	// (a library's cue is a launch animation's: its sound the last before the game, so the device closes once it has played)
	lib.onCue = [&sound](const std::string& n) { sound.play(n, true); };

	// the library and the menu are made on another thread while the boot animation plays
	std::shared_ptr<Menu> uiPtr;
	// the game launch animation (Display & sound > Launch animation, launchfx.h): its pictures made while the selection
	// rests, and the animation itself. (Android: the game is another app's start: none)
	LaunchPrep launchPrep;
	LaunchFx launchFx;
	auto launchFxWanted = [&]
	{
#ifdef __ANDROID__
		return false;
#else
		return settings["launch_animation"] == "on";
#endif
	};
	// the theme's menu: Carts (Banana's own), else ROCKNIXDS Pixel's engine in the dark or light palette
	auto makeMenu = [&](const std::string& theme, float sc) -> Menu*
	{
		if (theme == "carts") return new CartMenu(&lib, &be, o.banana + "/fonts", sc);
		std::string layout = themePath(theme);
		if (isLayoutTheme(layout))
		{
			applyTheme(theme, settings["accent"]);
			auto* lm = new LayoutMenu(&lib, &be, layout, sc, o.assets + "/fonts", o.banana + "/fonts");
			lm->setLaunchFx(launchFxWanted());
			return lm;
		}
		return new RndsMenu(&lib, &be, o.assets, sc, applyTheme(theme, settings["accent"]) == "light" ? "light" : "dark");
	};
	std::atomic<bool> ready{ false };
	std::thread loader([&]
	{
		double t0 = nowMs();
		cjkFont(disp.height() / 480.0f);	// (here, off the boot animation's thread)
		lib.scan();
		logf("library: %d shelves in %.0f ms", lib.systemCount(), nowMs() - t0);
		int startSys = 0;
		{
			std::ifstream f(o.data + "/last-system");
			f >> startSys;
			if (startSys < 0 || startSys >= lib.systemCount()) startSys = 0;
		}
		uiPtr.reset(makeMenu(settings["theme"], disp.height() / 480.0f));
		// (the Thor's tabs home: the library's Apps collection with it; any other menu: none)
		{
			auto* lm = dynamic_cast<LayoutMenu*>(uiPtr.get());
			lib.setTabsHome(lm && lm->tabsHome());
			uiPtr->dataChanged();
			logf("menu: tabs home %s", lib.tabsHome() ? "on" : "off");
		}
		uiPtr->setHome(startSys);
		// the menu's pictures decoded here too, while the animation plays (on the main thread at the hand-over they
		// stopped the screens for ~200 ms)
		uiPtr->update(nowMs());
		uiPtr->finishWork();
		ready = true;
	});
	playSplash(disp, be, o, variant, settings["splash"] != "off", ready, sound, sigPipe[0]);
	loader.join();
	// in English (no language active) the Language row still names each language in its own script (简体中文) and its
	// help credits the translator: the CJK font read once the menu is up, off the boot's path (7 MB, ~80 ms from the
	// card), so those names aren't boxes
	if (!lang::active() && lang::available(langDir).size() > 1)
	{
		const float sc = disp.height() / 480.0f;
		const std::string path = o.assets + "/fonts/fusion-pixel-12px-proportional-zh_hans.ttf";
		// (the first-time setup's first slide is Language: read before it, not beside it)
		if (Settings::setupNeeded(o.data) || access((o.data + "/setup-step").c_str(), F_OK) == 0)
		{
			if (auto f = rnds::Font::load(path)) rnds::setFallbackFont(f, 12, sc);
		}
		else std::thread([path, sc] { if (auto f = rnds::Font::load(path)) rnds::setFallbackFont(f, 12, sc); }).detach();
	}
	Menu* ui = uiPtr.get();
	ui->setLog([](const std::string& m) { logf("%s", m.c_str()); });
	Worker worker;
	worker.start(uiPtr);
	// the first boot after the installation: the setup (Wi-Fi, the time zone, the accounts) before anything else; or a
	// setup a restart cut off (a language picked on its first slide, a power cut, the setup again from Settings)
	// (an update from 0.4.x too: its setup-done is the old setup's, and 0.5.0's runs once, from what the card has)
	bool firstSetup = Settings::setupNeeded(o.data);
	bool stepBoot = true;
	const std::string setupAt = Settings::setupStep(o.data, &stepBoot);
	const bool setupNow = firstSetup || !setupAt.empty();

	Input input;
	openInput(input, disp, be, o.touch);
	float scale = disp.height() / 480.0f;
	Settings::useSystemsList(o.systems);
	Settings settingsView(&be, o.assets, o.data, scale, variant);
	settingsView.thumbArgs = "--assets " + shellQuote(o.assets) + " --splash " + shellQuote(o.splash) + " --banana " + shellQuote(o.banana) +
		" --systems " + shellQuote(o.systems) + " --roms " + shellQuote(o.roms);	// (the theme gallery's pictures)
	settingsView.setSystems(shelfSystems(lib));
	settingsView.setColors = [&](const ScreenColors& c) { std::string e = disp.setColors(c); if (!e.empty()) logf("screen colours: %s", e.c_str()); return e; };
	settingsView.setFontDir(o.banana + "/fonts");
	// a layout theme's own layer under the settings' pages (its screens.settings: the status bar, a glow)
	settingsView.chrome = [&ui](int sc) { if (auto* lm = dynamic_cast<LayoutMenu*>(ui)) lm->renderChrome("settings", sc); };
	settingsView.setLibraryPaths(o.systems, o.roms);
	settingsView.log = [](const std::string& m) { logf("%s", m.c_str()); };
	settingsView.wakeHost = [&] { uint64_t one = 1; if (write(worker.wakeFd, &one, 8) < 0) {} };	// (a Files job finished)
	unlink("/run/banana/files.pid");	// (a job of a menu that went away mid-way holds no sleep)
	unlink("/run/banana/game.held");	// (a menu that went away with its Home menu up: bananad holds no later game for it)
	settingsView.searchCount = [&](const std::string& q) { return lib.countMatches(q); };
	settingsView.artCount = [&] { return artCount(lib); };
	settingsView.setVariant(settings["theme"]);	// (Carts: Inter)
	if (setupNow)
	{
		// the very first start (no step reached yet): the arrival after the boot animation; else the animation's last
		// frame closed over by the iris. Then the setup fades in from black
		if (firstSetup && setupAt.empty() && gSplash.played()) playArrival(disp, be, o, input, sound, settingsView, sigPipe[0], [&] { boost.frame(nowMs()); });
		else if (gSplash.played())
		{
			Iris iris(disp, be);
			std::vector<uint32_t> was[2];
			grab(be, was);
			iris.close(was, Iris::CLOSE);
		}
		settingsView.setup(firstSetup || stepBoot, setupAt);
		if (firstSetup && rnds::themeFiles.transitions == "fade") settingsView.setupComeIn(nowMs());
		fadeInSettings(disp, be, settingsView);
		logf("first-time setup (%s%s)", firstSetup ? "first boot" : "again", setupAt.empty() ? "" : (", back on " + setupAt).c_str());
	}
	else irisToMenu(disp, be, *ui);
	// the lock (Settings > System > Lock, the AYN Thor): asked for over the menu before anything else (stream D)
	if (!settingsView.isOpen() && settingsView.lockSet()) { settingsView.openLock(true); logf("lock: asked at the start"); }
	if (settingsView.backupDue()) logf("backup: weekly, started");
	if (firstSetup) settingsView.backupOffer();	// (stream D: a backup found at the first boot is said)	// (stream D: Back up every week, looked at once a start)
	Settings::slept();	// (the sleep watch's first look: a later one that finds a jump asks for the lock again)
	bool lockWoke = false;	// (stream D) bananad's SIGUSR1 after a wake: the lock asked, as a clock jump does
	bootMark("banana-ui: the menu");
	recordEvent("menu", "up");

	// the bottom panel's idle dim (settings.conf's bottom_idle_seconds / bottom_dim_percent): the bottom backlight's
	// path comes from bananad. It runs only for a RetroArch game whose panel is the bottom screen (Mode A): the menu
	// and every other program keep the bottom screen awake, so ownership is never taken here, only by runGame().
	BottomIdle bottomIdle;
	// The screensaver (the AYN Thor's two OLED panels: a still menu would burn in): after settings.conf's
	// screensaver_seconds (15 on a Thor, 0 = off elsewhere) with no button and no touch, while the menu is up and
	// Settings closed, the menu draws its theme's saver screens (LayoutMenu::setSaver); the first press or touch only
	// wakes it (swallowed, with its release), what's pressed after acts as usual
	// (black: Settings' Screensaver look Black screens - instead of the theme's saver both windows are blanked and nothing
	// is drawn until a press; dark: that black up now)
	struct { double seconds = 0, last = 0; bool on = false; Key swallow = Key::NONE; bool swallowTouch = false; bool black = false, dark = false; } saver;
	double heapLooked = 0;	// (when the loop at rest last looked at the heap's free memory: heapTrim)
	auto saverReload = [&]()
	{
		std::string board;
		if (const char* b = getenv("BANANA_BOARD")) board = b;
		else { std::ifstream bf("/etc/banana/board"); std::getline(bf, board); }
		while (!board.empty() && isspace((unsigned char)board.back())) board.pop_back();
		const char* def = board == "thor" ? "60" : "0";	// (a minute on the Thor: the owner, 2026-11-14)
		std::string v = getConfValue(o.data + "/settings.conf", "screensaver_seconds", getConfValue("/etc/banana/settings.conf", "screensaver_seconds", def));
		saver.seconds = std::max(0.0, atof(v.c_str()));
		saver.black = getConfValue(o.data + "/settings.conf", "screensaver_look", board == "thor" ? "black" : "bananas") == "black";
		saver.last = nowMs();
	};
	saverReload();
	MenuIdle menuIdle;	// (ROCKNIX: Dim when idle, Sleep when idle)
	const std::function<void()> ownLevel = [&] { settingsView.ownLevelChanged(); };
	idleConfigure(menuIdle, o.data, nowMs());
	ra::configure(o.data);	// (RetroAchievements while browsing: only with the account's web key)
	auto bottomReload = [&]()
	{
		auto cv = [&](const char* k, const char* d) { return getConfValue(o.data + "/settings.conf", k, getConfValue("/etc/banana/settings.conf", k, d)); };
		bottomIdle.setOwned(false, nowMs());	// the menu never dims the bottom screen
		// Settings > Other systems > Second screen > Game panel when idle: stays on (no timer), dims (to bottom_dim_percent, 25 unless
		// set), or turns off (the backlight at 0); a mode-less card from before the row: a dim percent of 0 is off
		std::string mode = cv("bottom_idle_mode", "");
		int pc = atoi(cv("bottom_dim_percent", "25").c_str());
		if (mode.empty()) mode = pc > 0 ? "dim" : "off";
		double sec = mode == "on" ? 0 : atof(cv("bottom_idle_seconds", "30").c_str());
		bottomIdle.configure(sec, mode == "off" ? 0 : (pc > 0 ? pc : 25), o.data);
	};
	bottomReload();

	Repeat rep;
	bool dirty = true, quit = false, drawn = false;	// drawn: a frame on the canvas waiting for the flips
	double dispRetryAt = 0;	// the panels after a game: opened again until they come back
	bool shuttingDown = false;	// SIGTERM: rcK (a shutdown or a restart), so the shutdown animation plays
	double gameEnded = -1e9;
	double quietUntil = 0;	// no frame before this: the last one flipped nothing (see present below)
	// E10: the idle dim of Settings and the quick menu (the theme's behavior.idleDim) its last frame was drawn with; a
	// frame is wanted when it changes (LayoutMenu::idleDim, woken by idleDimWake)
	float engineDim[2] = { 1, 1 };
	ui->input(nowMs());	// (the idle time counts from here)
	int lastMinute = -1;
	pkmn::Companion companion;	// the game panel's Pokémon companion (pokemon.h), for the game running
	std::string gameRomPath;	// the running game's file (the game panel's save states)
	// (and the shelf it was started from, its title and its system's mode: what findGame and the Home menu go by)
	struct { std::string shelf, title, perf, rx; } playing;	// (rx: its ROCKNIX system, rocknixSystem's; "" not ROCKNIX's)
	CompLink compLink;	// the emulator's memory export (complink.h), when the emulator attaches to it (BananaFront, BananaDS)
	nds::Overlay ndsOverlay;	// the DS companion's picture for BananaDS's bottom screen (nds/overlay.h)
	gcomp::Engine gameComp;		// or its game companion (gamecomp.h), for another GBA game with a definition
	if (settingsView.bshareReceiving() && !getenv("BANANA_SAFE")) Settings::bshareServe(true);	// (Bshare's Receive on: seen from the start; not in a safe start)
	LowBattery low;
	BatteryEmpty empty;
	BshareNotice bsNotice;
	FetchNotice fetchNotice;
	fetchNotice.check(o.data, nowMs());	// (the jobs finished before the menu started: not news)
	// (stream A: both screens as one picture on the card, with a notice; the quick menu's tile calls it, and a button
	// combination may: screenshot.h)
	auto takeScreenshotNow = [&]() { std::string pth; const std::string m = takeScreenshot(&disp, be, !gameRomPath.empty(), o.roms, gameRomPath.empty() ? "" : playing.shelf, gameRomPath, pth); logf("screenshot: %s: %s", m.c_str(), pth.c_str()); bsNotice.show(m, pth.empty() ? "" : "In " + pth.substr(0, pth.find_last_of('/')) + ".", pth.empty() ? 2 : 1, pth.empty() ? 0xffb340 : 0x6fdc87, nowMs()); dirty = true; };
	settingsView.screenshot = takeScreenshotNow;
	ScreenRec screenRec;	// (stream A: Record the screens; the frames handed over after each present below)
	settingsView.screenRecToggle = [&]() -> std::string { if (screenRec.on() || screenRec.dead()) { const long n = screenRec.stop(); logf("recording: stopped, %ld frames, %s", n, screenRec.ok() ? "saved" : "failed"); if (!screenRec.ok()) { bsNotice.show("The recording failed", "The card may be full. What was saved is in recordings.", 2, 0xffb340, nowMs()); return "The recording failed: the card may be full."; } bsNotice.show("Recording saved", "In recordings on the card.", 1, 0x6fdc87, nowMs()); return "Stopped: " + std::to_string(n / 10) + " s saved in recordings on the card."; } std::string pth, why; if (!screenRec.start(o.roms, be.screenWidth(0), be.screenHeight(0), be.screenWidth(1), be.screenHeight(1), pth, why)) { logf("recording: %s", why.c_str()); return "Can't record: " + why + "."; } logf("recording: %s", pth.c_str()); return "Recording. Choose it again to stop."; };
	applyMenuScreens(o.data);	// (stream A: Screens in the menu, top only: the bottom one dark from the start)
	loadWallpapers(o.data);	// (stream A: your own pictures behind the Thor's screens)
	notices::Center noticeCenter;	// what tools posted with notify (notices.h): one at a time on the top screen
	SystemNotice sysNotice;	// (a rollback at this boot: said when the menu first looks, below)
	bool fetchDone = false;				// /run/banana/fetch.finished written: a Files job finished
	// a job of Files' the last menu paused for a game and never let go on (it went away during the game): on again, or
	// it would hold the sleep (bananad) and the queue until a reboot
	nas::pauseRunner(fetch::Paths::fromEnv(o.data), false);
	bool batteryDue = true;
	RomWatch roms;
	roms.watch(lib.watchDirs());
	// the systems' "changed" commands once at the start, now that the folders are watched: what was copied while the
	// menu wasn't running, and the second card when it was mounted before this (one mounted after is a change)
	roms.run(lib.changedCommands(), "the menu started");
	// the volume and brightness keys' level card, 1.5 s from the last key (bananad changes the level and says so)
	std::string osdLabel;
	int osdPercent = 0;
	double osdUntil = 0;
	// the games being read again (QA: after an update the game list was empty for a while, then everything came, and
	// nothing said the menu was at work): a pop-up while the second SD card is being mounted (sd2 marks it) and while
	// a change on the card waits for the list to be read again (2 s after the copying went quiet; on the home screen)
	auto looking = [&]() -> int
	{
		if (settingsView.isOpen()) return 0;
		if (access("/run/banana/sd2/busy", F_OK) == 0) return 2;
		// only where the list is read again (the home screen): in a game list it waited there until B, after every
		// game quit back to the list (owner, beta.7)
		return roms.due > 0 && rescanView(lib, *ui) ? 1 : 0;
	};
	be.overlay = [&](int screen)
	{
		if (screen != 0) return;
		double t = nowMs();
		// the flight recorder recording (bananad's /run/banana/recording): a small red dot in the top corner
		if (access("/run/banana/recording", F_OK) == 0)
			be.fill(std::round(disp.width() - 16 * scale), std::round(6 * scale), std::round(6 * scale), std::round(6 * scale), rnds::Color::hex(0xff3b30));
		settingsView.drawFriendsWindow(t);	// (the Friends window over the menu, the notices over it)
		if (low.showing(t)) settingsView.notice(low.title, low.body, low.percent);
		else if (bsNotice.showing(t)) settingsView.banner(bsNotice.title, bsNotice.body, bsNotice.sign, bsNotice.accent);
		else if (fetchNotice.showing(t)) settingsView.banner(fetchNotice.title, fetchNotice.body, fetchNotice.sign, fetchNotice.accent);
		else if (noticeCenter.showing(t)) settingsView.noticeBanner(noticeCenter.cur.title, noticeCenter.cur.text, noticeCenter.cur.icon);
		else if (sysNotice.showing(t)) settingsView.banner(sysNotice.title, sysNotice.body, sysNotice.sign, sysNotice.accent);
		else if (osdUntil > t) settingsView.level(osdLabel, osdPercent);
		else if (int k = looking())
			settingsView.popup(k == 2 ? "Reading the second SD card" : "Looking for games",
				k == 2 ? "Its games join the list in a moment" : ui->view() == rnds::UI::HOME ? "The game list is updated in a moment"
				: "The list is updated on the home screen");
		else settingsView.drawToast(t);	// (only while Settings is open: the account check's result)
	};

	// what a change on the settings screen means for the menu (called with uiLock held)
	bool quitGameAsked = false;	// the quick menu's Quit game over a game (the Home menu's loop ends the game: homeMenu)
	// programs in the background (apps.h: Discord while a game is played; the quick menu's Running tile): the Thor under
	// sway only (its windows are sway's to move). appCmdAfter: what the Running list picked (Show, Hide), run once the
	// quick menu's sheet is gone (the sheet's window and the app's would fight over the bottom output's fullscreen)
	const bool appsOn = [] { const char* b = getenv("BANANA_BOARD"); std::string s = b ? b : "";
		if (!b) { std::ifstream f("/etc/banana/board"); std::getline(f, s); }
		return s == "thor" && (getenv("SWAYSOCK") || getenv("BANANA_APPS")); }();
	banana::apps::Poller appPoll;
	if (appsOn) settingsView.appPoll = &appPoll;
	std::string appCmdAfter;
	MenuCover cover;
	auto appAfter = [&]
	{
		if (appCmdAfter.empty()) return;
		logf("apps: %s", appCmdAfter.c_str());
		banana::apps::spawn(appCmdAfter);
		appCmdAfter.clear();
		appPoll.soon(nowMs(), 400);
	};
	// the list read again (in the background); the screens an app is shown on over the menu are the app's (Display:
	// its window there isn't put back over it)
	auto appsTick = [&]
	{
		if (!appsOn || !appPoll.tick(nowMs())) return false;
		disp.appOver(banana::apps::activeMask(appPoll.list()));
		return true;
	};
	// the quick menu on the menu's own bottom window (in the menu, or over a game with the game panel) while an app is
	// shown there: the window raised over the app for the sheet to be seen, and the app shown there again when the quick
	// menu closes without another pick (appBack)
	std::string appBottom;
	auto raiseOverApp = [&]
	{
		if (!appsOn || !disp.compositor()) return;
		for (const banana::apps::App& a : appPoll.list()) if (a.where == "bottom") { appBottom = a.id; break; }
		if (appBottom.empty()) return;
		disp.raiseOver(1);
		logf("apps: the menu's bottom window over %s", appBottom.c_str());
	};
	auto appBack = [&]
	{
		if (appBottom.empty()) return;
		if (appCmdAfter.empty()) appCmdAfter = banana::apps::showCmd(appBottom, "bottom");
		appBottom.clear();
	};
	TopGhost topGhost;	// the top screen's fade as the selection moves (the Thor)
	// ROCKNIX's sleep (its power key, the lid, Settings > Sleep: rocknix-fake-suspend's flag files while it lasts): the
	// screens are off and games frozen, but the menu wasn't - a video background went on decoding, frames went on being
	// drawn. While a flag is there nothing is drawn, the video stops and the caches go (Menu::quiet)
	bool asleep = false;
	double asleepAt = 0;
	double shotNoticeAt = 0;	// the quick menu's Screenshot: its banner, once the shot is taken (it would be in it)
	auto applySettings = [&](Settings::Result r)
	{
		switch (r)
		{
		case Settings::MOVED: sound.play("scroll"); break;
		case Settings::QUIT_GAME: sound.play("select"); quitGameAsked = true; logf("home: Quit game"); break;
		case Settings::APP_SWITCH: sound.play("select"); appCmdAfter = settingsView.takeAppCommand(); break;	// (the quick menu closed)
		case Settings::SCREENSHOT:
			sound.play("select");
			shotNoticeAt = nowMs() + 1000;	// (the tool waits 0.3 s, then grim each screen)
			logf("quick menu: screenshot");
			break;
		case Settings::LANGUAGE:
			// every text cached in the menus is in the old language: banana-ui starts again (init runs it anew)
			logf("language changed to %s: starting again", getConfValue(o.data + "/settings.conf", "language", "en").c_str());
			sound.play("select");
			quit = true;
			break;
		case Settings::CHANGED:
		{
			settings = readSettings(o.data);
			lib.motion = applyMotionText(settings);
			lib.dsCartIcons = settings["ds_cart_art"] == "icon";
			lib.twelveHour = settings["clock"] == "12h";
			lib.batteryShown = settings["battery"] == "percent" ? "text" : "icon";
			sound.enabled = settings["sounds"] != "off";
			if (auto* lm = dynamic_cast<LayoutMenu*>(ui)) lm->setLaunchFx(launchFxWanted());
			if (!launchFxWanted()) launchPrep.drop();
			bottomReload();	// the idle dim's timeout or level may have changed
			saverReload();
			idleConfigure(menuIdle, o.data, nowMs());
			ra::configure(o.data);
			ui->dataChanged();
			sound.play("select");
			break;
		}
		case Settings::THEME:
		{
			// the menu again in the other palette, on the system it was showing
			settings = readSettings(o.data);
			lib.motion = applyMotionText(settings);	// (Text size: the menu made again at it)
			rnds::accentTextMode = rnds::accentTextModeOf(settings["accent_text"]);
			variant = applyTheme(settings["theme"], settings["accent"]);
			if (variant == "carts") variant = "dark";
			int sys = ui->systemIndex();
			uiPtr.reset(makeMenu(settings["theme"], scale));
			ui = uiPtr.get();
			ui->setLog([](const std::string& m) { logf("%s", m.c_str()); });
			worker.attach(uiPtr);
			ui->setHome(sys);
			ui->input(nowMs());	// (its idle time from the press that chose it, E10)
			sound.play("select");
			break;
		}
		case Settings::CLOSED: sound.play("back"); recordEvent("settings", "closed"); break;
		case Settings::TITLES:
		{
			// a game's own name or sort title typed on its page: the library again, the cursor on the same game
			int sys = ui->systemIndex(), g = ui->gameIndex();
			std::string path = g >= 0 && g < lib.gameCount() ? lib.gameAt(g).path : "";
			lib.setGameTitles(settingsView.gameKey, settingsView.gameName, settingsView.gameSort);
			ui->dataChanged();
			for (int i = 0; i < lib.gameCount(); i++) if (lib.gameAt(i).path == path) { ui->setLibrary(sys, i); break; }
			logf("titles %s: \"%s\" / \"%s\"", settingsView.gameKey.c_str(), settingsView.gameName.c_str(), settingsView.gameSort.c_str());
			sound.play("select");
			break;
		}
		case Settings::ACTED: sound.play("select"); break;	// (Files: a copy, a rename... no setting changed)
		case Settings::SEARCH:
		{
			// the Search collection first on the shelf, opened on its first game (an empty text takes it away)
			lib.setSearch(settingsView.searchText);
			ui->dataChanged();
			int s = lib.searchShelf();
			if (s >= 0) { lib.openLibrary(s); ui->setLibrary(s, 0); }
			else ui->setHome(0);
			logf("search \"%s\": %d games", settingsView.searchText.c_str(), s >= 0 ? (int)lib.shelf(s).games.size() : -1);
			sound.play("select");
			break;
		}
		case Settings::SHELVES: afterShelves(lib, *ui); roms.watch(lib.watchDirs()); break;
		case Settings::DELETED:
		{
			afterDelete(lib, *ui, settingsView.deletedFiles);
			roms.watch(lib.watchDirs());
			sound.play("select");
			break;
		}
		case Settings::REBOOT: logf("restarting"); recordEvent("menu", "restart (Settings)"); if (o.headless.empty()) kill(1, initSignal(true)); break;
		case Settings::POWEROFF: logf("shutting down"); recordEvent("menu", "shut down (Settings)"); if (o.headless.empty()) kill(1, initSignal(false)); break;	// (never a test's PC)
		default: break;
		}
		dirty = true;
	};

	ResumeLater resumeLater;	// (Power off after sleeping's game on the second card: resumeAfterPoweroff)
	// (the Home button over a game: its state, used by the menu's own key handling too; the rest is further down)
	const bool homeKey = getConfValue("/etc/banana/hw.conf", "HW_HOME", "") == "yes" || getenv("BANANA_HOME_KEY");
	// (which button it is: hw.conf's HW_HOME_KEY, the kernel's key code; the pad's "mode" button, 316, when it names none.
	// Several, comma-separated, where the button reaches the menu one of several ways: ROCKNIX's InputPlumber gives it
	// as its virtual pad's button while it runs, the AYN key's own KEY_F24 (194) without it)
	const std::vector<int> homeCodes = homeKeyCodes();
	auto isHome = [&](int code) { return std::find(homeCodes.begin(), homeCodes.end(), code) != homeCodes.end(); };
	// the Thor: its button in the menu (no game) opens the quick menu too, for its Power off (the power button only
	// sleeps it), and closes it again
	const bool homeQuick = []
	{
		const char* b = getenv("BANANA_BOARD");
		std::string s = b ? b : "";
		if (!b) { std::ifstream f("/etc/banana/board"); std::getline(f, s); }
		return s == "thor";
	}();
	struct { bool on = false, quick = false, resume = false, end = false; pid_t pid = 0; std::string rom, next; double told = 0; } home;
	// the quick menu opened or closed in the menu (the Thor button; B): its sheet slides up over the menu's bottom screen
	// with the in-game sheet's bounce, or drops off it, at the loop's next turn (what the bottom screen showed kept here
	// until then). Not over a game (homeMenu's own slide); as that one, whatever Settings' Motion says (the owner asked for
	// this bounce on a Thor whose Motion is off)
	struct { int move = 0; std::vector<uint32_t> px; } menuSheet;
	auto sheetFrom = [&](int move)
	{
		if (!disp.isOpen()) return;
		if (move < 0 && menuSheet.move > 0) { menuSheet.move = 0; menuSheet.px.clear(); return; }	// (closed before it came up)
		menuSheet.px.assign(be.pixels(1), be.pixels(1) + (size_t)disp.screenWidth(1) * disp.screenHeight(1));
		menuSheet.move = move;
	};
	std::function<void(const bool&)> mainLoop;	// (the menu's own loop, below: run here until the game is gone back to)
	auto saverOff = [&](const char* why)
	{
		if (!saver.on) return;
		std::lock_guard<std::mutex> l(worker.uiLock);
		ui->setSaver(false);
		saver.on = false;
		// (black: the windows were blanked behind the menu's back - drawn whole again, handed over whole)
		if (saver.dark) { saver.dark = false; be.invalidate(); if (disp.isOpen()) disp.presentWhole(); }
		saver.last = nowMs();
		dirty = true;
		logf("screensaver: off (%s)", why);
	};
	auto handle = [&](const InputEvent& ev)
	{
		// (a press or touch: the idle timers start again, dimmed screens come back up, before anything else sees it)
		if (ev.type != InputEvent::RELEASE && ev.type != InputEvent::TOUCH_UP) idleDo(menuIdle, menuIdle.activity(nowMs()), ownLevel);
		// E10: any input restores the idle dim (the theme's and Settings'), in the frame it brings
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (ui->input(nowMs())) dirty = true;
		}
		// the screensaver: a press or touch wakes the menu and goes no further (nor does its release); over a held game
		// too (saver.h: the Home button there wakes it and brings the game back)
		{
			const bool down = ev.type == InputEvent::PRESS || ev.type == InputEvent::TOUCH_DOWN;
			if (saver.on)
			{
				const SaverInput si = saverInput(true, down, isHome(ev.code), home.on);
				if (si.wake)
				{
					saverOff(ev.type == InputEvent::PRESS ? "a button" : "a touch");
					saver.swallow = si.swallow && ev.type == InputEvent::PRESS ? ev.key : Key::NONE;
					saver.swallowTouch = ev.type == InputEvent::TOUCH_DOWN;
				}
				if (si.swallow) return;
			}
			if (ev.type == InputEvent::RELEASE && saver.swallow != Key::NONE && ev.key == saver.swallow) { saver.swallow = Key::NONE; return; }
			if (saver.swallowTouch && (ev.type == InputEvent::TOUCH_MOVE || ev.type == InputEvent::TOUCH_UP))
			{
				if (ev.type == InputEvent::TOUCH_UP) saver.swallowTouch = false;
				return;
			}
			if (down || ev.type == InputEvent::TOUCH_MOVE) saver.last = nowMs();
		}
		// (the bottom screen's idle dim is a game-panel thing only, so its touch handling is in gamePanel's own sink)
		// the Home button over a stopped game: back into it
		if (homeResumes(home.on, isHome(ev.code), settingsView.locked())) { if (ev.type == InputEvent::PRESS) home.resume = true; return; }	// (stream D: not past the lock)
		// (and bananad's idle timers: it doesn't see the buttons the menu holds for itself over the game, Input::grab,
		// so game.held's time is the last press or touch, at most once a second)
		if (home.on && ev.type != InputEvent::RELEASE && ev.type != InputEvent::TOUCH_UP && nowMs() - home.told >= 1000)
		{
			home.told = nowMs();
			utimensat(AT_FDCWD, "/run/banana/game.held", nullptr, 0);
		}
		if (homeQuick && !home.on && isHome(ev.code))
		{
			if (ev.type != InputEvent::PRESS) return;
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (settingsView.isOpen())
			{
				if (settingsView.quickState() != "closed") { settingsView.close(); sheetFrom(-1); sound.play("back"); dirty = true; logf("home: quick menu closed"); }
				return;
			}
			if (ui->view() == rnds::UI::LAUNCH) return;
			ui->touchCancel();
			settingsView.setVariant(settings["theme"]);
			settingsView.gameRom("");	// (no game: no Quit game; the Thor's Performance tile is then the default for games)
			const double q0 = nowMs();
			settingsView.closeFriendsWindow(q0);	// (the quick menu instead of the Friends window)
			sheetFrom(1);	// (the menu's bottom screen as it is: what the sheet comes up over)
			openPage(settingsView, "quick");
			rep.key = Key::NONE;
			sound.play("select");
			dirty = true;
			logf("home: quick menu (in the menu), opened in %.0f ms", nowMs() - q0);
			return;
		}
		// a background app shown over the menu (Discord on the top screen): the buttons and the touches are the app's (its
		// on-screen keyboard on the bottom one), not the menu's hidden behind it; the Thor button stays the menu's, above:
		// its quick menu's Running list switches back
		if (appsOn && !home.on && !settingsView.isOpen() && banana::apps::shownMask(appPoll.list()) != 0) return;
		// the Friends window over the menu (settings_friends.cpp): the buttons and the top screen's touches are its own
		// while it is open; the bottom screen's tap outside it closes it
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (settingsView.friendsWindowOpen())
			{
				const double t = nowMs();
				Settings::Result r = Settings::NONE;
				if (ev.type == InputEvent::PRESS)
				{
					r = settingsView.pressFriendsWindow(ev.key, t);
					if (ev.key == Key::UP || ev.key == Key::DOWN) { rep.key = ev.key; rep.since = rep.last = t; }
				}
				else if (ev.type == InputEvent::RELEASE) { if (rep.key == ev.key) rep.key = Key::NONE; }
				else if (ev.screen == 0)
					r = settingsView.touchFriendsWindow(ev.type == InputEvent::TOUCH_DOWN ? 0 : ev.type == InputEvent::TOUCH_MOVE ? 1 : 2, ev.x, ev.y, t);
				else if (ev.type == InputEvent::TOUCH_UP) r = (settingsView.closeFriendsWindow(t), Settings::CLOSED);
				if (r == Settings::CLOSED) sound.play("back");
				else if (r != Settings::NONE) sound.play(ev.key == Key::A ? "select" : "scroll");
				dirty = true;
				return;
			}
			// R3 (the right stick pressed) on the main menu: the Friends window
			if (ev.type == InputEvent::PRESS && ev.code == BTN_THUMBR && !settingsView.isOpen() && settingsView.friendsAvailable() &&
				(ui->view() == rnds::UI::HOME || ui->view() == rnds::UI::LIBRARY))
			{
				ui->touchCancel();
				settingsView.setVariant(settings["theme"]);
				settingsView.openFriendsWindow(nowMs());
				rep.key = Key::NONE;
				sound.play("select");
				dirty = true;
				return;
			}
		}
		// (stream C: a USB or Bluetooth keyboard typing in a text field: its characters, Backspace, Enter as Start does)
		if (settingsView.typing() && ev.type == InputEvent::PRESS && (ev.ch || ev.code == KEY_BACKSPACE || ev.code == KEY_ENTER))
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (ev.ch) settingsView.typeText(std::string(1, ev.ch));
			else if (ev.code == KEY_BACKSPACE) settingsView.typeBack();
			else applySettings(settingsView.press(Key::START));
			dirty = true;
			return;
		}
		if (ev.key == Key::NONE && (ev.type == InputEvent::PRESS || ev.type == InputEvent::RELEASE)) return;	// (a key that only types)
		if (ev.type == InputEvent::PRESS && ev.key != Key::OTHER) inputTick();	// (stream C: Menu ticks, when on)
		if (ev.key == Key::OTHER) return;	// (back, L3, R3: the game panel's Companion buttons; nothing in the menu)
		if (ev.type == InputEvent::PRESS || ev.type == InputEvent::TOUCH_DOWN) { boost.frame(nowMs()); fstat.press(ev.t); }	// what it starts drawn fast
		if (ev.type == InputEvent::PRESS || ev.type == InputEvent::TOUCH_DOWN)
		{
			bool lowWas = low.hide(nowMs()), bsWas = bsNotice.hide(nowMs()), fetchWas = fetchNotice.hide(nowMs()), sysWas = sysNotice.hide(nowMs());	// (all hidden, whichever showed)
			bool noticeWas = noticeCenter.hide(nowMs());	// (and the notices waiting their turn: they are in the list)
			if (lowWas || bsWas || fetchWas || noticeWas || sysWas) dirty = true;
		}
		if ((ev.type == InputEvent::PRESS || ev.type == InputEvent::TOUCH_DOWN) && resumeLater.until > 0)
		{
			logf("resume after power-off: a press, %s not waited for any more", resumeLater.rom.c_str());
			resumeLater.until = 0;
		}
		if (settingsView.isOpen())
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			const bool quickUp = !home.on && settingsView.quickOpen();	// (closed by B in the menu: its sheet drops)
			Settings::Result r = Settings::NONE;
			// (what a tap or a press changed drawn at once: a page that doesn't animate (the quick menu) was drawn again
			// only at its next wake otherwise, the quick menu's a second away)
			// (a finger down on the quick menu's slider, and moving on it: the slider follows it)
			if (ev.type == InputEvent::TOUCH_DOWN && ev.screen == 1) { if (settingsView.touch(ev.x, ev.y, true) != Settings::NONE) dirty = true; }
			else if (ev.type == InputEvent::TOUCH_MOVE && ev.screen == 1) { if (settingsView.touchMove(ev.x, ev.y)) dirty = true; }
			else if (ev.type == InputEvent::TOUCH_UP && ev.screen == 1) { applySettings(r = settingsView.touch(ev.x, ev.y, false)); dirty = true; }
			else if (ev.type == InputEvent::RELEASE) { if (rep.key == ev.key) rep.key = Key::NONE; }
			else if (ev.type == InputEvent::PRESS)
			{
				applySettings(r = settingsView.press(ev.key));
				dirty = true;
				if (ev.key == Key::UP || ev.key == Key::DOWN || ev.key == Key::LEFT || ev.key == Key::RIGHT)
				{
					rep.key = ev.key; rep.since = rep.last = nowMs();
				}
			}
			if (quickUp && (r == Settings::CLOSED || r == Settings::APP_SWITCH)) sheetFrom(-1);
			return;
		}
		if (ev.type == InputEvent::PRESS && ev.key == Key::X)
		{
			// X on a game in the library: its own page (Settings' game page): a DS game's emulator and shader, and any
			// game's name and sort title
			std::lock_guard<std::mutex> l(worker.uiLock);
			int g = ui->gameIndex();
			if (ui->view() == rnds::UI::LIBRARY && g >= 0 && g < lib.gameCount())
			{
				ui->touchCancel();
				settingsView.setVariant(settings["theme"]);
				openGamePage(settingsView, lib, g);
				rep.key = Key::NONE;
				sound.play("select");
				dirty = true;
				return;
			}
		}
		if (ev.type == InputEvent::PRESS && ev.key == Key::SELECT)
		{
			// SELECT: the keyboard, to search the games
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (ui->view() == rnds::UI::LAUNCH) return;
			ui->touchCancel();
			settingsView.setVariant(settings["theme"]);
			settingsView.openSearch(lib.searchQuery());
			rep.key = Key::NONE;
			sound.play("select");
			dirty = true;
			return;
		}
		if (ev.type == InputEvent::PRESS && ev.key == Key::START)
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (ui->view() == rnds::UI::LAUNCH) return;
			ui->touchCancel();
			settingsView.setVariant(settings["theme"]);
			settingsView.open();
			recordEvent("settings", "open");
			rep.key = Key::NONE;
			sound.play("select");
			dirty = true;
			return;
		}
		if (ev.type == InputEvent::TOUCH_DOWN) { std::lock_guard<std::mutex> l(worker.uiLock); dirty |= ui->touch(ev.screen, ev.x, ev.y, true); return; }
		if (ev.type == InputEvent::TOUCH_MOVE) { std::lock_guard<std::mutex> l(worker.uiLock); dirty |= ui->touchMove(ev.screen, ev.x, ev.y); return; }
		if (ev.type == InputEvent::TOUCH_UP)
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			dirty |= ui->touch(ev.screen, ev.x, ev.y, false);
			// (the device's touch check, tools/thor-touch-check.py: while /tmp/banana-touch-log is there, each tap's place
			// on the menu's canvas and what is selected after it, as the headless evtouch logs them)
			if (access("/tmp/banana-touch-log", F_OK) == 0)
				logf("touch-log: screen %d at canvas %.0f %.0f: view %d sys %d game %d", ev.screen, ev.x, ev.y, (int)ui->view(), ui->systemIndex(), ui->gameIndex());
			// (a dock's shortcut: an app's page, Settings, the search: E15)
			const std::string rq = uiRequest(*ui, settingsView, lib, settings["theme"]);
			if (!rq.empty())
			{
				logf("tap: %s", rq.c_str());
				if (settingsView.isOpen()) recordEvent("settings", "open");
				rep.key = Key::NONE;
				sound.play("select");
				dirty = true;
			}
			return;
		}
		if (ev.type == InputEvent::RELEASE) { if (rep.key == ev.key) rep.key = Key::NONE; return; }
		if (ev.type == InputEvent::PRESS && (ev.key == Key::A || ev.key == Key::X))
		{
			// A or X on an internal page's tile (Files): its page
			std::lock_guard<std::mutex> l(worker.uiLock);
			int s = ui->systemIndex();
			if (ui->view() == rnds::UI::HOME && s >= 0 && s < lib.systemCount() && !internalPage(lib.shelf(s).def).empty())
			{
				ui->touchCancel();
				settingsView.setVariant(settings["theme"]);
				if (openPage(settingsView, internalPage(lib.shelf(s).def)))
				{
					rep.key = Key::NONE;
					sound.play("select");
					dirty = true;
					return;
				}
			}
		}
		rnds::UI::Button b;
		if (!uiButton(ev.key, b)) return;
		double now = nowMs();
		std::lock_guard<std::mutex> l(worker.uiLock);
		ui->update(now);
		auto before = ui->view();
		if (ui->press(b))
		{
			dirty = true;
			if (const char* s = soundOf(ev.key, before, ui->view())) sound.play(s);
		}
		// (a button the theme maps to an app's page, Settings, the search or the quick menu: E15)
		const std::string rq = uiRequest(*ui, settingsView, lib, settings["theme"]);
		if (!rq.empty()) { logf("press: %s", rq.c_str()); rep.key = Key::NONE; sound.play("select"); dirty = true; return; }
		if (fstat.on) logf("press %d: view %d sys %d game %d", (int)ev.key, (int)ui->view(), ui->systemIndex(), ui->gameIndex());
		if (ev.key == Key::LEFT || ev.key == Key::RIGHT || ev.key == Key::UP || ev.key == Key::DOWN || ev.key == Key::L || ev.key == Key::R)
		{
			rep.key = ev.key; rep.since = rep.last = now;
		}
	};

	// the game panel's loop while a RetroArch game runs on the other panel: its achievements and tiles drawn when they
	// change, touch on the panel's screen (when the panel is there and that screen has a touchscreen: the RG DS's top one
	// too, with the game on the bottom) turned into RetroArch's commands through the pipe
	// on its stdin (stdin_cmd_enable), until the game ends
	// (outFd: RetroArch's stdout, for the Pokémon companion's replies; -1 without one)
	// the game panel's on-screen keyboard (a computer's game): a virtual keyboard of its own, made before the game
	// starts so the emulator sees it as a keyboard plugged in, gone when the game ends (vkbd.h)
	VirtualKeyboard vkbd;
	bool keysOn = false;
	// The Home button (hw.conf HW_HOME=yes: the AYN Thor's, under the bottom screen). A press while a game runs
	// stops the game where it is (SIGSTOP: nothing is saved, nothing ends) and shows the menu on both screens; a
	// press again, or the same game picked, goes back into it. Held for three seconds it opens the quick menu on
	// the bottom screen instead (brightness, speed, the fan, the lights), the game's picture kept on the top one.
	// Both are a page flip: the menu never gave the display device away (the game draws through a DRM lease), so no
	// mode is set and no program starts. Another game picked from the menu ends the stopped one first.
	// The game stopped and let go again. Its launcher's process group alone isn't all of it: a program started inside
	// the compositor (run-wayland) is in a session of its own and would play on. So the game runs in a control group of
	// its own (rcS mounts the hierarchy; the child joins /sys/fs/cgroup/banana-game before it starts anything; under
	// systemd, the menu's unit's group's banana-game: gameCgroup) and the kernel freezes every process in it at once.
	// Without the hierarchy: SIGSTOP to the launcher's group, as before.
	// Where the system moves a game's processes into a group of its own (ROCKNIX: runemu.sh starts the emulator in a
	// scope of games.slice), that group is frozen too: hw.conf's HW_GAME_CGROUP (BANANA_GAME_CGROUP for a test). It is
	// neither made nor joined here, only frozen and thawed with the menu's own.
	const std::string GAME_CG = homeKey ? gameCgroup() : "/sys/fs/cgroup/banana-game";
	const std::string GAME_PROCS = GAME_CG + "/cgroup.procs";
	const std::string GAME_CG_SYS = !homeKey ? "" : getenv("BANANA_GAME_CGROUP") ? getenv("BANANA_GAME_CGROUP") :
		getConfValue("/etc/banana/hw.conf", "HW_GAME_CGROUP", "");
	auto cgWriteIn = [&](const std::string& dir, const char* file, const char* value)
	{
		const int f = ::open((dir + "/" + file).c_str(), O_WRONLY | O_CLOEXEC);
		if (f < 0) return false;
		const bool ok = ::write(f, value, strlen(value)) == (ssize_t)strlen(value);
		::close(f);
		return ok;
	};
	auto cgWrite = [&](const char* file, const char* value)
	{
		const bool own = cgWriteIn(GAME_CG, file, value);
		if (!GAME_CG_SYS.empty()) cgWriteIn(GAME_CG_SYS, file, value);
		return own;
	};
	auto gameFreeze = [&](pid_t pid, bool on)
	{
		const bool own = cgWriteIn(GAME_CG, "cgroup.freeze", on ? "1" : "0");
		const bool sys = !GAME_CG_SYS.empty() && cgWriteIn(GAME_CG_SYS, "cgroup.freeze", on ? "1" : "0");
		// (frozen before the menu draws over it: the kernel says so in cgroup.events, within a few ms)
		for (const std::string* dir : { &GAME_CG, &GAME_CG_SYS })
			for (int i = 0; on && (dir == &GAME_CG ? own : sys) && i < 100; i++)
			{
				std::ifstream ev(*dir + "/cgroup.events");
				std::string k; int v = 0; bool frozen = false;
				while (ev >> k >> v) if (k == "frozen") frozen = v == 1;
				if (frozen) break;
				usleep(1000);
			}
		if (own)
		{
			// (thawed, its launcher's group may still be stopped: bananad stops it for a sleep and leaves a game the
			// menu holds that way, bananad.c suspend_now)
			if (!on) kill(-pid, SIGCONT);
			return;
		}
		// (no group of the menu's own: the launcher's process group stopped as well, the system's group or not)
		kill(-pid, on ? SIGSTOP : SIGCONT);
	};
	// the battery empty under ROCKNIX (BatteryEmpty): a reading a minute, in the menu and while a game runs (game: its
	// launcher). Then as bananad's shutdown_now: the game ends first and writes its saves (let go if the Home menu holds
	// it), 5 s at most, then the power off Settings > Shut down asks for
	const bool menuPowersOff = getenv("BANANA_ROCKNIX") != nullptr;
	auto batteryEmptyTick = [&](pid_t game)
	{
		if (!menuPowersOff) return;
		const double t = nowMs();
		if (t < empty.next) return;
		empty.next = t + 60000;
		const Library::Power p = lib.power();
		if (!empty.reading(p, shutdownPercent(o.data))) return;
		logf("battery empty: %d%% twice in a row, shutting down", p.percent);
		recordEvent("power", "battery empty: shutting down");
		if (game > 0)
		{
			kill(-game, SIGTERM);
			if (home.on && home.pid == game) gameFreeze(game, false);
			for (int i = 0; i < 50; i++)
			{
				const pid_t w = waitpid(game, nullptr, WNOHANG);
				if (w == game || (w < 0 && errno == ECHILD)) break;
				usleep(100000);
			}
		}
		sync();
		if (o.headless.empty()) kill(1, initSignal(false));	// (never a test's PC)
	};
	auto homeMenu = [&](pid_t pid, bool quick)
	{
		const double t0 = nowMs();
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			settingsView.remapGame(playing.shelf, gameRomPath);	// (stream C: Remap buttons' "this game")
			// (the game under the menu: its ROCKNIX system, for the 3DS screen rows sent to a running AzaharPlus; its file is
			// gameRom's, said as it started)
			settingsView.gameRunning(playing.rx);
		}
		// the quick menu is a sheet on the bottom screen and nothing else: the game goes on, and its top screen is
		// never touched. On a plane of its own over a game that draws on both panels (1); on the menu's own bottom
		// screen, over the game panel (2); and only where neither is to be had, the old way: the game stopped and its
		// bottom panel borrowed (3). The menu proper (0) is over both screens, the game stopped behind it. Under a
		// compositor (SDL: sway on ROCKNIX) over a game on both outputs, the sheet is a window of the menu's raised over the
		// game's bottom one (4), the slide composed here as for 2, over a screenshot of what the game had there.
		const int sw = disp.screenWidth(1), sh = disp.screenHeight(1);
		std::vector<uint32_t> under;	// (what the sheet slides over, where the menu composes it itself)
		bool underShot = false;
#ifndef __ANDROID__
		// (taken before the sheet's window covers it)
		if (quick && disp.compositor() && disp.leasedScreen() == 2) underShot = disp.sheetUnder(under);
#endif
		const int sheet = !quick ? 0 : disp.sheetOpen() ? (disp.compositor() ? 4 : 1) : disp.leasedScreen() == 0 ? 2 : 3;
		const bool held = sheet == 0 || sheet == 3;
		if (sheet >= 2)
		{
			if (sheet == 2) under.assign(be.pixels(1), be.pixels(1) + (size_t)sw * sh);
			else if (sheet == 3 || !underShot) under.assign((size_t)sw * sh, 0xff000000);
		}
		if (held) gameFreeze(pid, true);
		// (the menu's own bottom window - the game panel's - under an app shown there: raised for the sheet)
		if (disp.leasedScreen() == 0) raiseOverApp();
		// (what is pressed and touched in the menu is not the game's: it would read it all when it goes on)
		input.grab(true);
		// (bananad: a sleep's end leaves this game stopped)
		if (held) { std::ofstream f("/run/banana/game.held"); f << pid << "\n"; }
		const int wasBorrowed = disp.borrowed();
		if (held) disp.borrow(quick ? 2 : 3);
		// the sheet's way up and down (sheet.h): the plane moved, or the frames composed here
		auto slide = [&](bool up)
		{
			if (!sheet || !disp.isOpen()) return;
			if (sheet >= 2)
			{
				const std::vector<uint32_t> menu(be.pixels(1), be.pixels(1) + (size_t)sw * sh);
				slideComposed(disp, be, under.data(), menu.data(), sw, sh, up);
			}
			else
			{
				const double dur = up ? SHEET_UP_MS : SHEET_DOWN_MS, s0 = nowMs();
				for (;;)
				{
					const double t = std::min(1.0, (nowMs() - s0) / dur);
					disp.sheetAt(up ? sheetUpAt(t) : sheetDownAt(t));
					usleep(6000);
					if (t >= 1) break;
				}
			}
			be.invalidate();
		};
		home.on = true; home.quick = quick; home.resume = home.end = false; home.pid = pid; home.rom = gameRomPath; home.next.clear();
		saver.last = nowMs();	// (stream A: the screensaver's time over the held game starts now, not at the game's start)
		home.told = nowMs();
		// (the menu over a running program, for that program's helpers: run-discord hides its on-screen keyboard)
		if (FILE* mf = fopen("/run/banana/menu-over-game", "w")) fclose(mf);
		// (a layout theme's "paused": the Thor's status bar says which game waits behind the menu)
		rnds::pausedGame = quick ? "" : playing.title;
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			ui->input(nowMs());	// (the Home press that brought it: the idle dim's time starts here, E10)
			if (quick)
			{
				settingsView.setVariant(settings["theme"]);
				openPage(settingsView, "quick");
			}
			else
			{
				// (on the game, wherever the menu was left the last time it was up over it)
				ui->dataChanged();
				const int at = findGame(lib, playing.shelf, gameRomPath);
				if (at >= 0) ui->setLibrary(lib.currentShelf(), at);
				else ui->setHome(0);
			}
		}
		rep.key = Key::NONE;
		be.invalidate();
		dirty = true; drawn = false;
		if (held && system("banana-perf ui &") != 0) {}	// (not waited for: the menu is up first)
		if (held) gameHook("held", playing.shelf, gameRomPath);
		if (sheet)
		{
			// (the sheet's picture first, then its way up)
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				settingsView.render();
			}
			if (sheet == 1)
			{
				const uint32_t* scr[2] = { be.pixels(0), be.pixels(1) };
				Damage dmg[2] = { Damage(), Damage{ 0, 0, sw, sh } };
				disp.present(scr, dmg);
			}
			slide(true);
			dirty = true; drawn = false;
		}
		if (sheet == 4) logf("home: the sheet over the game's bottom output, %s", underShot ? "over its picture" : "over black (no picture of it)");
		logf("home: %s, the %s up in %.0f ms", held ? "the game stopped" : "the game goes on", quick ? "quick menu" : "menu", nowMs() - t0);
		recordEvent("game", quick ? "quick menu" : "home");
		if (mainLoop) mainLoop(home.resume);
		const double t1 = nowMs();
		if (sheet && !quit && !home.end)
		{
			// (down again, as it was last seen: the page drawn once more if it closed itself)
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				if (!settingsView.isOpen()) openPage(settingsView, "quick");
				settingsView.render();
			}
			if (sheet == 1)
			{
				const uint32_t* scr[2] = { be.pixels(0), be.pixels(1) };
				Damage dmg[2] = { Damage(), Damage{ 0, 0, sw, sh } };
				disp.present(scr, dmg);
			}
			slide(false);
		}
		disp.sheetClose();
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (settingsView.isOpen()) settingsView.close();
		}
		home.on = false;
		{ std::lock_guard<std::mutex> l(worker.uiLock); settingsView.gameRunning(""); }	// (no game under the menu now)
		unlink("/run/banana/menu-over-game");
		saverOff("the game goes on");	// (stream A: the screensaver over a held game, gone with the menu)
		rnds::pausedGame.clear();
		input.grab(false);
		if (held && !wasBorrowed) disp.giveBack();
		if (held) unlink("/run/banana/game.held");
		if (!home.end && !quit) { appBack(); appAfter(); }	// (the Running list's Show / Hide: the game's views are back where they were)
		else { appCmdAfter.clear(); appBottom.clear(); }
		rep.key = Key::NONE;
		if (home.end || quit)
		{
			// another game picked, or the menu is going (a shutdown): this one ends, writing its saves
#ifdef __ANDROID__
			if (pid > 0)	// (Android: the quick sheet over another app's game, no process of ours to end)
#endif
			kill(-pid, SIGTERM);
			if (held) gameFreeze(pid, false);
			logf("home: the stopped game ended (%s)", quit ? "the menu is closing" : "another game was picked");
			return;
		}
		{
			// (the mode the game ran in: its own, else the default for games, else its system's)
			const std::string perf = settingsView.playPerf(gameRomPath.substr(gameRomPath.rfind('/') + 1), playing.perf);
			if (system(("banana-perf " + shellQuote(perf) + " &").c_str()) != 0) {}
		}
		if (held) gameHook("resumed", playing.shelf, gameRomPath);
		if (held) gameFreeze(pid, false);
		be.invalidate();
		logf("home: back in the game in %.0f ms", nowMs() - t1);
	};
	// the Home button while a game runs: its press and release timed (input.h's HomeTap: a tap, the quick menu with
	// Quit game first among its tiles; held 2 s, the whole menu over the stopped game; with another button, neither)
	struct HomeTap : banana::HomeTap { void event(const InputEvent& ev) { banana::HomeTap::event(ev, nowMs()); } };
	// Home with another button in a game: the owner's shortcut for that button (Settings > System > Hotkeys), RetroArch's
	// save, load and fast-forward down its command pipe (cmdFd, -1 without one), the rest by home-shortcut, not waited for
	auto homeShortcut = [&](int code, int cmdFd)
	{
		std::string a;
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			a = settingsView.homeShortcut(code);
		}
		const char* c = nullptr;
		const HomeRoute r = homeRoute(a, &c);
		if (r == HomeRoute::NONE) return;
		logf("home + %d: %s", code, a.c_str());
		if (r == HomeRoute::PIPE) { if (cmdFd < 0 || !pipeWrite(cmdFd, c, strlen(c))) logf("home + %d: no command pipe to the emulator", code); return; }
		if (r == HomeRoute::MENU) { takeScreenshotNow(); return; }	// (both screens, as the quick menu's Screenshot tile)
		if (r == HomeRoute::STRIP) { std::lock_guard<std::mutex> l(worker.uiLock); toggleMonitorStrip(); settingsView.gameUpdate(nowMs()); logf("home + %d: the monitor strip %s", code, settingsView.stripOn() ? "on" : "off"); return; }	// (stream B's)
		const char* lx = getenv("BANANA_LIBEXEC");
		const std::string tool = std::string(lx && *lx ? lx : "/usr/libexec/banana") + "/home-shortcut";
		if (system((shellQuote(tool) + " " + shellQuote(a) + " >/dev/null 2>&1 &").c_str()) != 0) {}
	};
	// a game that has both panels (through leaseBoth) and no game panel: only the Home button is the menu's
	auto homeWait = [&](pid_t pid, int& status)
	{
		// (the quick menu's Performance row and its header are this game's: no game panel names it to Settings)
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			settingsView.gameRom(gameRomPath);
		}
		const int pidFd = (int)syscall(SYS_pidfd_open, pid, 0);
		HomeTap tap;
		tap.codes = &homeCodes;
		// the virtual terminal the menu's screens are on: a game that takes the panels by switching to another one
		// (BananaDS on the Thor: VT12, DRM master from sway) has its own Home button handling; the menu can't draw
		// there, and stopping the game behind a menu nobody sees would hang it, so Home is left to the game meanwhile
		auto activeVt = []() { std::ifstream f("/sys/class/tty/tty0/active"); std::string v; std::getline(f, v); return v; };
		const std::string menuVt = activeVt();
		double lockKillAt = 0;	// (stream D: a game ended for the lock that is still there then is killed)
		for (;;)
		{
			pid_t w = waitpid(pid, &status, WNOHANG);
			if (w == pid || (w < 0 && errno != EINTR)) break;
			batteryEmptyTick(pid);
			gameNightTick(disp, o.data);	// (stream A: Night light follows the clock on the leased panels' colour matrix)
			tap.tick(nowMs());
			if (int c = tap.takeCombo()) homeShortcut(c, -1);
			// (stream D: a sleep during the game with a lock set: the game held under the menu, which asks for the lock; a game
			// on a VT of its own, where the menu can't draw, is stopped at once and ended, and the lock is the menu's first page)
			int lockAct = 0;
			if (lockKillAt > 0 && nowMs() > lockKillAt) { kill(-pid, SIGKILL); lockKillAt = 0; logf("lock: the game didn't end on SIGTERM: killed"); }
			{ std::lock_guard<std::mutex> l(worker.uiLock); lockAct = settingsView.gameSleepAction(!menuVt.empty() && activeVt() != menuVt); }
			if (lockAct == 1) { homeMenu(pid, false); tap = HomeTap(); tap.codes = &homeCodes; continue; }
			if (lockAct == 2) { gameFreeze(pid, true); kill(-pid, SIGTERM); gameFreeze(pid, false); lockKillAt = nowMs() + 3000; logf("lock: the game on %s ended", activeVt().c_str()); continue; }
			if (int a = tap.take())
			{
				std::string owner;
				if (banana::homeOwnedByApp(&owner))	// (an app with its own Home menu: Artemis' stream, home_own.h)
				{
					logf("home: %s handles the Home button itself", owner.c_str());
					tap = HomeTap();
					tap.codes = &homeCodes;
					continue;
				}
				if (!menuVt.empty() && activeVt() != menuVt)
				{
					logf("home: the game has the screens on %s (the menu's: %s), its own Home button handling", activeVt().c_str(), menuVt.c_str());
					tap = HomeTap();
					tap.codes = &homeCodes;
					continue;
				}
				homeMenu(pid, a == 2);
				// (the presses made in the menu aren't the game's Home presses)
				tap = HomeTap();
				tap.codes = &homeCodes;
				continue;
			}
			pollfd fds[40];
			int in[32], ni = input.fds(in, 32), nf = 0;
			for (int i = 0; i < ni; i++) fds[nf++] = { in[i], POLLIN, 0 };
			if (pidFd >= 0) fds[nf++] = { pidFd, POLLIN, 0 };
			if (poll(fds, nf, tap.down > 0 ? 50 : 1000) <= 0) continue;
			for (int i = 0; i < ni; i++)
				if (fds[i].revents & POLLIN) input.read(fds[i].fd, [&](const InputEvent& ev) { tap.event(ev); });
			// (a pad that came mid-game - its Guide button is a Home key too - or went: as the menu's own loop does)
			if (input.rescanDue()) openInput(input, disp, be, o.touch);
		}
		if (pidFd >= 0) ::close(pidFd);
	};
	auto gamePanel = [&](pid_t pid, int& status, int gameScreen, int cmdFd, int outFd, const std::string& title, const std::string& sysName)
	{
		HomeTap homeTap;
		homeTap.codes = &homeCodes;
		const int panelScreen = 1 - gameScreen;
		// the GBA Pokémon companion's pages (gba/panel.h, their data gba/host.h): every game the companion opens
		std::unique_ptr<gba::Host> gbaHost;
		if (outFd >= 0 && companion.active())
		{
			mkdir((o.data + "/cache").c_str(), 0755);
			mkdir((o.data + "/cache/gba-companion").c_str(), 0755);
			gbaHost = std::make_unique<gba::Host>(companion, o.data + "/cache/gba-companion",
				getConfValue(o.data + "/settings.conf", "gba_challenge", "off") == "on");	// (its own row: Second screen)
		}
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			settingsView.companion = outFd >= 0 && companion.active() ? &companion : nullptr;
			settingsView.gameComp = outFd >= 0 && gameComp.active() ? &gameComp : nullptr;
			settingsView.link = compLink.open() ? &compLink : nullptr;	// (the emulator's RA block, once it attaches)
			settingsView.gameRom(gameRomPath);
			settingsView.gameKeyboard(keysOn ? &vkbd : nullptr);
			settingsView.gameHome = homeKey;
			settingsView.gameOpen(title, sysName, panelScreen, input.hasTouch(panelScreen));
			settingsView.gbaAttach(gbaHost.get());
		}
		be.invalidate();
		bool want = true;
		// the game's end wakes the loop at once (a pidfd is readable then): the 100 ms poll alone kept the menu up to that
		// much longer before it saw it
		const int pidFd = (int)syscall(SYS_pidfd_open, pid, 0);
		bool linkSeen = false, pipeWarned = false;
		for (;;)
		{
			pid_t w = waitpid(pid, &status, WNOHANG);
			if (w == pid || (w < 0 && errno != EINTR)) break;
			batteryEmptyTick(pid);
			double t = nowMs();
			if (gameNightTick(disp, o.data)) { { std::lock_guard<std::mutex> l(worker.uiLock); be.invalidate(); } want = true; }	// (stream A: Night light on the game and its panel)
			homeTap.tick(t);
			// (a background app shown over the panel - Discord on the bottom screen -: its touches are the app's, and the
			// panel's idle dim doesn't darken it)
			appsTick();
			const bool appOnPanel = appsOn && (banana::apps::shownMask(appPoll.list()) & (1 << panelScreen));
			if (appOnPanel) bottomIdle.activity(t);
			if (int c = homeKey ? homeTap.takeCombo() : 0) homeShortcut(c, cmdFd);
			// (stream D: a sleep during the game with a lock set: the game held under the menu, which asks for the lock)
			bool lockDue = false;
			{ std::lock_guard<std::mutex> l(worker.uiLock); lockDue = settingsView.gameLockDue(); }
			if (lockDue) { homeMenu(pid, false); homeTap = HomeTap(); homeTap.codes = &homeCodes; bottomIdle.activity(nowMs()); want = true; continue; }
			if (int a = homeKey ? homeTap.take() : 0)
			{
				// (the quick menu wants the bottom screen: the menu's own already when the panel is there)
				homeMenu(pid, a == 2);
				homeTap = HomeTap();
				homeTap.codes = &homeCodes;
				bottomIdle.activity(nowMs());
				want = true;
				continue;
			}
			bottomIdle.tick(t);	// the bottom game panel dims on its own idle timer too (the game is on the other)
			if (outFd >= 0)
			{
				// the companion's reads of the game's memory, on RetroArch's stdin beside the tiles' commands
				std::string r = companion.active() ? companion.requests(t) : gameComp.requests(t);
				// through the emulator's memory export when it attached to it (BananaFront), else RetroArch's stdin
				if (!r.empty() && !compLink.send(r) && !pipeWrite(cmdFd, r.data(), r.size()) && !pipeWarned) { logf("companion: the command pipe is full or closed"); pipeWarned = true; }
			}
			if (compLink.attached() != linkSeen)	// (once a game: the log says which way the companion reads)
			{
				linkSeen = !linkSeen;
				if (linkSeen) logf("companion: the emulator attached to its memory export (shared memory)");
			}
			if (compLink.waiting())
			{
				std::string rep = compLink.receive();
				if (!rep.empty())
				{
					if (companion.active()) companion.feed(rep.data(), rep.size());
					else
					{
						std::lock_guard<std::mutex> l(worker.uiLock);
						gameComp.feed(rep.data(), rep.size());
					}
				}
			}
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				if (settingsView.gameUpdate(t)) want = true;
				if (settingsView.gameWake()) bottomIdle.activity(t);	// an achievement on the panel: shown lit
				if (want && !disp.flipPending())
				{
					settingsView.gameRender();
					const uint32_t* scr[2] = { be.pixels(0), be.pixels(1) };
					Damage dmg[2] = { be.takeDamage(0), be.takeDamage(1) };
					disp.present(scr, dmg);
					want = false;
				}
			}
			// for testing over SSH (as /run/banana/launch): "x y" in /run/banana/panel-tap, a tap on the game panel at
			// that place of a 640x480 panel (the companion's tabs and pages, with no hands on the handheld)
			if (access("/run/banana/panel-tap", F_OK) == 0)
			{
				// ("tab N": the game companion's page N, 0-6, 7 the Game tab)
				float tx = -1, ty = -1;
				std::string w;
				{ std::ifstream f("/run/banana/panel-tap"); f >> w; if (w == "tab") f >> tx; else { tx = (float)atof(w.c_str()); f >> ty; } }
				unlink("/run/banana/panel-tap");
				float k = disp.height() / 480.0f;
				std::lock_guard<std::mutex> l(worker.uiLock);
				if (w == "tab") settingsView.gcShow((int)tx);
				else if (tx >= 0 && ty >= 0)
				{
					settingsView.gameTouch(tx * k, ty * k, true);
					// (the tap's command goes to the emulator as a finger's would: a slot loaded from the States view...)
					Settings::GameAction a = settingsView.gameTouch(tx * k, ty * k, false);
					char slotCmd[32];
					snprintf(slotCmd, sizeof slotCmd, "LOAD_STATE_SLOT %d\n", settingsView.gameSlot());
					const char* c = a == Settings::G_LOADSLOT ? slotCmd : a == Settings::G_SAVE ? "SAVE_STATE\n" : a == Settings::G_LOAD ? "LOAD_STATE\n" :
						a == Settings::G_MENU ? "MENU_TOGGLE\n" : a == Settings::G_FFWD ? "FAST_FORWARD\n" : a == Settings::G_QUIT ? "QUIT\n" : nullptr;
					if (c) { logf("game panel: %.*s (panel-tap)", (int)strlen(c) - 1, c); if (!pipeWrite(cmdFd, c, strlen(c))) logf("game panel: the command pipe is full or closed: %.*s", (int)strlen(c) - 1, c); }
				}
				want = true;
				logf("panel tap %s %.0f %.0f", w.c_str(), tx, ty);
			}
			pollfd fds[40];
			int in[32], ni = input.fds(in, 32), nf = 0;
			int outAt = -1, pidAt = -1;
			fds[nf++] = { disp.pollFd(), POLLIN, 0 };
			for (int i = 0; i < ni; i++) fds[nf++] = { in[i], POLLIN, 0 };
			if (outFd >= 0) { outAt = nf; fds[nf++] = { outFd, POLLIN, 0 }; }
			if (pidFd >= 0) { pidAt = nf; fds[nf++] = { pidFd, POLLIN, 0 }; }
			if (poll(fds, nf, compLink.waiting() ? 10 : homeTap.down > 0 ? 50 : 100) <= 0) continue;	// (an export's answer is looked for, not signalled)
			if (pidAt >= 0 && (fds[pidAt].revents & POLLIN)) continue;	// it ended: waitpid above
			if (fds[0].revents & POLLIN) disp.handleEvents();
			if (outAt >= 0 && (fds[outAt].revents & POLLIN))
			{
				// (drained every time: RetroArch would wait on a full pipe)
				char buf[16384];
				ssize_t n;
				while ((n = read(outFd, buf, sizeof buf)) > 0)
				{
					if (companion.active()) companion.feed(buf, (size_t)n);
					else
					{
						std::lock_guard<std::mutex> l(worker.uiLock);	// (the panel reads its snapshot while drawing)
						gameComp.feed(buf, (size_t)n);
					}
				}
			}
			for (int i = 1; i <= ni; i++)
				if (fds[i].revents & POLLIN)
					input.read(fds[i].fd, [&](const InputEvent& ev)
					{
						// the buttons are the game's; F and a Companion button (the back button's job by default) also
						// switch the panel between its menu and the companion
						if (homeKey && isHome(ev.code)) { homeTap.event(ev); return; }	// (the Home button: the menu's)
						if (homeKey) homeTap.event(ev);	// (another button with Home down: a combination, the game's)
						if (ev.type == InputEvent::PRESS)
						{
							std::lock_guard<std::mutex> l(worker.uiLock);
							if (settingsView.gameButton(ev.code, nowMs())) want = true;
							return;
						}
						if (ev.type == InputEvent::RELEASE) return;
						if (ev.screen != panelScreen) return;	// touch only on the panel
						if (appOnPanel) return;	// (an app over it: its own)
						if (ev.type == InputEvent::TOUCH_MOVE)	// (the GBA companion's pages scroll by drag)
						{
							std::lock_guard<std::mutex> l(worker.uiLock);
							settingsView.gameTouchMove(ev.x, ev.y);
							want = true;
							return;
						}
						if (ev.type != InputEvent::TOUCH_DOWN && ev.type != InputEvent::TOUCH_UP) return;
						// a touch on the panel brings a dimmed bottom back (BottomIdle); the game's buttons don't: the
						// panel dims beside a game being played (a QA tester: "goes back with button input, which
						// defeats the point")
						bottomIdle.activity(nowMs());
						Settings::GameAction a;
						{
							std::lock_guard<std::mutex> l(worker.uiLock);
							a = settingsView.gameTouch(ev.x, ev.y, ev.type == InputEvent::TOUCH_DOWN);
						}
						want = true;
						char slotCmd[32];
						snprintf(slotCmd, sizeof slotCmd, "LOAD_STATE_SLOT %d\n", settingsView.gameSlot());
						const char* c = a == Settings::G_LOADSLOT ? slotCmd : a == Settings::G_SAVE ? "SAVE_STATE\n" : a == Settings::G_LOAD ? "LOAD_STATE\n" :
							a == Settings::G_MENU ? "MENU_TOGGLE\n" : a == Settings::G_FFWD ? "FAST_FORWARD\n" :
							a == Settings::G_QUIT ? "QUIT\n" : nullptr;
						if (c)
						{
							logf("game panel: %.*s", (int)strlen(c) - 1, c);
							if (!pipeWrite(cmdFd, c, strlen(c))) logf("game panel: the command pipe is full or closed: %.*s", (int)strlen(c) - 1, c);
						}
					});
			if (input.rescanDue()) openInput(input, disp, be, o.touch);	// (a pad that came or went mid-game)
		}
		if (pidFd >= 0) ::close(pidFd);
		if (gbaHost)
		{
			// (before gbaHost goes: the panel's pages let go of it; the Session saves the journey as it stops)
			std::lock_guard<std::mutex> l(worker.uiLock);
			settingsView.gbaRelease();
			logf("gba companion: %llu states handed to the logic", (unsigned long long)gbaHost->fed);
		}
	};

	// tail: the launch animation's last part (launchfx.h), played once the game's process has started when the panels
	// allow it (a compositor's windows: held up over the game's start), else before they are handed over
	auto runGame = [&](int game, std::function<void()> tail = nullptr)
	{
		// (a copy: the Home menu over the game can read the card again, and the library's own is gone then)
		const SystemDef sd = lib.systemOf(game);
		std::string rom = lib.gameAt(game).path;
		if (appsOn)
			if (std::string bg = backgroundStart(sd, lib.gameAt(game), o.data); !bg.empty())
			{
				// a background app (Discord): started beside the menu (or brought forward when it runs), not waited for;
				// picked from the menu over a stopped game, that game goes on with it
				logf("starting %s in the background: %s", sd.id.c_str(), bg.c_str());
				recordEvent("game", "app: %s (%s, in the background)", lib.gameAt(game).title.c_str(), sd.id.c_str());
				banana::apps::spawn(bg);
				if (tail) { tail(); tail = nullptr; }
				appPoll.soon(nowMs(), 500);
				if (home.on) home.resume = true;
				be.invalidate();
				dirty = true; drawn = false;
				return;
			}
		if (home.on)
		{
			// picked from the menu over a stopped game: that game itself is gone back to; another ends it and starts
			// once it has ended (through the launch file, as a launch asked for from outside)
			if (rom != home.rom) { home.end = true; home.next = rom; }
			home.resume = true;
			return;
		}
#ifdef __ANDROID__
		// Android: the game is another app, started through an intent from the launch table (android_launch.h). The menu
		// stays as it is behind it; the Home button brings it back over the game, and the game back (android/launcher)
		{
			const std::string gp = settingsView.gamePerf(rom.substr(rom.rfind('/') + 1));
			std::string page;
			if (!android::runGame(sd, rom, settings["core." + sd.id], !gp.empty() ? gp : sd.perf, page)) { dirty = true; return; }
			if (!page.empty())
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				settingsView.setVariant(settings["theme"]);
				if (!openPage(settingsView, page)) logf("launch: no page %s", page.c_str());
				dirty = true;
				return;
			}
			gameRomPath = rom;
			playing.shelf = lib.shelf(lib.currentShelf()).def.id;
			playing.title = lib.gameAt(game).title;
			playing.perf = sd.perf;
			playing.rx.clear();
			std::ofstream(o.data + "/last-system") << ui->systemIndex() << "\n";
			recordEvent("game", "start: %s (%s, by its intent)", playing.title.c_str(), sd.id.c_str());
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				settingsView.gameRom(gameRomPath);	// (the quick menu's Performance row: this game's)
			}
			rep.key = Key::NONE;
			dirty = true;
			return;
		}
#endif
		gameRomPath = rom;
		playing.shelf = lib.shelf(lib.currentShelf()).def.id;
		playing.title = lib.gameAt(game).title;
		playing.perf = sd.perf;
		playing.rx = rocknixSystem(sd);
		std::string cmd = replaceAll(replaceAll(sd.run, "%ROM%", shellQuote(rom)), "%SYSTEM%", shellQuote(sd.id));
		const double letGo = nowMs();
		// (the Friends window shut when a game starts however it was started - a launch file, a launch from Settings, the
		// resume after a power-off: left open it took the buttons from the quick menu over the game, and its Sign in ran
		// from a press meant for the quick menu. The owner's Thor, 2026-11-23)
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (settingsView.friendsWindowOpen()) { settingsView.closeFriendsWindow(nowMs()); logf("friends: closed for the game"); }
		}
		logf("starting %s: %s", sd.id.c_str(), cmd.c_str());
		{
			// the recorder: the game, its system, how it's run (the launcher's name: run-retroarch, run-nds...)
			std::string how = sd.run.substr(0, sd.run.find(' '));
			how = how.substr(how.rfind('/') + 1);
			recordEvent("game", "start: %s (%s, %s)", lib.gameAt(game).title.c_str(), sd.id.c_str(), how.c_str());
		}
		{
			std::ofstream f(o.data + "/last-system");
			f << ui->systemIndex() << "\n";
		}
		// everything the game wants goes back to the system: the panels, the buttons, the sound device. A RetroArch
		// game with the game panel on (settings.conf retroarch_panel) gets only its own panel, through a DRM lease
		// (Display::lease): the menu keeps the other for the game panel (Settings::gameRender) and reads its touch
		sound.release();
		const double soundMs = nowMs() - letGo;
		boost.release();
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			letGoForGame(*ui);
		}
		if (tail) disp.holdWindows();
		const char* FIFO = "/run/banana/retroarch.cmd";
		// run-ps1 and run-pico8's fake-08 fallback end up in run-retroarch just the same, so they get the game panel
		// (settings.conf retroarch_panel) and its touch tiles too; the official PICO-8, when it is on the card, takes
		// the panels itself.
		// BananaFront (run-bananafront) takes the same lease, pipe and tiles: it answers RetroArch's commands
		// ROCKNIX's games (run-rocknix) in RetroArch or BananaFront too: the game's window on the top output, the menu's
		// bottom one kept for the panel, the commands through run-rocknix (ra-netcmd: RetroArch's network commands)
		const std::string rxEmu = rocknixEmulator(sd, rom);
		bool ra = sd.run.find("run-retroarch") != std::string::npos || sd.run.find("run-ps1") != std::string::npos ||
			sd.run.find("run-bananafront") != std::string::npos || rxEmu == "retroarch" || rxEmu == "bananafront" ||
			(sd.run.find("run-pico8") != std::string::npos && access("/data/roms/pico-8/pico8_64", F_OK) != 0);
		bool panel = ra && settings["retroarch_panel"] != "off" && disp.isOpen();
		int gameScreen = 0, leaseFd = -1, cmdFd = -1, outFd = -1;
		const char* OUT = "/run/banana/retroarch.out";	// RetroArch's stdout, for the Pokémon companion
		if (panel)
		{
			// the panel RetroArch is set to use (Settings > Other systems > Screen: video_monitor_index 2 the top, 1 the
			// bottom)
			gameScreen = getConfValue("/data/retroarch/retroarch.cfg", "video_monitor_index", "2") == "1" ? 1 : 0;
			leaseFd = disp.lease(gameScreen);
			unlink(FIFO);
			unlink("/run/banana/retroarch.log");	// (the last game's: the panel must not read it as this one's)
			if (!compLink.create()) logf("companion: no shared memory: %s", strerror(errno));
			if (leaseFd >= 0 && mkfifo(FIFO, 0600) == 0) cmdFd = ::open(FIFO, O_RDWR | O_NONBLOCK | O_CLOEXEC);	// (read too: RetroArch never sees an end)
			if (leaseFd < 0 || cmdFd < 0)
			{
				logf("game panel: no lease (%d) or command pipe (%d): the game takes both panels", leaseFd, cmdFd);
				if (leaseFd >= 0) ::close(leaseFd);
				if (cmdFd >= 0) ::close(cmdFd);
				leaseFd = cmdFd = -1;
				panel = false;
			}
		}
		// the idle dim is armed for a RetroArch game in Mode A with its panel on the bottom (the game on the top): the
		// only case where the bottom screen is Banana's own while a game runs. A game drawing on the bottom, or on
		// both, is never dimmed. Tell bananad, which leaves the bottom to us for the game's length.
		bottomIdle.setOwned(panel && gameScreen == 0, nowMs());
		// a computer's game (C64, ZX Spectrum): the panel's Keys tile, for the LOAD"*",8,1 the handheld has no
		// keyboard for. Its virtual keyboard is made before the fork, so the emulator finds it as a keyboard plugged
		// in; and only when the game panel's screen has a touchscreen (the RG DS Plus's top one has none: its games'
		// panel is the bottom one)
		keysOn = false;	// (the last game's: only a computer's game has the Keys tile)
		if (panel && (sd.id == "c64" || sd.id == "zxspectrum"))
		{
			if (!input.hasTouch(1 - gameScreen))
				logf("on-screen keyboard: the game panel's screen (%d) has no touchscreen", 1 - gameScreen);
			else
			{
				errno = 0;
				keysOn = vkbd.open();
				if (keysOn) logf("on-screen keyboard: the game panel's Keys tile (a virtual keyboard on /dev/uinput)");
				else logf("on-screen keyboard: no virtual keyboard: %s", strerror(errno ? errno : EINVAL));
			}
		}
		// Settings > Other systems > Second screen > Pokémon companion, for a Pokémon game it knows (the ROM header): RetroArch's stdout
		// through a pipe the panel reads (held open both ways here: no end seen when RetroArch quits, and RetroArch
		// never meets a pipe with no reader)
		companion.close();
		gameComp.close();
		// Settings > Other systems > Second screen > Game companion: the same for another GBA game with a definition in
		// /data/banana/companions (the card's own, written or tried out there) or /usr/share/banana/companions
		// (gamecomp.h; the Pokémon games are the Pokémon companion's)
		bool pkOn = panel && sd.id == "gba" && settings["pokemon_companion"] == "on" && companion.open(rom);
		// (any system with a definition: the GBA's in the folder itself, another system's in <folder>/<system>/, schema 2)
		bool gcOn = !pkOn && panel && settings["game_companion"] == "on" &&
			((access("/data/banana/companions", F_OK) == 0 && gameComp.open(rom, "/data/banana/companions", sd.id)) ||
				gameComp.open(rom, "/usr/share/banana/companions", sd.id));	// (the card's own first)
		if (pkOn || gcOn)
		{
			unlink(OUT);
			if (mkfifo(OUT, 0600) == 0) outFd = ::open(OUT, O_RDWR | O_NONBLOCK | O_CLOEXEC);
			if (outFd < 0) { logf("companion: no pipe for RetroArch's replies"); companion.close(); gameComp.close(); }
			else if (pkOn) logf("pokemon companion: %s", companion.game()->name);
			else logf("game companion: %s (%s)", gameComp.game()->title.c_str(), gameComp.game()->file.c_str());
		}
		// the DS Pokémon companion (alpha; settings.conf nds_companion): no panel of its own beside a DS game, so its
		// pages go to BananaDS through the companion overlay (nds/overlay.h), which BananaDS shows on the bottom screen
		// when its icon is tapped. test: the overlay's test page for any DS game (the overlay's own checks and cost
		// runs); on: the companion's pages for the nine games, wired with them (nds/pages). SuperDrastic never
		// attaches: then nothing shows and the loop below just waits for the game, as before
		// (read at each start: a test flips it in the file between two games, and the Settings row writes the file)
		std::unique_ptr<nds::OverlayPage> ndsPage;
		nds::PagesPage* ndsPages = nullptr;
		std::future<nds::PageData> ndsLoad;	// (the ROM's data read in the background while the game starts)
		auto ndsStop = std::make_shared<std::atomic<bool>>(false);	// (the game ended: ndsLoad stops waiting for an unpacked zip)
		auto ndsHints = std::make_shared<nds::RamHints>();			// (ndsLoad's too: what the ROM tells the RAM reader)
		uint8_t ndsHdr[0x200] = {};
		const std::string ndsMode = !panel && sd.id == "nds" && disp.isOpen() ? getConfValue(o.data + "/settings.conf", "nds_companion", "off") : "off";
		if (ndsMode == "test" || ndsMode == "on")
		{
			nds::Game g;
			if (ndsMode == "on")
			{
				// (a zipped game: the header of the DS game inside it - the library lists .zip for the DS)
				if (!nds::romHeader(rom, ndsHdr)) memset(ndsHdr, 0, sizeof ndsHdr);
				g = nds::detectGame(ndsHdr, sizeof ndsHdr);
			}
			nds::setAssets(o.assets);
			const bool known = g.id != nds::GameId::NONE || (ndsMode == "on" && nds::maybeRomHack(ndsHdr, sizeof ndsHdr));	// (the reader decides)
			if ((ndsMode == "test" || known) && ndsOverlay.create(disp.width(), disp.height()))
			{
				if (ndsMode == "test") ndsPage = nds::makeTestPage(ndsOverlay);
				else
				{
					auto pp = std::make_unique<nds::PagesPage>(ndsOverlay, o.assets, variant == "light");
					nds::PageData reading;
					reading.reading = true;
					pp->setData(reading);
					ndsPages = pp.get();
					ndsPage = std::move(pp);
					// the ROM's names, sprites, places and trainers (decoded once, then from the card's cache) and our
					// guide for the game; the game's memory (the party, battles) comes through CompLink (nds/ram)
					const std::string cache = o.data + "/cache/nds-companion";
					ndsLoad = std::async(std::launch::async, [rom, cache, hdr = std::vector<uint8_t>(ndsHdr, ndsHdr + sizeof ndsHdr), stop = ndsStop, hints = ndsHints]
					{
						nds::PageData d;
						std::string err;
						nds::RomLoadInfo info;
						// a zipped game: the ROM reader reads the copy run-bananads unpacks it to, once that is whole (up to 2
						// minutes: a big zip on a slow card; given up when the game ends - run-bananads failed, a full card)
						std::string path = rom;
						if (nds::romZipped(rom) && (path = nds::waitUnzipped(rom, "/data/bananads/unzipped", hdr.data(), *stop, 120000)).empty())
						{
							logf("nds companion: the unpacked game didn't appear in /data/bananads/unzipped");
							return d;
						}
						nds::useModernTypeChart(false);	// (the DS games: their own chart; a GBA hack may have left Generation VI's on)
						auto r = nds::loadRom(path, cache, &err, &info);
						d.rom = r;
						if (r)
						{
							nds::useModernTypeChart(r->game.modern);	// (an hg-engine hack: Fairy and Generation VI's chart)
							auto gd = std::make_shared<nds::GuideData>();
							const nds::GuideResolver res = nds::guideResolver(*r);
							std::string why;
							// (the pages and the session need a guide object, an empty one when the game's file is missing or
							// bad: without it the session never started and the pages said "Waiting for your save")
							if (!nds::loadGuide(r->game, *gd, &why, &res)) { logf("nds companion: no guide: %s", why.c_str()); *gd = nds::GuideData(); }
							d.guide = gd;
							logf("nds companion: %s read in %.0f ms%s", r->game.title.c_str(), info.ms, info.fromCache ? " (from the cache)" : "");
							// (the battle overlay's bytes: "a battle is on" in any revision, nds/ram.h)
							*hints = nds::ramHints(*r);
							logf("nds companion: %s rev %d, battle code at %08x", r->game.code.c_str(), r->game.revision, hints->battleSig.addr);
						}
						else logf("nds companion: the game's data didn't read: %s", err.c_str());
						return d;
					});
				}
			}
			if (!ndsPage) { if (ndsMode == "test" || known) logf("nds companion: no overlay file: %s", strerror(errno)); ndsOverlay.close(); }
			else
			{
				logf("nds companion: %s (%dx%d)", ndsMode == "test" ? "the overlay's test page" : g.title.c_str(), disp.width(), disp.height());
				if (!compLink.create()) logf("companion: no shared memory: %s", strerror(errno));
			}
		}
		// a game that takes both panels, on a handheld with a Home button: it gets them through a lease too (both), so the
		// menu still has the display device and the buttons when Home is pressed (Settings: home_switch = off for the
		// way it was, the game opening the display device itself)
		bool homeLease = false;
		if (!panel && !ndsPage && homeKey && disp.isOpen() && settings["home_switch"] != "off")
		{
			leaseFd = disp.leaseBoth();
			homeLease = leaseFd >= 0;
			if (!homeLease) logf("home: no lease of both panels (%s): the game takes the display itself, the Home button is off", strerror(errno));
		}
		if (!panel && !homeLease)
		{
			// (the panels go now: the launch animation's end first)
			if (tail) { tail(); tail = nullptr; }
			input.close();
			disp.close();
		}
		drawn = false;	// the menu is drawn afresh when the panels come back
		rep.key = Key::NONE;
		{
			// the game's own mode (its options' Performance row) over the default for games (the quick menu outside a
			// game) over its system's
			const std::string perf = settingsView.playPerf(rom.substr(rom.rfind('/') + 1), sd.perf);
			if (system(("banana-perf " + shellQuote(perf)).c_str()) != 0) {}
		}
		gameHook("start", playing.shelf, rom);
		// a job of Files' (a download, an unpacking) stops while the game runs (the network, the card and the CPU are the
		// game's), and goes on after it: banana-fetch's runner and its 7zz, stopped as a group
		const fetch::Paths fetchPaths = fetch::Paths::fromEnv(o.data);
		nas::pauseRunner(fetchPaths, true);
		const char* PROGRESS = "/run/banana/ra-progress";	// "<unlocked> <total>", from the emulator (docs/EMULATORS.md)
		unlink(PROGRESS);
		double start = nowMs();
		if (homeKey)
		{
			// the game's control group (gameFreeze): made here, thawed in case the last game ended frozen
			if (mkdir(GAME_CG.c_str(), 0755) != 0 && errno != EEXIST) logf("home: no control group for the game (%s: %s): stopped by signals", GAME_CG.c_str(), strerror(errno));
			cgWrite("cgroup.freeze", "0");
		}
		pid_t pid = fork();
		// The parent lets go of its copy of the lease right away, whether the fork worked or not: the child has its own
		// through the fd table it inherited, and a fork that failed (pid < 0) would otherwise leak the lease fd, which
		// nothing else closes on that path.
		if (pid != 0 && leaseFd >= 0) { ::close(leaseFd); leaseFd = -1; }
		if (pid < 0) logf("fork failed: %s", strerror(errno));
		if (pid > 0) logf("game start: the menu let go in %.0f ms (the sound device %.0f ms)", start - letGo, soundMs);
		if (pid != 0)
		{
			// the launch animation's end over the game's start (its windows come up over the menu's when it is ready),
			// then the windows a lease left up go
			if (tail) { tail(); tail = nullptr; }
			disp.releaseWindows();
		}
		if (pid == 0)
		{
			setsid();
			if (homeKey)
			{
				// (into the game's control group before anything is started: every process of the game is born in it)
				const int cg = ::open(GAME_PROCS.c_str(), O_WRONLY);
				if (cg >= 0) { if (::write(cg, "0", 1) != 1) {} ::close(cg); }
			}
			signal(SIGPIPE, SIG_DFL);
			sigset_t none;
			sigemptyset(&none);
			sigprocmask(SIG_SETMASK, &none, nullptr);
			setenv("BANANA_ROM", rom.c_str(), 1);
			setenv("BANANA_SYSTEM", sd.id.c_str(), 1);
			setenv("BANANA_RA_PROGRESS", PROGRESS, 1);
			if (homeLease && !disp.compositor())	// (a compositor's windows: the game is its client, nothing to hand over)
			{
				// (the shim hands the lease to whatever opens the display device: RetroArch, a compositor, an emulator)
				setenv("BANANA_DRM_LEASE_FD", std::to_string(leaseFd).c_str(), 1);
				setenv("BANANA_HOME_LEASE", "1", 1);
				if (access("/usr/lib/banana/banana-leaseshim.so", R_OK) == 0) setenv("LD_PRELOAD", "/usr/lib/banana/banana-leaseshim.so", 1);
			}
			if (panel)
			{
				setenv("BANANA_DRM_LEASE_FD", std::to_string(leaseFd).c_str(), 1);
				setenv("BANANA_RA_CMD", FIFO, 1);
				if (compLink.open()) setenv(BCOMP_ENV, BCOMP_DEFAULT_PATH, 1);
				if (outFd >= 0) setenv("BANANA_RA_OUT", OUT, 1);
			}
			if (ndsPage)
			{
				setenv(BOVL_ENV, ndsOverlay.file().c_str(), 1);
				if (compLink.open()) setenv(BCOMP_ENV, BCOMP_DEFAULT_PATH, 1);
			}
			execl("/bin/sh", "sh", "-c", cmd.c_str(), (char*)nullptr);
			_exit(127);
		}
		int status = 0;
		if (pid > 0)
		{
			unlink("/run/banana/game.held");	// (an older game's, left behind: this one is not held)
			std::ofstream f("/run/banana/game.pid");	// bananad: the game to pause before a sleep
			f << pid;
			if (unsigned long long st = procStart(pid)) f << " " << st;	// (a reused pid is not this game)
			f << "\n";
			if (panel)
			{
				gamePanel(pid, status, gameScreen, cmdFd, outFd, playing.title, sd.name);
			}
			else if (homeLease) homeWait(pid, status);
			else if (ndsPage)
			{
				// the ROM's data and the guide once read (ndsLoad), then the game's memory: the Session polls it over
				// CompLink (BananaDS's export), works out the advice again when the game changed, and keeps the journey
				// log and the notices seen on the card per game + trainer (nds/session)
				// (the Session runs on a thread of its own, nds::SessionThread: the paint loop only takes what changed; CompLink
				// is the Session's alone while the game runs)
				nds::PageData ndsBase;
				std::unique_ptr<nds::SessionThread> ndsSession;
				nds::runWhileGame(ndsOverlay, *ndsPage, pid, status, [&](double)
				{
					if (!ndsPages) return;
					if (ndsLoad.valid() && ndsLoad.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
					{
						ndsBase = ndsLoad.get();
						ndsPages->setData(ndsBase);
						if (ndsBase.rom && ndsBase.guide)
						{
							auto ss = std::make_unique<nds::Session>(ndsBase.rom, ndsBase.guide, o.data + "/cache/nds-companion");
							ss->send = [&](const std::string& l) { return compLink.send(l); };
							ss->receive = [&] { return compLink.receive(); };
							ss->setChallenge(getConfValue(o.data + "/settings.conf", "nds_challenge", "off") == "on");
							ss->setHints(*ndsHints);
							ndsSession = std::make_unique<nds::SessionThread>(std::move(ss));
						}
					}
					if (!ndsSession) return;
					ndsSession->markSeen(ndsPages->takeSeen());
					ndsSession->setSeason(ndsPages->raw().seasonPick());	// (Gen V: the season picked on Here)
					nds::SessionThread::Snapshot sn;
					if (ndsSession->take(sn))
					{
						nds::PageData d = ndsBase;
						d.live = sn.live;
						d.advice = sn.advice;
						d.journey = sn.journey;
						d.seenNotices = sn.seen;
						ndsPages->setData(d);
					}
				});
				ndsSession.reset();	// (stopped before CompLink closes)
				logf("nds companion: %llu pictures sent (%.0f KB)", (unsigned long long)ndsOverlay.framesSent, ndsOverlay.bytesSent / 1024.0);
			}
			else while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
			unlink("/run/banana/game.pid");
			sysNotice.lookedAt = -1e9;	// (a PC game's memory verdict: looked at in the menu's next turn, not 5 s on)
			// a screen a launcher darkened for the game (run-rocknix: "backlight off 1", its marker in /run/banana) and
			// never lit again: the game was killed with its launcher (Quit game on one that ignores SIGTERM - Artemis),
			// so the launcher's own "on" never ran and the bottom screen stayed black under the menu
			for (int scr = 0; scr < 2; scr++)
			{
				struct stat ms;
				if (stat(("/run/banana/backlight-off-" + std::to_string(scr)).c_str(), &ms) == 0)
				{
					logf("game end: screen %d was left dark by its launcher: lit again", scr);
					if (system(("/usr/libexec/banana/backlight on " + std::to_string(scr) + " >/dev/null 2>&1").c_str()) != 0) {}
				}
			}
		}
		nas::pauseRunner(fetchPaths, false);
		if (ndsPage)
		{
			*ndsStop = true;
			if (ndsLoad.valid()) ndsLoad.wait();	// (a game quit while its data was still being read)
			ndsPage.reset();
			ndsOverlay.close();
			compLink.close();
		}
		const double ended = nowMs();
		if (panel)
		{
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				int a, b;
				if (settingsView.gameProgress(a, b)) std::ofstream(PROGRESS) << a << " " << b << "\n";	// RetroArch's, as the panel had it
				settingsView.gameKeyboard(nullptr);
				settingsView.gameClose();
				settingsView.companion = nullptr;
				settingsView.gameComp = nullptr;
				settingsView.link = nullptr;
			}
			vkbd.close();	// (the game's keyboard gone from /dev/input as the game is)
			::close(cmdFd);
			unlink(FIFO);
			if (outFd >= 0) { ::close(outFd); unlink(OUT); }
			compLink.close();
			companion.close();
			gameComp.close();
			input.close();
			disp.close();
		}
		if (homeLease)
		{
			input.close();
			disp.close();
		}
		if (!home.next.empty())
		{
			// the game picked over the stopped one: started at the loop's next turn
			std::ofstream f("/run/banana/launch.new");
			f << home.next << "\n";
			f.close();
			rename("/run/banana/launch.new", "/run/banana/launch");
			home.next.clear();
		}
		long secs = (long)((nowMs() - start) / 1000);
		logf("game ended after %ld s (status %d)", secs, status);
		recordEvent("game", "ended after %ld s (status %d)", secs, status);
		int openTries = 0;
		for (; !disp.open(o.top, err) && openTries < 100; openTries++) usleep(50000);
		if (disp.isOpen()) disp.blank();	// the game's last frame on either panel gone before the menu draws (issue: GBA's bottom UI lingering)
		else { logf("panels: %s: trying again", err.c_str()); dispRetryAt = nowMs() + 500; }
		const double opened = nowMs();
		// the display controller's interrupt storm (from the game's panel, or the lease given back): counted over the
		// iris instead of a 200 ms wait before it (every game's way back waited for it); the full check only if it storms
		const char* forceStorm = getenv("BANANA_STORM_MIN");	// (tests: the full check as before)
		if (forceStorm) disp.stormCheck();
		long long stormIrqs = Display::vopIrqCount();
		double stormFrom = nowMs();
		// (a game's own modeset may have dropped it; the Screen colours page, still up after a game started through the
		// launch file, draws the values itself: no table under it then)
		if (settingsView.colorsOpen()) disp.setColors(ScreenColors());
		else applyColors("after the game");
		be.invalidate();
		openInput(input, disp, be, o.touch);
		bottomIdle.setOwned(false, nowMs());	// the game session is over: the menu keeps the bottom screen awake
		std::lock_guard<std::mutex> l(worker.uiLock);
		// (found again: the Home menu over the game may have left the library on another shelf, or read the card again)
		const int at = findGame(lib, playing.shelf, rom);
		if (at >= 0)
		{
			int achA = -1, achB = 0;
			std::ifstream(PROGRESS) >> achA >> achB;
			lib.recordPlay(at, secs, achA, achB);	// (a start that failed straight away isn't a play)
		}
		ui->dataChanged();
		if (at >= 0) ui->setLibrary(lib.currentShelf(), at);
		else ui->setHome(0);
		if (disp.isOpen()) irisFromGame(disp, be, *ui);
		if (!forceStorm && stormIrqs >= 0 && disp.isOpen())
		{
			long long c = Display::vopIrqCount();
			double ms = nowMs() - stormFrom;
			if (c >= 0 && ms > 50 && (c - stormIrqs) * 1000 / ms > 20000) disp.stormCheck();	// (calm: ~120 a second)
		}
		gameEnded = nowMs();
		// Settings > Network > Home server > Auto sync: the saves to the server now the game has let go of them
		// (banana-sync reads the setting too, and does nothing unpaired or while another sync runs)
		if (settings["homesync_auto"] == "quit" || settings["homesync_auto"] == "both")
		{
			const char* tool = getenv("BANANA_SYNC") ? getenv("BANANA_SYNC") : "/usr/bin/banana-sync";
			if (access(tool, X_OK) == 0)
			{
				pid_t p = fork();
				if (p == 0)
				{
					if (fork() == 0)
					{
						setsid();
						int nul = open("/dev/null", O_RDWR);
						if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
						execl(tool, tool, "sync", "--auto", "quit", (char*)nullptr);
						_exit(127);
					}
					_exit(0);
				}
				if (p > 0) waitpid(p, nullptr, 0);
				logf("game end: home server sync started");
			}
		}
		gameHook("end", playing.shelf, rom);
		// the menu's clocks only now: the panels opened again and the iris ran at the game's (~1.4 GHz at most on schedutil
		// otherwise, from the game's end)
		if (system("banana-perf ui") != 0) {}
		logf("game end: the menu back in %.0f ms (its iris over; the panels open in %.0f ms, %d retries)", gameEnded - ended,
			opened - ended, openTries);
		dirty = true;
		saver.last = nowMs();	// (the screensaver's time starts again: the game was the last thing touched)
		menuIdle.activity(nowMs());	// (and the idle timers')
		// (a game started from the screensaver - the launch file, a resume - comes back to the menu awake: its saver,
		// black or the theme's, ended. Left on, the menu came back to a saver that no longer moved)
		if (saver.on) { ui->setSaver(false); saver.on = false; saver.dark = false; saver.swallow = Key::NONE; saver.swallowTouch = false; }
		// (and the idle dim's, E10. worker.uiLock is held already, since findGame above: locking it again here hung the
		// menu at every game's end - the owner's Thor, 2026-12-01)
		ui->input(nowMs());
		batteryDue = true;	// a step passed during the game shows now
	};

	if (system("banana-perf ui") != 0) {}
	// the launch hook (below) wakes the menu when it is written: an idle menu sleeps in poll() until a press otherwise,
	// and a launch written then started its game only at the next press, in the middle of whatever came next
	// the kernel's uevents for the charger (as bananad listens to them): the bolt on the battery icon as the cable goes in
	// or out, not at the next minute's redraw
	int uevent = socket(AF_NETLINK, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT);
	{
		sockaddr_nl a = {};
		a.nl_family = AF_NETLINK;
		a.nl_groups = 1;
		if (uevent >= 0 && bind(uevent, (sockaddr*)&a, sizeof a) < 0) { close(uevent); uevent = -1; }
	}
	bool charging = lib.power().charging;
	int launchWatch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if (launchWatch >= 0 && inotify_add_watch(launchWatch, "/run/banana", IN_CLOSE_WRITE | IN_MOVED_TO) < 0)
	{
		logf("launch file: can't watch /run/banana: %s", strerror(errno));
		close(launchWatch);
		launchWatch = -1;
	}
	// the mount table: poll() gives POLLPRI when a file system comes or goes (the second SD card in or out), so Files'
	// list of cards follows it while it is open (no read needed: the poll itself takes the event)
	int mountsFd = open("/proc/self/mounts", O_RDONLY | O_CLOEXEC);
	resumeAfterPoweroff(lib, o.data, "/run/banana/resume-once", &resumeLater, nowMs());	// (its game starts at the loop's first turn)
	std::string launchLater;	// a launch file's game not in the library yet (the rescan after a copy), tried again until launchLaterUntil
	double launchLaterUntil = 0;
	bool wasTyping = false;
	mainLoop = [&](const bool& stop)
	{
	while (!quit && !stop)
	{
		// the quick menu over a stopped game is its page and nothing else: closed (B), the game goes on
		if (home.on && quitGameAsked) { quitGameAsked = false; home.end = true; home.next.clear(); home.resume = true; continue; }
		quitGameAsked = false;
		if (home.on && home.quick && !settingsView.isOpen()) { home.resume = true; continue; }
#ifdef __ANDROID__
		// Android: the Home button held over a game (the app times it): the quick menu on an overlay of the bottom
		// screen, the game going on under it; and the launcher back over a game it started: that game's play time
		if (int a = android::takeHomeAsk())
		{
			if (a == 2 && !home.on && disp.isOpen() && disp.sheetOpen()) homeMenu(0, true);
			continue;
		}
		{
			std::string backRom;
			long backSecs = 0;
			if (android::takeGameBack(backRom, backSecs))
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				const int at = findGame(lib, playing.shelf, backRom);
				if (at >= 0) { lib.recordPlay(at, backSecs); ui->dataChanged(); dirty = true; }
			}
		}
#endif
		recordView(*ui, lib);	// (the recorder: the menu's screen when it changed)
		// the keyboard up or gone: bananad's recorder reads /run/banana/keyboard (no touch positions while typing)
		if (settingsView.typing() != wasTyping)
		{
			wasTyping = !wasTyping;
			if (wasTyping) { if (FILE* f = fopen("/run/banana/keyboard", "w")) fclose(f); }
			else unlink("/run/banana/keyboard");
		}
		if (settingsView.takeSetupFinished() && disp.isOpen())
		{
			// the first boot's setup is over: the Welcome, and the iris onto the menu; presses made meanwhile dropped
			logf("first-time setup done: the welcome");
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				welcomeToMenu(disp, be, *ui, settingsView, sound);
			}
			int in[32], ni = input.fds(in, 32);
			for (int i = 0; i < ni; i++) input.read(in[i], [](const InputEvent&) {});
			rep.key = Key::NONE;
			dirty = true;
			drawn = false;
		}
		double now = nowMs();
		if (!disp.isOpen() && now >= dispRetryAt)
		{
			if (disp.open(o.top, err)) { disp.blank(); applyColors("the display came back"); be.invalidate(); dirty = true; drawn = false; dispRetryAt = 0; }
			else dispRetryAt = now + 500;
		}
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			ui->update(now);
		}
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (rearrange(lib, *ui)) dirty = true;
		}
		if (input.rescanDue()) openInput(input, disp, be, o.touch);	// a pad came or went
		{
			// the display controller's interrupt storm, looked at every 10 s without waiting: over 20000 a second on
			// average since the last look, the full check (it measures again and switches the panels off and on)
			static double stormAt = 0;
			static long long stormIrqs = -1;
			if (now >= stormAt)
			{
				long long c = Display::vopIrqCount();
				if (stormIrqs >= 0 && c >= 0 && stormAt > 0 && (c - stormIrqs) / 10 > 20000) disp.stormCheck();
				stormIrqs = Display::vopIrqCount();
				stormAt = now + 10000;
			}
		}
		if (settingsView.isOpen())
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (settingsView.update(now)) dirty = true;	// a Wi-Fi scan came back, a network joined
			if (settingsView.takeLibraryChanged()) roms.due = now;	// box art fetched: the library again, at home
		}
		// Play on the PC games hub, System > Controls > Calibrate sticks (ROCKNIX's tool on its Tools shelf): the file
		// started as from its shelf
		{
			std::string file;
			bool got;
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				got = settingsView.takeShelfLaunch(file);
			}
			if (got) logf("launch from Settings: %s%s", file.c_str(), launchPath(lib, file) ? "" : " (not on a shelf)");
		}
		// for testing over SSH: a game's path written to /run/banana/launch starts it, as A on it in the library would
		if (access("/run/banana/launch", F_OK) == 0)
		{
			std::string want;
			{
				std::ifstream f("/run/banana/launch");
				std::getline(f, want);
			}
			unlink("/run/banana/launch");
			if (!launchPath(lib, want))
			{
				// a game just copied into a games folder isn't in the library until its rescan: kept and tried again
				// for 20 s (scripted stress runs copy the ROM in right before writing the launch file)
				if (access(want.c_str(), F_OK) == 0) { launchLater = want; launchLaterUntil = now + 20000.0; logf("launch file: %s not in the library yet: waiting for its rescan", want.c_str()); }
				else logf("launch file: no game at %s", want.c_str());
			}
		}
		else if (!launchLater.empty())
		{
			if (launchPath(lib, launchLater)) { logf("launch file: %s started after the rescan", launchLater.c_str()); launchLater.clear(); }
			else if (now > launchLaterUntil) { logf("launch file: no game at %s (20 s)", launchLater.c_str()); launchLater.clear(); }
		}
		if (friendsCount(settingsView, now)) dirty = true;	// (the status bar's count)
		if (lib.pendingFriends())
		{
			// a tap on the Thor theme's friends icon: the Friends window
			lib.clearFriends();
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (!settingsView.isOpen() && settingsView.friendsAvailable())
			{
				ui->touchCancel();
				settingsView.setVariant(settings["theme"]);
				settingsView.openFriendsWindow(nowMs());
				rep.key = Key::NONE; sound.play("select"); dirty = true;
			}
		}
		if (settingsView.friendsWindowOpen())
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (settingsView.friendsWindowTick(nowMs())) dirty = true;	// (its fade, its list, the sign-in's code)
		}
		if (lib.pendingAchievements() >= 0)
		{
			// a tap on a game's achievements (the Thor OLED theme): its game page, then its Achievements page over it
			const int a = lib.pendingAchievements();
			lib.clearAchievements();
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (!settingsView.isOpen() && a < lib.gameCount())
			{
				ui->touchCancel();
				settingsView.setVariant(settings["theme"]);
				openGamePage(settingsView, lib, a);
				settingsView.openAchievements();
				rep.key = Key::NONE;
				sound.play("select");
				dirty = true;
			}
		}
		// the launch animation's pictures for the case on the screen, made while the selection rests on it (launchfx.h)
		if (!settingsView.isOpen() && !saver.on && !home.on)
		{
			LaunchSource ls;
			bool have;
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				have = launchSource(*ui, be, ls);
			}
			if (have) launchPrep.see(ls, now);
		}
		int g = lib.pendingLaunch();
		if (g >= 0)
		{
			lib.clearLaunch();
			// an Apps tile that stands for a shelf (the Thor's tabs home: Windows, Heroic, the Media Player): that shelf's list
			if (lib.gameAt(g).path.compare(0, 6, "shelf:") == 0)
			{
				const std::string id = lib.gameAt(g).path.substr(6);
				std::lock_guard<std::mutex> l(worker.uiLock);
				for (int s = 0; s < lib.systemCount(); s++)
					if (lib.shelf(s).def.id == id && !lib.shelf(s).favorites) { ui->setLibrary(s, lib.openLibrary(s)); break; }
				rep.key = Key::NONE; dirty = true;
				logf("launch %d: the %s shelf from Apps", g, id.c_str());
				continue;
			}
			std::string page = launchPage(lib, g);
			if (!page.empty())
			{
				// an internal page's entry launched (a touch, the Carts and layout themes): its page, the shelf behind it
				// on the tile
				std::lock_guard<std::mutex> l(worker.uiLock);
				ui->setHome(lib.currentShelf());
				settingsView.setVariant(settings["theme"]);
				if (openPage(settingsView, page)) { rep.key = Key::NONE; dirty = true; }
				else logf("launch: no page %s", page.c_str());
				continue;
			}
			// the launch animation (Display & sound > Launch animation; a theme that has it): played here up to the
			// game's start, its last part over the start when a compositor's windows allow it (runGame's tail)
			std::function<void()> tail;
			auto* lfm = dynamic_cast<LayoutMenu*>(ui);
			// (not for a background app, Discord: it isn't a game, and the menu stays up behind it)
			if (!home.on && disp.isOpen() && lfm && lfm->launchFx() && !(appsOn && lib.systemOf(g).background))
			{
				std::string why;
				bool begun;
				{
					std::lock_guard<std::mutex> l(worker.uiLock);
					// (its pictures waited for 120 ms at most: not made yet, the case's own picture comes forward)
					begun = launchBegin(*ui, be, launchPrep, launchFx, nowMs(), 120, why);
				}
				if (begun)
				{
					const double t0 = nowMs();
					const bool overlap = disp.compositor();
					const bool skipped = playLaunchFx(disp, be, input, launchFx, t0, 0, overlap ? launchFx.gameAt() : launchFx.end(), sigPipe[0],
						[&] { boost.frame(nowMs()); });
					if (overlap && !skipped)
						tail = [&]
						{
							// (from where it stopped: the menu let go of the sound and the panels meanwhile; the CPU's clock
							// is the game's now, not raised again)
							playLaunchFx(disp, be, input, launchFx, nowMs() - launchFx.gameAt(), launchFx.gameAt(), launchFx.end(), sigPipe[0], [] {});
							logf("launchfx: the game started %.0f ms before its end", launchFx.end() - launchFx.gameAt());
							launchFx.stop();
						};
					else launchFx.stop();
				}
				else
				{
					// (the theme left its leaving to the animation: without one the menu fades to black itself)
					logf("launchfx: none (%s): the menu fades", why.c_str());
					std::vector<uint32_t> was[2];
					grabScreens(be, was);
					crossFade(disp, be, was, nullptr, 220);
				}
				launchPrep.drop();
			}
			runGame(g, std::move(tail));
			continue;
		}
		if (rep.due(now))
		{
			rnds::UI::Button b;
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (settingsView.isOpen()) { applySettings(settingsView.press(rep.key)); dirty = true; }
			else if (uiButton(rep.key, b) && ui->press(b)) { dirty = true; sound.play("scroll"); }
		}
		// the clock on the top screen
		time_t wall = time(nullptr);
		int minute = (int)(wall / 60);
		if (minute != lastMinute) { lastMinute = minute; dirty = true; batteryDue = true; }
		batteryEmptyTick(home.on ? home.pid : 0);	// (over a game: the Home menu's game)
		if (roms.due > 0 && now >= roms.due && !settingsView.isOpen())
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (rescanView(lib, *ui))
			{
				roms.due = 0;
				roms.logged = false;
				rescanKeep(lib, *ui);
				roms.watch(lib.watchDirs());
				logf("the games on the card changed: %d systems", lib.systemCount());
				// a system's "changed" command (systems.conf), for a change in its folder
				roms.run(lib.changedRuns(roms.changed), "a system's folder changed");
				roms.changed.clear();
				dirty = true;
			}
		}
		// Power off after sleeping's game on the second card: looked for every half second (the card can be mounted
		// before this menu watches for it), and once its file is there, the games read again and it is started
		if (resumeLater.until > 0 && now >= resumeLater.until)
		{
			logf("resume after power-off: %s didn't come in 30 s", resumeLater.rom.c_str());
			resumeLater.until = 0;
		}
		else if (resumeLater.until > 0 && now >= resumeLater.next && !settingsView.isOpen())
		{
			resumeLater.next = now + 500;
			struct stat st;
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (stat(resumeLater.rom.c_str(), &st) == 0 && ui->view() == rnds::UI::HOME)
			{
				int at = ui->systemIndex();
				lib.scan();
				ui->dataChanged();
				ui->setHome(std::min(at, std::max(0, lib.systemCount() - 1)));
				roms.watch(lib.watchDirs());
				dirty = true;
				if (resumeLaunch(lib, resumeLater.rom, resumeLater.emu, "/run/banana/resume-once")) resumeLater.until = 0;
			}
		}
		if (batteryDue)
		{
			batteryDue = false;
			Settings::batterySample();	// (stream B: the battery's history, a line a minute; the Thor only)
			if (low.check(lib.power(), shutdownPercent(o.data), now))
			{
				dirty = true;
				if (low.showing(now)) recordEvent("notice", "%s", low.title.c_str());
			}
		}
		if (bsNotice.check(now)) { logf("notice: %s", bsNotice.title.c_str()); dirty = true; }
		{ std::lock_guard<std::mutex> l(worker.uiLock); if (settingsView.lockAfterWake(lockWoke)) dirty = true; lockWoke = false; }	// (stream D: the lock after a sleep)
		if (noticeCenter.check(o.data, now)) { logf("notice: %s", noticeCenter.cur.title.c_str()); recordEvent("notice", "%s", noticeCenter.cur.title.c_str()); dirty = true; }
		if (sysNotice.check(o.data, settingsView.runPath(), now)) { logf("notice: %s: %s", sysNotice.title.c_str(), sysNotice.body.c_str()); recordEvent("notice", "%s", sysNotice.title.c_str()); dirty = true; }
		if (fetchDone)
		{
			fetchDone = false;
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (fetchNotice.check(o.data, now)) { logf("notice: %s", fetchNotice.title.c_str()); settingsView.offerSd2Roms(); dirty = true; }
		}

		switch (cover.step(menuCovered(appsOn, home.on, settingsView.isOpen() || menuSheet.move != 0, appPoll.list())))
		{
		case 1:
		{
			// (the screensaver off without the wake's swallowed press, the video stopped and the caches let go, both
			// windows black: what shows around the app - above Discord's keyboard - is nothing, not the menu)
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (saver.on) { ui->setSaver(false); saver.on = false; saver.dark = false; }
			saver.swallow = Key::NONE; saver.swallowTouch = false;
			ui->quiet();
			if (disp.isOpen()) disp.blank();
			logf("apps: the menu is covered (%s): quiet", appPoll.list().empty() ? "?" : appPoll.list()[0].id.c_str());
			break;
		}
		case -1:
			// (back as after a sleep: drawn whole and handed to the windows whole - their surfaces may be new, holding
			// another program's pixels: presentfull.h -, the idle timers and the screensaver counting from now)
			be.invalidate();
			disp.presentWhole();
			dirty = true; drawn = false;
			saver.last = nowMs();
			idleDo(menuIdle, menuIdle.activity(nowMs()), ownLevel);
			logf("apps: the menu is uncovered: awake");
			break;
		}
		if (cover.on) { saver.last = nowMs(); menuIdle.last = nowMs(); }	// (an app in use: not untouched)
		{ static NightLight night; static double nightAt = -1e9; if (nowMs() - nightAt >= 1000) { nightAt = nowMs(); night.load(o.data + "/settings.conf"); bool ch = false; for (int s = 0; s < 2; s++) { const NightTint nt = night.tint(s, nightNow()); if (nt != disp.tintOf(s)) { disp.setTint(s, nt); ch = true; } } int sx, sy; night.shiftAt(nightNow(), sx, sy); if (!disp.shiftIs(sx, sy)) { disp.setShift(sx, sy); ch = true; } if (disp.refreshCheck()) ch = true; if (ch) { { std::lock_guard<std::mutex> l(worker.uiLock); be.invalidate(); } dirty = true; logf("night light: %d %d %d / %d %d %d", disp.tintOf(0).r, disp.tintOf(0).g, disp.tintOf(0).b, disp.tintOf(1).r, disp.tintOf(1).g, disp.tintOf(1).b); } } }	// (stream A: Night light, checked once a second; a change draws both screens again)
		{ static double dockAt = -1e9; if (nowMs() - dockAt >= 2000) { dockAt = nowMs(); const char* sy = getenv("BANANA_SYS"); const char* rd = getenv("BANANA_RUN"); if (disp.checkExternal(dpConnected(sy && *sy ? sy : "/sys"))) { { std::lock_guard<std::mutex> l(worker.uiLock); be.invalidate(); } dirty = true; logf("external display: %s", disp.external() ? "on" : "off"); } applyDocked(disp.external(), o.data, rd && *rd ? rd : "/run/banana"); } }	// (stream A: a monitor plugged in or out, every 2 s; docked: runDir/docked and the handheld's screens)
		if (settingsView.isOpen() || rep.key != Key::NONE) saver.last = nowMs();	// (Settings up, or a button held: not untouched)
		// the idle dim and sleep (ROCKNIX): the menu's own time only, not over a paused game (Home)
		if (rep.key != Key::NONE || home.on) menuIdle.last = nowMs();
		else idleDo(menuIdle, menuIdle.tick(nowMs()), ownLevel);
		if (rep.key != Key::NONE) { std::lock_guard<std::mutex> l(worker.uiLock); if (ui->input(nowMs())) dirty = true; }	// (a held button: input, E10)
		if (!saver.on && saver.seconds > 0 && !settingsView.isOpen() && nowMs() - saver.last >= saver.seconds * 1000)
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			if (saver.black)
			{
				// both screens black and nothing drawn (the video stopped, the caches let go): no theme saver at all
				saver.on = true; saver.dark = true;
				ui->quiet();
				if (disp.isOpen()) disp.blank();
				logf("screensaver: black after %.0f s untouched", saver.seconds);
			}
			else
			{
				// (a theme with fades, the Thor's: the menu crossfades into the saver's first frame, never a cut)
				std::vector<uint32_t> was[2];
				const bool fade = fadeTransitions(be) && disp.isOpen();
				if (fade) grabScreens(be, was);
				if (ui->setSaver(true))
				{
					saver.on = true; dirty = true; logf("screensaver: on after %.0f s untouched", saver.seconds);
					if (fade) { std::vector<uint32_t> pic[2]; menuFrame(be, *ui, pic); crossFade(disp, be, was, pic, 900); }
				}
				else saver.seconds = 0;	// (a theme with no saver screens: nothing to show, the timer stops)
			}
		}
		if (shotNoticeAt > 0 && now >= shotNoticeAt)
		{
			// (over a game the menu's loop waits for the game: a banner that late would be news of nothing)
			if (now - shotNoticeAt < 3000) { bsNotice.show("Screenshot saved", "Both screens, in roms/screenshots.", 1, 0x6fdc87, now); dirty = true; }
			shotNoticeAt = 0;
		}
		if (now - asleepAt >= 1000)
		{
			asleepAt = now;
			const char* fl = getenv("BANANA_SLEEP_FLAGS");	// (the tests: a folder standing in for /var/run)
			const std::string dir = fl && *fl ? fl : "/var/run";
			const bool s = access((dir + "/power-fake-suspend-active.flag").c_str(), F_OK) == 0 || access((dir + "/lid-closed.flag").c_str(), F_OK) == 0;
			if (s != asleep)
			{
				asleep = s;
				logf("sleep: %s", s ? "asleep: quiet" : "awake");
				if (s) { std::lock_guard<std::mutex> l(worker.uiLock); ui->quiet(); }
				else
				{
					// (waking is the hands back: the idle timers and the screensaver count from now, a dim goes)
					dirty = true;
					saver.last = now;
					idleDo(menuIdle, menuIdle.activity(now), ownLevel);
				}
			}
		}
		{
			// the quick menu opened or closed in the menu: over an app shown on the bottom screen, the menu's window raised
			// for it (before its sheet slides up there) and the app back after
			static bool quickWas = false;
			const bool q = !home.on && settingsView.quickOpen();
			if (q && !quickWas) raiseOverApp();
			if (!q && quickWas) appBack();
			quickWas = q;
		}
		// the quick menu's sheet up over the menu's bottom screen, or down off it (menuSheet)
		if (menuSheet.move != 0)
		{
			const bool up = menuSheet.move > 0;
			menuSheet.move = 0;
			const int sw = disp.screenWidth(1), sh = disp.screenHeight(1);
			std::vector<uint32_t> other;
			if (disp.isOpen() && menuSheet.px.size() == (size_t)sw * sh)
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				// (the sheet drawn for the way up; the menu, for the way down)
				if (up ? settingsView.quickOpen() : !settingsView.isOpen())
				{
					if (up) settingsView.render(); else ui->render();
					other.assign(be.pixels(1), be.pixels(1) + (size_t)sw * sh);
				}
			}
			if (!other.empty())
			{
				const double t0 = nowMs();
				if (up) slideComposed(disp, be, menuSheet.px.data(), other.data(), sw, sh, true);
				else slideComposed(disp, be, other.data(), menuSheet.px.data(), sw, sh, false);
				logf("home: the quick menu's sheet %s in %.0f ms", up ? "up" : "down", nowMs() - t0);
				be.invalidate();
				dirty = true; drawn = false;
			}
			std::vector<uint32_t>().swap(menuSheet.px);
		}
		if (appsTick()) dirty = true;
		if (!appCmdAfter.empty() && !home.on && !settingsView.isOpen() && menuSheet.move == 0) appAfter();
		{
			// the quick menu up in the menu while an app runs: /run/banana/menu-over-game says so, as over a game (run-discord
			// hides Discord's on-screen keyboard on the bottom screen meanwhile: it would cover the sheet)
			static bool overApp = false;
			const bool over = appsOn && !home.on && settingsView.quickOpen() && !appPoll.list().empty();
			if (over != overApp)
			{
				overApp = over;
				if (!over) unlink("/run/banana/menu-over-game");
				else if (FILE* mf = fopen("/run/banana/menu-over-game", "w")) fclose(mf);
			}
		}
		bool want;
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			// (Settings: also its idle dim's last step when its time went by unwoken, E10; its frames come with the timeout below)
			want = !asleep && !cover.on && !saver.dark && (dirty || topGhost.on() || (settingsView.isOpen() ? settingsView.animating() ||
				(ui->idleDimWake(now) < 0 && (ui->idleDim(0, now) != engineDim[0] || ui->idleDim(1, now) != engineDim[1]))
				: (ui->animating() || ui->nextWake() == 0)));
		}
		// the next frame is drawn while the last one's flips are still pending (present copies it out, so the canvas is
		// free again at once), and handed over when both panels have flipped: drawing (~10 ms on the RG DS) and the wait
		// for the two panels' unaligned vblanks overlap instead of adding up to two refreshes a frame
		if (want && disp.isOpen() && !drawn && nowMs() >= quietUntil)
		{
			double t0 = nowMs();
			{
				std::lock_guard<std::mutex> l(worker.uiLock);
				if (settingsView.isOpen())
				{
					// (Settings and the quick menu are the engine's: dimmed for the theme when untouched, E10)
					for (int s = 0; s < 2; s++) be.dim[s] = engineDim[s] = ui->idleDim(s, now);
					settingsView.render();
					be.dim[0] = be.dim[1] = 1;
				}
				// (only a video's next frame due - nothing asked for this frame but the video's wake: drawn alone, the
				// theme not laid out again)
				else if (dirty || topGhost.on() || !ui->renderVideoFrame())
				{
					topGhost.before(be, *ui, t0);
					ui->render();
					topGhost.after(be, t0);
				}
			}
			fstat.draw(t0, nowMs() - t0);
			drawn = true;
			dirty = false;
		}
		if (drawn && disp.isOpen() && !disp.flipPending())
		{
			const uint32_t* scr[2] = { be.pixels(0), be.pixels(1) };
			Damage dmg[2] = { be.takeDamage(0), be.takeDamage(1) };
			double t0 = nowMs();
			bool flipped = disp.present(scr, dmg);
			if (screenRec.on()) screenRec.offer(scr[0], scr[1], nowMs());	// (stream A: Record the screens, ten a second at most)
			else if (screenRec.dead()) { screenRec.stop(); logf("recording: FFmpeg went away"); bsNotice.show("The recording stopped", "FFmpeg ended: the card may be full.", 2, 0xffb340, nowMs()); dirty = true; }	// (stream A)
			fstat.present(t0, nowMs() - t0, flipped);
			drawn = false;
			// a frame that changed nothing on the panels flips nothing, so no flip event paces the next one: it waits a
			// refresh instead (an animation that draws the same pixels, a picture still loading, ran this loop at
			// 400-900 frames a second on one core)
			if (!flipped) quietUntil = t0 + 1000.0 / 60;
			else boost.frame(t0);	// moving: the clock stays up (frames that change nothing don't keep it)
			continue;	// see whether the next frame is due before sleeping
		}

		// at rest (nothing to draw now, untouched for 3 s): the heap's free memory back to the system when it holds 16 MB or
		// more (looked at every 10 s at most). After a scroll through a long list that is 20-30 MB at the AYN Thor's sizes
		if (!want && !drawn && nowMs() - saver.last >= 3000 && nowMs() - heapLooked >= 10000)
		{
			heapLooked = nowMs();
			struct mallinfo2 mi = mallinfo2();
			if (mi.fordblks >= (16u << 20))
			{
				const double ms = heapTrim();
				logf("at rest: %.0f MB free in the heap given back in %.1f ms", mi.fordblks / 1048576.0, ms);
			}
		}
		int timeout;
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			timeout = want || drawn ? -1 : (settingsView.isOpen() ? settingsView.nextWake(now) : ui->nextWake());	// a frame is wanted: the flip event wakes us
			const int fw = want || drawn ? -1 : settingsView.friendsWindowWake(nowMs());
			if (fw >= 0 && (timeout < 0 || fw < timeout)) timeout = fw;
			// (Settings' idle dim: its time, then its fade's frames, E10)
			const int dw = want || drawn || !settingsView.isOpen() ? -1 : ui->idleDimWake(now);
			if (dw >= 0 && (timeout < 0 || dw < timeout)) timeout = dw;
		}
		if (want && !drawn && !disp.flipPending())	// ...unless no flip is pending: then the end of the quiet refresh
			timeout = std::max(1, (int)(quietUntil - nowMs() + 0.999));
		boost.idle(nowMs());
		if (!want && !drawn)
		{
			int b = boost.wake(nowMs());
			if (b >= 0 && (timeout < 0 || b < timeout)) timeout = b;
		}
		if (!home.on && !want && !drawn)
		{
			int s = menuIdle.wake(nowMs());
			if (s >= 0 && (timeout < 0 || s < timeout)) timeout = s;
		}
		if (!saver.on && saver.seconds > 0 && !want && !drawn)
		{
			int s = std::max(1, (int)(saver.last + saver.seconds * 1000 - nowMs() + 1));
			if (timeout < 0 || s < timeout) timeout = s;
		}
		int toMinute = (int)((60 - wall % 60) * 1000);
		if (timeout < 0 || timeout > toMinute) timeout = want || drawn ? timeout : toMinute;
		if (shotNoticeAt > 0) { int s = std::max(1, (int)(shotNoticeAt - now)); if (timeout < 0 || s < timeout) timeout = s; }
		if (asleep) timeout = 1000;	// (asleep: only the flag's end is waited for, a look a second)
		if (cover.on && (timeout < 0 || timeout > 1000 || !want)) timeout = 1000;	// (covered: the apps' list and the buttons only)
		int r = rep.wait(now);
		if (r >= 0 && (timeout < 0 || r < timeout)) timeout = r;
		bool rescanCan;
		{
			std::lock_guard<std::mutex> l(worker.uiLock);
			rescanCan = roms.due > 0 && !settingsView.isOpen() && rescanView(lib, *ui);	// else the next press brings it
		}
		if (rescanCan)
		{
			int left = std::max(0, (int)(roms.due - now)) + 1;
			if (timeout < 0 || left < timeout) timeout = left;
		}
		if (resumeLater.until > 0 && (timeout < 0 || timeout > 500)) timeout = 500;
		if (low.showing(now))
		{
			int left = (int)(low.until - now) + 1;
			if (timeout < 0 || left < timeout) timeout = left;
		}
		if (bsNotice.showing(now))
		{
			int left = (int)(bsNotice.until - now) + 1;
			if (timeout < 0 || left < timeout) timeout = left;
		}
		if (fetchNotice.showing(now))
		{
			int left = (int)(fetchNotice.until - now) + 1;
			if (timeout < 0 || left < timeout) timeout = left;
		}
		if (noticeCenter.showing(now) || noticeCenter.pending())
		{
			int left = noticeCenter.showing(now) ? (int)(noticeCenter.until - now) + 1 : 1;	// (the next one's turn)
			if (timeout < 0 || left < timeout) timeout = left;
		}
		if (sysNotice.showing(now))
		{
			int left = (int)(sysNotice.until - now) + 1;
			if (timeout < 0 || left < timeout) timeout = left;
		}
		{
			int left = (int)(bsNotice.lookedAt + 5000 - now) + 1;	// (a look at least every 5 s: the menu idle isn't woken more)
			if (left > 0 && (timeout < 0 || left < timeout)) timeout = left;
		}
		if (osdUntil > now)
		{
			int left = (int)(osdUntil - now) + 1;
			if (timeout < 0 || left < timeout) timeout = left;
		}

		pollfd fds[40];
		int in[32], ni = input.fds(in, 32), nf = 0;
		fds[nf++] = { sigPipe[0], POLLIN, 0 };
		fds[nf++] = { worker.wakeFd, POLLIN, 0 };
		if (roms.fd >= 0) fds[nf++] = { roms.fd, POLLIN, 0 };
		if (launchWatch >= 0) fds[nf++] = { launchWatch, POLLIN, 0 };
		if (uevent >= 0) fds[nf++] = { uevent, POLLIN, 0 };
		if (disp.isOpen()) fds[nf++] = { disp.pollFd(), POLLIN, 0 };
		for (int i = 0; i < ni; i++) fds[nf++] = { in[i], POLLIN, 0 };
		if (mountsFd >= 0) fds[nf++] = { mountsFd, POLLPRI, 0 };
		int n = poll(fds, nf, timeout);
		if (n == 0 && !want) dirty = true;	// the engine's next step is due
		if (n <= 0) continue;
		for (int i = 0; i < nf; i++)
		{
			auto& p = fds[i];
			if (p.fd == mountsFd)
			{
				if (!(p.revents & (POLLPRI | POLLERR))) continue;
				std::lock_guard<std::mutex> l(worker.uiLock);
				if (settingsView.isOpen() && settingsView.cardsChanged()) dirty = true;
				continue;
			}
			if (!(p.revents & POLLIN)) continue;
			if (p.fd == sigPipe[0])
			{
				char c;
				while (read(sigPipe[0], &c, 1) == 1)
				{
					if (c == SIGTERM || c == SIGINT) quit = true;
					if (c == SIGTERM) shuttingDown = true;
					// after a wake: the kernel has the panels showing our buffers again; a redraw brings the clock and
					// the battery up to date (no modeset: that would run the panels' power-on sequence once more)
					if (c == SIGUSR1) lockWoke = true;	// (stream D: the lock, below)
					if (c == SIGUSR1) { bottomIdle.activity(nowMs()); std::lock_guard<std::mutex> l(worker.uiLock); be.invalidate(); ui->dataChanged(); ui->input(nowMs()); dirty = true; batteryDue = true; }
					if (c == SIGUSR2)
					{
						// "volume 85" / "brightness 40", written just now (an old one is from a key pressed in a game)
						struct stat st;
						std::ifstream f("/run/banana/osd");
						std::string what; int pct = -1;
						// (and not one the menu's own slider made: osd-watch, ROCKNIX's, sees those too)
						if (stat("/run/banana/osd", &st) == 0 && time(nullptr) - st.st_mtime <= 2 && (f >> what >> pct) && pct >= 0 && !settingsView.ownLevelChange())
						{
							osdLabel = what == "brightness" ? "Brightness" : "Volume";
							osdPercent = pct;
							osdUntil = nowMs() + 1500;
							if (what == "brightness") bottomIdle.adopt(pct, nowMs());	// bananad already wrote it
							dirty = true;
						}
					}
				}
			}
			else if (p.fd == roms.fd)
			{
				roms.read(nowMs());
				dirty = true;	// (the pop-up saying so)
			}
			else if (p.fd == launchWatch)
			{
				// (the loop's next pass looks for the launch file); banana-fetch's runner's word that a job finished: said over
				// the top panel, whatever the menu shows (its progress is in a folder of its own, not watched)
				alignas(inotify_event) char buf[1024];
				for (ssize_t n; (n = read(launchWatch, buf, sizeof buf)) > 0;)
					for (char* q = buf; q < buf + n;)
					{
						auto* e = (inotify_event*)q;
						if (e->len && strcmp(e->name, "fetch.finished") == 0) fetchDone = true;
						q += sizeof(inotify_event) + e->len;
					}
			}
			else if (p.fd == uevent)
			{
				char buf[4096];
				ssize_t got;
				bool power = false;
				while ((got = recv(uevent, buf, sizeof buf - 1, 0)) > 0)
				{
					buf[got] = 0;
					for (char* s = buf; s < buf + got; s += strlen(s) + 1) if (!strcmp(s, "SUBSYSTEM=power_supply")) power = true;
				}
				if (power)
				{
					lib.powerChanged();
					bool c = lib.power().charging;
					if (c != charging) { charging = c; dirty = true; batteryDue = true; logf("charger %s", c ? "in" : "out"); }
				}
			}
			else if (p.fd == worker.wakeFd)
			{
				uint64_t v;
				if (read(worker.wakeFd, &v, 8) < 0) {}
				dirty = true;
			}
			else if (disp.isOpen() && p.fd == disp.pollFd())
			{
				disp.handleEvents();
				// (a compositor's windows: this is the 50 ms pump, not a flip; an uncovered window is drawn whole again)
				if (disp.compositor()) { if (disp.takeExposed()) { be.invalidate(); dirty = true; } }
				else if (!disp.flipPending()) fstat.flipped(nowMs());
			}
			else
				input.read(p.fd, handle);
		}
	}
	};
	{
		const bool never = false;
		mainLoop(never);
	}
	{
		std::ofstream f(o.data + "/last-system");
		f << ui->systemIndex() << "\n";
	}
	recordEvent("menu", "quit");
	bottomIdle.setOwned(false, nowMs());	// the backlight and the marker back as they were
	{
		std::lock_guard<std::mutex> l(worker.uiLock);
		settingsView.closeServers();	// (banana-fetch's session first: its answers wake the loop through the worker's eventfd)
	}
	worker.finish();
	// not straight after a game: a shutdown from it (the power button held) gives rcK's 3 s to its saves instead
	if (shuttingDown && disp.isOpen() && settings["splash"] != "off" && nowMs() - gameEnded > 2000)
	{
		logf("shutdown animation");
		playOutro(disp, be, o, variant, sound);
	}
	return 0;
}
