#include "layout.h"
#include "fonts.h"
#include "cores.h"
#include <sched.h>
#include "screens.h"
#include "library.h"
#include "pool.h"
#include "theme.h"
#include "video.h"
#include "ra_browse.h"
#include "box3d.h"
#include <unistd.h>
#include <utility>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <time.h>
#include <mutex>
#include <type_traits>
#include <unordered_map>
#include <string_view>

namespace banana
{
	namespace
	{
		double monoMs()
		{
			timespec ts;
			clock_gettime(CLOCK_MONOTONIC, &ts);
			return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
		}
		std::string hex(const rnds::Color& c)
		{
			char b[16];
			snprintf(b, sizeof b, "#%02x%02x%02x", (int)std::lround(c.r * 255), (int)std::lround(c.g * 255), (int)std::lround(c.b * 255));
			return b;
		}
		std::string hex(uint32_t rgb) { char b[16]; snprintf(b, sizeof b, "#%06x", rgb & 0xffffff); return b; }
		// std::lround of a float, inline (its library call was a good part of making a box): for x >= 0, x + 0.5 is
		// exact in a double and the integer part is the rounding half away from zero, as lround's
		inline long roundHalfUp(float x) { return x >= 0 ? (long)((double)x + 0.5) : std::lround(x); }

		rnds::Color colorFrom(uint32_t argb, float opacity)
		{
			return rnds::Color(((argb >> 16) & 255) / 255.0f, ((argb >> 8) & 255) / 255.0f, (argb & 255) / 255.0f, ((argb >> 24) & 255) / 255.0f * opacity);
		}
	}

	bool isLayoutTheme(const std::string& path)
	{
		if (path.empty()) return false;
		JPtr j = readThemeDoc(path);
		return j && j->get("screens") && j->get("screens")->isObj();
	}

	// ---- the compiled theme ------------------------------------------------------------------------------------------
	// hook's names by number
	static constexpr const char* const hookNames[] = { "time", "view", "W", "H", "clock", "date", "battery", "charging", "batteryMode", "online", "motion", "brand", "accent", "accent.base", "accent.light", "accent.dark", "accent.band", "accent.low", "accent.ink", "accent.inkSub", "cursor", "scroll", "count", "moved", "entered", "dir", "systems.count", "systemCount", "games.count", "gameCount", "launch.t", "launch.progress", "empty", "empty.title", "empty.hint", "screenX", "screenY", "screenW", "screenH", "day", "paused", "month", "monthDay", "tabs", "videoShowing", "saverTime", "textScale", "idle", "idle.progress", "videoAge", "launchFx", "friends", "wall.top", "wall.bottom" };
	static int hookIndex(const std::string& v)
	{
		static const std::unordered_map<std::string, int> ids = [] { std::unordered_map<std::string, int> m; for (int i = 0; i < (int)(sizeof hookNames / sizeof hookNames[0]); i++) m.emplace(hookNames[i], i); return m; }();
		auto it = ids.find(v);
		return it == ids.end() ? -1 : it->second;
	}
	static constexpr int hookConst(const char* v)
	{
		for (int i = 0; i < (int)(sizeof hookNames / sizeof hookNames[0]); i++)
		{
			const char *a = hookNames[i], *b = v;
			while (*a && *a == *b) { a++; b++; }
			if (*a == *b) return i;
		}
		return -1;
	}
#define HOOK(name) (std::integral_constant<int, hookConst(name)>::value)
	// sysField's names by number
	static constexpr const char* const sysFieldNames[] = { "id", "name", "maker", "color", "accent", "icon", "games", "played", "time", "fav", "app", "hasResume", "resumeTitle", "resumeEyebrow", "resumeBox", "resumeCart", "resumeLabel", "resumeArt", "index", "resumeWhen", "recent1Art", "recent2Art", "kind", "year" };
	static int sysFieldIndex(const std::string& v)
	{
		static const std::unordered_map<std::string, int> ids = [] { std::unordered_map<std::string, int> m; for (int i = 0; i < (int)(sizeof sysFieldNames / sizeof sysFieldNames[0]); i++) m.emplace(sysFieldNames[i], i); return m; }();
		auto it = ids.find(v);
		return it == ids.end() ? -1 : it->second;
	}
	static constexpr int sysFieldConst(const char* v)
	{
		for (int i = 0; i < (int)(sizeof sysFieldNames / sizeof sysFieldNames[0]); i++)
		{
			const char *a = sysFieldNames[i], *b = v;
			while (*a && *a == *b) { a++; b++; }
			if (*a == *b) return i;
		}
		return -1;
	}
#define SYSF(name) (std::integral_constant<int, sysFieldConst(name)>::value)
	// gameField's names by number
	static constexpr const char* const gameFieldNames[] = { "title", "sub", "plays", "last", "time", "box", "cart", "label", "art", "rom", "romIcon", "icon", "achA", "achievements", "achB", "achievementsTotal", "achLabel", "achProgress", "fav", "index", "system", "systemName", "systemId", "artAspect", "video", "shot", "raState", "raEarned", "raTotal", "raPoints", "raPointsEarned", "raBadges", "desc", "logo", "logoAspect", "kind", "group", "dlProgress", "boxAspect", "box3d", "boxShape", "region" };
	static int gameFieldIndex(const std::string& v)
	{
		static const std::unordered_map<std::string, int> ids = [] { std::unordered_map<std::string, int> m; for (int i = 0; i < (int)(sizeof gameFieldNames / sizeof gameFieldNames[0]); i++) m.emplace(gameFieldNames[i], i); return m; }();
		auto it = ids.find(v);
		return it == ids.end() ? -1 : it->second;
	}
	static constexpr int gameFieldConst(const char* v)
	{
		for (int i = 0; i < (int)(sizeof gameFieldNames / sizeof gameFieldNames[0]); i++)
		{
			const char *a = gameFieldNames[i], *b = v;
			while (*a && *a == *b) { a++; b++; }
			if (*a == *b) return i;
		}
		return -1;
	}
#define GAMEF(name) (std::integral_constant<int, gameFieldConst(name)>::value)

	typedef std::map<std::string, Prop, std::less<>> PropMap;	// (found by a string_view: no string made to look one up)

	// property names by number: an element's properties are found by the number of the name, an index into a table
	// made when the element is compiled, not looked up by the name each time (dozens for each element, each frame)
	static int keyId(std::string_view name)
	{
		static std::mutex lock;
		static std::unordered_map<std::string, int> ids;
		std::lock_guard<std::mutex> l(lock);
		auto it = ids.find(std::string(name));
		if (it != ids.end()) return it->second;
		int id = (int)ids.size();
		ids.emplace(std::string(name), id);
		return id;
	}
	struct Key
	{
		int id;
		std::string_view name;
		Key(int i, std::string_view n) : id(i), name(n) {}
		Key(const char* n) : id(keyId(n)), name(n) {}
		Key(const std::string& n) : id(keyId(n)), name(n) {}
	};
	// a name written in the code: its number worked out once, where it's written
#define K(lit) (Key([] { static const int i = keyId(lit); return i; }(), lit))
	// a property map's entries by name number (made when its element is compiled)
	struct PropIndex
	{
		std::vector<const Prop*> byId;
		void build(const PropMap& m) { byId.clear(); for (auto& e : m) { int id = keyId(e.first); if ((int)byId.size() <= id) byId.resize(id + 1, nullptr); byId[id] = &e.second; } }
		const Prop* get(int id) const { return id < (int)byId.size() ? byId[id] : nullptr; }
	};

	struct LayoutMenu::Node
	{
		std::string type;					// rect, text, image, group, list
		PropMap props;	// flattened: "shadow.blur", "gradient.stops.0", "radius.2"
		std::vector<std::shared_ptr<Node>> children;
		std::shared_ptr<Node> item;			// a list's template
		struct State { Prop when; PropMap props; PropIndex idx; };
		std::vector<State> states;			// overrides while their condition holds (the last one wins)
		std::vector<std::pair<std::string, Prop>> with;	// a component's parameters, set in its children's scope
		std::map<std::string, double, std::less<>> smooth;	// property -> time constant (ms): the value eases towards its target
		int serial = 0;
		PropIndex idx;	// (props and the states' made once they're complete: index()
		void index() { idx.build(props); for (auto& st : states) st.idx.build(st.props); }
	};
	typedef std::shared_ptr<LayoutMenu::Node> NodePtr;

	struct LayoutMenu::Impl
	{
		LayoutMenu* m;
		float s;						// device px per layout px (a screen is 480 high); while a screen is drawn, its own (s0 * dk)
		float s0 = 0;					// ...of the canvas
		float dk = 1;					// the screen's own pixels per device px of the canvas (Backend::stageScale): pictures,
										// boxes and text are made for the screen's pixels and drawn 1 / dk as large, so the
										// backend's fit of the canvas puts them back pixel for pixel
		float W = 640, H = 480;			// the screens in layout px
		// "stage": "screen": each screen laid out on its own size (the AYN Thor's 16:9 top and near-square bottom), its
		// top-left corner at 0,0; otherwise on the 640x480 canvas staged in its middle. W and H are the screen's being
		// drawn (scrW, scrH), screenX..screenH its whole area in the layout's units (scrArea: the canvas's 0,0 is
		// the canvas's top-left, so a canvas theme reaches the rest of the screen at negative x and past 640)
		bool screenStage = false;
		float scrW = 640, scrH = 480, scrArea[4] = { 0, 0, 640, 480 };
		std::string path, dir;
		std::vector<std::string> dirs;
		JPtr doc;
		std::map<std::string, JPtr> components;
		std::vector<std::pair<std::string, Prop>> vars;
		std::map<std::string, std::vector<NodePtr>> screens;	// "home.top", "library.bottom", "all.top", ...
		std::map<std::string, std::map<std::string, std::string>> input;	// view -> button -> action
		std::map<std::string, std::vector<std::pair<std::string, std::string>>> hintSets;
		bool extraHints = true;
		double launchMs = 900, settleMs = 600, scrollMs = 70, fps = 30;
		double launchFxMs = -1;			// (the theme's launch with the launch animation after it: -1 the theme has none)
		bool launchFx = false, hideBox = false;
		bool fxOn() const { return launchFx && launchFxMs >= 0; }
		double launchLen() const { return fxOn() ? launchFxMs : launchMs; }
		LayoutMenu::DrawnBox drawn, drawing;	// (the last frame's box3d, and the one being drawn)
		// E10, the idle policy (burn-in): idleMs after the last input (Menu::input) the theme gets a frame, then frames at
		// fps for its idleFadeMs fade (the hooks "idle" and "idle.progress"), then none; the engine-drawn pages are dimmed
		// to idleDim (top, bottom; 1: never) over the same fade. The screensaver draws at saverFps
		double idleMs = 20000, idleFadeMs = 2000, saverFps = 10;
		float idleDimK[2] = { 1, 1 };
		std::vector<std::pair<std::string, double>> cues;
		bool wrap = false, debug = false;
		int serials = 0;

		// fonts by name: the theme's, then the built-in ones
		std::map<std::string, std::string> fontFiles;
		std::map<std::string, std::shared_ptr<rnds::Font>> fonts;
		std::string defaultFont = "pixel";

		// data
		std::vector<rnds::SysInfo> systems;
		// the AYN Thor's tabs home (the theme's "home": "tabs", on a Thor only): no home view, the systems' tabs over the
		// games (the "tabs" list source); tabSrc: the systems with a tab (games of their own, or Apps and Home: E6), in order
		bool tabs = false;
		std::vector<int> tabSrc;
		int tabOf(int sys) const { for (size_t i = 0; i < tabSrc.size(); i++) if (tabSrc[i] == sys) return (int)i; return -1; }
		std::vector<rnds::GameInfo> games;
		std::string clock, date, day;
		double now = 0, last = 0, start = -1;
		double movedAt = -1e9, enteredAt = -1e9;
		int moveDir = 1;
		float scroll = 0;				// the cursor's eased position
		double launchAt = -1;
		int launchGame = -1;
		size_t cuesDone = 0;
		mutable bool usedTime = false;	// the last frame read "time": it moves by itself
		mutable bool usedSaverStep = false;	// the last frame read "saverTime" with Motion Reduced: it steps (SAVER_STEP_MS)
		static constexpr double SAVER_STEP_MS = 6000;
		double lastFrame = 0;			// (clockNow()'s)
		mutable bool usedIdle = false;	// the last frame read "idle" or "idle.progress"
		double idleDrawn = -1;			// the idle time the last frame was drawn at
		double inputAt = -1;			// the last input (Menu::input; else the first update), update()'s clock
		double nowMono = 0;				// monoMs() at the last update
		bool frozen = false;			// (freezeClock)
		// now on update()'s clock: its last time and the time since (the main loop's is the same monotonic clock)
		double clockNow() const { return frozen ? now : now + (monoMs() - nowMono); }
		double idleFor(double t) const { return inputAt < 0 ? 0 : std::max(0.0, t - inputAt); }
		// 0 until idleMs, then 0..1 through the fade
		double idleProgress(double t) const
		{
			const double i = idleFor(t);
			if (i < idleMs) return 0;
			return idleFadeMs <= 0 || rnds::reducedMotion ? 1 : std::min(1.0, (i - idleMs) / idleFadeMs);
		}
		// the ms from t until the idle's next frame (-1: none before an input): at idleMs, then the fade's frames paced
		// ms apart, the last one at its very end, then none. drawn: the idle time the last frame was drawn at
		int idleWake(double t, double drawn, double paced) const
		{
			const double i = idleFor(t), end = idleMs + (rnds::reducedMotion ? 0 : idleFadeMs);	// (Reduced: a cut)
			if (i < idleMs) return (int)std::ceil(idleMs - i);
			if (drawn >= end) return -1;	// (the fade's end is on the screens)
			if (i >= end) return 0;
			return std::max(0, (int)std::ceil(std::min(paced, end - i)));
		}

		// per element state: eased values and lists' first visible rows
		struct Smoothed { double v = 0, target = 0; bool set = false; double at = 0; };
		std::map<std::string, Smoothed> smoothed;
		bool smoothMoving = false;

		// what a tap can hit (device px), from the last frame
		struct Hit { int screen; float x0, y0, x1, y1; std::string source; int index; std::string action; };
		std::vector<Hit> hits;

		// textures
		struct TextTex { rnds::TexPtr tex; int padX = 0, padY = 0; float w = 0; uint64_t used = 0; size_t bytes = 0; };
		std::map<std::string, TextTex> texts;
		struct ShapeTex { rnds::TexPtr tex; uint64_t used = 0; size_t bytes = 0; };
		std::map<std::string, ShapeTex> shapes;
		// a box's parameters as they are (bytes) -> its key in shapes (made with printf: the key is worked out once
		// for parameters seen before)
		std::unordered_map<std::string, std::string> shapeKeys, textKeys;	// (texts: the same for its lines)
		size_t shapeBytes = 0, imageBytes = 0, textBytes = 0;
		uint64_t useTick = 0;	// the caches' clock: the least recently drawn go first when one is full
		uint64_t frameTick = 0;	// useTick when the last frame began: what was drawn since is on the screens
		size_t made = 0;		// pictures made (the headless "mem" op: how often a scroll made them again)
		// the canvas' area in bytes of 4-byte pixels (one screen's worth, the caches' budgets are counted in these)
		double screenBytes() const { return (double)W * s0 * H * s0 * 4; }
		// a cache over its budget lets go of its least recently drawn entries until it fits, never one drawn in the
		// last frame (those are on the screens: made again at once, they'd be made every frame)
		template <class M> void fitBudget(M& m, size_t& bytes, size_t budget)
		{
			if (bytes <= budget) return;
			std::vector<std::pair<uint64_t, typename M::iterator>> v;
			for (auto it = m.begin(); it != m.end(); ++it) if (it->second.used <= frameTick) v.push_back({ it->second.used, it });
			std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			for (size_t i = 0; i < v.size() && bytes > budget; i++)
			{
				bytes -= std::min(bytes, cacheBytes(v[i].second->second));
				m.erase(v[i].second);
			}
		}
		// a full cache dropped its least recently used quarter, not everything: a theme animating a size made new
		// boxes and texts every frame, and when the cache filled, every one on the screens (full-screen gradients too)
		// was made again in the same frame (~100 ms on a PC, most of a second on the handheld: Noir's stalls)
		template <class M> static void evictOldest(M& m, size_t keep, size_t* bytes = nullptr)
		{
			std::vector<std::pair<uint64_t, typename M::iterator>> v;
			for (auto it = m.begin(); it != m.end(); ++it) v.push_back({ it->second.used, it });
			std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			size_t drop = m.size() > keep ? m.size() - keep : 0;
			for (size_t i = 0; i < drop; i++)
			{
				if (bytes) *bytes -= std::min(*bytes, cacheBytes(v[i].second->second));
				m.erase(v[i].second);
			}
		}
		static size_t cacheBytes(const ShapeTex& t) { return t.bytes; }
		static size_t cacheBytes(const TextTex& t) { return t.bytes; }
		struct ImgTex { rnds::TexPtr tex; float ox = 0, oy = 0, w = 0, h = 0; uint64_t used = 0; size_t bytes = 0; float boxScale = 0; int bw = 0, bh = 0; };	// (bw, bh: the element's size it was made for, device px)	// placed in the box (device px); used: useTick when last drawn; boxScale: a sway pose's px a mm
		static size_t cacheBytes(const ImgTex& t) { return t.bytes; }
		static size_t texBytes(const rnds::TexPtr& t) { return t ? (size_t)t->w * t->h * (t->alpha ? 1 : 4) : 0; }
		std::map<std::string, ImgTex> images;	// by key (src, fit, size ...)
		std::map<std::string, std::string> latest;	// src -> its last key made (drawn scaled while another size is made)
		// what is done to a fitted picture before it is drawn (the image's blur, saturate, mask, rotate, tilt)
		struct Fx
		{
			float blur = 0, sat = 1, rot = 0, pivX = 0.5f, pivY = 0.5f, tilt = 0, persp = 0, m0 = 0, m1 = 1, mAngle = 90;
			int mask = 0;	// 1 radial, 2 linear
			// a "box3d" element's box (box3d.h): "<shape>:<yaw>:<pitch>:<light>:<align>:<valign>", the shape "ready" for a
			// ready-made render drawn as it is; "" a plain picture
			std::string box;
			// (a box's spine: the title printed along it, in this font file)
			std::string boxTitle, boxFont;
			// a "sway" pose of a box (poseYaw: its turn): the box's picture turned another way, at the scale and with the
			// centre of the one box gives (the frames of its slow sway, drawn over each other)
			bool pose = false;
			float poseYaw = 0;
			bool any() const { return blur > 0 || sat != 1 || rot != 0 || tilt != 0 || mask != 0 || !box.empty(); }
			std::string key() const
			{
				if (!any()) return "";
				char b[160];
				snprintf(b, sizeof b, "b%g,s%g,r%g,%g,%g,t%g,%g,m%d,%g,%g,%g", blur, sat, rot, pivX, pivY, tilt, persp, mask, m0, m1, mAngle);
				if (box.empty()) return b;
				std::string k = std::string(b) + ",x" + box + ",T" + boxTitle + ",F" + boxFont;
				if (pose) { snprintf(b, sizeof b, ",p%g", poseYaw); k += b; }
				return k;
			}
		};
		struct Job { std::string key, src, fit, crop; int w, h; float radius; Fx fx; };
		std::map<std::string, std::map<std::string, std::string>> sysData;
		std::set<std::string> sysDataKeys;
		std::string month;
		int monthDay = 0;
		std::deque<Job> jobs;
		std::set<std::string> pending, failed;
		void dropPending(const std::string& k) { auto it = pendingSrc.find(k); if (it != pendingSrc.end()) pendingSrc.erase(it); }
		std::multiset<std::string> pendingSrc;	// the pictures being made, once for each size of one (at most four at a time)
		std::vector<std::pair<std::string, ImgTex>> done;

		void err(const std::string& e)
		{
			if (std::find(m->mErrors.begin(), m->mErrors.end(), e) != m->mErrors.end()) return;
			m->mErrors.push_back(e);
			fprintf(stderr, "banana-ui: theme: %s\n", e.c_str());
		}

		// ---- loading ---------------------------------------------------------------------------------------------
		void flatten(const std::string& prefix, const JVal& v, PropMap& out, const std::string& where)
		{
			switch (v.kind)
			{
			case JVal::OBJ: for (auto& e : v.obj) flatten(prefix + "." + e.first, *e.second, out, where); break;
			case JVal::ARR: for (size_t k = 0; k < v.arr.size(); k++) flatten(prefix + "." + std::to_string(k), *v.arr[k], out, where); break;
			case JVal::STR:
			{
				Prop p = Prop::parse(v.s);
				if (!p.error.empty()) err(where + "." + prefix + ": " + p.error);
				out[prefix] = p;
				break;
			}
			case JVal::NUM: out[prefix] = Prop::number(v.n); break;
			case JVal::BOOL: out[prefix] = Prop::number(v.b ? 1 : 0); break;
			default: break;
			}
		}

		// a component's root with the instance's members over it
		JPtr expand(const JVal& v, int depth, const std::string& where)
		{
			const JVal* use = v.get("use");
			if (!use || !use->isStr()) return nullptr;
			auto it = components.find(use->s);
			if (it == components.end()) { err(where + ": no component \"" + use->s + "\""); return nullptr; }
			if (depth > 16) { err(where + ": components used inside themselves"); return nullptr; }
			auto merged = std::make_shared<JVal>(*it->second);
			for (auto& e : v.obj)
			{
				if (e.first == "use") continue;
				bool found = false;
				for (auto& me : merged->obj)
					if (me.first == e.first)
					{
						found = true;
						if (e.first == "with" && e.second->isObj() && me.second->isObj())
						{
							// the instance's values, then the component's own that it didn't give (worked out from them)
							auto w = std::make_shared<JVal>(*e.second);
							for (auto& ce : me.second->obj) if (!e.second->get(ce.first)) w->obj.push_back(ce);
							me.second = w;
						}
						else me.second = e.second;
					}
				if (!found) merged->obj.push_back(e);
			}
			// the component may itself be another one's instance
			const JVal* inner = it->second->get("use");
			if (inner && inner->isStr())
			{
				auto again = std::make_shared<JVal>(*merged);
				for (auto& me : again->obj) if (me.first == "use") me.second = std::make_shared<JVal>(*inner);
				JPtr r = expand(*again, depth + 1, where);
				if (r) return r;
			}
			auto& o = merged->obj;
			o.erase(std::remove_if(o.begin(), o.end(), [](const std::pair<std::string, JPtr>& e) { return e.first == "use"; }), o.end());
			return merged;
		}

		NodePtr compile(const JVal& v0, const std::string& where, int depth = 0)
		{
			if (depth > 48) { err(where + ": nested too deep"); return nullptr; }
			JPtr hold;
			const JVal* vp = &v0;
			if (v0.isObj() && v0.get("use")) { hold = expand(v0, depth, where); if (!hold) return nullptr; vp = hold.get(); }
			const JVal& v = *vp;
			if (v.isArr())	// a list of elements: a group of them
			{
				auto g = std::make_shared<Node>();
				g->type = "group";
				g->serial = ++serials;
				for (size_t k = 0; k < v.arr.size(); k++)
					if (NodePtr c = compile(*v.arr[k], where + "[" + std::to_string(k) + "]", depth + 1)) g->children.push_back(c);
				g->index();
				return g;
			}
			if (!v.isObj()) { err(where + ": an element is an object"); return nullptr; }
			auto n = std::make_shared<Node>();
			n->serial = ++serials;
			n->type = v.str("type", v.get("children") ? "group" : v.get("text") ? "text" : v.get("src") ? "image" : v.get("source") ? "list" : "rect");
			static const std::set<std::string> types = { "rect", "text", "image", "group", "list", "video", "box3d" };
			if (!types.count(n->type)) { err(where + ": unknown type \"" + n->type + "\""); return nullptr; }
			std::string here = where + (v.get("id") ? "#" + v.str("id") : "") + "(" + n->type + ")";
			for (auto& e : v.obj)
			{
				const std::string& k = e.first;
				if (k == "type" || k == "id" || k == "comment" || k == "//") continue;
				if (k == "children")
				{
					const JVal& c = *e.second;
					if (c.isArr()) { for (size_t i = 0; i < c.arr.size(); i++) if (NodePtr ch = compile(*c.arr[i], here + "[" + std::to_string(i) + "]", depth + 1)) n->children.push_back(ch); }
					else if (NodePtr ch = compile(c, here + ".children", depth + 1)) n->children.push_back(ch);
					continue;
				}
				if (k == "item") { n->item = compile(*e.second, here + ".item", depth + 1); continue; }
				if (k == "states")
				{
					if (!e.second->isArr()) { err(here + ".states: a list of { \"when\": ..., properties }"); continue; }
					for (auto& st : e.second->arr)
					{
						if (!st->isObj()) continue;
						Node::State S;
						S.when = Prop::parse(st->str("when", "0"));
						for (auto& se : st->obj) if (se.first != "when") flatten(se.first, *se.second, S.props, here + ".states");
						n->states.push_back(S);
					}
					continue;
				}
				if (k == "with" || k == "props")
				{
					if (!e.second->isObj()) continue;
					for (auto& pe : e.second->obj)
					{
						PropMap one;
						flatten(pe.first, *pe.second, one, here + ".with");
						for (auto& o : one) n->with.emplace_back(o.first, o.second);
					}
					continue;
				}
				if (k == "smooth")
				{
					if (e.second->isObj()) for (auto& se : e.second->obj) n->smooth[se.first] = se.second->isNum() ? se.second->n : 150;
					else if (e.second->isNum()) for (const char* p : { "x", "y", "w", "h", "opacity", "scale" }) n->smooth[p] = e.second->n;
					continue;
				}
				flatten(k, *e.second, n->props, here);
			}
			n->index();
			return n;
		}

		std::vector<NodePtr> compileScreen(const JVal* v, const std::string& where)
		{
			std::vector<NodePtr> r;
			if (!v) return r;
			if (v->isArr()) { for (size_t k = 0; k < v->arr.size(); k++) if (NodePtr n = compile(*v->arr[k], where + "[" + std::to_string(k) + "]")) r.push_back(n); }
			else if (NodePtr n = compile(*v, where)) r.push_back(n);
			return r;
		}

		std::string file(const std::string& name) const
		{
			if (name.empty() || name[0] == '/') return name;
			// (a theme that extends another: its own folder first, then that one's)
			for (size_t k = 0; k + 1 < dirs.size(); k++) if (access((dirs[k] + "/" + name).c_str(), F_OK) == 0) return dirs[k] + "/" + name;
			return (dirs.empty() ? dir : dirs.back()) + "/" + name;
		}

		void load(const std::string& pixelFonts, const std::string& interFonts)
		{
			// Creato Display behind the names the themes have always used (fonts.h), "creato-*" for each weight, and
			// "logo" for the BANANAOS wordmark (pixelFonts: rnds/fonts, where Creato is)
			(void)interFonts;
			const std::string cr = pixelFonts + "/";
			fontFiles["pixel"] = fontFiles["inter"] = fontFiles["creato"] = cr + fonts::REGULAR;
			fontFiles["pixel-medium"] = fontFiles["inter-medium"] = fontFiles["creato-medium"] = cr + fonts::MEDIUM;
			fontFiles["inter-semibold"] = fontFiles["creato-bold"] = cr + fonts::BOLD;
			fontFiles["inter-bold"] = fontFiles["creato-extrabold"] = cr + fonts::EXTRABOLD;
			fontFiles["creato-light"] = cr + fonts::LIGHT;
			fontFiles["creato-black"] = cr + fonts::BLACK;
			fontFiles["logo"] = cr + fonts::LOGO;
			std::string why;
			doc = readThemeDoc(path, &why, &dirs);
			if (!doc) { err(why); return; }
			if (const JVal* f = doc->get("fonts"))
				for (auto& e : f->obj) if (e.second->isStr()) fontFiles[e.first] = file(e.second->s);
			if (fontFiles.count("regular")) defaultFont = "regular";
			defaultFont = doc->str("font", defaultFont);
			if (const JVal* c = doc->get("components")) for (auto& e : c->obj) components[e.first] = e.second;
			if (const JVal* vv = doc->get("vars"))
				for (auto& e : vv->obj)
				{
					PropMap one;
					flatten(e.first, *e.second, one, "vars");
					for (auto& o : one) vars.emplace_back(o.first, o.second);
				}
			// the accent and the palette are the Settings screen's (theme.cpp): their colours are hooks here too
			// "home": "tabs": the AYN Thor's home of system tabs over the games; only on a Thor (its board), every other
			// handheld keeps the theme's home view whatever the theme says
			if (doc->str("home") == "tabs")
			{
				std::string board;
				if (const char* e = getenv("BANANA_BOARD")) board = e;
				else if (FILE* bf = fopen("/etc/banana/board", "r")) { char b[32] = ""; if (fgets(b, sizeof b, bf)) board = b; fclose(bf); }
				while (!board.empty() && (board.back() == '\n' || board.back() == ' ')) board.pop_back();
				tabs = board == "thor";
			}
			if (const JVal* b = doc->get("behavior"))
			{
				launchMs = b->num("launchMs", launchMs);
				launchFxMs = b->num("launchFxMs", launchFxMs);
				settleMs = b->num("settleMs", settleMs);
				scrollMs = b->num("scrollMs", scrollMs);
				fps = std::max(1.0, std::min(60.0, b->num("fps", fps)));
				idleMs = std::max(0.0, b->num("idleMs", idleMs));
				idleFadeMs = std::max(0.0, b->num("idleFadeMs", idleFadeMs));
				saverFps = std::max(1.0, std::min(60.0, b->num("saverFps", saverFps)));
				// idleDim: one brightness for both screens, or [top, bottom]
				if (const JVal* k = b->get("idleDim"))
				{
					if (k->isNum()) idleDimK[0] = idleDimK[1] = (float)k->n;
					else if (k->isArr()) for (size_t j = 0; j < 2 && j < k->arr.size(); j++) if (k->arr[j]->isNum()) idleDimK[j] = (float)k->arr[j]->n;
					for (float& v : idleDimK) v = std::max(0.0f, std::min(1.0f, v));
				}
				wrap = b->flag("wrap", wrap);
				extraHints = b->flag("extraHints", extraHints);
				if (const JVal* c = b->get("cues")) for (auto& e : c->obj) if (e.second->isNum()) cues.emplace_back(e.first, e.second->n);
				std::sort(cues.begin(), cues.end(), [](const std::pair<std::string, double>& a, const std::pair<std::string, double>& b) { return a.second < b.second; });
			}
			else cues.emplace_back("insert", 560);
			// the theme's own words for systems, by id: sys.<key> and item.<key>
			bool builtinSaid = false;
			if (const JVal* sd = doc->get("systems"))
				for (auto& e : sd->obj)
					if (e.second->isObj())
						for (auto& kv : e.second->obj)
						{
							// (a name the menu itself gives, sys.year above all - the cards' table, systems.cfg's year= - is the
							// menu's: the theme's own is not read, said once, not dropped unseen)
							if (sysFieldIndex(kv.first) >= 0) { if (!std::exchange(builtinSaid, true)) err("systems." + e.first + "." + kv.first + ": not read (sys." + kv.first + " is the menu's" + (kv.first == "year" ? ": the systems' cards' years, systems.cfg)" : ")")); continue; }
							sysData[e.first][kv.first] = kv.second->isStr() ? kv.second->s : kv.second->isNum() ? std::to_string((long)kv.second->n) : std::string(); sysDataKeys.insert(kv.first);
						}
			debug = doc->flag("debug");
			screenStage = doc->str("stage", "canvas") == "screen";
			const JVal* sc = doc->get("screens");
			for (auto& e : sc->obj)
			{
				if (!e.second->isObj()) { err("screens." + e.first + ": { \"top\": ..., \"bottom\": ... }"); continue; }
				for (const char* side : { "top", "bottom" })
					screens[e.first + "." + side] = compileScreen(e.second->get(side), "screens." + e.first + "." + side);
			}
			// the buttons: Carts' by default
			input["home"] = { { "left", "prev" }, { "up", "prev" }, { "l", "prev" }, { "right", "next" }, { "down", "next" }, { "r", "next" },
				{ "a", "open" }, { "x", "resume" }, { "y", "fav" } };
			input["library"] = { { "left", "prev" }, { "right", "next" }, { "up", "prev:10" }, { "down", "next:10" }, { "l", "prevSystem" },
				{ "r", "nextSystem" }, { "a", "open" }, { "b", "back" }, { "y", "fav" } };
			if (const JVal* in = doc->get("input"))
				for (auto& v : in->obj)
					if (v.second->isObj()) for (auto& b : v.second->obj) input[v.first][b.first] = b.second->isStr() ? b.second->s : "none";
			hintSets["home"] = { { "A", "Open" }, { "Y", "Favorite" } };
			hintSets["library"] = { { "A", "Play" }, { "B", "Back" }, { "Y", "Favorite" } };
			if (const JVal* h = doc->get("hints"))
				for (auto& v : h->obj)
				{
					if (!v.second->isArr()) continue;
					auto& set = hintSets[v.first];
					set.clear();
					for (auto& p : v.second->arr)
					{
						if (p->isArr() && p->arr.size() >= 2) set.emplace_back(p->arr[0]->s, p->arr[1]->s);
						else if (p->isObj()) set.emplace_back(p->str("key"), p->str("label"));
					}
				}
		}

		// ---- the data --------------------------------------------------------------------------------------------
		void rebuild()
		{
			systems.clear();
			games.clear();
			int n = m->src->systemCount();
			for (int i = 0; i < n; i++) systems.push_back(m->src->system(i));
			m->mSys = std::min(std::max(0, m->mSys), std::max(0, n - 1));
			tabSrc.clear();
			if (tabs)
				for (int i = 0; i < n; i++)
					if (!systems[i].inApps && (systems[i].games > 0 || systems[i].id == "apps" || systems[i].id == "home")) tabSrc.push_back(i);
			if (m->mView != rnds::UI::HOME)
			{
				int g = m->src->gameCount();
				for (int i = 0; i < g; i++) games.push_back(m->src->game(i));
				m->mGame = std::min(std::max(0, m->mGame), std::max(0, g - 1));
			}
		}
		int count() const { return m->mView == rnds::UI::HOME ? (int)systems.size() : (int)games.size(); }
		int cursor() const { return m->mView == rnds::UI::HOME ? m->mSys : m->mGame; }
		// (E8) the columns of the list the cursor is on, as last drawn, per view (0 home, 1 library): the "row-" / "row+"
		// step. A grid's "columns", 1 for any other list; frameCols is the frame's while it is drawn (0: none drawn)
		int listCols[2] = { 0, 0 }, frameCols = 0;
		int rowCols() const { return std::max(1, listCols[m->mView == rnds::UI::HOME ? 0 : 1]); }
		// how many items a button's action moves the cursor along a list ("next:4" 4, "row+" a row, "row+:3" three):
		// what a drag a row's height takes (0: not a move down a list)
		int stepOf(const std::string& act) const
		{
			const size_t colon = act.find(':');
			const std::string a = act.substr(0, colon);
			const int k = colon == std::string::npos ? 1 : std::max(1, atoi(act.c_str() + colon + 1));
			return a == "next" ? k : a == "row+" ? k * rowCols() : 0;
		}
		std::string viewName() const { return m->mView == rnds::UI::HOME ? "home" : m->mView == rnds::UI::LIBRARY ? "library" : "launch"; }

		bool sysField(const rnds::SysInfo& si, int index, const std::string& f, EV& out) const
		{
			const int fId = sysFieldIndex(f);	// (the name looked up once, not compared with each)
			if (fId == SYSF("id")) out = EV(si.id);
			else if (fId == SYSF("name")) out = EV(si.name);
			else if (fId == SYSF("maker")) out = EV(si.maker);
			else if (fId == SYSF("color") || fId == SYSF("accent")) out = EV(hex(si.accent));
			else if (fId == SYSF("icon")) out = EV(si.icon);
			else if (fId == SYSF("games")) out = EV((double)si.games);
			else if (fId == SYSF("played")) out = EV((double)si.played);
			else if (fId == SYSF("time")) out = EV(si.time);
			else if (fId == SYSF("fav")) out = EV(si.fav ? 1.0 : 0.0);
			else if (fId == SYSF("app")) out = EV(si.app ? 1.0 : 0.0);
			else if (fId == SYSF("hasResume")) out = EV(si.hasResume ? 1.0 : 0.0);
			else if (fId == SYSF("resumeTitle")) out = EV(si.resumeTitle);
			else if (fId == SYSF("resumeEyebrow")) out = EV(si.resumeEyebrow);
			else if (fId == SYSF("resumeBox")) out = EV(si.resumeBox);
			else if (fId == SYSF("resumeCart")) out = EV(si.resumeCart);
			else if (fId == SYSF("resumeLabel")) out = EV(si.resumeLabel);
			else if (fId == SYSF("resumeArt")) out = EV(!si.resumeBox.empty() ? si.resumeBox : !si.resumeLabel.empty() ? si.resumeLabel : si.resumeCart);
			else if (fId == SYSF("index")) out = EV((double)index);
			else if (fId == SYSF("resumeWhen")) out = EV(si.resumeWhen);
			else if (fId == SYSF("recent1Art")) out = EV(si.recentArt[0]);
			else if (fId == SYSF("recent2Art")) out = EV(si.recentArt[1]);
			else if (fId == SYSF("kind")) out = EV(std::string(si.app ? "app" : "system"));	// (E6)
			// (the menu's one table of systems' years, the cards': systems.cfg's year=, "" for a system with none. A
			// theme's own "year" in its "systems" is not read: the owner, 2026-12-01)
			else if (fId == SYSF("year")) out = EV(si.year);
			else if (sysDataKeys.count(f))
			{
				// the theme's own words for a system ("systems": { "nds": { "short": "DS" } }): "" for one it doesn't name
				auto it = sysData.find(si.id);
				std::string v;
				if (it != sysData.end()) { auto e = it->second.find(f); if (e != it->second.end()) v = e->second; }
				out = EV(v);
			}
			else return false;
			return true;
		}
		// a picture's width / height from its file's header (PNG's IHDR, JPEG's first SOF), remembered per path; 0 when
		// it can't be read (the theme keeps its own shape then)
		static double imageAspect(const std::string& path)
		{
			static std::unordered_map<std::string, double> known;
			static std::mutex lock;
			if (path.empty() || path.compare(0, 8, "romicon:") == 0) return 0;
			std::lock_guard<std::mutex> hold(lock);
			auto it = known.find(path);
			if (it != known.end()) return it->second;
			double a = 0;
			if (FILE* f = fopen(path.c_str(), "rb")) {
				unsigned char h[32];
				size_t n = fread(h, 1, sizeof h, f);
				if (n >= 24 && h[0] == 0x89 && h[1] == 'P' && h[2] == 'N' && h[3] == 'G') {
					unsigned w = (unsigned)h[16] << 24 | h[17] << 16 | h[18] << 8 | h[19], ht = (unsigned)h[20] << 24 | h[21] << 16 | h[22] << 8 | h[23];
					if (w && ht) a = (double)w / ht;
				} else if (n >= 4 && h[0] == 0xFF && h[1] == 0xD8) {
					fseek(f, 2, SEEK_SET);
					for (int guard = 0; guard < 64; guard++) {
						int c = fgetc(f);
						if (c != 0xFF) break;
						int m = fgetc(f);
						while (m == 0xFF) m = fgetc(f);
						unsigned char l[2];
						if (m == EOF || fread(l, 1, 2, f) != 2) break;
						int len = l[0] << 8 | l[1];
						if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
							unsigned char sof[5];
							if (fread(sof, 1, 5, f) == 5) { int ht = sof[1] << 8 | sof[2], w = sof[3] << 8 | sof[4]; if (w && ht) a = (double)w / ht; }
							break;
						}
						if (len < 2 || fseek(f, len - 2, SEEK_CUR) != 0) break;
					}
				}
				fclose(f);
			}
			if (known.size() > 4096) known.clear();
			known[path] = a;
			return a;
		}
		// the system a game belongs to (its own in a mixed list: Recently played, a search)
		std::string gameSystemId(int index) const
		{
			Library* lib = dynamic_cast<Library*>(m->src);
			if (lib && index >= 0 && index < m->src->gameCount()) return lib->systemOf(index).id;
			return m->mSys < (int)systems.size() ? systems[m->mSys].id : std::string();
		}
		bool gameField(const rnds::GameInfo& g, int index, const std::string& f, EV& out) const
		{
			const int fId = gameFieldIndex(f);	// (the name looked up once, not compared with each)
			if (fId == GAMEF("title")) out = EV(g.title);
			else if (fId == GAMEF("sub")) out = EV(g.sub);
			else if (fId == GAMEF("plays")) out = EV(g.plays);
			else if (fId == GAMEF("last")) out = EV(g.last);
			else if (fId == GAMEF("time")) out = EV(g.time);
			else if (fId == GAMEF("box")) out = EV(g.box);
			else if (fId == GAMEF("cart")) out = EV(g.cart);
			else if (fId == GAMEF("label")) out = EV(g.label);
			else if (fId == GAMEF("art")) out = EV(!g.box.empty() ? g.box : !g.label.empty() ? g.label : g.cart);
			else if (fId == GAMEF("artAspect")) out = EV(imageAspect(!g.box.empty() ? g.box : !g.label.empty() ? g.label : g.cart));
			// (its system's box's front, width / height: the same for every game of a system; 0 no box known)
			else if (fId == GAMEF("boxAspect")) out = EV((double)boxFrontAspect(gameSystemId(index)));
			else if (fId == GAMEF("raState") || fId == GAMEF("raEarned") || fId == GAMEF("raTotal") || fId == GAMEF("raPoints") ||
					 fId == GAMEF("raPointsEarned") || fId == GAMEF("raBadges"))
			{
				// RetroAchievements (ra_browse.h): "" (no account / not asked), "working", "none", "ok"
				const RaGame r = ra::lookup(g.path, gameSystemId(index));
				if (r.state == RaGame::WORKING) raWorking = true;
				if (fId == GAMEF("raState")) out = EV(std::string(r.state == RaGame::OK ? "ok" : r.state == RaGame::NO_SET ? "none" : r.state == RaGame::WORKING ? "working" : ""));
				else if (fId == GAMEF("raEarned")) out = EV((double)r.earned);
				else if (fId == GAMEF("raTotal")) out = EV((double)r.total);
				else if (fId == GAMEF("raPoints")) out = EV((double)r.points);
				else if (fId == GAMEF("raPointsEarned")) out = EV((double)r.pointsEarned);
				else out = EV((double)r.badges.size());
			}
			else if (f.compare(0, 7, "raBadge") == 0 && f.size() > 7)
			{
				// raBadge1..: a badge's picture; raBadge1Earned..: 1 when it's unlocked; raBadge1Title..
				size_t n = 7;
				int idx = 0;
				while (n < f.size() && isdigit((unsigned char)f[n])) idx = idx * 10 + (f[n++] - '0');
				const RaGame r = ra::lookup(g.path, gameSystemId(index));
				std::string rest = f.substr(n);
				bool have = idx >= 1 && idx <= (int)r.badges.size();
				if (rest == "Earned") out = EV(have && r.badges[idx - 1].earned ? 1.0 : 0.0);
				else if (rest == "Title") out = EV(have ? r.badges[idx - 1].title : std::string());
				else out = EV(have ? r.badges[idx - 1].path : std::string());
			}
			else if (fId == GAMEF("box3d")) out = EV(g.box3d);
			else if (fId == GAMEF("boxShape"))
			{
				// the case a box3d element would build for it ("" none: the theme's 2D cover; "ready" a ready-made render)
				const std::string& art = !g.box.empty() ? g.box : !g.label.empty() ? g.label : g.cart;
				out = EV(!g.box3d.empty() ? std::string("ready") : art.empty() ? std::string() : boxShapeFor(gameSystemId(index), (float)imageAspect(art), boxRegionOf(g.path)));
			}
			else if (fId == GAMEF("region")) out = EV(boxRegionOf(g.path));	// (its file name's: "na", "eu", "jp" or "")
			else if (fId == GAMEF("video")) out = EV(g.video);
			else if (fId == GAMEF("shot")) out = EV(g.shot);
			// (E16) the scraped description (plain text, one line, at most 400 characters) and the game's logo; both
			// read at the scan and kept with the game, so a move costs no lookup
			else if (fId == GAMEF("desc")) out = EV(g.desc);
			else if (fId == GAMEF("logo")) out = EV(g.logo);
			else if (fId == GAMEF("logoAspect")) out = EV(imageAspect(g.logo));
			// (E6) what the entry is ("game", "app": no game stats, "system": a tile that opens a shelf) and its row in the
			// tabs home's Home ("continue", "recent", "favorites"; "" elsewhere)
			else if (fId == GAMEF("kind")) out = EV(g.kind.empty() ? std::string("game") : g.kind);
			else if (fId == GAMEF("group")) out = EV(g.group);
			else if (fId == GAMEF("rom")) out = EV(g.rom);
			else if (fId == GAMEF("romIcon")) out = EV(g.rom.empty() ? std::string() : "romicon:" + g.rom);
			else if (fId == GAMEF("icon")) out = EV(g.icon);
			else if (fId == GAMEF("achA") || fId == GAMEF("achievements")) out = EV((double)g.achA);
			else if (fId == GAMEF("achB") || fId == GAMEF("achievementsTotal")) out = EV((double)g.achB);
			else if (fId == GAMEF("achLabel")) out = EV(g.achLabel);
			else if (fId == GAMEF("achProgress")) out = EV(g.achB > 0 ? (double)g.achA / g.achB : 0.0);
			else if (fId == GAMEF("fav")) out = EV(g.fav ? 1.0 : 0.0);
			else if (fId == GAMEF("dlProgress")) out = EV(dlProgress(g.path));
			else if (fId == GAMEF("index")) out = EV((double)index);
			else if (fId == GAMEF("system") || fId == GAMEF("systemName") || fId == GAMEF("systemId"))
			{
				Library* lib = dynamic_cast<Library*>(m->src);
				if (lib && index >= 0 && index < m->src->gameCount()) out = EV(fId == GAMEF("systemName") ? lib->systemOf(index).name : lib->systemOf(index).id);
				else out = EV(m->mSys < (int)systems.size() ? (fId == GAMEF("systemName") ? systems[m->mSys].name : systems[m->mSys].id) : std::string());
			}
			else return false;
			return true;
		}

		// the menu's hooks: everything a theme's expressions can read
		bool hook(const std::string& n, EV& out) const
		{
			const int nId = hookIndex(n);	// (the name looked up once, not compared with each)
			auto pre = [&](const char* p, std::string& rest) { size_t l = strlen(p); if (n.compare(0, l, p) != 0) return false; rest = n.substr(l); return true; };
			std::string rest;
			if (nId == HOOK("time")) { usedTime = true; out = EV(now - start); return true; }
			if (nId == HOOK("view")) { out = EV(viewName()); return true; }
			// (Motion Reduced: the screensaver's time in steps of SAVER_STEP_MS, so what it draws moves in cuts, a frame a step)
			if (nId == HOOK("saverTime") && rnds::reducedMotion) { usedSaverStep = saver; out = EV(saver ? std::floor((now - saverAt) / SAVER_STEP_MS) * SAVER_STEP_MS : 0.0); return true; }
			if (nId == HOOK("saverTime")) { usedTime = true; out = EV(saver ? now - saverAt : 0.0); return true; }
			if (nId == HOOK("textScale")) { out = EV((double)rnds::textScale); return true; }	// (Settings > Text size: 1, or 1.15 at Large)
			// E10: ms since the last input of any kind, and 0..1 through the idle fade (0 before behavior.idleMs)
			if (nId == HOOK("idle")) { usedIdle = true; out = EV(idleFor(now)); return true; }
			if (nId == HOOK("idle.progress")) { usedIdle = true; out = EV(idleProgress(now)); return true; }
			if (nId == HOOK("videoShowing")) { out = EV(videoShowing ? 1.0 : 0.0); return true; }
			if (nId == HOOK("videoAge"))
			{
				// (time-driven only while a theme can still be fading on it: after 1.5 s the frames are the video's own,
				// 30 a second. Always on, the menu drew 60 a second for as long as a video played: a whole core)
				const double age = videoShowing ? now - videoShownAt : 0.0;
				if (videoShowing && age < 1500) usedTime = true;	// (not showing: the video's own wake starts it)
				out = EV(std::min(age, 1500.0));
				return true;
			}
			if (nId == HOOK("wall.top")) { out = EV(wallpaperPath[0]); return true; }	// (your own picture behind the top screen, screens.h)
			if (nId == HOOK("wall.bottom")) { out = EV(wallpaperPath[1]); return true; }
			if (nId == HOOK("W")) { out = EV((double)scrW); return true; }
			if (nId == HOOK("H")) { out = EV((double)scrH); return true; }
			if (nId == HOOK("screenX")) { out = EV((double)scrArea[0]); return true; }
			if (nId == HOOK("screenY")) { out = EV((double)scrArea[1]); return true; }
			if (nId == HOOK("screenW")) { out = EV((double)scrArea[2]); return true; }
			if (nId == HOOK("screenH")) { out = EV((double)scrArea[3]); return true; }
			if (nId == HOOK("day")) { out = EV(day); return true; }
			if (nId == HOOK("month")) { out = EV(month); return true; }
			if (nId == HOOK("monthDay")) { out = EV((double)monthDay); return true; }
			if (nId == HOOK("clock")) { out = EV(clock); return true; }
			if (nId == HOOK("date")) { out = EV(date); return true; }
			if (nId == HOOK("battery"))
			{
				float b = m->src->battery();
				out = EV(b < 0 ? -1.0 : std::round(b * 100));
				return true;
			}
			if (nId == HOOK("charging")) { Library* lib = dynamic_cast<Library*>(m->src); out = EV(lib && lib->power().charging ? 1.0 : 0.0); return true; }
			if (nId == HOOK("batteryMode")) { out = EV(m->src->batteryMode()); return true; }
			if (nId == HOOK("online")) { out = EV(m->src->online() ? 1.0 : 0.0); return true; }
			if (nId == HOOK("motion")) { out = EV(m->src->topMotion() ? 1.0 : 0.0); return true; }
			if (nId == HOOK("brand")) { out = EV(rnds::brandNote); return true; }
			if (nId == HOOK("paused")) { out = EV(rnds::pausedGame); return true; }
			if (nId == HOOK("friends")) { out = EV((double)rnds::friendsOnline); return true; }
			if (nId == HOOK("accent") || nId == HOOK("accent.base")) { out = EV(hex(rnds::accent.base)); return true; }
			if (nId == HOOK("accent.light")) { out = EV(hex(rnds::accent.light)); return true; }
			if (nId == HOOK("accent.dark")) { out = EV(hex(rnds::accent.dark)); return true; }
			if (nId == HOOK("accent.band")) { out = EV(hex(rnds::accent.band)); return true; }
			if (nId == HOOK("accent.low")) { out = EV(hex(rnds::accent.low)); return true; }
			// text on the accent: dark or light by contrast (Settings > Text on accent), and a second line in its hue
			if (nId == HOOK("accent.ink")) { out = EV(hex(rnds::accentInk && !rnds::accentTextMode ? rnds::accentInk & 0xffffff : rnds::inkOn(rnds::accent.base))); return true; }
			if (nId == HOOK("accent.inkSub")) { out = EV(hex(rnds::subInkOn(rnds::accent.base))); return true; }
			if (pre("palette.", rest)) { rnds::Color c; if (rnds::themeColor(rest.c_str(), c)) { out = EV(hex(c)); return true; } out = EV(""); return true; }
			if (nId == HOOK("cursor")) { out = EV((double)cursor()); return true; }
			if (nId == HOOK("tabs")) { out = EV(tabs ? 1.0 : 0.0); return true; }	// (the Thor's tabs home is on)
			if (nId == HOOK("scroll")) { out = EV((double)scroll); return true; }
			if (nId == HOOK("count")) { out = EV((double)count()); return true; }
			if (nId == HOOK("moved")) { out = EV(now - movedAt); return true; }
			if (nId == HOOK("entered")) { out = EV(now - enteredAt); return true; }
			if (nId == HOOK("dir")) { out = EV((double)moveDir); return true; }
			if (nId == HOOK("systems.count") || nId == HOOK("systemCount")) { out = EV((double)systems.size()); return true; }
			if (nId == HOOK("games.count") || nId == HOOK("gameCount")) { out = EV((double)games.size()); return true; }
			if (nId == HOOK("launch.t")) { out = EV(launchAt < 0 ? 0.0 : now - launchAt); return true; }
			if (nId == HOOK("launch.progress")) { out = EV(launchAt < 0 ? 0.0 : rnds::reducedMotion ? 1.0 : std::min(1.0, (now - launchAt) / std::max(1.0, launchLen()))); return true; }
			if (nId == HOOK("launchFx")) { out = EV(fxOn() ? 1.0 : 0.0); return true; }
			if (nId == HOOK("empty")) { out = EV(m->mView != rnds::UI::HOME && games.empty() ? 1.0 : 0.0); return true; }
			if (nId == HOOK("empty.title")) { out = EV(m->src->emptyTitle()); return true; }
			if (nId == HOOK("empty.hint")) { out = EV(m->src->emptyHint()); return true; }
			if (pre("sys.", rest)) { if (m->mSys < (int)systems.size()) { if (sysField(systems[m->mSys], m->mSys, rest, out)) return true; } out = EV(""); return true; }
			if (pre("game.", rest))
			{
				if (m->mView != rnds::UI::HOME && m->mGame < (int)games.size() && gameField(games[m->mGame], m->mGame, rest, out)) return true;
				out = EV("");
				return true;
			}
			return false;
		}

		// ---- evaluation ------------------------------------------------------------------------------------------
		struct Ctx
		{
			const Node* n;
			const Scope* sc;
			std::vector<const Node::State*> on;	// the states that hold, the last first
			const std::string* key;	// the element's identity (its node and list indices): its eased values (held by the caller)
		};
		static const std::string& noKey() { static const std::string k; return k; }
		Ctx ctx(const Node* n, const Scope* sc, const std::string& key) const
		{
			Ctx c{ n, sc, {}, &key };
			for (auto it = n->states.rbegin(); it != n->states.rend(); ++it) if (it->when.eval(*sc).truthy()) c.on.push_back(&*it);
			return c;
		}
		const Prop* find(const Ctx& c, const Key& k) const
		{
			for (auto* st : c.on) if (const Prop* p = st->idx.get(k.id)) return p;
			return c.n->idx.get(k.id);
		}
		bool has(const Ctx& c, const Key& k) const { return find(c, k) != nullptr; }
		EV val(const Ctx& c, const Key& k, const EV& def = EV("")) const
		{
			const Prop* p = find(c, k);
			return p ? p->eval(*c.sc) : def;
		}
		std::string str(const Ctx& c, const Key& k, const std::string& def = "") const
		{
			const Prop* p = find(c, k);
			if (!p) return def;
			return p->kind == Prop::LITERAL ? p->lit.str() : p->eval(*c.sc).str();
		}
		// a theme's number as an int or a float in a range, NaN as lo: the casts of 1e88 and the sums with it are undefined,
		// and a text 1e6 px high asked for terabytes
		static int intIn(double v, int lo, int hi) { return v >= hi ? hi : v > lo ? (int)v : lo; }
		static float floatIn(double v, float lo, float hi) { return v >= hi ? hi : v > lo ? (float)v : lo; }
		// a size on the screen in device px (at most a screen's area is ever drawn: shape() and drawImage refuse more)
		static int pxOf(double v) { return intIn(std::round(v), -(1 << 20), 1 << 20); }
		// a length: a number, or "50%" of the parent's (rel)
		double num(const Ctx& c, const Key& k, double def, double rel = 0)
		{
			const Prop* p = find(c, k);
			if (!p) return smoothOf(c, k, def);
			// (a value written as it is: read in place, not copied)
			EV ev;
			const EV& v = p->kind == Prop::LITERAL ? p->lit : (ev = p->eval(*c.sc));
			double r = def;
			if (v.isStr)
			{
				const std::string& t = v.s;
				if (!t.empty() && t.back() == '%') r = atof(t.c_str()) / 100 * rel;
				else if (!t.empty()) r = v.num();
			}
			else r = v.n;
			return smoothOf(c, k, r);
		}
		double smoothOf(const Ctx& c, const Key& k, double target)
		{
			auto sm = c.n->smooth.find(k.name);
			if (sm == c.n->smooth.end() || sm->second <= 0) return target;
			Smoothed& st = smoothed[*c.key + "." + std::string(k.name)];
			if (!st.set || rnds::reducedMotion) { st.set = true; st.v = target; st.target = target; st.at = now; return target; }	// (Motion Reduced: there at once)
			st.target = target;
			double dt = std::max(0.0, now - st.at);
			st.at = now;
			st.v += (target - st.v) * (1 - std::exp(-dt / sm->second));
			if (std::fabs(target - st.v) < 0.05) st.v = target;
			else smoothMoving = true;
			return st.v;
		}
		bool color(const Ctx& c, const Key& k, uint32_t& out) const
		{
			const Prop* p = find(c, k);
			if (!p) return false;
			if (p->kind == Prop::LITERAL)
			{
				// a colour written as it is: read once
				if (!p->lit.isStr) { out = 0xff000000 | (uint32_t)p->lit.n; return true; }
				if (p->litColor < 0) p->litColor = parseColorText(p->lit.s, p->litColorV) ? 1 : 0;
				if (p->litColor) out = p->litColorV;
				return p->litColor == 1;
			}
			EV v = p->eval(*c.sc);
			if (!v.isStr) { out = 0xff000000 | (uint32_t)v.n; return true; }
			return parseColorText(v.s, out);
		}
		bool flag(const Ctx& c, const Key& k, bool def = false) const { const Prop* p = find(c, k); return p ? (p->kind == Prop::LITERAL ? p->lit.truthy() : p->eval(*c.sc).truthy()) : def; }

		// ---- drawing ---------------------------------------------------------------------------------------------
		struct Frame { float x, y, k; float opacity; int screen; };	// the parent's origin (layout px), scale, opacity

		std::shared_ptr<rnds::Font> font(const std::string& name)
		{
			auto it = fonts.find(name);
			if (it != fonts.end()) return it->second;
			auto f = fontFiles.find(name);
			std::shared_ptr<rnds::Font> r;
			if (f != fontFiles.end()) r = rnds::Font::load(f->second);
			if (!r && name != defaultFont) { err("font \"" + name + "\" can't be loaded (" + (f != fontFiles.end() ? f->second : "not in fonts") + ")"); r = font(defaultFont); }
			if (!r && name != "pixel") r = font("pixel");
			fonts[name] = r;
			return r;
		}

		static bool readsTitle(const std::string& n) { return n == "game.title" || n == "item.title" || n == "sys.resumeTitle" || n == "item.resumeTitle" || n == "game.desc" || n == "item.desc"; }
		// text's own size (layout px): the widest line and the lines' height
		struct TextLayout { std::vector<rnds::TextLine> lines; float w = 0, h = 0, lineH = 0, asc = 0; rnds::TextStyle st; };
		TextLayout layoutText(const Ctx& c, float k, float boxW)
		{
			TextLayout L;
			// a text with a game's title in it is drawn as it is (not through the menu's language, whose "Keep %s" turned
			// the game Keep Calm into Säilytä Calm)
			const Prop* tp = find(c, K("text"));
			rnds::Verbatim named(tp && tp->reads(readsTitle));
			std::string t = str(c, K("text"));
			L.st.font = font(str(c, K("font"), defaultFont));
			if (!L.st.font) return L;
			L.st.size = floatIn(num(c, K("size"), 16) * k, 0, 1024);
			L.st.letterSpacing = floatIn(num(c, K("spacing"), 0) * k, -1024, 1024);
			L.st.upper = flag(c, K("upper"));
			L.asc = L.st.font->ascent(L.st.size);
			L.lineH = has(c, K("lineHeight")) ? floatIn(num(c, K("lineHeight"), 0) * k, 0, 4096) : L.st.font->normalLineHeight(L.st.size);
			if (t.empty()) { L.h = 0; return L; }
			std::u32string u = rnds::utf8to32(t);
			int maxLines = intIn(num(c, K("maxLines"), flag(c, K("wrap")) ? 0 : 1), 0, 4096);
			const int boxPx = intIn(boxW, 0, 1 << 20);
			// lines the text itself breaks, each wrapped or cut to the box
			std::vector<std::u32string> paras;
			std::u32string cur;
			for (char32_t ch : u) { if (ch == U'\n') { paras.push_back(cur); cur.clear(); } else cur += ch; }
			paras.push_back(cur);
			for (auto& p : paras)
			{
				if (maxLines > 0 && (int)L.lines.size() >= maxLines) break;
				if (boxW > 0 && (flag(c, K("wrap")) || maxLines != 1))
				{
					int left = maxLines > 0 ? maxLines - (int)L.lines.size() : 0;
					for (auto& l : rnds::layoutWrap(p, L.st, boxPx, left)) L.lines.push_back(l);
				}
				else if (boxW > 0 && flag(c, K("ellipsis"), true)) L.lines.push_back(rnds::layoutEllipsis(p, L.st, boxPx));
				else L.lines.push_back(rnds::layoutLine(p, L.st));
			}
			for (auto& l : L.lines) L.w = std::max(L.w, l.width);
			L.h = L.lines.size() * L.lineH;
			return L;
		}

		void drawLine(const rnds::TextLine& l, const rnds::TextStyle& st, float asc, float x, float y, const rnds::Color& col)
		{
			if (l.text.empty()) return;
			// the cache's key (printf'd numbers) worked out once for the same values as they are (bytes)
			struct Raw { const void* font; float size, spacing, width, scale; bool upper; } raw;
			memset(&raw, 0, sizeof raw);
			raw.font = st.font.get(); raw.size = st.size; raw.spacing = st.letterSpacing; raw.width = l.width; raw.upper = st.upper;
			raw.scale = s;	// (a screen with its own pixel size has its own lines)
			std::string rawKey((const char*)&raw, sizeof raw);
			rawKey.append((const char*)l.text.data(), l.text.size() * sizeof(char32_t));
			auto known = textKeys.find(rawKey);
			if (known == textKeys.end())
			{
				std::string k = std::to_string((uintptr_t)st.font.get()) + "|" + std::to_string(st.size) + "|" + std::to_string(st.letterSpacing) +
					(st.upper ? "U|" : "|") + std::to_string(l.width) + "|" + (dk != 1 ? std::to_string(s) + "|" : "");
				for (char32_t ch : l.text) { k += (char)(ch & 0xff); if (ch > 0xff) { k += (char)(ch >> 8); k += (char)(ch >> 16); } }
				if (textKeys.size() >= 4096) textKeys.clear();
				known = textKeys.emplace(std::move(rawKey), std::move(k)).first;
			}
			const std::string& key = known->second;
			auto it = texts.find(key);
			if (it == texts.end())
			{
				// the line drawn at device size: layout px times s, at the size already scaled
				rnds::TextBitmap tb = rnds::renderLine(l, st, s, asc);
				TextTex tt;
				if (!tb.bmp.empty()) tt.tex = m->be->upload(tb.bmp, true);
				tt.padX = tb.padX; tt.padY = tb.padY; tt.w = l.width;
				tt.bytes = texBytes(tt.tex);
				// at most 800 lines, and two screens' worth of bytes (eight screens of one-byte coverage: 12 MB at the AYN
				// Thor's canvas, where the 800 of a long game list's big titles held 30 MB, 2026-11-18)
				if (texts.size() > 800) evictOldest(texts, 600, &textBytes);
				fitBudget(texts, textBytes, (size_t)(2 * screenBytes()));
				it = texts.emplace(key, tt).first;
				textBytes += tt.bytes;
			}
			it->second.used = ++useTick;
			const TextTex& tt = it->second;
			if (tt.tex) m->be->draw(tt.tex, (std::floor(x * s) - tt.padX) / dk, (std::floor(y * s) - tt.padY) / dk, tt.tex->w / dk, tt.tex->h / dk, col);
		}

		// a rounded box's pixels: fill (a colour or a gradient), border, and a soft shadow, by its signed distance
		rnds::TexPtr shape(int w, int h, const float rad[4], uint32_t fill, const std::vector<std::pair<float, uint32_t>>& stops, float angle,
			float border, uint32_t borderColor, float blur, float spread, uint32_t shadowColor, int& padOut)
		{
			int pad = shadowColor >> 24 ? intIn(std::ceil(blur + std::max(0.0f, spread)), 0, 4096) + 1 : 0;
			struct Raw { int w, h; float rad[4]; uint32_t fill; float angle, border; uint32_t borderColor; float blur, spread; uint32_t shadowColor; } raw;
			memset(&raw, 0, sizeof raw);
			raw.w = w; raw.h = h; memcpy(raw.rad, rad, sizeof raw.rad); raw.fill = fill; raw.angle = angle; raw.border = border;
			raw.borderColor = borderColor; raw.blur = blur; raw.spread = spread; raw.shadowColor = shadowColor;
			std::string rawKey((const char*)&raw, sizeof raw);
			for (auto& st : stops) { rawKey.append((const char*)&st.first, sizeof st.first); rawKey.append((const char*)&st.second, sizeof st.second); }
			auto known = shapeKeys.find(rawKey);
			if (known == shapeKeys.end())
			{
				char kb[256];
				snprintf(kb, sizeof kb, "%d|%d|%g,%g,%g,%g|%08x|%g|%g|%08x|%g|%g|%08x", w, h, rad[0], rad[1], rad[2], rad[3], fill, angle, border, borderColor, blur, spread, shadowColor);
				std::string k = kb;
				for (auto& st : stops) { snprintf(kb, sizeof kb, "|%g:%08x", st.first, st.second); k += kb; }
				if (shapeKeys.size() >= 4096) shapeKeys.clear();
				known = shapeKeys.emplace(std::move(rawKey), std::move(k)).first;
			}
			const std::string& key = known->second;
			padOut = pad;
			auto it = shapes.find(key);
			if (it != shapes.end()) { it->second.used = ++useTick; return it->second.tex; }
			rnds::Bitmap b;
			b.w = w + 2 * pad; b.h = h + 2 * pad;
			if (b.w <= 0 || b.h <= 0 || (size_t)b.w * b.h > 4096u * 4096u) return nullptr;
			b.px.assign((size_t)b.w * b.h * 4, 0);
			float hw = w / 2.0f, hh = h / 2.0f;
			float maxR = std::min(hw, hh);
			// the gradient's direction (CSS: 180deg runs top to bottom)
			float ar = (angle - 90) * 3.14159265f / 180, dx = std::cos(ar), dy = std::sin(ar);
			float span = std::fabs(w * dx) + std::fabs(h * dy);
			auto sdf = [&](float px, float py, float grow)	// px, py from the centre
			{
				float r = std::min(maxR, px < 0 ? (py < 0 ? rad[0] : rad[3]) : (py < 0 ? rad[1] : rad[2]));
				r = std::max(0.0f, r + grow);
				float qx = std::fabs(px) - (hw + grow) + r, qy = std::fabs(py) - (hh + grow) + r;
				float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
				return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
			};
			auto ch = [](uint32_t c, int sh) { return ((c >> sh) & 255) / 255.0f; };
			// inside, where the fill covers all of a pixel with no border on it, the pixel depends on the fill's
			// colour alone when the fill is solid (whatever the shadow under it: the shadow isn't worked out there) or
			// there is no shadow: with a plain fill it is the same one each time (made once), with a gradient the
			// same as the last one when its colour is
			bool solidFill = stops.empty() ? (fill >> 24) == 255 : std::all_of(stops.begin(), stops.end(), [](const std::pair<float, uint32_t>& st) { return (st.second >> 24) == 255; });
			bool borderOn = border > 0 && borderColor >> 24;
			// with no gradient, a box whose corners match side to side (top to bottom) is the same mirrored: pixel
			// centres are whole numbers and a half from its middle, exactly, so the mirrored pixel's sums are the
			// same ones and only half of it (a quarter) is worked out
			bool xSym = stops.empty() && rad[0] == rad[1] && rad[3] == rad[2], ySym = stops.empty() && rad[0] == rad[3] && rad[1] == rad[2];
			// the colours' channels (0..1) worked out once, not for every pixel (a division each)
			const float shC[4] = { ch(shadowColor, 16), ch(shadowColor, 8), ch(shadowColor, 0), ch(shadowColor, 24) };
			const float bdC[4] = { ch(borderColor, 16), ch(borderColor, 8), ch(borderColor, 0), ch(borderColor, 24) };
			// rows [ya, yb), with their own remembered colours (the same pixels whichever rows go together)
			auto rows = [&](int ya, int yb)
			{
				uint8_t inner[4];
				bool innerMade = false;
				float fillC[4] = { 0, 0, 0, 0 };
				uint32_t fillFor = 0;	// (no colour has its alpha 0 here)
				// a gradient's colour by where the pixel is along it (the last one: along a row it's mostly the same), and
				// a covered pixel by its colour (the last one)
				float lastT = std::nanf("");
				uint32_t lastFc = 0, lastCoveredFc = 0;
				uint8_t lastCovered[4];
				bool coveredMade = false;
				size_t lastK = 0;
				float lastF = 0;
				uint32_t lastMixed = 0;
				auto gradient = [&](float px, float py)
				{
					float t = span > 0 ? ((px * dx + py * dy) / span + 0.5f) : 0;
					if (t == lastT) return lastFc;
					// the colour between the last two stops it is past (the ones before that were worked out and replaced)
					size_t k = 0;
					while (k + 1 < stops.size() && !(t <= stops[k].first)) k++;
					uint32_t fc = stops.front().second;
					if (k > 0)
					{
						float t0 = stops[k - 1].first, t1 = stops[k].first;
						float f = t1 > t0 ? std::min(1.0f, (t - t0) / (t1 - t0)) : 1;
						if (k == lastK && f == lastF) fc = lastMixed;
						else
						{
							uint32_t c0 = stops[k - 1].second, c1 = stops[k].second;
							auto lp = [&](int sh) { return (uint32_t)roundHalfUp(((c0 >> sh) & 255) + ((float)((c1 >> sh) & 255) - ((c0 >> sh) & 255)) * f) << sh; };
							fc = lp(24) | lp(16) | lp(8) | lp(0);
							lastK = k; lastF = f; lastMixed = fc;
						}
					}
					lastT = t; lastFc = fc;
					return fc;
				};
				for (int y = ya; y < yb; y++)
				{
					int xEnd = xSym ? (b.w + 1) / 2 : b.w;
					for (int x = 0; x < xEnd; x++)
					{
						float px = x - pad + 0.5f - hw, py = y - pad + 0.5f - hh;
						float d = sdf(px, py, 0);
						bool covered = (solidFill || !pad) && std::min(1.0f, std::max(0.0f, 0.5f - d)) == 1.0f && !(borderOn && std::min(1.0f, std::max(0.0f, 0.5f + d + border)) > 0);
						if (covered && innerMade && stops.empty()) { memcpy(&b.px[((size_t)y * b.w + x) * 4], inner, 4); continue; }
						uint32_t gfc = stops.empty() || !(0.5f - d > 0) ? 0 : gradient(px, py);
						if (covered && !stops.empty() && coveredMade && gfc == lastCoveredFc) { memcpy(&b.px[((size_t)y * b.w + x) * 4], lastCovered, 4); continue; }
						float r = 0, g = 0, bl = 0, a = 0;	// premultiplied while it's built
						auto over = [&](float cr, float cg, float cb, float ca)
						{
							r = cr * ca + r * (1 - ca); g = cg * ca + g * (1 - ca); bl = cb * ca + bl * (1 - ca); a = ca + a * (1 - ca);
						};
						if (pad && !covered)
						{
							float ds = sdf(px, py, spread);
							float sa = blur > 0 ? 1 - std::min(1.0f, std::max(0.0f, (ds + blur) / (2 * blur))) : std::min(1.0f, std::max(0.0f, 0.5f - ds));
							sa = sa * sa * (3 - 2 * sa);
							if (sa > 0) over(shC[0], shC[1], shC[2], sa * shC[3]);
						}
						float cov = std::min(1.0f, std::max(0.0f, 0.5f - d));
						if (cov > 0)
						{
							uint32_t fc = fill;
							if (!stops.empty()) fc = gfc;
							if (fc >> 24)
							{
								if (fc != fillFor) { fillFor = fc; fillC[0] = ch(fc, 16); fillC[1] = ch(fc, 8); fillC[2] = ch(fc, 0); fillC[3] = ch(fc, 24); }
								over(fillC[0], fillC[1], fillC[2], cov * fillC[3]);
							}
							if (border > 0 && borderColor >> 24)
							{
								float bc = cov * std::min(1.0f, std::max(0.0f, 0.5f + d + border));
								if (bc > 0) over(bdC[0], bdC[1], bdC[2], bc * bdC[3]);
							}
						}
						uint8_t* o = &b.px[((size_t)y * b.w + x) * 4];
						if (a == 1.0f) { o[0] = (uint8_t)roundHalfUp(r * 255); o[1] = (uint8_t)roundHalfUp(g * 255); o[2] = (uint8_t)roundHalfUp(bl * 255); }	// (x / 1 is x)
						else if (a > 0) { o[0] = (uint8_t)roundHalfUp(r / a * 255); o[1] = (uint8_t)roundHalfUp(g / a * 255); o[2] = (uint8_t)roundHalfUp(bl / a * 255); }
						o[3] = (uint8_t)roundHalfUp(a * 255);
						if (covered && !innerMade) { memcpy(inner, o, 4); innerMade = true; }
						if (covered && !stops.empty()) { memcpy(lastCovered, o, 4); lastCoveredFc = gfc; coveredMade = true; }
					}
					for (int x = xEnd; x < b.w; x++) memcpy(&b.px[((size_t)y * b.w + x) * 4], &b.px[((size_t)y * b.w + (b.w - 1 - x)) * 4], 4);
				}
			};
			// (E18) a plain gradient over a square-cornered box with no border and no shadow (the backdrops' full-screen
			// shades): each pixel is the gradient's colour as it is, so it is written straight, a row at a time. The
			// general path below made the same pixels with the coverage and blending sums and cost 25-35 ms for each
			// 1920x1080 one, on the UI thread, the frame a game with art first showed (the 75-120 ms hitch)
			const bool plain = !stops.empty() && pad == 0 && !borderOn && rad[0] <= 0 && rad[1] <= 0 && rad[2] <= 0 && rad[3] <= 0;
			// (each colour the gradient takes, worked out once: GRAD_STEPS along it, the same sums as gradient() below)
			std::vector<uint32_t> lut;
			const int GRAD_STEPS = 4096;
			auto colourAt = [&](float tt)
			{
				size_t k = 0;
				while (k + 1 < stops.size() && !(tt <= stops[k].first)) k++;
				uint32_t fc = stops.front().second;
				if (k > 0)
				{
					const float t0 = stops[k - 1].first, t1 = stops[k].first;
					const float f = t1 > t0 ? std::min(1.0f, (tt - t0) / (t1 - t0)) : 1;
					const uint32_t c0 = stops[k - 1].second, c1 = stops[k].second;
					auto lp = [&](int sh) { return (uint32_t)roundHalfUp(((c0 >> sh) & 255) + ((float)((c1 >> sh) & 255) - ((c0 >> sh) & 255)) * f) << sh; };
					fc = lp(24) | lp(16) | lp(8) | lp(0);
				}
				// (the general path's sums, premultiplied and back: the same bytes)
				const float ca = ((fc >> 24) & 255) / 255.0f;
				auto chan = [&](int sh) { const float r = ((fc >> sh) & 255) / 255.0f * ca; return (uint32_t)roundHalfUp(ca == 1.0f ? r * 255 : r / ca * 255); };
				uint8_t o[4] = { 0, 0, 0, (uint8_t)roundHalfUp(ca * 255) };
				if (ca > 0) { o[0] = (uint8_t)chan(16); o[1] = (uint8_t)chan(8); o[2] = (uint8_t)chan(0); }
				uint32_t w;
				memcpy(&w, o, 4);
				return w;
			};
			if (plain)
			{
				lut.resize(GRAD_STEPS + 1);
				for (int i = 0; i <= GRAD_STEPS; i++) lut[i] = colourAt((float)i / GRAD_STEPS);
			}
			auto plainRows = [&](int ya, int yb)
			{
				for (int y = ya; y < yb; y++)
				{
					uint8_t* row = &b.px[(size_t)y * b.w * 4];
					// (a gradient across: every row as the first one)
					if (y > ya && std::fabs(dy) < 1e-6f) { memcpy(row, row - (size_t)b.w * 4, (size_t)b.w * 4); continue; }
					const float py = y + 0.5f - hh;
					// (along a row the place on the gradient grows by the same step each pixel: counted in 16.16 fixed
					// point, the LUT's index without a division or a rounding a pixel)
					const double t0 = span > 0 ? (((0.5 - hw) * dx + py * dy) / span + 0.5) * GRAD_STEPS : 0;
					const double st = span > 0 ? (double)dx / span * GRAD_STEPS : 0;
					int64_t at = (int64_t)std::llround(t0 * 65536.0) + 32768;
					const int64_t step = (int64_t)std::llround(st * 65536.0);
					for (int x = 0; x < b.w; x++, at += step)
					{
						const int64_t li = at >> 16;
						memcpy(row + (size_t)x * 4, &lut[li < 0 ? 0 : li > GRAD_STEPS ? GRAD_STEPS : (size_t)li], 4);
					}
				}
			};
			if (plain)
			{
				const int parts = (size_t)b.w * b.h >= 16384 ? std::min(16, std::max(1, b.h / 8)) : 1;
				if (parts > 1) Pool::get().run(parts, [&](int i) { plainRows(b.h * i / parts, b.h * (i + 1) / parts); });
				else plainRows(0, b.h);
			}
			// a big one's rows shared out among the cores, the mirrored half after
			int yEnd = plain ? 0 : ySym ? (b.h + 1) / 2 : b.h;
			int parts = (size_t)b.w * yEnd >= 16384 ? std::min(16, std::max(1, yEnd / 8)) : 1;
			if (parts > 1) Pool::get().run(parts, [&](int i) { rows(yEnd * i / parts, yEnd * (i + 1) / parts); });
			else if (yEnd > 0) rows(0, yEnd);
			for (int y = plain ? b.h : yEnd; y < b.h; y++) memcpy(&b.px[(size_t)y * b.w * 4], &b.px[(size_t)(b.h - 1 - y) * b.w * 4], (size_t)b.w * 4);
			if (shadowColor == 0xffffffffu && !(fill >> 24) && stops.empty() && !(border > 0 && borderColor >> 24))
			{
				// a white glow drawn in its colour: kept as coverage (one byte a pixel, blended as text is)
				rnds::Bitmap a8;
				a8.w = b.w; a8.h = b.h; a8.alpha = true;
				a8.px.resize((size_t)b.w * b.h);
				for (size_t i = 0; i < a8.px.size(); i++) a8.px[i] = b.px[i * 4 + 3];
				b = std::move(a8);
			}
			rnds::TexPtr t = m->be->upload(b, false);
			// at most 400, and 32 screens' worth (100 MB at the Plus' 1024x768, 39 MB at 640x480: Nebula's home row
			// keeps ~90 MB at the Plus' size, a gradient and a glow for each system; with less, moving along it made
			// them again all the time). Dropped when a game starts (trim)
			ShapeTex st{ t, ++useTick, (size_t)b.w * b.h * (b.alpha ? 1 : 4) };
			const size_t budget = (size_t)(32.0 * W * s * H * s * 4);
			if (shapes.size() >= 400 || shapeBytes + st.bytes > budget) evictOldest(shapes, shapes.size() * 3 / 4, &shapeBytes);
			while (!shapes.empty() && shapeBytes + st.bytes > budget) evictOldest(shapes, shapes.size() - 1, &shapeBytes);
			shapes[key] = st;
			shapeBytes += st.bytes;
			return t;
		}

		void drawRect(const Ctx& c, float x, float y, float w, float h, const Frame& f)
		{
			float k = f.k;
			uint32_t fill = 0;
			bool hasFill = color(c, K("fill"), fill) || color(c, K("color"), fill);
			std::vector<std::pair<float, uint32_t>> stops;
			for (int i = 0; i < 16; i++)
			{
				// (the keys made once)
				static const std::vector<std::string> stopNames = [] { std::vector<std::string> v; for (int j = 0; j < 16; j++) v.push_back("gradient.stops." + std::to_string(j)); return v; }();
				static const std::vector<std::string> shortNames = [] { std::vector<std::string> v; for (int j = 0; j < 16; j++) v.push_back("gradient." + std::to_string(j)); return v; }();
				static const std::vector<Key> stopKeys(stopNames.begin(), stopNames.end()), shortKeys(shortNames.begin(), shortNames.end());
				const Key* key = &stopKeys[i];
				if (!has(c, *key)) { key = &shortKeys[i]; if (!has(c, *key)) break; }
				std::string t = str(c, *key);
				// "#rrggbb" or "#rrggbb 40%"
				size_t sp = t.find(' ');
				uint32_t col = 0;
				if (!parseColorText(sp == std::string::npos ? t : t.substr(0, sp), col)) continue;
				float at = sp == std::string::npos ? -1 : atof(t.c_str() + sp + 1) / 100.0f;
				stops.emplace_back(at, col);
			}
			if (!stops.empty())
			{
				for (size_t i = 0; i < stops.size(); i++) if (stops[i].first < 0) stops[i].first = stops.size() == 1 ? 0 : (float)i / (stops.size() - 1);
				if (stops.size() == 1) { fill = stops[0].second; hasFill = true; stops.clear(); }
			}
			float angle = (float)num(c, K("gradient.angle"), 180);
			float rad[4];
			double r0 = num(c, K("radius"), 0, std::min(w, h));
			static const Key radKeys[4] = { Key("radius.0"), Key("radius.1"), Key("radius.2"), Key("radius.3") };
			for (int i = 0; i < 4; i++) rad[i] = (float)(has(c, radKeys[i]) ? num(c, radKeys[i], 0) : r0) * k * s;
			float border = (float)num(c, K("border"), 0) * k * s;
			if (has(c, K("border.width"))) border = (float)num(c, K("border.width"), 0) * k * s;
			uint32_t bc = 0;
			if (!color(c, K("borderColor"), bc)) color(c, K("border.color"), bc);
			uint32_t shc = 0;
			color(c, K("shadow.color"), shc);
			float blur = floatIn(num(c, K("shadow.blur"), 0) * k * s, 0, 4096), spread = floatIn(num(c, K("shadow.spread"), 0) * k * s, -4096, 4096);
			float sx = (float)num(c, K("shadow.x"), 0) * k * s, sy = (float)num(c, K("shadow.y"), 0) * k * s;
			if (!hasFill && stops.empty() && !(border > 0 && bc >> 24) && !(shc >> 24)) return;
			float dx = x * s, dy = y * s, dw = w * s, dh = h * s;
			bool plain = stops.empty() && !(border > 0 && bc >> 24) && !(shc >> 24) && rad[0] <= 0 && rad[1] <= 0 && rad[2] <= 0 && rad[3] <= 0;
			if (plain) { m->be->fill(std::round(dx) / dk, std::round(dy) / dk, (std::round(dx + dw) - std::round(dx)) / dk, (std::round(dy + dh) - std::round(dy)) / dk, colorFrom(fill, f.opacity)); return; }
			int iw = pxOf(dw), ih = pxOf(dh);
			if (iw <= 0 || ih <= 0) return;
			rnds::Color tint(1, 1, 1, f.opacity);
			if (shc >> 24 && (sx != 0 || sy != 0))
			{
				// the shadow offset: drawn on its own, under the box
				int pad;
				float zero[4] = { rad[0], rad[1], rad[2], rad[3] };
				// (made in white and drawn in its colour: one picture for every colour it takes, as Nebula's glow
				// takes the selected system's)
				rnds::TexPtr st = shape(iw, ih, zero, 0, {}, 0, 0, 0, blur, spread, 0xffffffffu, pad);
				if (st) m->be->draw(st, (std::round(dx + sx) - pad) / dk, (std::round(dy + sy) - pad) / dk, st->w / dk, st->h / dk, colorFrom(shc, f.opacity));
				shc = 0;
			}
			int pad;
			if (!hasFill && stops.empty() && !(border > 0 && bc >> 24) && shc >> 24)
			{
				// a shadow alone (a glow): in white, drawn in its colour, as above
				rnds::TexPtr t = shape(iw, ih, rad, 0, stops, angle, 0, 0, blur, spread, 0xffffffffu, pad);
				if (t) m->be->draw(t, (std::round(dx) - pad) / dk, (std::round(dy) - pad) / dk, t->w / dk, t->h / dk, colorFrom(shc, f.opacity));
				return;
			}
			// (E18) a plain gradient on a square-cornered box (no border, no shadow) that runs straight across or straight
			// down (the backdrops' full-screen shades): every row (column) is the same, so it is made one pixel high (wide)
			// and drawn stretched, which samples it as it is. A 1920x1080 shade was 8 MB made and uploaded on the UI
			// thread the first frame a hero showed (three of them: the 60-70 ms frame); now 1920 pixels, made at once
			if (!stops.empty() && !(border > 0 && bc >> 24) && !(shc >> 24) && rad[0] <= 0 && rad[1] <= 0 && rad[2] <= 0 && rad[3] <= 0 && iw > 1 && ih > 1)
			{
				const float a = std::fmod(std::fmod(angle, 180.0f) + 180.0f, 180.0f);
				const bool across = std::fabs(a - 90) < 1e-3f, down = a < 1e-3f || a > 180 - 1e-3f;
				if (across || down)
				{
					rnds::TexPtr t = shape(across ? iw : 1, across ? 1 : ih, rad, hasFill ? fill : 0, stops, angle, 0, 0, 0, 0, 0, pad);
					if (t) m->be->draw(t, std::round(dx) / dk, std::round(dy) / dk, iw / dk, ih / dk, tint);
					return;
				}
			}
			rnds::TexPtr t = shape(iw, ih, rad, hasFill ? fill : 0, stops, angle, border, bc, blur, spread, shc, pad);
			if (t) m->be->draw(t, (std::round(dx) - pad) / dk, (std::round(dy) - pad) / dk, t->w / dk, t->h / dk, tint);
		}

		void drawText(const Ctx& c, float x, float y, float w, float h, const Frame& f, const TextLayout& L)
		{
			if (L.lines.empty() || !L.st.font) return;
			uint32_t col = 0xffffffff;
			color(c, K("color"), col);
			std::string align = str(c, K("align"), "left"), valign = str(c, K("valign"), "top");
			float top = y;
			if (h > 0 && valign == "middle") top = y + (h - L.h) / 2;
			else if (h > 0 && valign == "bottom") top = y + h - L.h;
			uint32_t shc = 0;
			bool shadow = color(c, K("shadow.color"), shc) && shc >> 24;
			float sx = (float)num(c, K("shadow.x"), 1) * f.k, sy = (float)num(c, K("shadow.y"), 1) * f.k;
			uint32_t olc = 0;
			bool outline = color(c, K("outline.color"), olc) && olc >> 24;
			float ow = (float)num(c, K("outline.width"), 1) * f.k;
			for (size_t i = 0; i < L.lines.size(); i++)
			{
				const rnds::TextLine& l = L.lines[i];
				float lx = x;
				if (w > 0 && align == "center") lx = x + (w - l.width) / 2;
				else if (w > 0 && align == "right") lx = x + w - l.width;
				float ly = top + i * L.lineH + (L.lineH - L.st.font->normalLineHeight(L.st.size)) / 2;
				if (outline)
					for (int k = 0; k < 8; k++)
					{
						static const int ox[8] = { -1, 0, 1, -1, 1, -1, 0, 1 }, oy[8] = { -1, -1, -1, 0, 0, 1, 1, 1 };
						drawLine(l, L.st, L.asc, lx + ox[k] * ow, ly + oy[k] * ow, colorFrom(olc, f.opacity));
					}
				if (shadow) drawLine(l, L.st, L.asc, lx + sx, ly + sy, colorFrom(shc, f.opacity));
				drawLine(l, L.st, L.asc, lx, ly, colorFrom(col, f.opacity));
			}
		}

		std::string imageSrc(const Ctx& c, const Key& k)
		{
			std::string v = str(c, k);
			if (v.empty() || v.compare(0, 8, "romicon:") == 0 || v[0] == '/') return v;
			// the theme's own files are next to it; a hook's path (relative only in a test run) is the host's
			std::string t = file(v);
			return std::ifstream(t) ? t : v;
		}

		// a system's card (rnds/icons/sys/<file>.png: its name, maker and year on it, tools/system-icons/make-icons.py)
		// drawn smaller than this, in pixels on the screen, is drawn as its small variant instead (sys/small/<file>.png:
		// the frame and the picture, no words): the card's maker and year are 30-36 of its 384 px, under 9 px tall
		// below 100 px, so they don't read. By drawn size, in every theme and every place (a game list's badge, the
		// "last played" box, a list row's icon): the owner, 2026-12-01
		static constexpr int SMALL_CARD_PX = 100;
		static const std::string& smallCard(const std::string& src)
		{
			static const std::string dir = "/icons/sys/";
			const size_t at = src.rfind(dir);
			if (at == std::string::npos || src.find('/', at + dir.size()) != std::string::npos) return src;
			static std::unordered_map<std::string, std::string> known;	// card -> what to draw (the card when it has no small one)
			static std::mutex lock;
			std::lock_guard<std::mutex> hold(lock);
			auto it = known.find(src);
			if (it != known.end()) return it->second;
			std::string small = src.substr(0, at + dir.size()) + "small/" + src.substr(at + dir.size());
			return known.emplace(src, std::ifstream(small) ? small : src).first->second;	// (never erased: the reference lasts)
		}

		void drawImage(const Ctx& c, float x, float y, float w, float h, const Frame& f)
		{
			std::string src = imageSrc(c, K("src"));
			const bool box3d = c.n->type == "box3d";
			if (box3d && hideBox) return;
			const std::string ready = box3d ? imageSrc(c, K("ready")) : std::string();
			const bool useReady = !ready.empty() && !failed.count(ready);
			if (useReady) src = ready;
			if ((src.empty() || failed.count(src)) && has(c, K("fallback"))) src = imageSrc(c, K("fallback"));
			if (src.empty() || failed.count(src)) { drawPlaceholder(c, x, y, w, h, f); return; }
			std::string fit = str(c, K("fit"), "cover"), crop = str(c, K("crop"));
			Fx fx;
			if (box3d)
			{
				// the game's box in 3D (box3d.h) from its cover, contained in the element's box: "shape" (else the one
				// "system" came in: a game's system id, in "region"'s edition: "na", "eu", "jp", game.region), "yaw", "pitch",
				// "light", "align" / "valign" (-1, 0, 1: where the picture sits in the element when its shape leaves room);
				// "ready": a ready-made 3D render, drawn as it is in its place when there is one
				std::string shape;
				if (useReady) shape = "ready";
				else
				{
					shape = str(c, K("shape"));
					if (shape.empty()) shape = boxShapeFor(str(c, K("system")), (float)imageAspect(src), str(c, K("region")));
					if (shape.empty()) shape = "none";	// (the cover itself, contained)
				}
				char bb[96];
				snprintf(bb, sizeof bb, "%s:%g:%g:%g:%d:%d", shape.c_str(), floatIn(num(c, K("yaw"), 22), -80, 80), floatIn(num(c, K("pitch"), 5), -60, 60),
					floatIn(num(c, K("light"), 1), 0, 3), (int)floatIn(num(c, K("align"), 0), -1, 1), (int)floatIn(num(c, K("valign"), 0), -1, 1));
				fx.box = bb;
				if (shape != "ready" && shape != "none")
				{
					// what is printed along its spine: "title" (the game's), in "font" (one of the theme's; Inter
					// SemiBold when not said)
					fx.boxTitle = str(c, K("title"));
					auto ff = fontFiles.find(str(c, K("font"), "inter-semibold"));
					if (!fx.boxTitle.empty() && ff != fontFiles.end()) fx.boxFont = ff->second;
					else fx.boxTitle.clear();
				}
				fit = "contain"; crop.clear();
			}
			int iw = pxOf(w * s), ih = pxOf(h * s);
			if (iw <= 0 || ih <= 0 || (size_t)iw * ih > 4096u * 4096u) return;	// (a picture bigger than that: as shape() refuses a box)
			// (the size the picture is drawn at: the box's shorter side when it is fitted in, its longer one when it fills
			// the box and is cut, "cover", or repeats, "tile")
			if (!box3d)
			{
				const bool fills = fit == "cover" || fit == "coverTop" || fit == "tile";
				if ((fills ? std::max(iw, ih) : std::min(iw, ih)) < SMALL_CARD_PX) src = smallCard(src);
			}
			float radius = fx.box.empty() ? (float)num(c, K("radius"), 0, std::min(w, h)) * f.k * s : 0;
			if (fx.box.empty() && has(c, K("blur"))) fx.blur = floatIn(num(c, K("blur"), 0) * f.k * s, 0, 1024);
			if (fx.box.empty() && has(c, K("saturate"))) fx.sat = floatIn(num(c, K("saturate"), 1), 0, 8);
			if (fx.box.empty() && has(c, K("rotate"))) fx.rot = floatIn(num(c, K("rotate"), 0), -360, 360);
			if (fx.box.empty() && has(c, K("tilt"))) { fx.tilt = floatIn(num(c, K("tilt"), 0), -80, 80); fx.persp = floatIn(num(c, K("perspective"), 1000) * f.k * s, 1, 1 << 20); }
			if (fx.rot != 0 || fx.tilt != 0) { fx.pivX = floatIn(num(c, K("pivot.0"), 0.5), -8, 8); fx.pivY = floatIn(num(c, K("pivot.1"), 0.5), -8, 8); }
			if (fx.box.empty() && (has(c, K("mask")) || has(c, K("mask.shape"))))
			{
				std::string shape = str(c, has(c, K("mask.shape")) ? K("mask.shape") : K("mask"), "radial");
				fx.mask = shape == "linear" ? 2 : 1;
				fx.m0 = floatIn(num(c, K("mask.from"), 0), -8, 8); fx.m1 = floatIn(num(c, K("mask.to"), 1), -8, 8);
				fx.mAngle = floatIn(num(c, K("mask.angle"), 90), -720, 720);
			}
			char kb[64];
			snprintf(kb, sizeof kb, "|%d|%d|%g|", iw, ih, radius);
			std::string key = src + "|" + fit + "|" + crop + kb + fx.key();
			uint32_t tc = 0xffffffff;
			color(c, K("tint"), tc);
			rnds::Color tint = colorFrom(tc, f.opacity);
			const bool hold = num(c, K("hold"), 0) != 0;
			// a box's sway ("sway": degrees each way, over "swayPeriod" ms; "bob": px up and down, over "bobPeriod" ms;
			// starting "swayDelay" ms after the selection came to rest on it): see Sway
			Sway* sw = nullptr;
			float swayDeg = 0, bobPx = 0;
			if (box3d && fx.box.compare(0, 6, "ready:") && fx.box.compare(0, 5, "none:"))
			{
				swayDeg = floatIn(num(c, K("sway"), 0), 0, 20);
				bobPx = floatIn(num(c, K("bob"), 0) * s, 0, 200);
				if (swayDeg > 0.05f || bobPx >= 0.5f) sw = &sways[c.n];
			}
			const bool swShown = sw && sw->drawn + 1 >= frameNo;	// (drawn last frame: its pose was on the screen)
			if (sw) sw->drawn = frameNo;
			if (sw && sw->base != key)
			{
				// another game's box: the pose the last one was drawn in is what it held (it fades out from there)
				if (hold && sw->shown.tex && swShown)
				{
					Held& hd = holdFor(c.n);
					if (hd.key == sw->base) { hd.now = sw->shown; hd.nowDy = sw->shownDy; }
				}
				dropPoses(*sw);
				sw->base = key;
				sw->t = 0; sw->last = -1;
				sw->shown = ImgTex(); sw->shownDy = 0;
				// (poses about 1.4 degrees apart: neighbours differ by a px or two at the box's edges, so the crossfade
				// between them reads as a turn, not a double image)
				sw->n = swayDeg > 0.05f ? std::max(1, std::min(6, (int)std::ceil(swayDeg / 1.4f))) : 0;
				sw->step = sw->n ? swayDeg / sw->n : 0;
			}
			auto it = images.find(key);
			if (it != images.end()) it->second.used = ++useTick;
			if (it == images.end())
			{
				// another size of the same picture meanwhile, scaled (an element growing), else the placeholder
				// (a picture with something done to it, a blur, a turn, is another picture: never the stand-in for the plain one)
				const std::string made = src + "|" + fx.key();
				auto lt = latest.find(made);
				if (lt != latest.end()) it = images.find(lt->second);
				if (it != images.end()) it->second.used = ++useTick;
				// (a game's 3D box - tens of ms on a picture worker - only once the selection rests on it, 110 ms: scrolling
				// fast it was made for every game passed, and the shelf's covers waited behind those - covers came late on
				// the owner's Thor, 2026-11-23. The box held meanwhile is the last one shown, or none)
				const bool boxWait = box3d && fx.box.compare(0, 6, "ready:") != 0 && fx.box.compare(0, 5, "none:") != 0 &&
					now - movedAt < 110;	// (a move, not a list just entered; under a held pad's repeat, so a held scroll skips them. Not
											// waiting for the shelf to settle too: the box came 520 ms after a step, on the Thor)
				if (boxWait)
				{
					// (a frame again when it may start: 150 ms after the move, or soon while the shelf still eases)
					const double wake = std::max(8.0, 110 - (now - movedAt));
					boxWakeIn = boxWakeIn < 0 ? wake : std::min(boxWakeIn, wake);
				}
				std::lock_guard<std::mutex> l(m->jm);
				if (!boxWait && !pending.count(key) && pendingSrc.count(made) < 4)
				{
					static const bool boxTraceQ = getenv("BANANA_BOX_TRACE") != nullptr;
					if (boxTraceQ && box3d) fprintf(stderr, "banana-ui: box: queued %s at %.0f (moved %.0f ms ago)\n", src.substr(src.rfind('/') + 1).c_str(), monoMs(), now - movedAt);
					pending.insert(key);
					pendingSrc.insert(made);
					jobs.push_back(Job{ key, src, fit, crop, iw, ih, radius, fx });
					while (jobs.size() > 32) { pending.erase(jobs.front().key); dropPending(jobs.front().src + "|" + jobs.front().fx.key()); jobs.pop_front(); }
					if (m->mQueued) m->mQueued();
				}
				if (it == images.end())
				{
					// "hold": the element's last picture until the new one is made (a background as the selection
					// moves: not black between games)
					if (hold)
					{
						Held& hd = holdFor(c.n);
						if (hd.prevVideo.tex) { drawVideoFrame(hd.prevVideo); return; }
						if (hd.now.tex) { drawFitted(hd.now, x, y + hd.nowDy / s, iw, ih, tint); return; }
					}
					drawPlaceholder(c, x, y, w, h, f);
					return;
				}
				if (!it->second.tex) return;
				drawFitted(it->second, x, y, iw, ih, tint);
				return;
			}
			const ImgTex& im = it->second;
			if (!im.tex) return;
			if (hold)
			{
				// a new picture on this element: over the one it held (or the video frame that covered it), faded in
				// ("fadeIn" ms, default 250)
				Held& hd = holdFor(c.n);
				if (hd.key != key)
				{
					if (hd.prevVideo.tex) hd.since = now;
					else if (!hd.key.empty() && hd.now.tex) { hd.prev = hd.now; hd.prevDy = hd.nowDy; hd.since = now; }
					else hd.since = -1;
					hd.key = key;
					hd.now = im;
					hd.nowDy = 0;
				}
				const double fadeMs = num(c, K("fadeIn"), 250);
				if (hd.since >= 0 && (hd.prev.tex || hd.prevVideo.tex) && now - hd.since < fadeMs)
				{
					usedTime = true;	// (frames go on until it is in)
					const float p = (float)((now - hd.since) / fadeMs), e = p * p * (3 - 2 * p);
					// (the old out as the new comes in, both over what is under them: a background drawn see-through (the Thor
					// OLED's at 34 %) faded in over the old one at full showed the old one through it until the fade's end,
					// then dropped a step - the flash the owner saw, 2026-11-18)
					if (hd.prevVideo.tex) { VideoFrame v = hd.prevVideo; v.alpha *= 1 - e; drawVideoFrame(v); }
					else { rnds::Color t1 = tint; t1.a *= 1 - e; drawFitted(hd.prev, x, y + hd.prevDy / s, iw, ih, t1); }
					rnds::Color t2 = tint; t2.a *= e;
					drawFitted(im, x, y, iw, ih, t2);
					return;
				}
				hd.prev = ImgTex();
				hd.prevVideo = VideoFrame();
			}
			// (the picture drawn: the box itself, or the sway's pose nearest the turn; dy device px lower)
			const ImgTex* shown = &im;
			float dy = 0, yawOff = 0;
			if (sw) shown = drawSway(c, *sw, im, src, fit, crop, iw, ih, radius, fx, x, y, tint, swayDeg, bobPx, dy, yawOff);
			else m->be->draw(im.tex, (std::round(x * s) + im.ox) / dk, (std::round(y * s) + im.oy) / dk, im.w / dk, im.h / dk, tint);
			if (box3d)
			{
				// (the launch animation's starting point: this box as drawn, whole - not while it fades in or out)
				LayoutMenu::DrawnBox& b = drawing;
				b.screen = f.screen;
				b.x = (std::round(x * s) + shown->ox) / dk; b.y = (std::round(y * s) + shown->oy + dy) / dk; b.w = shown->w / dk; b.h = shown->h / dk;
				b.tex = tint.a >= 0.999f ? shown->tex : nullptr;
				b.src = src;
				char shape[32] = "";
				sscanf(fx.box.c_str(), "%31[^:]:%f:%f:%f", shape, &b.yaw, &b.pitch, &b.light);
				b.shape = shape;
				b.system = str(c, K("system"));
				b.boxW = iw; b.boxH = ih;
				b.title = fx.boxTitle; b.font = fx.boxFont;
				// (a pose: turned from the box's own pose, at the box's scale, not one fitted to the element at its turn)
				b.turn = 0; b.scale = 0;
				if (shown != &im) { b.turn = yawOff; b.scale = shown->boxScale; }
			}
		}
		// a fitted picture into a box of iw x ih device px at x, y (scaled when it was made for another size)
		void drawFitted(const ImgTex& im, float x, float y, int iw, int ih, const rnds::Color& tint)
		{
			// (made for this element's size: where it sat, at its own size - as drawn at rest. Taking it as centred stretched the Thor's box, set against its element's left edge, a fifth
			// wider for as long as it faded from one game to the next: the owner's Thor, 2026-11-23)
			if (im.bw == iw && im.bh == ih)
			{
				m->be->draw(im.tex, (std::round(x * s) + im.ox) / dk, (std::round(y * s) + im.oy) / dk, im.w / dk, im.h / dk, tint);
				return;
			}
			// (made for another size - an element growing with the same picture, or the last game's cover held while the next
			// one is made for a frame of another shape -: scaled evenly and centred, in its own shape. Stretched to the new
			// frame, the last cover was squeezed or widened for the 100-300 ms the next one took to make, then snapped: "the
			// top screen boxart is being resized whenever you scroll past games" - the owner's Thor, 2026-12-01)
			// (the picture itself, without the margin it had in the element it was made for - the bottom screen's tile, the
			// cover centred in a square -: contained in this one's box, so a cover of the same shape fills it exactly)
			const float k = std::min(iw / std::max(1.0f, im.w), ih / std::max(1.0f, im.h));
			const float cx = (iw - im.w * k) / 2, cy = (ih - im.h * k) / 2;
			m->be->draw(im.tex, (std::round(x * s) + cx) / dk, (std::round(y * s) + cy) / dk, im.w * k / dk, im.h * k / dk, tint);
		}
		// "hold" images: what each element showed last (and, while a new one fades in, what it showed before)
		// (a video's last frame as drawn: where, how strong, in which frame - a "hold" picture the video covered takes it
		// as what it holds: the screen showed the video, not the picture under it)
		struct VideoFrame { rnds::TexPtr tex; float x = 0, y = 0, w = 0, h = 0, alpha = 1; uint64_t frame = 0; };
		VideoFrame lastVideo;
		uint64_t frameNo = 0;	// (render's count)
		void drawVideoFrame(const VideoFrame& v) { if (v.tex) m->be->draw(v.tex, v.x, v.y, v.w, v.h, colorFrom(0xffffffffu, v.alpha)); }
		// (nowDy, prevDy: device px a swaying box's picture was drawn lower than its place - see Sway)
		struct Held { ImgTex now, prev; VideoFrame prevVideo; std::string key; double since = -1; uint64_t drawn = 0; float nowDy = 0, prevDy = 0; };
		std::map<const Node*, Held> held;
		// A box3d element's "sway" (the Thor OLED's box): the box turning a few degrees to and fro and bobbing a few px,
		// slowly, while the selection rests on its game. The box is ray-marched in software (tens of ms): never each frame.
		// Its poses are made once on the picture workers (2n + 1 turns, "step" degrees apart, the middle one the box
		// itself), and each frame draws the two the turn is between, the further one over the nearer by how far it is
		// (crossfaded), whole device px lower or higher. A frame is asked for only when that changes (boxWakeIn); the video
		// behind goes on being drawn alone between them. Only the swaying boxes' poses are kept: a game's go when the
		// selection leaves it.
		struct Sway
		{
			std::string base;					// the box's picture's key it sways
			int n = 0;							// poses each side
			float step = 0;						// degrees between them
			std::vector<std::string> keys;		// the poses' keys, turned -n..n steps (keys[n]: the box itself, base)
			double askedAt = -1;				// when its poses were asked for (missing ones asked again after a while)
			double t = 0, last = -1;			// its clock (ms; runs only while the selection rests) and the time it last drew
			ImgTex shown;						// the pose drawn last and how much lower (what a new game's box comes in over)
			float shownDy = 0;
			uint64_t drawn = 0;					// (the frame it was last drawn in: one not drawn lets go of its poses)
		};
		std::map<const Node*, Sway> sways;
		std::map<std::string, ImgTex> poseImgs;	// the poses made, by key (only the swaying boxes')
		std::set<std::string> poseWant;			// (their keys: kept apart from images when they're made)
		double boxWakeIn = -1;					// ms after this frame when a sway next draws something else (-1: none)
		double boxWakeAt = -1;					// (the same on monoMs' clock: the video's frames drawn alone don't move it)
		// a box's poses not wanted any more: let go of, and those not made yet taken off the queue
		void dropPoses(Sway& sw)
		{
			std::set<std::string> gone(sw.keys.begin(), sw.keys.end());
			for (const std::string& k : sw.keys) { poseImgs.erase(k); poseWant.erase(k); }
			{
				std::lock_guard<std::mutex> l(m->jm);
				for (auto it = jobs.begin(); it != jobs.end();)
				{
					if (!it->fx.pose || !gone.count(it->key)) { ++it; continue; }
					pending.erase(it->key);
					dropPending(it->src + "|" + it->fx.key());
					it = jobs.erase(it);
				}
			}
			sw.keys.clear();
			sw.askedAt = -1;
		}
		// a swaying box (Sway) drawn: its picture (im) or the two poses its turn is between now, dy device px lower; its
		// poses asked for once the selection rests on it. Returns the picture that shows most (dy and yawOff: where, and
		// how much more it is turned than the box itself)
		const ImgTex* drawSway(const Ctx& c, Sway& sw, const ImgTex& im, const std::string& src, const std::string& fit, const std::string& crop,
			int iw, int ih, float radius, const Fx& fx, float x, float y, const rnds::Color& tint, float swayDeg, float bobPx, float& dy, float& yawOff)
		{
			const double period = floatIn(num(c, K("swayPeriod"), 7000), 1000, 120000), bobPeriod = floatIn(num(c, K("bobPeriod"), 3600), 1000, 120000);
			const double delay = floatIn(num(c, K("swayDelay"), 600), 0, 60000);
			// at rest: the selection on it for delay ms, not running past and not launching (its fade-in is over: a box
			// fading in isn't drawn here)
			const double rest = now - std::max(movedAt, enteredAt);
			const bool resting = rest >= delay && launchAt < 0 && std::fabs(scroll - (float)cursor()) <= 0.002f;
			float baseYaw = 22;
			sscanf(fx.box.c_str(), "%*[^:]:%f", &baseYaw);
			auto poseFx = [&](int i) { Fx pf = fx; pf.pose = true; pf.poseYaw = baseYaw + i * sw.step; return pf; };
			char kb[64];
			snprintf(kb, sizeof kb, "|%d|%d|%g|", iw, ih, radius);
			if (sw.n > 0 && sw.keys.empty())
				for (int i = -sw.n; i <= sw.n; i++) sw.keys.push_back(i ? src + "|" + fit + "|" + crop + kb + poseFx(i).key() : sw.base);
			bool ready = true;
			for (int i = 0; i < (int)sw.keys.size(); i++) if (i != sw.n && !poseImgs.count(sw.keys[(size_t)i])) ready = false;
			if (resting && !ready && (sw.askedAt < 0 || now - sw.askedAt > 3000))
			{
				// the poses not made yet, the furthest first (the queue makes the newest first: the nearest are ready first)
				sw.askedAt = now;
				std::lock_guard<std::mutex> l(m->jm);
				for (int k = sw.n; k >= 1; k--)
					for (int i : { -k, k })
					{
						const std::string& key = sw.keys[(size_t)(i + sw.n)];
						if (poseImgs.count(key) || pending.count(key)) continue;
						const Fx pf = poseFx(i);
						poseWant.insert(key);
						pending.insert(key);
						pendingSrc.insert(src + "|" + pf.key());
						jobs.push_back(Job{ key, src, fit, crop, iw, ih, radius, pf });
					}
				while (jobs.size() > 32) { pending.erase(jobs.front().key); dropPending(jobs.front().src + "|" + jobs.front().fx.key()); jobs.pop_front(); }
				if (m->mQueued) m->mQueued();
			}
			// its clock: on while it rests with its poses made (a frame late after a sleep or the screensaver: 100 ms at most)
			if (sw.last >= 0 && resting && ready) sw.t += std::min(100.0, std::max(0.0, now - sw.last));
			sw.last = now;
			// where it is at t: the pose below its turn and how far on to the next (eighths), and px lower. Sine
			// waves, coming in over their first 1.5 s
			auto at = [&](double t, int& i0, int& w8, int& d)
			{
				const double e = std::min(1.0, t / 1500), env = e * e * (3 - 2 * e);
				double fp = sw.n ? swayDeg * env * std::sin(2 * M_PI * t / period) / sw.step + sw.n : 0;
				fp = std::min((double)(2 * sw.n), std::max(0.0, fp));
				i0 = (int)std::floor(fp);
				w8 = (int)std::lround((fp - i0) * 8);
				if (w8 >= 8 || i0 >= 2 * sw.n) { i0 = std::min(i0 + (w8 >= 8), 2 * sw.n); w8 = 0; }
				d = (int)std::lround(bobPx * env * std::sin(2 * M_PI * t / bobPeriod));
			};
			int i0 = sw.n, w8 = 0, d = 0;
			if (ready) at(sw.t, i0, w8, d);
			auto pose = [&](int i) -> const ImgTex*
			{
				if (i == sw.n || i < 0 || i >= (int)sw.keys.size()) return &im;
				auto p = poseImgs.find(sw.keys[(size_t)i]);
				return p != poseImgs.end() && p->second.tex ? &p->second : &im;
			};
			const ImgTex* a = pose(i0);
			m->be->draw(a->tex, (std::round(x * s) + a->ox) / dk, (std::round(y * s) + a->oy + d) / dk, a->w / dk, a->h / dk, tint);
			if (w8 > 0)
			{
				// (the next pose over it, as strong as the turn is near it: where both cover, a blend of the two)
				const ImgTex* b = pose(i0 + 1);
				rnds::Color t2 = tint;
				t2.a *= w8 / 8.0f;
				m->be->draw(b->tex, (std::round(x * s) + b->ox) / dk, (std::round(y * s) + b->oy + d) / dk, b->w / dk, b->h / dk, t2);
			}
			const int most = w8 >= 4 ? i0 + 1 : i0;
			const ImgTex* shown = pose(most);
			dy = (float)d;
			yawOff = shown == &im ? 0.0f : (most - sw.n) * sw.step;
			sw.shown = *shown;
			sw.shownDy = dy;
			// the next frame: when what it draws next changes (looked ahead 8 ms at a time, a quarter second at most), 100
			// ms on at least (10 a second: the motion is slow, a third of a degree or a px at most between them; each
			// is a whole frame of the menu); not at rest yet, when it will be
			double wake = -1;
			if (resting && ready)
			{
				wake = 250;
				for (double dt = 8; dt <= 250; dt += 8)
				{
					int a2, b2, d2;
					at(sw.t + dt, a2, b2, d2);
					if (a2 != i0 || b2 != w8 || d2 != d) { wake = std::max(dt, 100.0); break; }
				}
			}
			else if (rest < delay && launchAt < 0) wake = delay - rest + 1;
			if (wake >= 0) boxWakeIn = boxWakeIn < 0 ? wake : std::min(boxWakeIn, wake);
			return shown;
		}
		// a "hold" element's state for this frame: one not drawn last frame while a video was (it was hidden under the
		// video) holds the video's last frame, not its own old picture - the screen showed the video (a third picture,
		// the last game's still, flashed between the video and the next game's picture, 2026-11-18)
		Held& holdFor(const Node* n)
		{
			Held& hd = held[n];
			if (hd.drawn != frameNo)
			{
				const bool hidden = hd.drawn + 1 < frameNo;
				// (the video stops being drawn a frame before the picture comes back - its own src changes first: a few
				// frames' grace)
				if (hidden && lastVideo.tex && lastVideo.frame + 3 >= frameNo) { hd.prevVideo = lastVideo; hd.now = ImgTex(); hd.key.clear(); hd.prev = ImgTex(); }
				// (hidden with no video over it - a game with no cover: the element wasn't on the screen, so it holds
				// nothing. It held the picture it drew before, another game's - another list's, a DS case on a GBA game -,
				// shown while the next game's was being made: the owner's Thor, 2026-11-23)
				else if (hidden) { hd.now = ImgTex(); hd.key.clear(); hd.prev = ImgTex(); hd.prevVideo = VideoFrame(); hd.since = -1; hd.nowDy = hd.prevDy = 0; }
				hd.drawn = frameNo;
			}
			return hd;
		}
		// a "video" element: src (a file; "" plays nothing), shown after "delay" ms on the same src (default 700: not
		// while the selection runs past), silent and looping, cut to cover its box, once its first frame is there (what's
		// drawn under it shows until then; the hook "videoShowing" says when its frames are up, to leave that out). Its
		// own opacity is put into the frames as they're made (a dimmed background is then a plain copy, not a blend:
		// the software renderer drew 100-150 ms a frame blending a scaled one); the opacity of what holds it fades it.
		// One video at a time: the last drawn element's; it stops when no element draws it
		banana::VideoPlayer video;
		std::string videoWant;
		double videoWantAt = 0, videoDelay = 700;
		uint64_t videoSerial = 0;
		rnds::TexPtr videoTex;
		std::string videoTexSrc;
		bool videoDrawn = false, videoShowing = false;
		// the last frame was a full one that drew the video once, on the top screen, and read nothing that moves by
		// itself: its next frame can be drawn alone (renderVideoFrame). Anything that changes the menu clears it
		bool videoAlone = false;
		int videoDraws = 0, videoScreen = -1;
		double videoShownAt = 0;	// (when its frames came up: the hook "videoAge")
		mutable bool raWorking = false;	// a RetroAchievements answer is awaited (the menu looks again a few times a second)

		// (E5) a PC game's download, for the hook game.dlProgress (item.dlProgress in a list): 0..1 while the steam tool
		// downloads that .pc's game, -1 otherwise. The tool's one-line steam.progress ("<app id> <percent> <state> ...") is
		// read at most once a second, each .pc's "steam = <app id>" once. While a frame drew a game with a download under
		// way, nextWake looks at the file each second and draws again when it changed
		mutable std::mutex dlMu;
		mutable double dlReadAt = -1e9;
		mutable std::string dlLine, dlId;
		mutable double dlFrac = -1;
		mutable std::unordered_map<std::string, std::string> pcIds;
		mutable bool dlWatch = false;
		static std::string dlFile() { const char* r = getenv("BANANA_RUN"); return std::string(r && *r ? r : "/run/banana") + "/steam.progress"; }
		static std::string dlRead() { std::ifstream f(dlFile()); std::string l; std::getline(f, l); return l; }
		double dlProgress(const std::string& path) const
		{
			if (path.size() < 4 || path.compare(path.size() - 3, 3, ".pc") != 0) return -1;
			std::lock_guard<std::mutex> l(dlMu);
			const double t = monoMs();
			if (t - dlReadAt >= 1000)
			{
				dlReadAt = t;
				dlLine = dlRead();
				char id[32] = "", st[16] = "";
				int pct = 0;
				const bool on = sscanf(dlLine.c_str(), "%31s %d %15s", id, &pct, st) == 3 && !strcmp(st, "downloading");
				dlId = on ? id : "";
				dlFrac = std::max(0, std::min(100, pct)) / 100.0;
			}
			if (dlId.empty()) return -1;
			dlWatch = true;
			auto it = pcIds.find(path);
			if (it == pcIds.end())
			{
				if (pcIds.size() > 4096) pcIds.clear();
				std::string v;
				std::ifstream f(path);
				for (std::string ln; std::getline(f, ln);)
				{
					size_t a = ln.find_first_not_of(" \t");
					if (a == std::string::npos || ln.compare(a, 5, "steam") != 0) continue;
					size_t e = ln.find_first_not_of(" \t", a + 5);
					if (e == std::string::npos || ln[e] != '=') continue;
					v = ln.substr(e + 1);
					v.erase(0, v.find_first_not_of(" \t"));
					while (!v.empty() && (v.back() == ' ' || v.back() == '\r' || v.back() == '\t')) v.pop_back();
				}
				it = pcIds.emplace(path, v).first;
			}
			return !it->second.empty() && it->second == dlId ? dlFrac : -1;
		}
		// (nextWake's look: the file changed since the frame read it, the next frame reads it again)
		bool dlChanged() const
		{
			std::lock_guard<std::mutex> l(dlMu);
			if (dlRead() == dlLine) return false;
			dlReadAt = -1e9;
			return true;
		}
		void drawVideo(const Ctx& c, float x, float y, float w, float h, const Frame& f)
		{
			std::string src = imageSrc(c, K("src"));
			if (src != videoWant) { videoWant = src; videoWantAt = now; }
			videoDelay = num(c, K("delay"), 700);
			videoDrawn = true;
			if (src.empty()) { if (!video.path().empty()) video.close(); return; }
			const float bw = std::round(w * s), bh = std::round(h * s), bx = std::round(x * s), by = std::round(y * s);
			const int pw = std::max(2, (int)bw), ph = std::max(2, (int)bh);
			const float own = (float)std::max(0.0, std::min(1.0, num(c, K("opacity"), 1)));
			if (video.path() != src || video.path().empty())
			{
				if (now - videoWantAt < videoDelay) return;
				videoSerial = 0;
				videoTex.reset();
				videoTexSrc.clear();
			}
			video.open(src, pw, ph, own);	// (the same file at the same size: nothing done)
			std::vector<uint32_t> px;
			int vw = 0, vh = 0;
			if (video.take(videoSerial, px, vw, vh)) { videoTex = m->be->uploadXRGB(std::move(px), vw, vh); videoTexSrc = src; }
			if (!videoTex || videoTexSrc != src || videoTex->w <= 0 || videoTex->h <= 0) return;
			videoDraws++;
			videoScreen = f.screen;
			if (!videoShowing) { videoShownAt = now; fprintf(stderr, "banana-ui: video: %s with %s\n", src.substr(src.rfind('/') + 1).c_str(), video.decoderName().c_str()); }	// (the hook "videoAge": ms since its frames came up)
			videoShowing = true;
			uint32_t tc = 0xffffffff;
			color(c, K("tint"), tc);
			const float va = own > 0 ? std::min(1.0f, f.opacity / own) : 0;
			m->be->draw(videoTex, bx / dk, by / dk, videoTex->w / dk, videoTex->h / dk, colorFrom(tc, va));
			lastVideo = { videoTex, bx / dk, by / dk, videoTex->w / dk, videoTex->h / dk, va, frameNo };
		}
		// after a frame: a video no element drew any more stops (another view, a game started)
		void videoAfterFrame()
		{
			if (!videoDrawn && (!video.path().empty() || videoTex)) { video.close(); videoTex.reset(); videoTexSrc.clear(); videoWant.clear(); }
			if (!videoDrawn || videoTexSrc != videoWant) videoShowing = false;
			videoDrawn = false;
		}
		// ms until the video wants the next frame drawn (its next frame, or the end of its delay), -1 none
		int videoWake() const
		{
			if (videoWant.empty()) return -1;
			if (video.path() != videoWant) return std::max(0, (int)(videoWantAt + videoDelay - now));
			return video.nextFrameMs();
		}
		void drawPlaceholder(const Ctx& c, float x, float y, float w, float h, const Frame& f)
		{
			uint32_t pc;
			if (color(c, K("placeholder"), pc) && pc >> 24) m->be->fill(std::round(x * s) / dk, std::round(y * s) / dk, std::round(w * s) / dk, std::round(h * s) / dk, colorFrom(pc, f.opacity));
		}

		// an element's box in its parent (layout px, before the frame's scale): x, y, w, h
		struct Box { float x, y, w, h; };
		Box boxOf(const Ctx& c, float pw, float ph, float natW, float natH)
		{
			float w = (float)num(c, K("w"), -1, pw), h = (float)num(c, K("h"), -1, ph);
			bool hasX = has(c, K("x")), hasR = has(c, K("right")), hasY = has(c, K("y")), hasB = has(c, K("bottom"));
			float x = (float)num(c, K("x"), 0, pw), y = (float)num(c, K("y"), 0, ph);
			if (w < 0 && hasX && hasR) w = pw - x - (float)num(c, K("right"), 0, pw);
			if (h < 0 && hasY && hasB) h = ph - y - (float)num(c, K("bottom"), 0, ph);
			if (w < 0) w = natW >= 0 ? natW : (c.n->type == "text" || c.n->type == "image" || c.n->type == "box3d" ? 0 : pw);
			if (h < 0) h = natH >= 0 ? natH : (c.n->type == "text" || c.n->type == "image" || c.n->type == "box3d" ? 0 : ph);
			if (!hasX && hasR) x = pw - (float)num(c, K("right"), 0, pw) - w;
			if (!hasY && hasB) y = ph - (float)num(c, K("bottom"), 0, ph) - h;
			// the anchor: where on the element its x, y are ("center", "bottom", "top right", or ax, ay 0..1)
			float ax = 0, ay = 0;
			std::string an = str(c, K("anchor"));
			if (!an.empty())
			{
				if (an.find("center") != std::string::npos || an.find("middle") != std::string::npos) { ax = 0.5f; ay = 0.5f; }
				if (an.find("left") != std::string::npos) ax = 0;
				if (an.find("right") != std::string::npos) ax = 1;
				if (an.find("top") != std::string::npos) ay = 0;
				if (an.find("bottom") != std::string::npos) ay = 1;
				if (an == "top" || an == "bottom") ax = 0.5f;
				if (an == "left" || an == "right") ay = 0.5f;
			}
			ax = (float)num(c, K("ax"), ax); ay = (float)num(c, K("ay"), ay);
			// "scale": the element grown or shrunk about its anchor point
			float sc = (float)num(c, K("scale"), 1);
			x -= ax * w * sc; y -= ay * h * sc;
			return { x, y, w * sc, h * sc };
		}

		// a group's children placed one after another ("layout": "row" or "column"): their positions along it
		struct Placed { float dx = 0, dy = 0; bool set = false; };

		// the natural size of an element (text: its lines; groups laid out in a row or column: the sum)
		void natural(const Ctx& c0, float pw, float ph, float k, float& nw, float& nh)
		{
			nw = -1; nh = -1;
			// a component's parameters are in the scope its size is worked out in, as in its drawing
			Scope inner;
			Ctx c = c0;
			if (!c0.n->with.empty())
			{
				inner.parent = c0.sc;
				for (auto& w : c0.n->with) inner.set(w.first, w.second.eval(*c0.sc));
				c.sc = &inner;
			}
			if (c.n->type == "text")
			{
				float bw = (float)num(c, K("w"), 0, pw);
				TextLayout L = layoutText(c, k, bw * k);
				nw = bw > 0 ? bw : L.w / k; nh = L.h / k;
				return;
			}
			// a row or a column: its children's sizes, the gaps and the padding (a pill as wide as its text)
			std::string lay = str(c, K("layout"));
			if (c.n->type != "group" || (lay != "row" && lay != "column")) return;
			bool row = lay == "row";
			float gap = (float)num(c, K("gap"), 0), pad = (float)num(c, K("padding"), 0), along = 0, across = 0;
			int kids = 0;
			for (auto& ch : c.n->children)
			{
				Ctx cc = ctx(ch.get(), c.sc, noKey());
				if ((has(cc, K("visible")) && !flag(cc, K("visible"))) || (has(cc, K("if")) && !flag(cc, K("if")))) continue;
				float kw, kh;
				natural(cc, pw, ph, k, kw, kh);
				kw = (float)num(cc, K("w"), kw >= 0 ? kw : 0, pw); kh = (float)num(cc, K("h"), kh >= 0 ? kh : 0, ph);
				along += row ? kw : kh;
				across = std::max(across, row ? kh : kw);
				kids++;
			}
			along += gap * std::max(0, kids - 1) + 2 * pad;
			across += 2 * pad;
			nw = row ? along : across;
			nh = row ? across : along;
		}

		void renderNode(const Node* n, const Scope& sc, const Frame& f, float pw, float ph, const std::string& key)
		{
			Ctx c = ctx(n, &sc, key);
			if (has(c, K("visible")) && !flag(c, K("visible"))) return;
			if (has(c, K("if")) && !flag(c, K("if"))) return;
			float opacity = f.opacity * (float)std::min(1.0, std::max(0.0, num(c, K("opacity"), 1)));
			if (opacity <= 0.002f) return;
			// the scope of the children: a component's parameters
			Scope inner;
			inner.parent = &sc;
			for (auto& w : n->with) inner.set(w.first, w.second.eval(sc));
			const Scope& csc = n->with.empty() ? sc : inner;
			if (!n->with.empty()) c.sc = &csc;
			float nw = -1, nh = -1;
			TextLayout L;
			if (n->type == "text")
			{
				float bw = (float)num(c, K("w"), 0, pw);
				float sc0 = (float)num(c, K("scale"), 1);
				L = layoutText(c, f.k * sc0, bw * f.k * sc0);
				nw = L.w / (f.k * sc0); nh = L.h / (f.k * sc0);
				if (bw > 0) nw = bw;
			}
			else if (n->type == "group" && (!has(c, K("w")) || !has(c, K("h")))) natural(c, pw, ph, f.k, nw, nh);
			Box b = boxOf(c, pw, ph, nw, nh);
			float ax0 = f.x + b.x * f.k, ay0 = f.y + b.y * f.k, aw = b.w * f.k, ah = b.h * f.k;	// absolute layout px
			if (has(c, K("onTap")) || has(c, K("tap")))
				hits.push_back(Hit{ f.screen, ax0 * s0, ay0 * s0, (ax0 + aw) * s0, (ay0 + ah) * s0, "", -1, str(c, has(c, K("onTap")) ? "onTap" : "tap") });
			// its scale to 1/100: boxes and texts are drawn anew for every size they are seen at, and a scale that
			// moves all the time (Noir's pulsing cards) made new ones each frame; to the hundredth, a pulse goes
			// through a few sizes that stay cached (a step is ~1 px on a 100 px box)
			double scl = num(c, K("scale"), 1);
			if (scl != 1) scl = std::round(scl * 100) / 100;
			Frame cf{ ax0, ay0, f.k * (float)scl, opacity, f.screen };
			if (n->type == "rect") drawRect(c, ax0, ay0, aw, ah, cf);
			else if (n->type == "text")
			{
				// scaled text is laid out at its scaled size (sharp, not a stretched bitmap)
				drawText(c, ax0, ay0, has(c, K("w")) ? aw : 0, has(c, K("h")) ? ah : 0, cf, L);
			}
			else if (n->type == "image" || n->type == "box3d") drawImage(c, ax0, ay0, aw, ah, cf);
			else if (n->type == "video") drawVideo(c, ax0, ay0, aw, ah, cf);
			else if (n->type == "group")
			{
				// a group can paint a box behind its children too
				if (has(c, K("fill")) || has(c, K("gradient.stops.0")) || has(c, K("gradient.0")) || has(c, K("border")) || has(c, K("border.width")) || has(c, K("shadow.color"))) drawRect(c, ax0, ay0, aw, ah, cf);
			}
			bool clip = flag(c, K("clip"));
			if (clip) m->be->pushClip(std::round(ax0 * s) / dk, std::round(ay0 * s) / dk, std::round(aw * s) / dk, std::round(ah * s) / dk);
			if (n->type == "list") renderList(c, csc, cf, b.w, b.h, key);
			else if (!n->children.empty())
			{
				std::string lay = str(c, K("layout"));
				if (lay == "row" || lay == "column") renderFlow(c, csc, cf, b.w, b.h, key, lay == "row");
				else for (size_t i = 0; i < n->children.size(); i++) renderNode(n->children[i].get(), csc, cf, b.w, b.h, key + "/" + std::to_string(i));
			}
			if (clip) m->be->popClip();
		}

		// children one after another: each one's size from its own w/h (or its text), gap between, justify along and
		// align across the group
		void renderFlow(const Ctx& c, const Scope& sc, const Frame& f, float w, float h, const std::string& key, bool row)
		{
			float gap = (float)num(c, K("gap"), 0), pad = (float)num(c, K("padding"), 0);
			std::string justify = str(c, K("justify"), "start"), align = str(c, K("align"), "start");
			struct Kid { const Node* n; float w, h; };
			std::vector<Kid> kids;
			float total = 0;
			for (auto& ch : c.n->children)
			{
				Ctx cc = ctx(ch.get(), &sc, noKey());
				if ((has(cc, K("visible")) && !flag(cc, K("visible"))) || (has(cc, K("if")) && !flag(cc, K("if")))) continue;
				float nw, nh;
				natural(cc, w, h, f.k, nw, nh);
				float kw = (float)num(cc, K("w"), nw >= 0 ? nw : 0, w), kh = (float)num(cc, K("h"), nh >= 0 ? nh : 0, h);
				kids.push_back({ ch.get(), kw, kh });
				total += row ? kw : kh;
			}
			if (kids.empty()) return;
			total += gap * (kids.size() - 1);
			float avail = (row ? w : h) - 2 * pad, at = pad, extra = 0;
			if (justify == "center") at = pad + (avail - total) / 2;
			else if (justify == "end") at = pad + avail - total;
			else if (justify == "between" && kids.size() > 1) extra = (avail - total) / (kids.size() - 1);
			for (size_t i = 0; i < kids.size(); i++)
			{
				const Kid& k = kids[i];
				float cross = row ? h - 2 * pad - k.h : w - 2 * pad - k.w, off = pad;
				if (align == "center") off = pad + cross / 2;
				else if (align == "end") off = pad + cross;
				Frame kf = f;
				kf.x = f.x + (row ? at : off) * f.k;
				kf.y = f.y + (row ? off : at) * f.k;
				renderNode(k.n, sc, kf, k.w, k.h, key + "/" + std::to_string(i));
				at += (row ? k.w : k.h) + gap + extra;
			}
		}

		void renderList(const Ctx& c, const Scope& sc, const Frame& f, float w, float h, const std::string& key)
		{
			const Node* tpl = c.n->item.get();
			if (!tpl) { if (c.n->children.empty()) return; tpl = c.n->children[0].get(); }
			std::string source = str(c, K("source"), "systems");
			int n = 0, cur = -1;
			std::vector<std::pair<std::string, std::string>> hl;
			std::vector<int> appIdx;
			if (source == "systems") { n = (int)systems.size(); cur = m->mSys; }
			else if (source == "tabs") { n = (int)tabSrc.size(); cur = tabOf(m->mSys); }
			else if (source == "games") { n = (int)games.size(); cur = m->mView == rnds::UI::HOME ? -1 : m->mGame; }
			else if (source == "hints") { hl = hintsNow(); n = (int)hl.size(); }
			else if (source == "range") n = intIn(num(c, K("count"), 0), 0, 4096);
			else if (source == "apps")
			{
				// (E15) the apps on the shelf, in the order of "ids" (comma-separated system ids; those not on the shelf,
				// not installed or hidden, left out): a dock's shortcuts. A tap opens one as A on its home tile does
				std::string ids = str(c, K("ids"), "files,rocknixdsstore,bshare,pc,browser");
				for (size_t a = 0; a <= ids.size(); )
				{
					size_t b = ids.find(',', a);
					if (b == std::string::npos) b = ids.size();
					std::string id = ids.substr(a, b - a);
					while (!id.empty() && id.front() == ' ') id.erase(0, 1);
					while (!id.empty() && id.back() == ' ') id.pop_back();
					for (int i = 0; i < (int)systems.size(); i++) if (!id.empty() && systems[i].id == id) { appIdx.push_back(i); break; }
					a = b + 1;
				}
				n = (int)appIdx.size();
			}
			else { err("list source \"" + source + "\": systems, tabs, games, apps, hints or range"); return; }
			std::string dirn = str(c, K("direction"), "free");
			float itemW = (float)num(c, K("itemW"), dirn == "column" ? w : 100), itemH = (float)num(c, K("itemH"), dirn == "row" ? h : 40);
			float gap = (float)num(c, K("gap"), 0);
			int cols = intIn(num(c, K("columns"), 1), 1, 1024);
			float stepX = (float)num(c, K("stepX"), itemW + gap), stepY = (float)num(c, K("stepY"), itemH + gap);
			std::string mode = str(c, K("scrollMode"), "center");
			bool loop = flag(c, K("loop")) && n > 0;
			// the list the cursor is on scrolls with its eased position; another one stands at its selection
			bool active = (source == "systems" && m->mView == rnds::UI::HOME) || (source == "games" && m->mView != rnds::UI::HOME);
			// (E8: "row-" / "row+" step by its columns; a grid's wins over another list of the same items)
			if (active) frameCols = dirn == "grid" ? cols : frameCols > 0 ? frameCols : -1;
			float pos0 = active ? scroll : (float)std::max(0, cur);
			// the scroll along the list (items, or rows of a grid): "center" keeps the selection in the middle,
			// "edge" scrolls only when it would leave the box, "none" doesn't
			float along = dirn == "row" ? w : h, step = dirn == "row" ? stepX : stepY;
			int lineOfCur = std::max(0, cur) / (dirn == "grid" ? cols : 1);
			float posLine = dirn == "grid" ? pos0 / cols : pos0;
			int visible = intIn(std::floor((along + gap) / std::max(1.0f, step)), 1, 1 << 20);
			float first = 0;
			if (mode == "center") first = posLine - (along - (step - gap)) / 2 / std::max(1.0f, step);
			else if (mode == "edge")
			{
				Smoothed& st = smoothed[key + ".first"];
				double target = st.set ? st.target : std::max(0, lineOfCur - visible + 1);
				if (lineOfCur < target) target = lineOfCur;
				if (lineOfCur > target + visible - 1) target = lineOfCur - visible + 1;
				double dt = st.set ? std::max(0.0, now - st.at) : 0;
				// (not drawn for a while - the list of another view, come back to: back from a game list to the systems -
				// it is where its selection is at once, not scrolled there from where it stood: "it should just
				// immediately go to the console that the user was previously in", the owner's Thor, 2026-12-01)
				// (and in a view's first frames - entered just now: the list made new there was first laid out from the top in
				// the same frame, then eased down from it)
				if (!st.set || dt > 250 || now - enteredAt < 40) { st.set = true; st.v = target; }
				st.target = target;
				st.at = now;
				st.v += (st.target - st.v) * (rnds::reducedMotion ? 1 : 1 - std::exp(-dt / std::max(1.0, scrollMs)));
				if (std::fabs(st.v - st.target) < 0.002) st.v = st.target; else smoothMoving = true;
				first = (float)st.v;
			}
			int lines = dirn == "grid" ? (n + cols - 1) / cols : n;
			// the items in view (and one more each side); a free list draws those within "range" of the cursor
			int lo = 0, hi = n - 1;
			if (dirn == "free") { int r = intIn(num(c, K("range"), 8), 0, 4096); int cc = std::max(0, cur); lo = cc - r; hi = cc + r; if (!loop) { lo = std::max(0, lo); hi = std::min(n - 1, hi); } }
			else
			{
				int l0 = intIn(std::floor(first), -(1 << 20), 1 << 20) - 1, l1 = intIn(std::ceil(first + along / std::max(1.0f, step)), -(1 << 20), 1 << 20) + 1;
				if (!loop) { l0 = std::max(0, l0); l1 = std::min(lines - 1, l1); }
				lo = dirn == "grid" ? l0 * cols : l0;
				hi = dirn == "grid" ? l1 * cols + cols - 1 : l1;
				if (!loop) hi = std::min(n - 1, hi);
			}
			if (n == 0) return;
			hi = std::min(hi, lo + 8192);	// (a looping list has no end of its own: at most this many are drawn)
			std::vector<int> order;
			for (int i = lo; i <= hi; i++) order.push_back(i);
			// the selected one drawn last (over its neighbours) unless the theme says otherwise
			if (flag(c, K("selectedOnTop"), true) && cur >= 0) std::stable_sort(order.begin(), order.end(), [&](int a, int b) { auto idx = [&](int v) { return ((v % n) + n) % n; }; return (idx(a) == cur) < (idx(b) == cur); });
			// an item's scope: its index, whether it's the selection, where it is from the cursor, its own fields
			auto fill = [&](Scope& is, int v, int i)
			{
				is.parent = &sc;
				float rel = (float)(v - std::max(0, cur)), pos = (float)v - pos0;
				if (loop && n > 1)
				{
					// the shortest way round
					float half = n / 2.0f;
					while (pos > half) pos -= n;
					while (pos < -half) pos += n;
					while (rel > half) rel -= n;
					while (rel < -half) rel += n;
				}
				is.vars.reserve(12);
				is.set("i", EV((double)i));
				is.set("n", EV((double)n));
				is.set("sel", EV(i == cur ? 1.0 : 0.0));
				is.set("rel", EV((double)rel));
				is.set("pos", EV((double)pos));
				is.set("first", EV(i == 0 ? 1.0 : 0.0));
				is.set("last", EV(i == n - 1 ? 1.0 : 0.0));
				if (source == "hints") { is.set("item.key", EV(hl[i].first)); is.set("item.label", EV(hl[i].second)); }
				else if (source == "tabs") { const rnds::SysInfo* si = &systems[tabSrc[i]]; int idx = tabSrc[i]; is.resolve = [this, si, idx](const std::string& k, EV& o) { return k.compare(0, 5, "item.") == 0 && sysField(*si, idx, k.substr(5), o); }; }
				else if (source == "apps") { const rnds::SysInfo* si = &systems[appIdx[i]]; int idx = appIdx[i]; is.resolve = [this, si, idx](const std::string& k, EV& o) { return k.compare(0, 5, "item.") == 0 && sysField(*si, idx, k.substr(5), o); }; }
				else if (source == "systems") { const rnds::SysInfo* si = &systems[i]; int idx = i; is.resolve = [this, si, idx](const std::string& k, EV& o) { return k.compare(0, 5, "item.") == 0 && sysField(*si, idx, k.substr(5), o); }; }
				else if (source == "games") { const rnds::GameInfo* gi = &games[i]; int idx = i; is.resolve = [this, gi, idx](const std::string& k, EV& o) { return k.compare(0, 5, "item.") == 0 && gameField(*gi, idx, k.substr(5), o); }; }
			};
			// "flow": each item as wide (row) or high (column) as it is, one after another (hints of different lengths)
			std::vector<float> flowAt;
			if (flag(c, K("flow")) && (dirn == "row" || dirn == "column"))
			{
				float at = 0;
				for (int i = 0; i < n; i++)
				{
					flowAt.push_back(at);
					Scope is;
					fill(is, i, i);
					Ctx tc = ctx(tpl, &is, noKey());
					float nw, nh;
					natural(tc, itemW, itemH, f.k, nw, nh);
					at += (float)(dirn == "row" ? num(tc, K("w"), nw >= 0 ? nw : itemW, itemW) : num(tc, K("h"), nh >= 0 ? nh : itemH, itemH)) + gap;
				}
			}
			for (int v : order)
			{
				int i = ((v % n) + n) % n;
				Scope is;
				fill(is, v, i);
				std::string ik = key + "@" + std::to_string(i);
				// where the item's box goes
				float ix = 0, iy = 0;
				if (dirn == "row") ix = (v - first) * stepX;
				else if (dirn == "column") iy = (v - first) * stepY;
				else if (dirn == "grid") { int row = (int)std::floor((float)v / cols); ix = (v - row * cols) * stepX; iy = (row - first) * stepY; }
				if (dirn == "row" && mode == "none") ix = v * stepX;
				if (dirn == "column" && mode == "none") iy = v * stepY;
				if (!flowAt.empty()) { if (dirn == "row") ix = flowAt[i]; else iy = flowAt[i]; }
				is.set("ix", EV((double)ix));
				is.set("iy", EV((double)iy));
				Frame itf = f;
				itf.x = f.x + ix * f.k; itf.y = f.y + iy * f.k;
				float iw = dirn == "free" ? w : itemW, ih = dirn == "free" ? h : itemH;
				size_t before = hits.size();
				renderNode(tpl, is, itf, iw, ih, ik);
				// the item can be tapped: its box (a free list's: the template's root box)
				if (source != "range" && hits.size() == before)
				{
					Ctx tc = ctx(tpl, &is, ik);
					if (has(tc, K("visible")) && !flag(tc, K("visible"))) continue;	// (an item the theme hid: no target)
					float nw, nh;
					natural(tc, iw, ih, f.k, nw, nh);
					Box tb = boxOf(tc, iw, ih, nw, nh);
					float x0 = itf.x + tb.x * f.k, y0 = itf.y + tb.y * f.k;
					hits.push_back(Hit{ f.screen, x0 * s0, y0 * s0, (x0 + tb.w * f.k) * s0, (y0 + tb.h * f.k) * s0, source, i,
						source == "hints" ? "key:" + hl[i].first : source == "apps" ? "open:" + systems[appIdx[i]].id : "" });
				}
			}
		}

		std::vector<std::pair<std::string, std::string>> hintsNow()
		{
			std::string v = m->mView == rnds::UI::HOME ? "home" : "library";
			auto r = hintSets[v];
			if (extraHints)
				for (auto& h : m->src->hints(m->mView != rnds::UI::HOME, m->mSys, m->mGame))
					if (std::none_of(r.begin(), r.end(), [&](const std::pair<std::string, std::string>& e) { return e.first == h.first; })) r.push_back(h);
			return r;
		}

		const std::vector<NodePtr>* screenFor(const std::string& view, const char* side) const
		{
			for (const std::string& v : { view, std::string(view == "launch" ? "library" : "home"), std::string("home") })
			{
				auto it = screens.find(v + "." + side);
				if (it != screens.end() && !it->second.empty()) return &it->second;
			}
			return nullptr;
		}

		double saverAt = 0;		// when it came on (the hook "saverTime": ms since)
		bool saver = false;		// the screensaver: only the theme's "saver.top" / "saver.bottom" screens are drawn
		void render()
		{
			frameNo++;
			frameTick = useTick;
			hits.clear();
			raWorking = false;
			dlWatch = false;
			usedTime = false;
			boxWakeIn = -1;
			smoothMoving = false;
			videoDraws = 0;
			videoScreen = -1;
			// (the video's hooks are read before its element draws: in the frame its first frame comes up they still say
			// it isn't showing, and that frame's fade starts on the next. Not one to draw the next frames from)
			const bool wasShowing = videoShowing;
			usedSaverStep = false;
			usedIdle = false;
			frameCols = 0;
			Scope root;
			root.resolve = [this](const std::string& n, EV& out) { return hook(n, out); };
			drawing = LayoutMenu::DrawnBox();
			for (int screen = 0; screen < 2; screen++)
			{
				const char* side = screen == 0 ? "top" : "bottom";
				m->be->beginScreen(screen);
				dk = std::max(0.05f, m->be->stageScale());
				s = s0 * dk;
				// the screen's whole area (the canvas itself on the RG DS), and the size the theme lays out on
				float ax, ay, aw, ah;
				rnds::screenArea(m->be, s0, ax, ay, aw, ah);
				scrW = screenStage ? aw : W; scrH = screenStage ? ah : H;
				scrArea[0] = screenStage ? 0 : ax; scrArea[1] = screenStage ? 0 : ay; scrArea[2] = aw; scrArea[3] = ah;
				// (the vars for each screen: they may read its W and H)
				Scope vs;
				vs.parent = &root;
				for (auto& v : vars) vs.set(v.first, v.second.eval(vs));
				Scope ss;
				ss.parent = &vs;
				ss.set("screen", EV((double)screen));
				Frame f{ screenStage ? ax : 0, screenStage ? ay : 0, 1, 1, screen };
				auto sv = screens.find(std::string("saver.") + side);
				if (saver)
				{
					if (sv != screens.end())
						for (size_t i = 0; i < sv->second.size(); i++) renderNode(sv->second[i].get(), ss, f, scrW, scrH, std::string("saver.") + side + std::to_string(i));
					else m->be->fill(0, 0, 4096, 4096, rnds::Color{ 0, 0, 0, 1 });
					m->be->endScreen();
					continue;
				}
				if (const auto* nodes = screenFor(viewName(), side))
					for (size_t i = 0; i < nodes->size(); i++) renderNode((*nodes)[i].get(), ss, f, scrW, scrH, std::string(side) + std::to_string(i));
				auto all = screens.find(std::string("all.") + side);
				if (all != screens.end())
					for (size_t i = 0; i < all->second.size(); i++) renderNode(all->second[i].get(), ss, f, scrW, scrH, std::string("all.") + side + std::to_string(i));
				if (debug && screen == 0 && !m->mErrors.empty()) drawErrors();
				m->be->endScreen();
			}
			s = s0; dk = 1;
			if (!saver) drawn = drawing;
			// (a swaying box not drawn in this frame - a game with no box, one that doesn't sway, the screensaver - lets go
			// of its poses: they are made again when it sways next)
			for (auto& e : sways)
				if (e.second.drawn != frameNo && !e.second.base.empty()) { dropPoses(e.second); e.second.base.clear(); e.second.shown = ImgTex(); }
			if (frameCols != 0 && !saver) listCols[m->mView == rnds::UI::HOME ? 0 : 1] = std::max(1, frameCols);
			lastFrame = clockNow();
			idleDrawn = idleFor(now);
			// (the sway's wake on monoMs' clock: the video's frames drawn alone don't move it)
			boxWakeAt = boxWakeIn >= 0 ? monoMs() + boxWakeIn : -1;
			videoAfterFrame();
			videoAlone = videoDraws == 1 && videoScreen == 0 && wasShowing && videoShowing && !usedTime && !raWorking && !saver;
		}
		// the video's next frame alone: the last frame again with it (SoftBackend::replay), when nothing else can have
		// changed since it was drawn - nothing moving by itself in it (time, an easing, a list scrolling, the launch), no
		// pictures made since, no answer from RetroAchievements; the host asks only when it has nothing to draw itself
		// (no input, no notice, no fade). No new frame yet: nothing drawn (as a full frame would have changed nothing)
		bool videoFrame(bool animating)
		{
			if (!videoAlone || animating || usedTime || raWorking || ra::changed()) return false;
			if (boxWakeAt >= 0 && monoMs() >= boxWakeAt) return false;	// (a box's sway moves on: the whole frame)
			{
				std::lock_guard<std::mutex> l(m->jm);
				if (!done.empty()) return false;
			}
			if (!videoTex || video.path() != videoWant || videoTexSrc != videoWant) return false;
			std::vector<uint32_t> px;
			int vw = 0, vh = 0;
			if (!video.take(videoSerial, px, vw, vh)) return true;
			rnds::TexPtr next = m->be->uploadXRGB(std::move(px), vw, vh);
			const bool ok = next && next->w == videoTex->w && next->h == videoTex->h && m->be->replay(0, videoTex, next);
			videoTex = next;	// (not drawn alone: the full frame draws it)
			if (!ok) { videoAlone = false; return false; }
			lastFrame = clockNow();
			return true;
		}

		bool renderChrome(const std::string& name, int screen)
		{
			videoAlone = false;	// (drawn into another view's screens: the last frame isn't the menu's)
			auto it = screens.find(name + (screen == 0 ? ".top" : ".bottom"));
			if (it == screens.end() || it->second.empty()) return false;
			Scope root;
			root.resolve = [this](const std::string& n, EV& out) { return hook(n, out); };
			float ax, ay, aw, ah;
			rnds::screenArea(m->be, s0, ax, ay, aw, ah);
			dk = std::max(0.05f, m->be->stageScale());
			s = s0 * dk;
			const float w0 = scrW, h0 = scrH;
			scrW = screenStage ? aw : W; scrH = screenStage ? ah : H;
			float a0[4] = { scrArea[0], scrArea[1], scrArea[2], scrArea[3] };
			scrArea[0] = screenStage ? 0 : ax; scrArea[1] = screenStage ? 0 : ay; scrArea[2] = aw; scrArea[3] = ah;
			Scope vs;
			vs.parent = &root;
			for (auto& v : vars) vs.set(v.first, v.second.eval(vs));
			Scope ss;
			ss.parent = &vs;
			ss.set("screen", EV((double)screen));
			Frame f{ screenStage ? ax : 0, screenStage ? ay : 0, 1, 1, screen };
			const size_t hits0 = hits.size();
			for (size_t i = 0; i < it->second.size(); i++) renderNode(it->second[i].get(), ss, f, scrW, scrH, name + std::to_string(screen) + "." + std::to_string(i));
			hits.erase(hits.begin() + hits0, hits.end());	// (nothing of it is the menu's to tap)
			s = s0; dk = 1;
			scrW = w0; scrH = h0;
			for (int i = 0; i < 4; i++) scrArea[i] = a0[i];
			return true;
		}

		void drawErrors()
		{
			auto f = font("pixel");
			if (!f) return;
			m->be->fill(0, 0, W * s, std::min(H, 16.0f + 14 * m->mErrors.size()) * s, rnds::Color(0.3f, 0, 0, 0.85f));
			rnds::TextStyle st; st.font = f; st.size = 12;
			for (size_t i = 0; i < m->mErrors.size() && i < 30; i++)
				drawLine(rnds::layoutEllipsis(rnds::utf8to32(m->mErrors[i]), st, (int)W - 16), st, f->ascent(12), 8, 4 + 14 * i, rnds::Color(1, 0.85f, 0.85f, 1));
		}

		// ---- the picture worker --------------------------------------------------------------------------------------
		static rnds::Bitmap roundCorners(rnds::Bitmap b, float r)
		{
			if (r <= 0 || b.empty() || b.alpha) return b;
			rnds::Bitmap mask = rnds::paintMask(b.w, b.h, r);
			for (size_t i = 0; i < (size_t)b.w * b.h; i++) b.px[i * 4 + 3] = (uint8_t)(b.px[i * 4 + 3] * mask.px[i] / 255);
			return b;
		}
		// the picture repeated at its own pixel size over the box (a texture: dots, grain)
		static rnds::Bitmap tiled(const rnds::Bitmap& src, int w, int h)
		{
			rnds::Bitmap b;
			if (src.empty() || src.alpha || w <= 0 || h <= 0) return b;
			b.w = w; b.h = h; b.px.resize((size_t)w * h * 4);
			for (int y = 0; y < h; y++)
				for (int x = 0; x < w; x++) memcpy(&b.px[((size_t)y * w + x) * 4], &src.px[((size_t)(y % src.h) * src.w + x % src.w) * 4], 4);
			return b;
		}
		static void saturate(rnds::Bitmap& b, float k)
		{
			if (b.alpha) return;
			for (size_t i = 0; i < (size_t)b.w * b.h; i++)
			{
				uint8_t* p = &b.px[i * 4];
				float l = 0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2];
				for (int ch = 0; ch < 3; ch++) p[ch] = (uint8_t)std::min(255.0f, std::max(0.0f, l + (p[ch] - l) * k + 0.5f));
			}
		}
		// a Gaussian blur of deviation sigma (px), as CSS's blur(): made on a smaller copy (three box blurs), which is
		// what comes back, to be drawn stretched (smooth) over the picture's box. The edges repeat
		static rnds::Bitmap blurred(const rnds::Bitmap& src, float sigma)
		{
			if (src.empty() || src.alpha) return src;
			int f = std::max(1, (int)std::floor(sigma / 6));
			int sw = std::max(2, src.w / f), sh = std::max(2, src.h / f);
			rnds::Bitmap b = f > 1 ? rnds::resize(src, sw, sh) : src;
			float ss = sigma * sw / std::max(1, src.w);
			int box = std::max(1, (int)std::lround(std::sqrt(4 * ss * ss + 1)));
			if (box % 2 == 0) box++;
			int r = box / 2;
			std::vector<float> a((size_t)b.w * b.h * 4), t(a.size());
			for (size_t i = 0; i < a.size(); i++) a[i] = b.px[i];
			auto pass = [&](std::vector<float>& from, std::vector<float>& to, bool horiz)
			{
				int n = horiz ? b.w : b.h, lines = horiz ? b.h : b.w;
				for (int l = 0; l < lines; l++)
					for (int ch = 0; ch < 4; ch++)
					{
						auto at = [&](int i) -> float& { i = std::min(n - 1, std::max(0, i)); return from[((size_t)(horiz ? l : i) * b.w + (horiz ? i : l)) * 4 + ch]; };
						float sum = 0;
						for (int i = -r; i <= r; i++) sum += at(i);
						for (int i = 0; i < n; i++)
						{
							to[((size_t)(horiz ? l : i) * b.w + (horiz ? i : l)) * 4 + ch] = sum / box;
							sum += at(i + r + 1) - at(i - r);
						}
					}
			};
			for (int k = 0; k < 3; k++) { pass(a, t, true); pass(t, a, false); }
			for (size_t i = 0; i < a.size(); i++) b.px[i] = (uint8_t)std::min(255.0f, std::max(0.0f, a[i] + 0.5f));
			return b;
		}
		// the picture fading out: from its middle to its nearest side (radial) or along an angle (linear), whole up to
		// "from" and gone at "to" (0..1 of the way)
		static void masked(rnds::Bitmap& b, const Fx& fx)
		{
			if (b.empty() || b.alpha) return;
			float ar = (fx.mAngle - 90) * 3.14159265f / 180, dx = std::cos(ar), dy = std::sin(ar);
			float span = std::fabs(b.w * dx) + std::fabs(b.h * dy), rr = std::min(b.w, b.h) / 2.0f;
			for (int y = 0; y < b.h; y++)
				for (int x = 0; x < b.w; x++)
				{
					float px = x + 0.5f - b.w / 2.0f, py = y + 0.5f - b.h / 2.0f;
					float t = fx.mask == 1 ? std::sqrt(px * px + py * py) / std::max(1.0f, rr) : (span > 0 ? (px * dx + py * dy) / span + 0.5f : 0);
					float k = fx.m1 > fx.m0 ? 1 - std::min(1.0f, std::max(0.0f, (t - fx.m0) / (fx.m1 - fx.m0))) : (t <= fx.m0 ? 1.0f : 0.0f);
					uint8_t& al = b.px[((size_t)y * b.w + x) * 4 + 3];
					al = (uint8_t)(al * k + 0.5f);
				}
		}
		// the picture turned about its pivot (rotate, degrees clockwise) or swung round the upright line through it as
		// a door (tilt, seen from "perspective" px away): into the box that holds it, whose corner from the picture's is
		// (offX, offY)
		static rnds::Bitmap warped(const rnds::Bitmap& src, const Fx& fx, float& offX, float& offY)
		{
			if (src.empty() || src.alpha) return src;
			const float cx = fx.pivX * src.w, cy = fx.pivY * src.h;
			const float a = fx.rot * 3.14159265f / 180, ca = std::cos(a), sa = std::sin(a);
			const float th = fx.tilt * 3.14159265f / 180, ct = std::cos(th), stn = std::sin(th), d = fx.persp;
			const bool tilt = fx.tilt != 0;
			auto fwd = [&](float x, float y, float& ox, float& oy)
			{
				x -= cx; y -= cy;
				if (tilt) { float k = d / std::max(1.0f, d + x * stn); ox = x * ct * k; oy = y * k; }
				else { ox = x * ca - y * sa; oy = x * sa + y * ca; }
			};
			auto inv = [&](float ox, float oy, float& x, float& y)
			{
				if (tilt) { float den = d * ct - ox * stn; x = std::fabs(den) > 1e-3f ? ox * d / den : 1e9f; y = oy * (d + x * stn) / d; }
				else { x = ox * ca + oy * sa; y = -ox * sa + oy * ca; }
				x += cx; y += cy;
			};
			float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
			for (int k = 0; k < 4; k++)
			{
				float ox, oy;
				fwd(k & 1 ? (float)src.w : 0.0f, k & 2 ? (float)src.h : 0.0f, ox, oy);
				x0 = std::min(x0, ox); y0 = std::min(y0, oy); x1 = std::max(x1, ox); y1 = std::max(y1, oy);
			}
			int bx = (int)std::floor(x0) - 1, by = (int)std::floor(y0) - 1;
			rnds::Bitmap b;
			b.w = (int)std::ceil(x1) + 1 - bx; b.h = (int)std::ceil(y1) + 1 - by;
			if (b.w <= 0 || b.h <= 0 || (size_t)b.w * b.h > 4096u * 4096u) return src;
			b.px.assign((size_t)b.w * b.h * 4, 0);
			auto texel = [&](int x, int y, float w, float acc[4])
			{
				if (x < 0 || y < 0 || x >= src.w || y >= src.h) return;
				const uint8_t* p = &src.px[((size_t)y * src.w + x) * 4];
				float al = p[3] / 255.0f * w;
				acc[0] += p[0] * al; acc[1] += p[1] * al; acc[2] += p[2] * al; acc[3] += al;
			};
			for (int y = 0; y < b.h; y++)
				for (int x = 0; x < b.w; x++)
				{
					float sx, sy;
					inv(x + bx + 0.5f, y + by + 0.5f, sx, sy);
					sx -= 0.5f; sy -= 0.5f;
					if (sx < -1 || sy < -1 || sx > src.w || sy > src.h) continue;
					int ix = (int)std::floor(sx), iy = (int)std::floor(sy);
					float fx2 = sx - ix, fy2 = sy - iy, acc[4] = { 0, 0, 0, 0 };
					texel(ix, iy, (1 - fx2) * (1 - fy2), acc); texel(ix + 1, iy, fx2 * (1 - fy2), acc);
					texel(ix, iy + 1, (1 - fx2) * fy2, acc); texel(ix + 1, iy + 1, fx2 * fy2, acc);
					if (acc[3] <= 0) continue;
					uint8_t* o = &b.px[((size_t)y * b.w + x) * 4];
					for (int ch = 0; ch < 3; ch++) o[ch] = (uint8_t)std::min(255.0f, acc[ch] / acc[3] + 0.5f);
					o[3] = (uint8_t)std::min(255.0f, acc[3] * 255 + 0.5f);
				}
			offX = (float)bx + cx; offY = (float)by + cy;
			return b;
		}
		bool work()
		{
			Job j;
			{
				std::lock_guard<std::mutex> l(m->jm);
				if (jobs.empty()) return false;
				j = jobs.back();	// the newest first: what the cursor is on now
				jobs.pop_back();
			}
			// (BANANA_BOX_TRACE: each 3D box's picture: queued how long ago, made in how long, on which core - stderr)
			static const bool boxTrace = getenv("BANANA_BOX_TRACE") != nullptr;
			const double tJob = boxTrace && !j.fx.box.empty() ? monoMs() : 0;
			rnds::Bitmap src = j.src.compare(0, 8, "romicon:") == 0 ? rnds::romIcon(j.src.substr(8)) : rnds::decodeFile(j.src);
			ImgTex it;
			if (!src.empty())
			{
				if (j.crop == "cardLabel") src = rnds::cardLabelArt(src);
				else if (j.crop == "noStrip") src = rnds::coverWithoutStrip(src);
				rnds::Bitmap out;
				float ox = 0, oy = 0;
				bool boxed = false;
				if (!j.fx.box.empty())
				{
					// a box3d element's: the box rendered from the cover (a ready-made render, or a picture that already is a
					// box on a transparent background: as it is), placed by its align / valign
					char shape[32] = "";
					float yaw = 22, pitch = 5, light = 1;
					int al = 0, va = 0;
					sscanf(j.fx.box.c_str(), "%31[^:]:%f:%f:%f:%d:%d", shape, &yaw, &pitch, &light, &al, &va);
					BoxPrint print{ j.fx.boxTitle, j.fx.boxFont };
					BoxPlace base;
					bool posed = false;
					if (strcmp(shape, "ready") && strcmp(shape, "none") && !isRenderedBox(src))
					{
						BoxPose pose;
						pose.yaw = yaw; pose.pitch = pitch; pose.light = light;
						if (j.fx.pose && placeBox(shape, src.w, src.h, pose, j.w, j.h, base))
						{
							// a sway pose: turned poseYaw, at the scale the box itself has, its centre where the box's is
							BoxPose pp = pose;
							pp.yaw = j.fx.poseYaw; pp.scale = base.scale;
							BoxPlace at;
							out = renderBox(shape, src, pp, 4096, 4096, &at, &print);
							if (!out.empty())
							{
								ox = (al < 0 ? 0.0f : al > 0 ? (float)(j.w - base.w) : (j.w - base.w) / 2.0f) + base.cx - at.cx;
								oy = (va < 0 ? 0.0f : va > 0 ? (float)(j.h - base.h) : (j.h - base.h) / 2.0f) + base.cy - at.cy;
								posed = true;
								it.boxScale = base.scale;
							}
						}
						else if (!j.fx.pose) out = renderBox(shape, src, pose, j.w, j.h, nullptr, &print);
					}
					if (out.empty() && !j.fx.pose)
					{
						float fw, fh;
						rnds::containSize(src.w, src.h, j.w, j.h, fw, fh);
						out = rnds::resize(src, std::max(1, (int)std::lround(fw)), std::max(1, (int)std::lround(fh)));
					}
					if (!posed)
					{
						ox = al < 0 ? 0.0f : al > 0 ? (float)(j.w - out.w) : (j.w - out.w) / 2.0f;
						oy = va < 0 ? 0.0f : va > 0 ? (float)(j.h - out.h) : (j.h - out.h) / 2.0f;
					}
					boxed = true;
				}
				else if (j.fit == "contain" || j.fit == "pixelContain")
				{
					float fw, fh;
					rnds::containSize(src.w, src.h, j.w, j.h, fw, fh);
					int iw = std::max(1, (int)std::lround(fw)), ih = std::max(1, (int)std::lround(fh));
					if (j.fit == "pixelContain" && src.w <= j.w && src.h <= j.h)
					{
						// whole multiples of the pixels when it's grown (pixel art kept sharp)
						int k = std::max(1, std::min(j.w / std::max(1, src.w), j.h / std::max(1, src.h)));
						if (k >= 1 && src.w * k <= j.w && src.h * k <= j.h) { iw = src.w * k; ih = src.h * k; }
						out = rnds::resizeNearest(src, iw, ih);
					}
					// (a picture larger than its box - the 256 px system pictures, 2026-12-01 - is made smaller smoothly, as
					// "contain": dropped pixels would leave it ragged)
					else out = rnds::resize(src, iw, ih);
					ox = (j.w - iw) / 2.0f; oy = (j.h - ih) / 2.0f;
				}
				else if (j.fit == "fill") out = rnds::resize(src, j.w, j.h);
				else if (j.fit == "pixel") out = rnds::resizeNearest(src, j.w, j.h);
				else if (j.fit == "coverTop") out = rnds::coverTop(src, j.w, j.h);
				else if (j.fit == "tile") out = tiled(src, j.w, j.h);
				else out = rnds::cover(src, j.w, j.h);
				const int fullW = out.w, fullH = out.h;
				const Fx& fx = boxed ? Fx() : j.fx;
				if (fx.sat != 1) saturate(out, fx.sat);
				if (fx.blur > 0)
				{
					out = blurred(out, fx.blur);
					// (made small and blurred, then brought back to its full size here, once: drawn stretched and smoothed,
					// a large one - the Thor theme's 1300-unit backdrop - cost 50-90 ms a frame in software while the menu moved)
					if (out.w < fullW || out.h < fullH) out = rnds::resize(out, fullW, fullH);
				}
				if (fx.mask) masked(out, fx);
				out = roundCorners(out, j.radius * out.w / std::max(1, fullW));
				float drawW = (float)fullW, drawH = (float)fullH;
				if (fx.blur <= 0 && (fx.rot != 0 || fx.tilt != 0)) { float wx = 0, wy = 0; out = warped(out, fx, wx, wy); ox += wx; oy += wy; drawW = (float)out.w; drawH = (float)out.h; }
				if (!out.empty())	// (a sway pose not made: no picture)
				{
					it.tex = m->be->upload(out, fx.blur > 0 && (out.w < fullW || out.h < fullH));
					it.ox = std::round(ox); it.oy = std::round(oy); it.w = drawW; it.h = drawH; it.bw = j.w; it.bh = j.h;
				}
			}
			if (tJob > 0)
				fprintf(stderr, "banana-ui: box: made %s in %.0f ms on cpu %d, at %.0f\n", j.src.substr(j.src.rfind('/') + 1).c_str(), monoMs() - tJob,
#ifdef __EMSCRIPTEN__
					0,
#else
					sched_getcpu(),
#endif
					monoMs());
			{
				std::lock_guard<std::mutex> l(m->jm);
				done.emplace_back(j.key, it);
				if (src.empty()) failed.insert(j.src);
			}
			{
				std::lock_guard<std::mutex> l(m->jm);
				made++;
			}
			if (m->mFinished) m->mFinished();
			return true;
		}

		void take()
		{
			std::lock_guard<std::mutex> l(m->jm);
			for (auto& dn : done)
			{
				pending.erase(dn.first);
				std::string src = dn.first.substr(0, dn.first.find('|'));
				// (the src itself may hold '|': the key's own last six fields are what follow it)
				size_t cut = dn.first.size();
				for (int k = 0; k < 6 && cut != std::string::npos; k++) cut = dn.first.rfind('|', cut - 1);
				if (cut != std::string::npos) src = dn.first.substr(0, cut);
				src += dn.first.substr(dn.first.rfind('|'));	// (and what was done to it: see drawImage)
				dropPending(src);
				if (poseWant.count(dn.first))
				{
					// (a sway pose: kept with the others of its box, not in the pictures' cache)
					if (dn.second.tex) { ImgTex& pi = poseImgs[dn.first]; pi = dn.second; pi.bytes = texBytes(pi.tex); }
					continue;
				}
				if (!dn.second.tex) continue;
				ImgTex& im = images[dn.first];
				imageBytes -= std::min(imageBytes, im.bytes);
				im = dn.second;
				im.used = ++useTick;
				im.bytes = texBytes(im.tex);
				imageBytes += im.bytes;
				latest[src] = dn.first;
			}
			done.clear();
			// (at most 160: the least recently drawn quarter goes. It went oldest-made first, so a theme growing ten
			// badges made 160 new sizes in a moment and the cover and the background on the screen went with them,
			// blinking as they were made again: the Thor's top screen, 2026-11-18)
			if (images.size() > 160) evictOldest(images, 120, &imageBytes);
			// and twelve screens' worth of bytes (75 MB at the AYN Thor's canvas, 38 MB at the RG DS Plus', 15 MB at the RG
			// DS'): the Thor's game list kept 160 pictures of up to 8 MB, a screen-sized background for each game passed,
			// 140 MB after 200 games (2026-11-18); what is on the screens is kept whatever its size
			fitBudget(images, imageBytes, (size_t)(12 * screenBytes()));
		}
	};

	// ---- the menu ----------------------------------------------------------------------------------------------------
	LayoutMenu::LayoutMenu(rnds::Source* src_, rnds::Backend* be_, const std::string& path, float scale,
		const std::string& pixelFonts, const std::string& interFonts)
		: d(new Impl), src(src_), be(be_)
	{
		d->m = this;
		d->s = d->s0 = scale;
		d->path = path;
		d->dir = path.substr(0, path.rfind('/'));
		d->load(pixelFonts, interFonts);
		d->rebuild();
	}
	LayoutMenu::~LayoutMenu() {}

	void LayoutMenu::setLog(std::function<void(const std::string&)> log)
	{
		mLog = log;
	}

	bool LayoutMenu::tabsHome() const { return d->tabs; }

	void LayoutMenu::setHome(int sys)
	{
		d->videoAlone = false;
		// (the tabs home has no home view: the system's tab, its games; a system without a tab: the first tab's)
		if (d->tabs)
		{
			mSys = sys;
			d->rebuild();
			if (!d->tabSrc.empty())
			{
				int s = d->tabOf(sys) >= 0 ? sys : d->tabSrc[0];
				setLibrary(s, src->openLibrary(s));
				return;
			}
		}
		mView = rnds::UI::HOME;
		mSys = sys;
		d->rebuild();
		d->scroll = (float)mSys;
		d->enteredAt = d->now;
		d->launchAt = -1;
	}

	void LayoutMenu::setLibrary(int sys, int game)
	{
		d->videoAlone = false;
		mView = rnds::UI::LIBRARY;
		mSys = sys;
		mGame = game;
		d->rebuild();
		d->scroll = (float)mGame;
		d->enteredAt = d->now;
		d->launchAt = -1;
	}

	std::string LayoutMenu::memReport() const
	{
		auto bytes = [](const rnds::TexPtr& t) { return t ? (double)t->w * t->h * (t->alpha ? 1 : 4) : 0.0; };
		double im = 0, sh = 0, tx = 0;
		for (auto& e : d->images) im += bytes(e.second.tex);
		for (auto& e : d->shapes) sh += bytes(e.second.tex);
		for (auto& e : d->texts) tx += bytes(e.second.tex);
		double po = 0;
		for (auto& e : d->poseImgs) po += bytes(e.second.tex);
		char b[320];
		size_t made;
		{
			std::lock_guard<std::mutex> l(jm);
			made = d->made;
		}
		snprintf(b, sizeof b, "images %zu %.1f MB, shapes %zu %.1f MB, texts %zu %.1f MB, held %zu, video %.1f MB, pictures made %zu, sway poses %zu %.1f MB",
			d->images.size(), im / 1048576, d->shapes.size(), sh / 1048576, d->texts.size(), tx / 1048576, d->held.size(), bytes(d->videoTex) / 1048576, made,
			d->poseImgs.size(), po / 1048576);
		return b;
	}

	void LayoutMenu::trim()
	{
		// the pictures not on the screens too (those drawn in the last frame stay: the menu comes back as it was, its
		// covers not popping in), and the video (no frame is drawn while the game runs: it went on decoding)
		d->fitBudget(d->images, d->imageBytes, 0);
		// (the boxes' sway poses: made again when the menu rests on a game next)
		for (auto& e : d->sways) { d->dropPoses(e.second); e.second.base.clear(); e.second.shown = Impl::ImgTex(); }
		for (auto it = d->latest.begin(); it != d->latest.end();) it = d->images.count(it->second) ? std::next(it) : d->latest.erase(it);
		d->video.close();
		d->videoTex.reset();
		d->videoTexSrc.clear();
		d->videoShowing = false;
		d->videoAlone = false;
		d->shapes.clear();
		d->shapeBytes = 0;
		d->shapeKeys.clear();
		d->textKeys.clear();
		d->texts.clear();
	}

	void LayoutMenu::quiet()
	{
		d->videoAlone = false;
		trim();
		// (the video's decoder thread went on decoding at its frame rate behind the dark screens; the next frame drawn
		// after the wake starts it again, after its delay)
		d->video.close();
		d->videoTex.reset();
		d->videoTexSrc.clear();
		d->videoWant.clear();
		d->videoShowing = false;
	}

	void LayoutMenu::dataChanged()
	{
		d->videoAlone = false;
		d->rebuild();
		d->texts.clear();
	}

	namespace
	{
		const char* buttonName(rnds::UI::Button b)
		{
			switch (b)
			{
			case rnds::UI::LEFT: return "left";
			case rnds::UI::RIGHT: return "right";
			case rnds::UI::UP: return "up";
			case rnds::UI::DOWN: return "down";
			case rnds::UI::A: return "a";
			case rnds::UI::B: return "b";
			case rnds::UI::X: return "x";
			case rnds::UI::Y: return "y";
			case rnds::UI::L: return "l";
			case rnds::UI::R: return "r";
			}
			return "";
		}
	}

	bool LayoutMenu::press(Button b)
	{
		d->videoAlone = false;
		if (d->launchAt >= 0) return false;
		std::string v = mView == rnds::UI::HOME ? "home" : "library";
		auto& map = d->input[v];
		auto it = map.find(buttonName(b));
		// (the tabs home: L and R are the system tabs, whatever the theme's library keys say)
		const bool tabKey = d->tabs && mView == rnds::UI::LIBRARY && (b == rnds::UI::L || b == rnds::UI::R);
		if (it == map.end() && !tabKey) return false;
		std::string act = tabKey ? (b == rnds::UI::R ? "nextSystem" : "prevSystem") : it->second, arg;
		size_t colon = act.find(':');
		if (colon != std::string::npos) { arg = act.substr(colon + 1); act = act.substr(0, colon); }
		int n = d->count(), c = d->cursor();
		auto move = [&](int to)
		{
			if (n == 0) return false;
			if (d->wrap) to = ((to % n) + n) % n;
			else to = std::min(std::max(0, to), n - 1);
			if (to == c) return false;
			d->moveDir = to > c ? 1 : -1;
			if (d->wrap && std::abs(to - c) > n / 2) d->moveDir = -d->moveDir;
			if (mView == rnds::UI::HOME) { mSys = to; src->selectSystem(to); }
			else { mGame = to; src->selectGame(to); }
			// (a wrap's jump: the eased scroll goes the short way, as if it came from beside)
			if (d->wrap && std::abs(to - c) > n / 2) d->scroll += to > c ? n : -n;
			d->movedAt = d->now; cores::moved();
			return true;
		};
		auto launch = [&](int game)
		{
			d->launchGame = game;
			d->launchAt = d->now;
			d->cuesDone = 0;
			mView = rnds::UI::LAUNCH;
			d->enteredAt = d->now;
		};
		int k = arg.empty() ? 1 : std::max(1, atoi(arg.c_str()));
		if (act == "none") return false;
		// (E15) a button mapped to what the host does: "open:files", "settings", "search", "quick"
		if ((act == "open" && !arg.empty() && !isdigit((unsigned char)arg[0])) || act == "settings" || act == "search" || act == "quick")
			return request(arg.empty() ? act : act + ":" + arg);
		if (act == "prev") return move(c - k);
		if (act == "next") return move(c + k);
		if (act == "row-" || act == "row+")
		{
			// (E8) k rows up or down the list the cursor is on, in the same column: as many items as its columns (a grid's
			// "columns", else 1). Past the first or last row: that row (a short last row: its last item); with
			// behavior.wrap, round to the other end's row
			if (n == 0) return false;
			const int cols = d->rowCols(), rows = (n - 1) / cols + 1, r = c / cols;
			int to = r + (act == "row+" ? k : -k);
			to = d->wrap ? ((to % rows) + rows) % rows : std::min(std::max(0, to), rows - 1);
			return move(std::min(n - 1, to * cols + c % cols));
		}
		if (act == "first") return move(0);
		if (act == "last") return move(n - 1);
		if (mView == rnds::UI::HOME)
		{
			if (n == 0) return false;
			if (act == "open")
			{
				if (d->systems[c].app) { int g = src->openLibrary(c); mGame = g; d->rebuild(); launch(g); return true; }
				mGame = src->openLibrary(c);
				mView = rnds::UI::LIBRARY;
				d->rebuild();
				d->scroll = (float)mGame;
				d->enteredAt = d->now; d->moveDir = 1;
				return true;
			}
			if (act == "resume")
			{
				int g = src->resumeGame(c);
				if (g < 0) return false;
				mView = rnds::UI::LIBRARY;
				mGame = g;
				d->rebuild();
				d->scroll = (float)g;
				launch(g);
				return true;
			}
			if (act == "fav") { src->toggleSystemFav(c); d->rebuild(); return true; }
			return false;
		}
		if (act == "open" || act == "launch") { if (n == 0) return false; launch(c); return true; }
		if (act == "back" && d->tabs)
		{
			// (no home view to go back to) B is never a dead key on the tabs home (UX-MAP P-3): to this tab's first game,
			// then to the first tab
			if (n > 0 && c > 0) return move(0);
			if (d->tabSrc.empty() || d->tabSrc[0] == mSys) return false;
			const int to = d->tabSrc[0];
			src->backToHome();
			mSys = to;
			src->selectSystem(to);
			mGame = src->openLibrary(to);
			d->rebuild();
			d->scroll = (float)mGame;
			d->enteredAt = d->now; d->moveDir = -1;
			return true;
		}
		if (act == "back")
		{
			src->backToHome();
			mView = rnds::UI::HOME;
			d->rebuild();
			d->scroll = (float)mSys;
			d->enteredAt = d->now; d->moveDir = -1;
			return true;
		}
		if (act == "fav") { if (n == 0) return false; src->toggleGameFav(c); d->rebuild(); return true; }
		if (act == "prevSystem" || act == "nextSystem")
		{
			int ns = (int)d->systems.size(), dd = act == "nextSystem" ? 1 : -1, to = mSys;
			for (int i = 0; i < ns; i++)
			{
				to = (to + dd + ns) % ns;
				if (d->tabs ? d->tabOf(to) >= 0 : !d->systems[to].app) break;
			}
			if (to == mSys) return false;
			src->backToHome();
			mSys = to;
			src->selectSystem(to);
			mGame = src->openLibrary(to);
			d->rebuild();
			d->scroll = (float)mGame;
			d->enteredAt = d->now; d->moveDir = dd;
			return true;
		}
		return false;
	}

	bool LayoutMenu::touch(int screen, float x, float y, bool down)
	{
		d->videoAlone = false;
		if (d->launchAt >= 0) return false;
		if (down)
		{
			mDown = true; downX = x; downY = y; downScreen = screen; swipeX = x; swiped = 0; downAt = d->now;
			dragAxis = 0; dragRowH = 0; dragY0 = dragY1 = y; dragT0 = dragT1 = d->clockNow();	// (the engine's clock: the script's in the tests)
			return false;
		}
		if (!mDown) return false;
		mDown = false;
		// (a swipe: the selection moved with the finger, nothing tapped. A quick flick that didn't reach a game's width:
		// one game on, the way it went)
		if (swiped)
		{
			// (a drag up or down: a flick goes on - its last 80 ms or so: about a row for each 0.5 device px per ms)
			if (dragAxis == 2 && dragRowH > 0)
			{
				const double dt = std::max(1.0, d->clockNow() - dragT0);
				const float v = (float)((dragY0 - y) / dt);	// (device px per ms; up the screen: on down the list)
				if (d->clockNow() - dragT1 < 120 && std::fabs(v) > 0.6f * d->s)
					dragRows(y, (int)std::lround(std::min(8.0f, std::fabs(v) * 220 / dragRowH)) * (v > 0 ? 1 : -1));
			}
			swiped = 0;
			return true;
		}
		if (screen == downScreen && screen == 1 && (mView == rnds::UI::LIBRARY || mView == rnds::UI::HOME) && d->now - downAt < 300 &&
			std::fabs(x - downX) > 40 * d->s && std::fabs(x - downX) > 2 * std::fabs(y - downY))
			return press(x < downX ? rnds::UI::RIGHT : rnds::UI::LEFT);
		// a drag up or down over the list the cursor is on (E3): the cursor a row on for each row's height dragged (a
		// grid's row: the theme's "down" step, next:4 in Peel), so the list scrolls with the finger. Sideways or short:
		// a tap's, or nothing
		if (screen == downScreen && std::fabs(y - downY) > 48 * d->s && std::fabs(y - downY) > std::fabs(x - downX))
		{
			const std::string src0 = mView == rnds::UI::HOME ? "systems" : "games";
			float rowH = 0;
			for (const Impl::Hit& h : d->hits)
				if (h.screen == screen && h.source == src0 && h.x0 <= downX && downX < h.x1 && h.y0 <= downY && downY < h.y1) { rowH = h.y1 - h.y0; break; }
			if (rowH <= 0) return false;	// (not on the list)
			int step = 1;
			auto& map = d->input[mView == rnds::UI::HOME ? "home" : "library"];
			auto dn = map.find("down");
			if (dn != map.end()) step = std::max(1, d->stepOf(dn->second));
			const int rows = std::max(1, (int)std::lround(std::fabs(y - downY) / rowH));
			const int n = d->count(), c = d->cursor();
			if (n <= 0) return false;
			const int to = std::min(n - 1, std::max(0, c + (y < downY ? 1 : -1) * rows * step));
			if (to == c) return false;
			if (mView == rnds::UI::HOME) { mSys = to; src->selectSystem(to); }
			else { mGame = to; src->selectGame(to); }
			d->moveDir = to > c ? 1 : -1;
			d->movedAt = d->now;
			return true;
		}
		if (screen != downScreen || std::fabs(x - downX) > 24 * d->s || std::fabs(y - downY) > 24 * d->s) return false;
		// the topmost thing under the finger: the last drawn
		for (auto it = d->hits.rbegin(); it != d->hits.rend(); ++it)
		{
			const Impl::Hit& h = *it;
			if (h.screen != screen || x < h.x0 || x >= h.x1 || y < h.y0 || y >= h.y1) continue;
			std::string act = h.action;
			if (act.compare(0, 4, "key:") == 0) act = act.substr(4);
			if (!act.empty())
			{
				std::string a = act;
				for (auto& ch : a) ch = (char)tolower((unsigned char)ch);
				// the selected game's whole achievements list (the host opens it: Source::openAchievements)
				if (a == "achievements")
				{
					if (mView != rnds::UI::LIBRARY || mGame < 0 || mGame >= src->gameCount()) continue;
					src->openAchievements(mGame);
					return true;
				}
				// the Friends page (the host opens it: Source::openFriends); nothing where there is none
				if (a == "friends")
				{
					if (rnds::friendsOnline < -1) continue;
					src->openFriends();
					return true;
				}
				static const std::map<std::string, Button> btn = { { "a", rnds::UI::A }, { "b", rnds::UI::B }, { "x", rnds::UI::X }, { "y", rnds::UI::Y },
					{ "l", rnds::UI::L }, { "r", rnds::UI::R }, { "left", rnds::UI::LEFT }, { "right", rnds::UI::RIGHT }, { "up", rnds::UI::UP }, { "down", rnds::UI::DOWN } };
				auto b = btn.find(a);
				if (b != btn.end()) return press(b->second);
				// (E15) what the host does: a system's page or shelf, Settings, search, the quick menu (Start and Select's
				// taps are the menu's Settings and search: they were dead taps before)
				if (request(a == "start" ? "settings" : a == "select" ? "search" : act)) return true;
				continue;
			}
			bool homeList = h.source == "systems" && mView == rnds::UI::HOME, gameList = h.source == "games" && mView == rnds::UI::LIBRARY;
			if (!homeList && !gameList) continue;
			int c = d->cursor();
			if (h.index == c) return press(rnds::UI::A);
			if (homeList) { mSys = h.index; src->selectSystem(h.index); }
			else { mGame = h.index; src->selectGame(h.index); }
			d->moveDir = h.index > c ? 1 : -1;
			d->movedAt = d->now; cores::moved();
			return true;
		}
		return false;
	}

	// a finger moving on the bottom screen in a list (the games, the systems): the selection follows it, one entry for
	// each shelf step it moves (left: the next one, as the shelf slides that way), as long as it moves more across than
	// up and down. The owner's Thor, 2026-11-23: "you should be able to swipe between games on the bottom screen"
	bool LayoutMenu::dragRows(float y, int extra)
	{
		const int n = d->count(), c = d->cursor();
		if (n <= 0 || dragRowH <= 0) return false;
		const int rows = (int)std::lround((downY - y) / dragRowH) + extra;	// (the finger up the screen: on down the list)
		const int to = std::min(n - 1, std::max(0, dragBase + rows * dragStep));
		if (to == c) return false;
		if (mView == rnds::UI::HOME) { mSys = to; src->selectSystem(to); }
		else { mGame = to; src->selectGame(to); }
		d->moveDir = to > c ? 1 : -1;
		d->movedAt = d->now;
		swiped++;
		return true;
	}

	bool LayoutMenu::touchMove(int screen, float x, float y)
	{
		if (!mDown || screen != downScreen || screen != 1 || d->launchAt >= 0) return false;
		if (mView != rnds::UI::LIBRARY && mView != rnds::UI::HOME) return false;
		// which way the drag goes, once it has gone 24 px: up and down a list it moves the list under the finger, a row for
		// each row's height (the list's own eased scroll makes that smooth), across it is the shelf's swipe below
		if (dragAxis == 0)
		{
			const float ax = std::fabs(x - downX), ay = std::fabs(y - downY);
			if (ay > 24 * d->s && ay > ax)
			{
				dragAxis = 3;
				const std::string src0 = mView == rnds::UI::HOME ? "systems" : "games";
				for (const Impl::Hit& h : d->hits)
					if (h.screen == screen && h.source == src0 && h.x0 <= downX && downX < h.x1 && h.y0 <= downY && downY < h.y1) { dragRowH = h.y1 - h.y0; break; }
				if (dragRowH > 0)
				{
					auto& map = d->input[mView == rnds::UI::HOME ? "home" : "library"];
					auto dn = map.find("down");
					dragStep = dn != map.end() ? std::max(1, d->stepOf(dn->second)) : 1;
					dragBase = d->cursor();
					dragAxis = 2;
				}
			}
			else if (ax > 24 * d->s && ax >= 2 * ay) dragAxis = 1;
			else return false;
		}
		if (dragAxis == 2)
		{
			const double t = d->clockNow();
			if (t - dragT1 > 40) { dragY0 = dragY1; dragT0 = dragT1; }	// (the samples for a flick: the last ~40-80 ms)
			dragY1 = y; dragT1 = t;
			return dragRows(y, 0);
		}
		if (dragAxis != 1) return false;
		if (!swiped && std::fabs(x - downX) < 2 * std::fabs(y - downY)) return false;
		const float step = 128 * d->s;	// (the Thor OLED shelf's tile pitch, 248 of its 1240 px, on a 640 px panel: the games move with the finger)
		bool moved = false;
		while (x - swipeX <= -step) { swipeX -= step; moved |= press(rnds::UI::RIGHT); swiped++; }
		while (x - swipeX >= step) { swipeX += step; moved |= press(rnds::UI::LEFT); swiped++; }
		return moved;
	}

	bool LayoutMenu::request(const std::string& act)
	{
		if (act == "settings" || act == "search" || act == "quick") { mRequest = act; return true; }
		if (act.compare(0, 5, "open:") == 0 && act.size() > 5) { mRequest = act; return true; }
		return false;
	}

	void LayoutMenu::update(double t)
	{
		double dt = d->last > 0 ? std::max(0.0, t - d->last) : 16;	// (a long gap: nothing moved meanwhile, it arrives)
		d->last = t;
		d->now = t;
		d->nowMono = monoMs();
		if (d->start < 0) d->start = t;
		if (d->inputAt < 0) d->inputAt = t;	// (untouched since it started)
		d->take();
		d->clock = src->clockText();
		d->date = src->dateText();
		{
			// the day of the week ("Thu"), beside the date
			static const char* const DAYS[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
			const char* fixed = getenv("BANANA_NOW");	// (the clock's own: the tests' fixed time)
			time_t tt = fixed && *fixed ? (time_t)atoll(fixed) : time(nullptr);
			struct tm lt;
			static const char* const MONTHS[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
			const bool ok = localtime_r(&tt, &lt) != nullptr;
			d->day = ok ? DAYS[lt.tm_wday % 7] : "";
			d->month = ok ? MONTHS[lt.tm_mon % 12] : "";
			d->monthDay = ok ? lt.tm_mday : 0;
		}
		float to = (float)d->cursor();
		float k = rnds::reducedMotion ? 1 : 1 - (float)std::exp(-dt / std::max(1.0, d->scrollMs));	// (Motion Reduced: the list there at once)
		d->scroll += (to - d->scroll) * k;
		if (std::fabs(to - d->scroll) < 0.002f) d->scroll = to;
		if (d->launchAt >= 0)
		{
			while (d->cuesDone < d->cues.size() && t - d->launchAt >= d->cues[d->cuesDone].second) src->cue(d->cues[d->cuesDone++].first);
			if (t - d->launchAt >= d->launchLen())
			{
				// (the launch animation after a shortened launch: the theme's cues still to come played now, as it starts)
				while (d->cuesDone < d->cues.size()) src->cue(d->cues[d->cuesDone++].first);
				d->launchAt = -1;
				mView = rnds::UI::LIBRARY;
				src->launch(d->launchGame);	// the main loop starts it (the library's pending launch)
			}
		}
	}

	void LayoutMenu::render() { d->render(); }
	bool LayoutMenu::renderVideoFrame() { return d->videoFrame(animating()); }
	bool LayoutMenu::drawnBox(DrawnBox& out) const
	{
		if (d->drawn.screen < 0 || !d->drawn.tex) return false;
		out = d->drawn;
		return true;
	}
	void LayoutMenu::setLaunchFx(bool on) { d->launchFx = on; }
	bool LayoutMenu::launchFx() const { return d->fxOn(); }
	void LayoutMenu::renderLaunchEnd(bool withBox)
	{
		const View v = mView;
		const double at = d->launchAt;
		mView = rnds::UI::LAUNCH;
		d->launchAt = d->now - d->launchLen();
		d->hideBox = !withBox;
		d->render();
		d->hideBox = false;
		d->launchAt = at;
		mView = v;
	}
	bool LayoutMenu::setSaver(bool on)
	{
		d->videoAlone = false;
		if (on && d->screens.find("saver.top") == d->screens.end() && d->screens.find("saver.bottom") == d->screens.end()) return false;
		if (on && !d->saver) d->saverAt = d->now;
		d->saver = on;
		return true;
	}
	bool LayoutMenu::renderChrome(const std::string& name, int screen) { return d->renderChrome(name, screen); }

	bool LayoutMenu::animating() const
	{
		return std::fabs(d->scroll - (float)d->cursor()) > 0.002f || d->launchAt >= 0 || d->smoothMoving ||
			d->now - std::max(d->movedAt, d->enteredAt) < d->settleMs;
	}

	int LayoutMenu::nextWake() const
	{
		if (animating()) return 0;
		{
			std::lock_guard<std::mutex> l(jm);
			if (!d->done.empty()) return 0;
		}
		int w = d->videoWake();
		if (ra::changed()) return 0;
		auto sooner = [&w](int v) { if (v >= 0 && (w < 0 || v < w)) w = v; };
		if (d->raWorking) sooner(250);
		// (a box's sway: its own frame, or with a video playing, the video's next one - drawn whole when the sway is due -
		// so the two don't each cost a frame)
		if (d->boxWakeAt >= 0 && !(d->videoShowing && w >= 0)) sooner(std::max(0, (int)std::ceil(d->boxWakeAt - monoMs())));
		// (the screensaver at its own rate, behavior.saverFps: PERF-01)
		const double t = d->clockNow(), paced = d->lastFrame + 1000.0 / (d->saver ? d->saverFps : d->fps) - t;
		if (d->dlWatch) { if (d->dlChanged()) return 0; sooner(1000); }	// (a download's bar, E5)
		if (d->usedTime) sooner(std::max(0, (int)paced));
		// E10: a frame when the idle time comes, the fade's frames, then nothing
		if (d->usedIdle && !d->saver) sooner(d->idleWake(t, d->idleDrawn, paced));
		if (d->usedSaverStep)
		{
			// (E11: Motion Reduced: the screensaver's next step)
			const double since = d->now - d->saverAt;
			sooner(std::max(1, (int)std::ceil(Impl::SAVER_STEP_MS - std::fmod(std::max(0.0, since), Impl::SAVER_STEP_MS))));
		}
		return w;
	}

	bool LayoutMenu::input(double t)
	{
		const bool was = (d->usedIdle || idleDim(0, t) < 1 || idleDim(1, t) < 1) && d->idleFor(t) >= d->idleMs;
		d->inputAt = t;
		return was;
	}
	double LayoutMenu::idleFor(double t) const { return d->idleFor(t); }
	float LayoutMenu::idleDim(int screen, double t) const
	{
		const float k = d->idleDimK[screen & 1];
		return k >= 1 ? 1.0f : 1.0f - (1.0f - k) * (float)d->idleProgress(t);
	}
	int LayoutMenu::idleDimWake(double t) const
	{
		if (d->idleDimK[0] >= 1 && d->idleDimK[1] >= 1) return -1;
		const double i = d->idleFor(t), end = d->idleMs + d->idleFadeMs;
		if (i < d->idleMs) return (int)std::ceil(d->idleMs - i);
		if (i >= end) return -1;
		// the fade's frames on a grid of 1000 / fps ms from idleMs, the last at its end: the same times whatever else
		// wakes the host's loop meanwhile (it keeps no frame time of the engine's pages here)
		const double step = 1000.0 / d->fps, next = std::min(end, d->idleMs + (std::floor((i - d->idleMs) / step) + 1) * step);
		return std::max(1, (int)std::ceil(next - i));
	}
	void LayoutMenu::freezeClock(bool on) { d->frozen = on; }

	bool LayoutMenu::workOnce() { return d->work(); }
}
