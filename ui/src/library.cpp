#include "library.h"
#include <vector>
#include "theme.h"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>
#include <glob.h>
#include <map>
#include <mutex>
#include <unordered_map>
#include "../rnds/RndsRaster.h"
#include "../third_party/stb_image_write.h"

namespace banana
{
	static std::string trim(const std::string& s)
	{
		size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
		return a == std::string::npos ? "" : s.substr(a, b - a + 1);
	}

	static std::string lower(std::string s)
	{
		for (auto& c : s) c = (char)tolower((unsigned char)c);
		return s;
	}

	static bool exists(const std::string& p)
	{
		struct stat st;
		return !p.empty() && stat(p.c_str(), &st) == 0;
	}

	static std::string readLine(const std::string& path)
	{
		std::ifstream f(path);
		std::string s;
		std::getline(f, s);
		return trim(s);
	}

	// a name as the engine shows it: no file-name leftovers ("(USA, Europe)", "[!]", underscores), as ROCKNIXDS does
	static std::string cleanTitle(std::string t)
	{
		for (auto& c : t) if (c == '_') c = ' ';
		std::string r = trim(t);
		for (;;)
		{
			if (r.size() < 3) break;
			char e = r.back();
			char o = e == ')' ? '(' : (e == ']' ? '[' : 0);
			if (!o) break;
			size_t at = r.rfind(o);
			if (at == std::string::npos || at == 0) break;
			std::string rest = trim(r.substr(0, at));
			if (rest.empty()) break;
			r = rest;
		}
		return r.empty() ? trim(t) : r;
	}

	static std::string fmtTime(long secs)
	{
		long h = secs / 3600, m = (secs % 3600) / 60;
		char b[32];
		if (h > 0) snprintf(b, sizeof b, "%ldh %02ldm", h, m);
		else snprintf(b, sizeof b, "%ldm", m);
		return b;
	}

	static std::string relDay(time_t t)
	{
		if (t <= 0) return "Never";
		time_t now = time(nullptr);
		struct tm a, b;
		localtime_r(&t, &a);
		localtime_r(&now, &b);
		struct tm da = a, db = b;
		da.tm_hour = db.tm_hour = 12; da.tm_min = db.tm_min = 0; da.tm_sec = db.tm_sec = 0;
		long days = (long)std::lround(difftime(mktime(&db), mktime(&da)) / 86400.0);
		static const char* wd[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
		static const char* mo[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
		if (days <= 0) return "Today";
		if (days == 1) return "Yesterday";
		if (days < 7) return wd[a.tm_wday];
		if (days < 14) return "Last week";
		char buf[32];
		if (days < 330) snprintf(buf, sizeof buf, "%s %d", mo[a.tm_mon], a.tm_mday);
		else snprintf(buf, sizeof buf, "%s %d", mo[a.tm_mon], a.tm_year + 1900);
		return buf;
	}

	// ---- gamelist.xml: just the fields the shelf shows -------------------------------------------------------------
	// the order a list is in: the sort title where there is one, else the title, without case
	static std::string sortKey(const Game& g) { return lower(g.sort.empty() ? g.title : g.sort); }

	struct GlEntry { std::string name, sortname, genre, date, image, thumb, cart, boxback, video, desc, marquee, wheel; };
	// The box art of a gamelist.xml entry. Scrapers disagree on which tag holds it (Skraper / ES: <thumbnail> the box,
	// <image> a screenshot; ROCKNIX's own lists: <image> the box, <thumbnail> the title screen), so the picture's folder
	// or name decides: one in a box folder first, a title screen or screenshot only when there's nothing else.
	static bool lowerHas(const std::string& p, std::initializer_list<const char*> words)
	{
		std::string l = p;
		for (char& c : l) c = (char)tolower((unsigned char)c);
		for (const char* w : words) if (l.find(w) != std::string::npos) return true;
		return false;
	}
	static std::string gamelistBox(const std::string& thumb, const std::string& image)
	{
		auto boxy = [](const std::string& p) { return lowerHas(p, { "/box/", "/boxart/", "/boxarts/", "/box2d/", "/covers/", "/cover/", "-box.", "-boxart.", "-thumb.", "-cover." }); };
		auto screen = [](const std::string& p) { return lowerHas(p, { "/label/", "/labels/", "/title/", "/titles/", "/titlescreens/", "/screenshot", "/snap", "/images/screens", "-image.", "-title.", "-screenshot.", "-snap." }); };
		const bool t = exists(thumb), i = exists(image);
		if (t && boxy(thumb)) return thumb;
		if (i && boxy(image)) return image;
		if (t && !screen(thumb)) return thumb;
		if (i && !screen(image)) return image;
		return t ? thumb : i ? image : "";
	}

	// a character as UTF-8 (a numeric entity's; one no text can hold: U+FFFD)
	static void putUtf8(std::string& r, unsigned long c)
	{
		if (c == 0 || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) c = 0xfffd;
		if (c < 0x80) r += (char)c;
		else if (c < 0x800) { r += (char)(0xc0 | c >> 6); r += (char)(0x80 | (c & 0x3f)); }
		else if (c < 0x10000) { r += (char)(0xe0 | c >> 12); r += (char)(0x80 | ((c >> 6) & 0x3f)); r += (char)(0x80 | (c & 0x3f)); }
		else { r += (char)(0xf0 | c >> 18); r += (char)(0x80 | ((c >> 12) & 0x3f)); r += (char)(0x80 | ((c >> 6) & 0x3f)); r += (char)(0x80 | (c & 0x3f)); }
	}

	// a tag's text, its entities decoded: the five named ones and numeric ones, a CDATA section as it is; an entity it
	// doesn't know stays as written
	static std::string xmlText(const std::string& block, const char* tag)
	{
		std::string open = std::string("<") + tag + ">", close = std::string("</") + tag + ">";
		size_t a = block.find(open);
		if (a == std::string::npos) return "";
		a += open.size();
		size_t b = block.find(close, a);
		if (b == std::string::npos) return "";
		std::string r;
		r.reserve(b - a);
		static const std::pair<const char*, char> ents[] = { { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' } };
		static const char cdata[] = "<![CDATA[";
		for (size_t i = a; i < b;)
		{
			const char ch = block[i];
			if (ch == '<' && !block.compare(i, sizeof cdata - 1, cdata))
			{
				// a CDATA section: as it is, nothing decoded in it
				size_t e = block.find("]]>", i + sizeof cdata - 1);
				if (e == std::string::npos || e > b) e = b;
				r.append(block, i + sizeof cdata - 1, e - (i + sizeof cdata - 1));
				i = std::min(b, e + 3);
				continue;
			}
			if (ch == '&')
			{
				bool hit = false;
				for (auto& e : ents)
					if (!block.compare(i, strlen(e.first), e.first)) { r += e.second; i += strlen(e.first); hit = true; break; }
				if (hit) continue;
				// a numeric one: &#39; &#x2019; &#10; (scrapers write apostrophes, dashes and line breaks so)
				if (i + 2 < b && block[i + 1] == '#')
				{
					const bool hex = block[i + 2] == 'x' || block[i + 2] == 'X';
					size_t d = i + (hex ? 3 : 2), e = d;
					while (e < b && e - d < 8 && (hex ? isxdigit((unsigned char)block[e]) : isdigit((unsigned char)block[e]))) e++;
					if (e > d && e < b && block[e] == ';')
					{
						putUtf8(r, strtoul(block.substr(d, e - d).c_str(), nullptr, hex ? 16 : 10));
						i = e + 1;
						continue;
					}
				}
			}
			r += ch;
			i++;
		}
		return trim(r);
	}

	// (E16) a description as the hero shows it: plain text on one line (line breaks and runs of spaces one space, control
	// characters gone) and at most 400 characters (characters, not bytes: none is cut in two). A longer one is cut back to
	// the end of a word (one in its last quarter) and ends in "…"
	static std::string plainDesc(const std::string& s)
	{
		static const size_t most = 400;
		std::string r;
		r.reserve(std::min<size_t>(s.size(), most * 4));
		std::vector<size_t> starts;	// where each character starts in r
		bool space = false, more = false;
		for (size_t i = 0; i < s.size(); i++)
		{
			const unsigned char c = (unsigned char)s[i];
			if (c < 0x20 || c == 0x7f || c == ' ') { space = !r.empty(); continue; }
			if ((c & 0xc0) == 0x80) { if (!r.empty()) r += (char)c; continue; }	// (the rest of a character)
			if (starts.size() + (space ? 1 : 0) >= most) { more = true; break; }
			if (space) { starts.push_back(r.size()); r += ' '; space = false; }
			starts.push_back(r.size());
			r += (char)c;
		}
		if (!more) return r;
		// (a character left for the "…")
		size_t cut = starts.size() >= most ? starts[most - 1] : r.size();
		size_t word = r.rfind(' ', cut);
		if (word != std::string::npos && word > cut * 3 / 4) cut = word;
		r.resize(cut);
		while (!r.empty() && strchr(" ,;:-", r.back())) r.pop_back();
		return r + "…";
	}

	static std::map<std::string, GlEntry> readGamelist(const std::string& dir)
	{
		std::map<std::string, GlEntry> out;
		std::ifstream f(dir + "/gamelist.xml");
		if (!f) return out;
		std::stringstream ss;
		ss << f.rdbuf();
		std::string x = ss.str();
		size_t at = 0;
		auto rel = [&dir](std::string p)
		{
			if (p.empty()) return p;
			if (p.compare(0, 2, "./") == 0) return dir + "/" + p.substr(2);
			if (p[0] != '/') return dir + "/" + p;
			return p;
		};
		while ((at = x.find("<game", at)) != std::string::npos)
		{
			size_t end = x.find("</game>", at);
			if (end == std::string::npos) break;
			std::string b = x.substr(at, end - at);
			at = end + 7;
			std::string path = xmlText(b, "path");
			if (path.compare(0, 2, "./") == 0) path = path.substr(2);
			if (path.empty()) continue;
			GlEntry e;
			e.name = xmlText(b, "name"); e.sortname = xmlText(b, "sortname"); e.genre = xmlText(b, "genre"); e.date = xmlText(b, "releasedate");
			e.image = rel(xmlText(b, "image")); e.thumb = rel(xmlText(b, "thumbnail")); e.video = rel(xmlText(b, "video"));
			e.cart = rel(xmlText(b, "cartridge")); e.boxback = rel(xmlText(b, "boxback"));
			// (E16) the description, and the game's logo (ES's, Batocera's and ROCKNIX's lists: <marquee>, or <wheel>)
			e.desc = plainDesc(xmlText(b, "desc")); e.marquee = rel(xmlText(b, "marquee")); e.wheel = rel(xmlText(b, "wheel"));
			out[path] = e;
		}
		return out;
	}

	// A gamelist picture in SVG (ROCKNIX's Tools list: /storage/.config/modules/images/*.svg), which the menu can't
	// decode: drawn once to <data>/cache/svg/<hash of path, time>.png by ImageMagick in the background (one at a time,
	// niced, behind a lock), "" until that is there - the next scan picks it up. Not SVG: the path as it is
	static std::string svgBox(const std::string& dataDir, const std::string& pic)
	{
		if (pic.size() < 5 || lower(pic.substr(pic.size() - 4)) != ".svg") return pic;
		// (BANANA_NO_SVG: a run that only takes a picture - Settings' theme thumbnails, each with a data folder of its own,
		// whose cache starts empty: every Tools icon was converted again per theme, in the background, all at once - the
		// Thor's load went to 24 with the Themes gallery open, 2026-12-01)
		if (getenv("BANANA_NO_SVG")) return "";
		struct stat ps;
		if (stat(pic.c_str(), &ps) != 0) return "";
		const std::string dir = dataDir + "/cache/svg";
		char name[48];
		snprintf(name, sizeof name, "%016llx-%lld.png", (unsigned long long)std::hash<std::string>()(pic), (long long)ps.st_mtime);
		const std::string out = dir + "/" + name;
		struct stat os;
		if (stat(out.c_str(), &os) == 0) return os.st_size > 0 ? out : "";
		static std::mutex lock;
		static std::set<std::string> asked;	// (one conversion per picture per run of the menu)
		{
			std::lock_guard<std::mutex> l(lock);
			if (!asked.insert(out).second) return "";
		}
		static const bool have = system("command -v magick >/dev/null 2>&1") == 0;
		if (!have) return "";
		if ((mkdir((dataDir + "/cache").c_str(), 0755) && errno != EEXIST) || (mkdir(dir.c_str(), 0755) && errno != EEXIST)) return "";
		auto q = [](const std::string& v) { std::string r = "'"; for (char c : v) { if (c == '\'') r += "'\\''"; else r += c; } return r + "'"; };
		const std::string cmd = "(flock " + q(dir + "/.lock") + " nice -n 19 magick -background none -density 300 " + q(pic) +
			" -resize 512x512 " + q("png32:" + out + ".tmp") + " && mv -f " + q(out + ".tmp") + " " + q(out) + ") </dev/null >/dev/null 2>&1 &";
		if (system(cmd.c_str()) != 0) {}
		return "";
	}

	// ---- setup ------------------------------------------------------------------------------------------------------
	// A DS game with no box art: its own icon (the banner's 32x32, as the bottom screen's cartridge shows it) drawn up
	// with hard pixel edges to the cover's size on this panel (the cover frame is 214 CSS px wide, 1.6x on the RG DS
	// Plus's 1024x768), written once to <data>/cache/icons, so the top screen's cover and the home screen's
	// last-played cartridge show the game instead of the system's console. "" when the ROM has no icon.
	// Its cache name has the ROM's whole path (a hash), size and time: two games of one name in two folders or on two
	// cards each have their own, and a ROM replaced under its name is read again. Worked out once per scan per ROM (a
	// stat of the card each time the top screen asks otherwise).
	static std::mutex iconNamesLock;
	static std::unordered_map<std::string, std::string> iconNames;	// the ROM's path -> its cache name, "" when it can't be read
	static void forgetIconNames() { std::lock_guard<std::mutex> l(iconNamesLock); iconNames.clear(); }
	static std::string iconName(const std::string& rom)
	{
		std::lock_guard<std::mutex> l(iconNamesLock);
		auto known = iconNames.find(rom);
		if (known != iconNames.end()) return known->second;
		struct stat rs;
		if (stat(rom.c_str(), &rs) != 0) return "";	// (not remembered: a card that comes back)
		// the file's name for whoever looks in the folder, cut on a character's start to leave room in a name (255 bytes)
		std::string base = rom.substr(rom.find_last_of('/') + 1);
		if (base.size() > 160)
		{
			size_t cut = 160;
			while (cut > 0 && ((unsigned char)base[cut] & 0xc0) == 0x80) cut--;
			base.resize(cut);
		}
		for (char& c : base) if (c == '\\') c = '_';
		uint64_t h = 0xcbf29ce484222325ULL;	// FNV-1a
		for (unsigned char c : rom) { h ^= c; h *= 0x100000001b3ULL; }
		char tail[80];
		snprintf(tail, sizeof tail, ".%016llx.%llx.%llx", (unsigned long long)h, (unsigned long long)rs.st_size, (unsigned long long)rs.st_mtime);
		return iconNames[rom] = base + tail;
	}

	static std::string romIconCover(const std::string& dataDir, const std::string& rom)
	{
		static int size = 0;
		if (!size)
		{
			int w = 640;
			glob_t g;
			if (!glob("/sys/class/drm/card*-DSI-*/modes", 0, nullptr, &g))
			{
				for (size_t i = 0; i < g.gl_pathc && w == 640; i++)
					if (FILE* f = fopen(g.gl_pathv[i], "r")) { int a, b; if (fscanf(f, "%dx%d", &a, &b) == 2 && a > 0) w = a; fclose(f); }
				globfree(&g);
			}
			size = (int)std::lround(214.0 * w / 640);
		}
		std::string name = iconName(rom);
		if (name.empty()) return "";
		std::string dir = dataDir + "/cache/icons", out = dir + "/" + name + "." + std::to_string(size) + ".png";
		struct stat st;
		if (!stat(out.c_str(), &st)) return st.st_size > 0 ? out : "";
		// (this icon's picture under the name it had before the path and time were in it: gone)
		unlink((dir + "/" + rom.substr(rom.find_last_of('/') + 1) + "." + std::to_string(size) + ".png").c_str());
		rnds::Bitmap ic = rnds::romIcon(rom);
		if (mkdir((dataDir + "/cache").c_str(), 0755) && errno != EEXIST) return "";
		if (mkdir(dir.c_str(), 0755) && errno != EEXIST) return "";
		if (ic.empty() || ic.alpha || ic.px.size() < (size_t)ic.w * ic.h * 4)
		{
			if (FILE* f = fopen(out.c_str(), "w")) fclose(f);	// (an empty file: no icon, asked once)
			return "";
		}
		std::vector<uint8_t> big((size_t)size * size * 4);
		for (int y = 0; y < size; y++)
			for (int x = 0; x < size; x++)
				memcpy(&big[((size_t)y * size + x) * 4], &ic.px[((size_t)(y * ic.h / size) * ic.w + x * ic.w / size) * 4], 4);
		std::string tmp = out + ".tmp";
		if (!stbi_write_png(tmp.c_str(), size, size, 4, big.data(), size * 4) || rename(tmp.c_str(), out.c_str())) { unlink(tmp.c_str()); return ""; }
		return out;
	}
	static bool isDsRom(const std::string& path, const std::string& system)
	{
		std::string ext = path.substr(path.rfind('.') + 1);
		for (char& c : ext) c = (char)tolower((unsigned char)c);
		return ext == "nds" || (ext == "zip" && system == "nds");
	}

	// a system's folder: under the card's roms, or an absolute path (an app shipped with the system, whose one entry
	// is in /usr/share/banana/apps/<id>)
	static std::string folderPath(const std::string& romRoot, const std::string& folder)
	{
		return !folder.empty() && folder[0] == '/' ? folder : romRoot + "/" + folder;
	}

	Library::Library(const std::string& conf, const std::string& roms, const std::string& data, const std::string& a)
		: confPath(conf), romRoot(roms), dataDir(data), assets(a)
	{
		loadDefs();
		loadLooks();
	}

	// systems.conf: [id] sections of key = value (name, maker, folder, ext, run, perf, always, flat, changed)
	void Library::loadDefs()
	{
		defs.clear();
		std::ifstream f(confPath);
		std::string ln;
		SystemDef* cur = nullptr;
		while (std::getline(f, ln))
		{
			ln = trim(ln);
			if (ln.empty() || ln[0] == '#') continue;
			if (ln[0] == '[' && ln.back() == ']')
			{
				defs.push_back(SystemDef());
				cur = &defs.back();
				cur->id = cur->folder = lower(ln.substr(1, ln.size() - 2));
				continue;
			}
			size_t eq = ln.find('=');
			if (!cur || eq == std::string::npos) continue;
			std::string k = trim(ln.substr(0, eq)), v = trim(ln.substr(eq + 1));
			if (k == "name") cur->name = v;
			else if (k == "maker") cur->maker = v;
			else if (k == "folder") cur->folder = v;
			else if (k == "run") cur->run = v;
			else if (k == "perf") cur->perf = v;
			else if (k == "always") cur->always = v == "yes" || v == "1" || v == "true";
			else if (k == "flat") cur->flat = v == "yes" || v == "1" || v == "true";
			else if (k == "background") cur->background = v == "yes" || v == "1" || v == "true";
			else if (k == "changed") cur->changed = v;
			else if (k == "ext")
			{
				std::istringstream is(v);
				std::string e;
				while (is >> e) cur->exts.push_back(lower(e[0] == '.' ? e.substr(1) : e));
			}
		}
		// the menu's own Files page on a user's copy too: banana/systems.conf replaces this file, and one made before
		// Files came has no [files] (no way to it otherwise). A [files] of the user's own is taken as it is (an empty
		// folder and always = no hide the tile)
		if (std::none_of(defs.begin(), defs.end(), [](const SystemDef& d) { return d.id == "files" || d.run == "banana:files"; }))
		{
			SystemDef d;
			d.id = "files"; d.name = "Files"; d.maker = "Banana"; d.folder = "/usr/share/banana/apps/files";
			d.exts = { "app" }; d.run = "banana:files"; d.always = true;
			defs.push_back(d);
		}
	}

	// the theme's systems.cfg, read the way ROCKNIXDS reads it (RndsEs.cpp)
	void Library::loadLooks()
	{
		looks.clear();
		std::ifstream f(assets + "/systems.cfg");
		std::string ln;
		while (std::getline(f, ln))
		{
			if (ln.empty() || ln[0] == '#') continue;
			if (ln[0] == '@')
			{
				size_t hash = ln.rfind('#');
				if (hash == std::string::npos) continue;
				Look mk;
				mk.accent = rnds::Color::hex((uint32_t)strtoul(ln.c_str() + hash + 1, nullptr, 16));
				mk.hasAccent = true;
				looks["@" + lower(trim(ln.substr(1, hash - 1)))] = mk;
				continue;
			}
			std::istringstream is(ln);
			std::string names, icon, accent, maker;
			is >> names >> icon >> accent;
			std::getline(is, maker);
			maker = trim(maker);
			Look look;
			// (year=NNNN: the system's first release, from the cards' table - tools/system-icons/map.tsv - the menu's one
			// source of systems' years: sys.year)
			size_t yr = maker.find("year=");
			if (yr != std::string::npos && (yr == 0 || maker[yr - 1] == ' ' || maker[yr - 1] == '\t'))
			{
				size_t end = maker.find_first_of(" \t", yr);
				look.year = maker.substr(yr + 5, end == std::string::npos ? std::string::npos : end - yr - 5);
				maker = trim(maker.substr(0, yr) + (end == std::string::npos ? "" : maker.substr(end)));
			}
			look.icon = icon == "-" ? "" : assets + "/icons/" + icon;
			if (accent.size() == 7 && accent[0] == '#')
			{
				look.accent = rnds::Color::hex((uint32_t)strtoul(accent.c_str() + 1, nullptr, 16));
				look.hasAccent = true;
			}
			if (maker.size() >= 5 && maker.compare(maker.size() - 5, 5, "[app]") == 0)
			{
				look.app = true;
				maker = trim(maker.substr(0, maker.size() - 5));
			}
			look.maker = maker;
			std::stringstream ns(names);
			std::string n;
			while (std::getline(ns, n, ',')) looks[lower(n)] = look;
		}
	}

	Library::Look Library::lookOf(const std::string& id) const
	{
		auto it = looks.find(lower(id));
		if (it == looks.end()) it = looks.find("*");
		return it == looks.end() ? Look() : it->second;
	}

	void Library::loadState()
	{
		favGames.clear(); favSystems.clear(); stats.clear();
		std::string ln;
		{
			std::ifstream f(dataDir + "/favorites.txt");
			while (std::getline(f, ln)) if (!trim(ln).empty()) favGames.insert(trim(ln));
		}
		{
			std::ifstream f(dataDir + "/favorite-systems.txt");
			while (std::getline(f, ln)) if (!trim(ln).empty()) favSystems.insert(trim(ln));
		}
		{
			// <system>/<rel> TAB plays TAB seconds TAB last (epoch) [TAB achievements unlocked TAB total]
			std::ifstream f(dataDir + "/playstats.tsv");
			while (std::getline(f, ln))
			{
				std::vector<std::string> c;
				std::stringstream ls(ln);
				std::string part;
				while (std::getline(ls, part, '\t')) c.push_back(part);
				if (c.size() < 4) continue;
				Stat s;
				s.plays = atoi(c[1].c_str()); s.seconds = atol(c[2].c_str()); s.last = (time_t)atoll(c[3].c_str());
				if (c.size() >= 6) { s.achA = atoi(c[4].c_str()); s.achB = atoi(c[5].c_str()); }
				stats[c[0]] = s;
			}
		}
		hidden.clear();
		{
			// the built-in apps removed in the Store (Döda Kvarter, Poketool): their systems, one per line, left out
			std::ifstream f(storeDir() + "/hidden-systems");
			while (std::getline(f, ln)) if (!trim(ln).empty() && trim(ln)[0] != '#') hidden.insert(lower(trim(ln)));
			hidden.erase("rocknixdsstore");	// never the Store itself or its Apps shelf: they'd be gone for good
			hidden.erase("storeapps");
		}
		matched.clear();
		{
			// the games whose cover was picked by name on their page (banana-scrape --match): that cover over a
			// gamelist.xml's picture
			std::ifstream f(dataDir + "/boxart-match.tsv");
			while (std::getline(f, ln)) { size_t t = ln.find('\t'); if (t != std::string::npos) matched.insert(ln.substr(0, t)); }
		}
		titles.clear();
		{
			// <system>/<rel> TAB name TAB sort title (the game page's; either may be empty)
			std::ifstream f(dataDir + "/game-titles.tsv");
			while (std::getline(f, ln))
			{
				std::vector<std::string> c;
				std::stringstream ls(ln);
				std::string part;
				while (std::getline(ls, part, '\t')) c.push_back(part);
				if (c.size() < 2 || c[0].empty()) continue;
				titles[c[0]] = { trim(c[1]), c.size() > 2 ? trim(c[2]) : "" };
			}
		}
	}


	// written beside and renamed over, so a power cut leaves the old file or the new one (and a full card, a write
	// that fell short: the old one, not the short copy over it)
	static void writeAtomic(const std::string& path, const std::string& body)
	{
		std::string tmp = path + ".new";
		FILE* f = fopen(tmp.c_str(), "w");
		if (!f) return;
		bool ok = fwrite(body.data(), 1, body.size(), f) == body.size();
		ok &= fflush(f) == 0 && fsync(fileno(f)) == 0;
		ok &= fclose(f) == 0;
		if (!ok || rename(tmp.c_str(), path.c_str()) != 0) unlink(tmp.c_str());
	}

	void Library::setGameTitles(const std::string& key, const std::string& name, const std::string& sort)
	{
		auto clean = [](std::string s) { for (auto& ch : s) if (ch == '\t' || ch == '\n' || ch == '\r') ch = ' '; return trim(s); };
		Titles was = gameTitles(key), now = { clean(name), clean(sort) };
		if (was.name == now.name && was.sort == now.sort) { scan(); return; }	// (only the library again: a new cover)
		if (now.name.empty() && now.sort.empty()) titles.erase(key);
		else titles[key] = now;
		std::string out;
		for (auto& kv : titles) out += kv.first + "\t" + kv.second.name + "\t" + kv.second.sort + "\n";
		writeAtomic(dataDir + "/game-titles.tsv", out);
		scan();
	}

	void Library::saveFavs()
	{
		std::string a, b;
		for (auto& g : favGames) a += g + "\n";
		for (auto& s : favSystems) b += s + "\n";
		writeAtomic(dataDir + "/favorites.txt", a);
		writeAtomic(dataDir + "/favorite-systems.txt", b);
	}

	void Library::saveStats()
	{
		std::string out;
		for (auto& kv : stats)
		{
			out += kv.first + "\t" + std::to_string(kv.second.plays) + "\t" + std::to_string(kv.second.seconds) + "\t" + std::to_string((long long)kv.second.last);
			if (kv.second.achB > 0) out += "\t" + std::to_string(kv.second.achA) + "\t" + std::to_string(kv.second.achB);
			out += "\n";
		}
		writeAtomic(dataDir + "/playstats.tsv", out);
	}

	static void listRoms(const std::string& dir, const std::string& relDir, const std::vector<std::string>& exts, std::vector<std::string>& out, int depth, int maxDepth = 2)
	{
		DIR* d = opendir(dir.c_str());
		if (!d) return;
		while (dirent* e = readdir(d))
		{
			if (e->d_name[0] == '.') continue;
			std::string name = e->d_name, full = dir + "/" + name, rel = relDir.empty() ? name : relDir + "/" + name;
			// the directory's own word for what each entry is (exFAT and vfat give it): a stat only when it doesn't
			// say, or for a link (a thousand stats on the card at each scan before)
			bool isDir = e->d_type == DT_DIR;
			if (e->d_type == DT_UNKNOWN || e->d_type == DT_LNK)
			{
				struct stat st;
				if (stat(full.c_str(), &st)) continue;
				isDir = S_ISDIR(st.st_mode);
			}
			if (isDir)
			{
				// art and ES's own folders are not games
				std::string ln = lower(name);
				if (depth < maxDepth && ln != "media" && ln != "images" && ln != "videos" && ln != "manuals" && ln != "downloaded_images")
					listRoms(full, rel, exts, out, depth + 1, maxDepth);
				continue;
			}
			// an extension can have dots of its own (PICO-8's "p8.png": a plain .png isn't a cart)
			std::string ln = lower(name);
			for (const std::string& x : exts)
				if (ln.size() > x.size() + 1 && ln.compare(ln.size() - x.size() - 1, std::string::npos, "." + x) == 0) { out.push_back(rel); break; }
		}
		closedir(d);
	}

	// media/<kind>/<rom name>.png or .jpg. Each folder is listed once a scan and looked up in memory: a name that
	// isn't there walks the whole folder on exFAT, and every game missed in box/, cart/ and label/ and as .png before
	// .jpg (a thousand games: thousands of walks of a thousand names). Matched without case, as exFAT opens them
	struct MediaIndex
	{
		std::map<std::string, std::unordered_map<std::string, std::string>> dirs;	// folder -> lower-case name -> name
		std::string find(const std::string& sysDir, const char* kind, const std::string& stem,
						 std::initializer_list<const char*> exts = { ".png", ".jpg" })
		{
			return findIn(sysDir + "/media/" + kind, stem, exts);
		}
		// in EmulationStation's own folders (its scraper's): <sys>/<folder>/<stem><suffix><ext>: videos/X-video.mp4,
		// images/X-image.png (a screenshot), images/X-thumb.png (the box); never its -marquee (the game's logo)
		std::string findEs(const std::string& sysDir, const char* folder, const std::string& stem, const char* suffix,
						   std::initializer_list<const char*> exts)
		{
			return findIn(sysDir + "/" + folder, stem + suffix, exts);
		}
		std::string findIn(const std::string& d, const std::string& stem, std::initializer_list<const char*> exts)
		{
			auto it = dirs.find(d);
			if (it == dirs.end())
			{
				std::unordered_map<std::string, std::string> names;
				if (DIR* dd = opendir(d.c_str()))
				{
					while (dirent* e = readdir(dd)) if (e->d_name[0] != '.') names.emplace(lower(e->d_name), e->d_name);
					closedir(dd);
				}
				it = dirs.emplace(d, std::move(names)).first;
			}
			if (it->second.empty()) return "";
			for (const char* ext : exts)
			{
				auto n = it->second.find(lower(stem + ext));
				if (n != it->second.end()) return d + "/" + n->second;
			}
			return "";
		}
	};

	// the Store's folder beside Banana's own (/data/store next to /data/banana)
	std::string Library::storeDir() const
	{
		size_t cut = dataDir.find_last_of('/');
		return (cut == std::string::npos ? std::string(".") : dataDir.substr(0, cut)) + "/store";
	}

	std::vector<std::string> Library::roots() const
	{
		std::vector<std::string> r = { romRoot };
		std::ifstream f("/run/banana/sd2/roms");
		std::string ln;
		if (f && std::getline(f, ln) && !trim(ln).empty() && trim(ln) != romRoot) r.push_back(trim(ln));
		return r;
	}

	// the folders under a system's folder that listRoms looks into (not art's or ES's own), to watch them as well: a game
	// copied into one of them otherwise went unseen until the next scan for another reason
	static void gameDirs(const std::string& dir, int depth, std::vector<std::string>& out)
	{
		if (depth >= 2) return;
		DIR* d = opendir(dir.c_str());
		if (!d) return;
		while (dirent* e = readdir(d))
		{
			if (e->d_name[0] == '.' || (e->d_type != DT_DIR && e->d_type != DT_UNKNOWN)) continue;
			std::string ln = lower(e->d_name), full = dir + "/" + e->d_name;
			if (ln == "media" || ln == "images" || ln == "videos" || ln == "manuals" || ln == "downloaded_images") continue;
			struct stat st;
			if (e->d_type == DT_UNKNOWN && (stat(full.c_str(), &st) || !S_ISDIR(st.st_mode))) continue;
			out.push_back(full);
			gameDirs(full, depth + 1, out);
		}
		closedir(d);
	}

	std::vector<std::string> Library::watchDirs() const
	{
		// the second card in or out, a built-in app removed or put back in the Store: a new scan
		std::vector<std::string> r = { "/run/banana/sd2", storeDir() };
		for (auto& root : roots())
		{
			r.push_back(root);
			for (auto& d : defs)
			{
				if (root != romRoot && !d.folder.empty() && d.folder[0] == '/') continue;	// an absolute folder: one place
				std::string dir = folderPath(root, d.folder);
				r.push_back(dir);
				r.push_back(dir + "/media");
				for (const char* m : { "box", "cart", "label" }) r.push_back(dir + "/media/" + m);
				// the folders games are found in too (listRoms looks 2 deep); a system with a "changed" command, its
				// folders' files too (Game & Watch's artwork zips, in artwork/)
				if (!d.flat || !d.changed.empty()) gameDirs(dir, 0, r);
			}
		}
		return r;
	}

	std::vector<std::string> Library::changedCommands() const
	{
		std::vector<std::string> r;
		for (auto& d : defs)
		{
			if (!d.changed.empty() && std::find(r.begin(), r.end(), d.changed) == r.end())
			{
				r.push_back(d.changed);
			}
		}
		return r;
	}

	std::vector<std::string> Library::changedRuns(const std::set<std::string>& dirs) const
	{
		std::vector<std::string> r;
		// the second card came in (bananad names its roms folder in /run/banana/sd2): every system's folder on it is
		// new to the menu, so it counts as changed (a card in at boot is mounted after the menu started)
		bool card = dirs.count("/run/banana/sd2") > 0;
		for (auto& d : defs)
		{
			if (d.changed.empty())
			{
				continue;
			}
			bool hit = false;
			for (auto& root : roots())
			{
				if (card && root != romRoot)
				{
					hit = true;
				}
				std::string dir = folderPath(root, d.folder);
				for (auto& c : dirs)
				{
					if (c == dir || c.compare(0, dir.size() + 1, dir + "/") == 0)
					{
						hit = true;
					}
				}
			}
			if (hit && std::find(r.begin(), r.end(), d.changed) == r.end())
			{
				r.push_back(d.changed);
			}
		}
		return r;
	}

	// Settings > Display & sound > Shown systems: settings.conf's shelf.<id> = auto (on the home row when it has
	// something to start), hide or show (always, with nothing in it too)
	std::map<std::string, std::string> Library::shelfModes() const
	{
		std::map<std::string, std::string> m;
		std::ifstream f(dataDir + "/settings.conf");
		std::string ln;
		while (std::getline(f, ln))
		{
			size_t eq = ln.find('=');
			if (eq == std::string::npos) continue;
			std::string k = trim(ln.substr(0, eq)), v = trim(ln.substr(eq + 1));
			if (k.compare(0, 6, "shelf.") == 0) m[k.substr(6)] = v;
		}
		return m;
	}

	void Library::scan()
	{
		forgetIconNames();
		loadState();
		shelves.clear();
		MediaIndex media;
		std::map<std::string, std::string> modes = shelfModes();
		for (auto& def : defs)
		{
			if (hidden.count(def.id)) continue;
			std::string mode = modes.count(def.id) ? modes[def.id] : "auto";
			if (mode == "hide") continue;
			Shelf sh;
			sh.def = def;
			sh.order = (int)(&def - &defs[0]);
			auto rootList = roots();
			for (size_t ri = 0; ri < rootList.size(); ri++)
			{
				if (ri > 0 && !def.folder.empty() && def.folder[0] == '/') continue;	// an absolute folder: one place
				std::string dir = folderPath(rootList[ri], def.folder);
				std::vector<std::string> rels;
				listRoms(dir, "", def.exts, rels, 0, def.flat ? 0 : 2);
				auto gl = readGamelist(dir);
				for (auto& rel : rels)
				{
					Game g;
					g.rel = (ri > 0 ? "@sd2/" : "") + rel; g.path = dir + "/" + rel;
					std::string base = rel.substr(rel.rfind('/') == std::string::npos ? 0 : rel.rfind('/') + 1);
					std::string stem = base.substr(0, base.rfind('.'));
					if (lower(stem).size() > 3 && lower(stem).compare(stem.size() - 3, 3, ".p8") == 0) stem.resize(stem.size() - 3);	// a .p8.png cart
					g.title = cleanTitle(stem);
					std::string titleShot;
					auto it = gl.find(rel);
					if (it != gl.end())
					{
						if (!it->second.name.empty()) g.title = cleanTitle(it->second.name);
						std::string genre = it->second.genre;
						size_t cut = genre.find_first_of(",;/|");
						g.genre = trim(cut == std::string::npos ? genre : genre.substr(0, cut));
						const std::string& d = it->second.date;
						if (d.size() >= 4 && d.compare(0, 4, "0000") && std::all_of(d.begin(), d.begin() + 4, ::isdigit)) g.year = d.substr(0, 4);
						g.box = svgBox(dataDir, gamelistBox(it->second.thumb, it->second.image));
						if (exists(it->second.video)) g.video = it->second.video;
						// the picture of the game running: whichever of the two isn't the box (a title screen only when
						// there's no screenshot in media/ either: titleShot)
						for (const std::string* p : { &it->second.image, &it->second.thumb })
							if (*p != g.box && exists(*p))
							{
								if (lowerHas(*p, { "/label/", "/labels/", "/title/", "/titles/", "/titlescreens/", "-title." })) { if (titleShot.empty()) titleShot = *p; }
								else if (g.shot.empty()) g.shot = *p;
							}
						if (exists(it->second.cart)) g.cart = it->second.cart;
						if (exists(it->second.boxback)) g.label = it->second.boxback;
						g.desc = it->second.desc;
						for (const std::string* p : { &it->second.marquee, &it->second.wheel })
							if (g.logo.empty() && exists(*p)) g.logo = svgBox(dataDir, *p);
					}
					if (matched.count(def.id + "/" + stem))
					{
						std::string b = media.find(dir, "box", stem), l = media.find(dir, "label", stem);
						if (!b.empty()) g.box = b;
						if (!l.empty()) g.label = l;
					}
					if (g.box.empty()) g.box = media.find(dir, "box", stem);
					if (g.cart.empty()) g.cart = media.find(dir, "cart", stem);
					if (g.label.empty()) g.label = media.find(dir, "label", stem);
					if (g.video.empty()) g.video = media.find(dir, "videos", stem, { ".mp4", ".mkv", ".webm", ".avi" });
					if (g.video.empty()) g.video = media.find(dir, "video", stem, { ".mp4", ".mkv", ".webm", ".avi" });
					if (g.video.empty()) g.video = media.findEs(dir, "videos", stem, "-video", { ".mp4", ".mkv", ".webm", ".avi" });
					if (g.box.empty()) g.box = media.findEs(dir, "images", stem, "-thumb", { ".png", ".jpg" });
					// a ready-made 3D box (a scraper's "box-3D": PNG, transparent round the box), in media/box3d/ or beside
					// EmulationStation's pictures as images/X-box3d.png
					g.box3d = media.find(dir, "box3d", stem, { ".png" });
					if (g.box3d.empty()) g.box3d = media.findEs(dir, "images", stem, "-box3d", { ".png" });
					if (g.shot.empty()) g.shot = media.findEs(dir, "images", stem, "-image", { ".png", ".jpg" });
					for (const char* k : { "screenshot", "screenshots", "snap", "snaps" })
						if (g.shot.empty()) g.shot = media.find(dir, k, stem);
					if (g.shot.empty()) g.shot = !titleShot.empty() ? titleShot : media.find(dir, "label", stem);
					// (E16) the game's logo: ES-DE's media/marquees/ (its logos), media/wheel/ (Batocera's, Skraper's), then
					// EmulationStation's own images/X-marquee.png (each folder listed once a scan, as the rest)
					for (const char* k : { "marquees", "marquee", "wheel", "wheels" })
						if (g.logo.empty()) g.logo = media.find(dir, k, stem);
					if (g.logo.empty()) g.logo = media.findEs(dir, "images", stem, "-marquee", { ".png", ".jpg" });
					std::string key = def.id + "/" + g.rel;
					if (it != gl.end()) g.sort = it->second.sortname;
					g.scraped = g.title;
					auto tt = titles.find(key);
					if (tt != titles.end())
					{
						if (!tt->second.name.empty()) g.title = tt->second.name;
						if (!tt->second.sort.empty()) g.sort = tt->second.sort;
					}
					auto st = stats.find(key);
					if (st != stats.end()) { g.plays = st->second.plays; g.seconds = st->second.seconds; g.last = st->second.last; g.achA = st->second.achA; g.achB = st->second.achB; }
					g.fav = favGames.count(key) > 0;
					sh.games.push_back(g);
				}
			}
			std::sort(sh.games.begin(), sh.games.end(), [](const Game& a, const Game& b) { return sortKey(a) < sortKey(b); });
			// on the home row with something to start in it. PortMaster's own entry counts: it is what gets ports, and
			// with it left out, deleting the last port took PortMaster off the row too (reachable again only through
			// Shown systems > Ports > Always; QA 2026-10-26). Shown systems > Ports > Hidden takes it off
			bool launchable = !sh.games.empty();
			if (launchable || def.always || mode == "show") shelves.push_back(sh);
		}
		arrange();
		if (lib >= (int)shelves.size()) lib = 0;
	}

	// the shelf's order and the Favorites collection, from the systems' games and the favourites as they are now
	// a search's words, lower case; a game matches when its name, file name, genre or year has each of them. A short name
	// people type for a genre the box-art scrape spells out ("Role Playing Game", "Shooter / FPV") also matches by those
	// words: "rpg" finds a Role Playing Game and Super Mario RPG
	struct SearchWord { std::string word; std::vector<std::string> genre; };

	static std::vector<SearchWord> searchWords(const std::string& q)
	{
		std::vector<SearchWord> words;
		std::istringstream ws(lower(q));
		for (std::string w; ws >> w;)
		{
			SearchWord sw;
			sw.word = w;
			if (w == "rpg" || w == "jrpg") sw.genre = { "role", "playing" };
			else if (w == "fps" || w == "shmup") sw.genre = { "shoot" };
			words.push_back(sw);
		}
		return words;
	}

	static bool searchMatch(const Game& g, const std::vector<SearchWord>& words)
	{
		if (words.empty()) return false;
		std::string t = lower(g.title) + " " + lower(g.rel) + " " + lower(g.genre) + " " + g.year;
		auto has = [&](const std::string& w) { return t.find(w) != std::string::npos; };
		for (auto& w : words)
			if (!has(w.word) && (w.genre.empty() || !std::all_of(w.genre.begin(), w.genre.end(), has))) return false;
		return true;
	}

	int Library::countMatches(const std::string& q) const
	{
		std::vector<SearchWord> words = searchWords(q);
		int n = 0;
		for (auto& sh : shelves)
			if (!sh.favorites)
				for (auto& g : sh.games) n += searchMatch(g, words);
		return n;
	}

	// the app-like systems whose entries are the Apps tab's tiles (the Thor's tabs home): ROCKNIX's Tools and Ports,
	// its Steam, the Store and the apps installed from it, the menu's own pages and BananaOS's apps, the Banana app
	// launchers (Steam's own, banana-apps)
	bool Library::inApps(const std::string& id)
	{
		// (not "pc": a Steam library is hundreds of games, and they buried the apps - the PC games shelf is a tab of its own,
		// the theme's "Steam". The owner, 2026-11-23)
		// (not "steam" either: ROCKNIX's Steam shelf - the Steam app and the games it installed - is the Steam tab:
		// the owner, 2026-11-23, "We should just use the steam app to install games on the device instead")
		static const std::set<std::string> ids = { "tools", "ports", "rocknixdsstore", "storeapps", "dodakvarter",
			"activity", "bshare", "files", "banana-apps", "discord" };
		return ids.count(id) > 0;
	}
	bool Library::appsShelfTile(const std::string& id)
	{
		static const std::set<std::string> ids = { "windows", "heroic", "mplayer" };
		return ids.count(id) > 0;
	}

	// (E6) an entry's kind: a tile that opens a shelf ("shelf:<id>", Apps'), an entry of an app-like system (the menu's own
	// pages, the Store and its apps, Steam's launcher, ROCKNIX's Tools, the Banana launchers; an [app] system's one entry),
	// else a game: Ports' scripts (PortMaster's games) and the PC games are games, with plays and play time
	std::string Library::kindOf(const SystemDef& def, const Game& g) const
	{
		if (g.path.compare(0, 6, "shelf:") == 0) return "system";
		static const std::set<std::string> apps = { "tools", "steam", "rocknixdsstore", "storeapps", "dodakvarter", "activity", "bshare",
			"files", "banana-apps", "browser" };
		if (apps.count(def.id) || def.run.compare(0, 7, "banana:") == 0 || lookOf(def.id).app) return "app";
		return "game";
	}

	void Library::arrange()
	{
		shelves.erase(std::remove_if(shelves.begin(), shelves.end(), [](const Shelf& s) { return s.favorites; }), shelves.end());
		// the configured order, favourite systems first
		std::stable_sort(shelves.begin(), shelves.end(), [this](const Shelf& a, const Shelf& b)
		{
			int fa = (int)favSystems.count(a.def.id), fb = (int)favSystems.count(b.def.id);
			return fa != fb ? fa > fb : a.order < b.order;
		});
		// Favorites: a collection after the systems (its place among them as a favourite itself), when not empty
		Shelf fav;
		fav.favorites = true;
		fav.order = 1 << 20;
		fav.def.id = "favorites"; fav.def.name = "Favorites"; fav.def.maker = "Collection";
		for (int s = 0; s < (int)shelves.size(); s++)
			for (auto& g : shelves[s].games)
				if (g.fav) { fav.games.push_back(g); fav.sysOf.push_back(s); }
		std::sort(fav.games.begin(), fav.games.end(), [](const Game& a, const Game& b) { return sortKey(a) < sortKey(b); });
		// sysOf follows the sort: find each game's system again by its path
		for (size_t k = 0; k < fav.games.size(); k++)
			for (int s = 0; s < (int)shelves.size(); s++)
			{
				bool in = false;
				for (auto& root : roots())
				{
					std::string d = folderPath(root, shelves[s].def.folder) + "/";
					if (fav.games[k].path.compare(0, d.size(), d) == 0) { in = true; break; }
				}
				if (in) { fav.sysOf[k] = s; break; }
			}
		if (!fav.games.empty())
		{
			// after the favourite systems when the collection is starred itself, else at the end; on the tabs home, the
			// first tab after Home (E6: the collections first, then the systems, then Apps)
			size_t at = shelves.size();
			if (tabsHomeOn) at = 0;
			else if (favSystems.count("favorites"))
				for (at = 0; at < shelves.size() && favSystems.count(shelves[at].def.id); at++) {}
			// the systems from there on move one along: sysOf follows them (else a favourite launched with the
			// shelf before its own system's emulator, and its plays were kept under "favorites/")
			for (int& s : fav.sysOf) if (s >= (int)at) s++;
			shelves.insert(shelves.begin() + (long)at, fav);
		}
		// Recently played: the last games played on any system, newest first, a collection at the end of the shelf (one L
		// from the first system; at the end, so the systems' places, and the menu's saved one, don't move)
		{
			Shelf rec;
			rec.favorites = rec.recent = true;
			rec.order = 1 << 21;
			rec.def.id = "recently-played"; rec.def.name = "Recently played"; rec.def.maker = "Collection";
			std::vector<std::pair<time_t, std::pair<int, size_t>>> played;	// last play, (system, game)
			for (int s = 0; s < (int)shelves.size(); s++)
				if (!shelves[s].favorites)
					for (size_t i = 0; i < shelves[s].games.size(); i++)
						if (shelves[s].games[i].last > 0) played.push_back({ shelves[s].games[i].last, { s, i } });
			std::sort(played.begin(), played.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
			for (size_t k = 0; k < played.size() && rec.games.size() < 12; k++)
			{
				const Shelf& from = shelves[played[k].second.first];
				const Game& g = from.games[played[k].second.second];
				if (tabsHomeOn && kindOf(from.def, g) == "app") continue;	// (Home's Continue and Recent: games, not tools)
				rec.games.push_back(g);
				rec.sysOf.push_back(played[k].second.first);
			}
			if (!tabsHomeOn) { if (!rec.games.empty()) shelves.push_back(rec); }
			else
			{
				// (E6) the tabs home's first tab, Home: the last game played (Continue: the tab opens on it), the ones played
				// before it (Recent), then the favourites (the first 12 by name; the Favorites tab has them all). Each says its
				// row (item.group); a game in both rows is in both. A tab even with nothing in it: its empty text says why
				Shelf home;
				home.favorites = home.home = true;
				home.order = -1;
				home.def.id = "home"; home.def.name = "Home"; home.def.maker = "Collection"; home.def.always = true;
				for (size_t k = 0; k < rec.games.size(); k++)
				{
					home.games.push_back(rec.games[k]);
					home.games.back().group = k == 0 ? "continue" : "recent";
					home.sysOf.push_back(rec.sysOf[k]);
				}
				// (the Favorites tab is at 0 now, its systems already one along)
				const Shelf* favs = !shelves.empty() && shelves[0].favorites ? &shelves[0] : nullptr;
				for (size_t k = 0; favs && k < favs->games.size() && k < 12; k++)
				{
					home.games.push_back(favs->games[k]);
					home.games.back().group = "favorites";
					home.sysOf.push_back(favs->sysOf[k]);
				}
				// first: the systems and the collections before it move one along
				for (auto& sh : shelves) if (sh.favorites) for (int& s : sh.sysOf) s++;
				for (int& s : home.sysOf) s++;
				shelves.insert(shelves.begin(), home);
			}
		}
		// Apps (the AYN Thor's tabs home): every entry of the app-like systems, then a tile for each media / PC shelf that
		// holds something; after Recently played, before Search (which moves every collection's systems one along)
		if (tabsHomeOn)
		{
			Shelf apps;
			apps.favorites = apps.apps = true;
			apps.order = 1 << 22;
			apps.def.id = "apps"; apps.def.name = "Apps"; apps.def.maker = "Collection"; apps.def.always = true;
			std::vector<std::pair<std::string, std::pair<Game, int>>> items;	// (sort key, (entry, its system))
			for (int s = 0; s < (int)shelves.size(); s++)
			{
				const Shelf& sh = shelves[s];
				if (sh.favorites) continue;
				// (in three groups, each by name: the owner's apps first - the menu's own launchers and the Ports scripts:
				// PokeDaisy, Steam, Artemis -, then the menu's pages and shelves, then ROCKNIX's Tools scripts, which are
				// many and buried the apps among them)
				const char* group = sh.def.id == "banana-apps" || sh.def.id == "ports" ? "0" : sh.def.id == "tools" ? "2" : "1";
				if (inApps(sh.def.id))
					for (const Game& g : sh.games) items.push_back({ group + lower(g.title), { g, s } });
				else if (appsShelfTile(sh.def.id) && !sh.games.empty())
				{
					Game t;
					t.path = "shelf:" + sh.def.id; t.rel = sh.def.id;
					t.title = sh.def.name.empty() ? sh.def.id : sh.def.name;
					items.push_back({ "1" + lower(t.title), { t, s } });
				}
			}
			std::stable_sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			for (auto& it : items) { apps.games.push_back(it.second.first); apps.sysOf.push_back(it.second.second); }
			shelves.push_back(apps);
		}
		// Search: first on the shelf while there is a query, the games of every system whose name (or file name) has each
		// of its words, case aside
		if (!query.empty())
		{
			std::vector<SearchWord> words = searchWords(query);
			Shelf srch;
			srch.favorites = srch.search = true;
			srch.def.id = "search"; srch.def.name = "Search"; srch.def.maker = "\u201c" + query + "\u201d";
			for (int s = 0; s < (int)shelves.size(); s++)
			{
				if (shelves[s].favorites) continue;
				for (auto& g : shelves[s].games)
				{
					if (searchMatch(g, words)) { srch.games.push_back(g); srch.sysOf.push_back(s + 1); }	// (+1: the systems move one along)
				}
			}
			std::vector<size_t> ix(srch.games.size());
			for (size_t k = 0; k < ix.size(); k++) ix[k] = k;
			std::stable_sort(ix.begin(), ix.end(), [&](size_t a, size_t b) { return sortKey(srch.games[a]) < sortKey(srch.games[b]); });
			Shelf sorted = srch;
			for (size_t k = 0; k < ix.size(); k++) { sorted.games[k] = srch.games[ix[k]]; sorted.sysOf[k] = srch.sysOf[ix[k]]; }
			for (auto& sh : shelves) if (sh.favorites) for (int& s : sh.sysOf) s++;
			shelves.insert(shelves.begin(), sorted);
		}
		if (lib >= (int)shelves.size()) lib = 0;
		changed = false;
	}

	Game* Library::sourceOf(int shelf, int game, int* sys)
	{
		if (shelf < 0 || shelf >= (int)shelves.size()) return nullptr;
		Shelf& sh = shelves[shelf];
		if (game < 0 || game >= (int)sh.games.size()) return nullptr;
		if (!sh.favorites) { if (sys) *sys = shelf; return &sh.games[game]; }
		int s = sh.sysOf[game];
		if (sys) *sys = s;
		for (auto& g : shelves[s].games)
			if (g.path == sh.games[game].path) return &g;
		return nullptr;
	}

	std::string Library::gameKey(int game)
	{
		int sys = -1;
		Game* g = sourceOf(lib, game, &sys);
		return g && sys >= 0 ? shelves[sys].def.id + "/" + g->rel : "";
	}

	const SystemDef& Library::systemOf(int game) const
	{
		const Shelf& sh = shelves[lib];
		if (sh.favorites && game >= 0 && game < (int)sh.sysOf.size()) return shelves[sh.sysOf[game]].def;
		return sh.def;
	}

	void Library::recordPlay(int game, long seconds, int achA, int achB)
	{
		int sys = lib;
		Game* g = sourceOf(lib, game, &sys);
		if (!g) return;
		Stat& st = stats[shelves[sys].def.id + "/" + g->rel];
		if (seconds >= 5)	// a start that failed straight away isn't a play
		{
			st.plays++;
			st.seconds += seconds;
			st.last = time(nullptr);
		}
		if (achB > 0) { st.achA = achA; st.achB = achB; }
		saveStats();
		g->plays = st.plays; g->seconds = st.seconds; g->last = st.last; g->achA = st.achA; g->achB = st.achB;
		changed = true;	// Recently played is arranged again once the shelf shows
		if (shelves[lib].favorites) { Game& f = shelves[lib].games[game]; f.plays = st.plays; f.seconds = st.seconds; f.last = st.last; f.achA = st.achA; f.achB = st.achB; }
	}

	// ---- Source -----------------------------------------------------------------------------------------------------
	int Library::resumeIndex(const Shelf& s) const
	{
		int best = -1;
		for (int i = 0; i < (int)s.games.size(); i++)
			if (s.games[i].last > 0 && (best < 0 || s.games[i].last > s.games[best].last)) best = i;
		return best >= 0 ? best : (s.games.empty() ? -1 : 0);
	}

	rnds::SysInfo Library::system(int i)
	{
		rnds::SysInfo r;
		if (i < 0 || i >= (int)shelves.size()) return r;
		const Shelf& s = shelves[i];
		Look look = lookOf(s.def.id);
		r.id = s.def.id;
		r.name = s.def.name.empty() ? s.def.id : s.def.name;
		r.maker = !s.def.maker.empty() ? s.def.maker : look.maker;
		r.year = look.year;
		r.accent = look.hasAccent ? look.accent : rnds::Color::hex(0x3d8ec4);
		if (!look.hasAccent)
		{
			auto mk = looks.find("@" + lower(r.maker));
			if (mk != looks.end()) r.accent = mk->second.accent;
		}
		r.icon = themedIcon(s.def.id, look.icon);	// a user theme's own icon for the system (theme.h)
		r.app = look.app;
		r.inApps = tabsHomeOn && !s.favorites && (inApps(s.def.id) || appsShelfTile(s.def.id));
		r.games = (int)s.games.size();
		long secs = 0;
		for (auto& g : s.games) { if (g.plays > 0) r.played++; secs += g.seconds; }
		r.time = fmtTime(secs);
		r.fav = favSystems.count(s.def.id) > 0;
		// (one of the menu's own pages, as Files: never played, so no "Not played yet" chip for its one entry, nor "Last
		// played: Files"; X on it opens the page as A does)
		int res = s.def.run.compare(0, 7, "banana:") == 0 ? -1 : resumeIndex(s);
		if (res >= 0)
		{
			const Game& g = s.games[res];
			r.hasResume = true;
			r.resumeEyebrow = g.last > 0 ? "Last played" : "Not played yet";
			r.resumeTitle = g.title;
			r.resumeBox = g.box; r.resumeCart = g.cart; r.resumeLabel = g.label;
			if (g.box.empty() && g.cart.empty() && g.label.empty() && isDsRom(g.path, s.def.id))
				r.resumeLabel = romIconCover(dataDir, g.path);	// the game's own icon on the chip's cartridge
			else if (dsCartIcons && isDsRom(g.path, s.def.id))
			{
				// DS cartridges: Game icon, as the reel has it (#107): over the label art and the card's scan, the box
				// kept for an icon that doesn't decode ("" without an icon: the art, as before)
				std::string ic = romIconCover(dataDir, g.path);
				if (!ic.empty()) { r.resumeLabel = ic; r.resumeCart.clear(); }
			}
			if (g.last > 0) r.resumeWhen = relDay(g.last);
			// the two games played before it, for a theme that shows more than one cover (then the shelf's first with art)
			auto artOf = [](const Game& o) { return !o.box.empty() ? o.box : !o.label.empty() ? o.label : o.cart; };
			int picked[2] = { -1, -1 };
			for (int k = 0; k < 2; k++)
			{
				int best = -1;
				for (int i = 0; i < (int)s.games.size(); i++)
				{
					if (i == res || i == picked[0] || artOf(s.games[i]).empty()) continue;
					if (best < 0 || s.games[i].last > s.games[best].last) best = i;
				}
				picked[k] = best;
				if (best >= 0) r.recentArt[k] = artOf(s.games[best]);
			}
		}
		return r;
	}

	int Library::gameCount()
	{
		return lib >= 0 && lib < (int)shelves.size() ? (int)shelves[lib].games.size() : 0;
	}

	// a Steam game's play time on Steam (minutes, pc/steam/library.tsv's third column: steam library), -1 when not
	// known; the entry's app id from its .pc file ("steam = <id>"), both read again when the file changes
	static long steamMinutes(const std::string& pcFile)
	{
		static std::map<std::string, std::string> idOf;
		static std::map<std::string, long> mins;
		static time_t seen = -1;
		const char* pcd = getenv("BANANA_PC");
		const std::string tsv = std::string(pcd && *pcd ? pcd : "/data/pc") + "/steam/library.tsv";
		struct stat st{};
		const time_t mt = stat(tsv.c_str(), &st) == 0 ? st.st_mtime : 0;
		if (mt != seen)
		{
			seen = mt; mins.clear();
			std::ifstream f(tsv);
			for (std::string l; std::getline(f, l);)
			{
				const size_t a = l.find('\t'), b = l.rfind('\t');
				if (a == std::string::npos || b == a) continue;
				mins[l.substr(0, a)] = atol(l.c_str() + b + 1);
			}
		}
		auto it = idOf.find(pcFile);
		if (it == idOf.end())
		{
			std::string id;
			std::ifstream f(pcFile);
			for (std::string l; std::getline(f, l);)
			{
				const size_t k = l.find_first_not_of(" \t");
				if (k != std::string::npos && l.compare(k, 5, "steam") == 0 && l.find('=') != std::string::npos)
				{
					id = l.substr(l.find('=') + 1);
					id.erase(0, id.find_first_not_of(" \t"));
					id.erase(id.find_last_not_of(" \t\r") + 1);
				}
			}
			it = idOf.emplace(pcFile, id).first;
		}
		auto m = it->second.empty() ? mins.end() : mins.find(it->second);
		return m == mins.end() ? -1 : m->second;
	}

	// the Steam app's own play time of a game it installed (ROCKNIX's Steam shelf: a .desktop whose Exec is
	// "steam steam://rungameid/<id>"), minutes, -1 when not known. From the Steam app's files on the handheld, no
	// network: userdata/<account>/config/localconfig.vdf, "Software" > "Valve" > "Steam" > "apps" > "<id>" >
	// "Playtime" (the largest when several accounts signed in). Read again when a file changes. (BANANA_STEAM_HOME:
	// the Steam app's folder, ROCKNIX's /storage/.local/share/Steam)
	static long steamAppMinutes(const std::string& desktopFile)
	{
		static std::map<std::string, std::string> idOf;
		static std::map<std::string, long> mins;
		static std::string seenKey = "-";
		const char* sh = getenv("BANANA_STEAM_HOME");
		const std::string home = sh && *sh ? sh : "/storage/.local/share/Steam";
		// (the accounts' files and their times: read again when any changed)
		std::vector<std::string> files;
		std::string key;
		if (DIR* d = opendir((home + "/userdata").c_str()))
		{
			while (dirent* e = readdir(d))
			{
				if (e->d_name[0] == '.') continue;
				const std::string f = home + "/userdata/" + e->d_name + "/config/localconfig.vdf";
				struct stat st{};
				if (stat(f.c_str(), &st) == 0) { files.push_back(f); key += f + ":" + std::to_string((long long)st.st_mtime) + ";"; }
			}
			closedir(d);
		}
		if (key != seenKey)
		{
			seenKey = key; mins.clear();
			for (const std::string& f : files)
			{
				// (a VDF walk: quoted tokens, braces open and close a key's block)
				std::ifstream in(f);
				std::stringstream ss; ss << in.rdbuf();
				const std::string t = ss.str();
				std::vector<std::string> path;
				std::string pending;
				bool havePending = false;
				for (size_t i = 0; i < t.size(); i++)
				{
					const char c = t[i];
					if (c == '"')
					{
						std::string tok;
						for (i++; i < t.size() && t[i] != '"'; i++) { if (t[i] == '\\' && i + 1 < t.size()) i++; tok += t[i]; }
						if (!havePending) { pending = tok; havePending = true; }
						else
						{
							// key "value": Playtime under .../apps/<id>
							const size_t n = path.size();
							if (pending == "Playtime" && n >= 2 && lower(path[n - 2]) == "apps")
							{
								long v = atol(tok.c_str());
								long& m = mins[path[n - 1]];
								if (v > m) m = v;
							}
							havePending = false;
						}
					}
					else if (c == '{') { path.push_back(havePending ? pending : ""); havePending = false; }
					else if (c == '}') { if (!path.empty()) path.pop_back(); havePending = false; }
				}
			}
		}
		auto it = idOf.find(desktopFile);
		if (it == idOf.end())
		{
			std::string id;
			std::ifstream f(desktopFile);
			for (std::string l; std::getline(f, l);)
				if (l.compare(0, 5, "Exec=") == 0)
				{
					const size_t k = l.find("steam://rungameid/");
					if (k != std::string::npos)
					{
						id = l.substr(k + 18);
						id.erase(id.find_first_not_of("0123456789") == std::string::npos ? id.size() : id.find_first_not_of("0123456789"));
					}
					break;
				}
			it = idOf.emplace(desktopFile, id).first;
		}
		if (it->second.empty()) return -1;
		auto m = mins.find(it->second);
		return m == mins.end() ? -1 : m->second;
	}

	rnds::GameInfo Library::game(int i)
	{
		rnds::GameInfo r;
		if (i < 0 || i >= gameCount()) return r;
		const Game& g = shelves[lib].games[i];
		r.title = g.title;
		r.sub = !g.genre.empty() && !g.year.empty() ? g.genre + " · " + g.year : (!g.genre.empty() ? g.genre : (!g.year.empty() ? g.year : systemOf(i).name));
		r.plays = std::to_string(g.plays);
		r.last = relDay(g.last);
		r.time = fmtTime(g.seconds);
		// (a Steam game: its play time on Steam, the owner's real one, not the handheld's - the owner, 2026-11-23)
		if (g.path.size() > 3 && lower(g.path.substr(g.path.size() - 3)) == ".pc")
			if (long m = steamMinutes(g.path); m >= 0) r.time = fmtTime(m * 60);
		if (systemOf(i).id == "steam" && g.path.size() > 8 && lower(g.path.substr(g.path.size() - 8)) == ".desktop")
			if (long m = steamAppMinutes(g.path); m >= 0) r.time = fmtTime(m * 60);
		r.box = g.box; r.box3d = g.box3d; r.cart = g.cart; r.label = g.label; r.video = g.video; r.shot = g.shot; r.path = g.path;
		r.desc = g.desc; r.logo = g.logo;
		r.kind = kindOf(systemOf(i), g); r.group = g.group;
		if (r.box.empty() && isDsRom(g.path, systemOf(i).id)) r.box = romIconCover(dataDir, g.path);	// its own icon
		std::string ext = lower(g.path.substr(g.path.rfind('.') + 1));
		// the DS ROM's own icon on the cartridge: when there is no art (from inside a .zip too), or on every one when the
		// owner picked the icons (DS cartridges: Game icon)
		if (ext == "nds" || (ext == "zip" && systemOf(i).id == "nds"))
		{
			if (dsCartIcons || g.box.empty()) r.rom = g.path;
			if (dsCartIcons) r.cartArt = romIconCover(dataDir, g.path);	// ("" without an icon: the art, as before)
		}
		r.icon = themedIcon(systemOf(i).id, lookOf(systemOf(i).id).icon);
		// what the emulator last said of its RetroAchievements (the block is left out until a game has said so)
		if (g.achB > 0)
		{
			r.achA = std::max(0, g.achA); r.achB = g.achB;
			r.achLabel = std::to_string(r.achA) + " / " + std::to_string(r.achB) + " achievements";
		}
		r.fav = g.fav;
		return r;
	}

	// the clock's time: now, or BANANA_NOW's (seconds since 1970) for the tests that compare two runs' pictures (a minute
	// turning between them changed the status bar)
	static time_t clockNow()
	{
		const char* n = getenv("BANANA_NOW");
		return n && *n ? (time_t)atoll(n) : time(nullptr);
	}

	std::string Library::clockText()
	{
		time_t now = clockNow();
		struct tm t;
		localtime_r(&now, &t);
		char b[16];
		strftime(b, sizeof b, twelveHour ? "%I:%M %p" : "%H:%M", &t);
		return b;
	}

	std::string Library::dateText()
	{
		time_t now = clockNow();
		struct tm t;
		localtime_r(&now, &t);
		char b[16];
		strftime(b, sizeof b, "%m/%d", &t);
		return b;
	}

	// (BOOTTIME: it counts the time asleep, so the first look after a wake reads /sys again)
	static double monoSec()
	{
		timespec ts;
		clock_gettime(CLOCK_BOOTTIME, &ts);
		return ts.tv_sec + ts.tv_nsec / 1e9;
	}

	// read again at most every 2 s: the top screen asks on every frame it draws (a directory and five files a frame
	// while the shelf scrolls)
	Library::Power Library::power()
	{
		if (testPower.percent >= 0) return testPower;
		double now = monoSec();
		if (powerAt > 0 && now - powerAt < 2) return powerSeen;
		powerAt = now;
		Power r;
		bool charger = false;
		// (BANANA_POWER_SUPPLY: a made-up /sys/class/power_supply for the tests)
		const char* ps = getenv("BANANA_POWER_SUPPLY");
		const std::string root = ps && *ps ? ps : "/sys/class/power_supply";
		DIR* d = opendir(root.c_str());
		if (!d) return powerSeen = r;
		while (dirent* e = readdir(d))
		{
			if (e->d_name[0] == '.') continue;
			std::string base = root + "/" + e->d_name;
			// (a paired controller's battery, scope "Device" (the Thor's DualSense: ps-controller-battery-...), is
			// another device's: not the handheld's, whichever the directory lists first)
			if (readLine(base + "/type") == "Battery" && readLine(base + "/scope") == "Device") continue;
			if (readLine(base + "/type") != "Battery")
			{
				// a charger plugged in (USB, Mains): the rk817's gauge says "Discharging" while it charges, so its own
				// status alone showed no bolt and kept the low-battery notice up on the cable (as bananad's LED)
				if (readLine(base + "/online") == "1") charger = true;
				continue;
			}
			if (r.percent >= 0) continue;
			std::string cap = readLine(base + "/capacity");
			if (cap.empty()) continue;
			r.percent = std::min(100, std::max(0, atoi(cap.c_str())));
			std::string st = readLine(base + "/status");
			r.charging = st == "Charging" || st == "Full";
			r.discharging = st == "Discharging";
		}
		closedir(d);
		if (charger && r.percent >= 0) { r.charging = true; r.discharging = false; }
		return powerSeen = r;
	}

	float Library::battery()
	{
		Power p = power();
		return p.percent < 0 ? -1 : p.percent / 100.0f;
	}

	bool Library::online()
	{
		if (testOnline >= 0) return testOnline == 1;
		double now = monoSec();
		if (onlineAt > 0 && now - onlineAt < 2) return onlineSeen;
		onlineAt = now;
		return onlineSeen = readLine("/sys/class/net/wlan0/operstate") == "up";
	}

	int Library::openLibrary(int sys)
	{
		if (sys < 0 || sys >= (int)shelves.size()) return 0;
		lib = sys;
		int r = resumeIndex(shelves[sys]);
		return r < 0 ? 0 : r;
	}

	int Library::resumeGame(int sys)
	{
		if (sys < 0 || sys >= (int)shelves.size()) return -1;
		lib = sys;
		return resumeIndex(shelves[sys]);
	}

	void Library::toggleSystemFav(int sys)
	{
		if (sys < 0 || sys >= (int)shelves.size()) return;
		const std::string& id = shelves[sys].def.id;
		if (!favSystems.erase(id)) favSystems.insert(id);
		saveFavs();
		changed = true;
	}

	void Library::toggleGameFav(int game)
	{
		int sys = lib;
		Game* g = sourceOf(lib, game, &sys);
		if (!g) return;
		std::string key = shelves[sys].def.id + "/" + g->rel;
		g->fav = !g->fav;
		if (g->fav) favGames.insert(key); else favGames.erase(key);
		if (shelves[lib].favorites) shelves[lib].games[game].fav = g->fav;
		saveFavs();
		changed = true;
	}

	// rcS couldn't mount the card's data partition (a tmpfs stands in for it)
	static bool dataFailed() { return access("/run/banana/data-failed", F_OK) == 0; }

	std::string Library::emptyTitle()
	{
		if (dataFailed()) return "Can't read the card's games";
		if (lib < (int)shelves.size() && shelves[lib].search) return "No games match";
		return lib < (int)shelves.size() && shelves[lib].favorites ? "Nothing here yet" : "No games yet";
	}

	// the bottom bar's hints for Banana's own buttons: SELECT searches (main.cpp), X on a DS game picks its emulator
	std::vector<std::pair<std::string, std::string>> Library::hints(bool library, int /*sys*/, int game)
	{
		std::vector<std::pair<std::string, std::string>> r;
		// the settings (and from them Y: Sleep, Restart, Shut down) said on the home screen, where nothing showed START;
		// first, as the bar keeps the hints that fit in order: in Russian SELECT's came first and START's was left out
		// (bug hunt 0.5.1.1 BUG-ui-10), and a player who can't find Settings can't find anything else either
		if (!library) r.push_back({ "START", "Settings" });
		if (library && game >= 0 && game < gameCount()) r.push_back({ "X", "Options" });	// (the game page: a DS game's emulator and shader, any game's name)
		r.push_back({ "SELECT", "Search" });
		return r;
	}

	std::string Library::emptyHint()
	{
		if (dataFailed()) return "The BANANA partition needs exFAT";
		if (lib >= (int)shelves.size()) return "";
		const Shelf& s = shelves[lib];
		if (s.search) return "SELECT searches again";
		// (one text per collection: the Recent and Apps tabs said "Y on a game adds it here", UX-MAP P-13)
		if (s.recent || s.home) return "Games you play show up here";
		if (s.apps) return "Apps from the Store show up here";
		if (s.favorites) return "Y on a game adds it here";
		std::string ext = s.def.exts.empty() ? "" : "." + s.def.exts[0] + " ";
		return "Copy " + ext + "files to roms/" + s.def.folder;
	}
}
