// banana-ui: ra_browse.h
#include "ra_browse.h"
#include "json.h"
#include "settings_curl.h"
#include "sync_util.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <sys/stat.h>
#include <thread>
#include <time.h>
#include <unistd.h>

namespace banana
{
	namespace ra
	{
		namespace
		{
			struct Entry { RaGame g; time_t fetched = 0; bool queued = false; };
			// (all of it made once and never destroyed: the worker is detached and may still be waiting on the lock
			// while the program exits; destroying them under it hung the exit)
			std::mutex& m = *new std::mutex;
			std::condition_variable& cv = *new std::condition_variable;
			std::string &data = *new std::string, &user = *new std::string, &key = *new std::string;
			std::map<std::string, Entry>& games = *new std::map<std::string, Entry>;				// path -> what's known
			std::deque<std::pair<std::string, std::string>>& queue = *new std::deque<std::pair<std::string, std::string>>;	// newest first
			std::map<std::string, std::string>& hashes = *new std::map<std::string, std::string>;	// "path|size|mtime" -> hash ("-": none)
			std::map<int, std::map<std::string, int>>& lists = *new std::map<int, std::map<std::string, int>>;	// console -> hash -> id
			std::map<int, std::map<std::string, int>>& titles = *new std::map<int, std::map<std::string, int>>;	// console -> name -> id
			std::atomic<bool> dirty{ false };
			std::atomic<unsigned> gen{ 0 };
			bool started = false;
			bool netFailed = false;	// (the worker's: an API call this game's lookup made got no answer)
			// the badges the Achievements page asked for (badge()): newest first, on their own thread
			std::deque<std::string>& wanted = *new std::deque<std::string>;
			std::map<std::string, time_t>& asked = *new std::map<std::string, time_t>;	// file -> when (queued, fetching, or failed then)
			bool badgeThread = false;
			std::condition_variable& badgeCv = *new std::condition_variable;

			std::string readAll(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
			void writeAll(const std::string& p, const std::string& s)
			{
				std::string tmp = p + ".part" + std::to_string((unsigned long)gettid());	// (badges are fetched on four threads)
				FILE* f = fopen(tmp.c_str(), "wb");
				if (!f) return;
				bool ok = fwrite(s.data(), 1, s.size(), f) == s.size();
				ok = fclose(f) == 0 && ok;
				if (ok) rename(tmp.c_str(), p.c_str()); else unlink(tmp.c_str());
			}
			std::string conf(const std::string& path, const std::string& k)
			{
				std::ifstream f(path);
				std::string ln;
				while (std::getline(f, ln)) if (ln.compare(0, k.size() + 1, k + "=") == 0) return ln.substr(k.size() + 1);
				return "";
			}
			std::string urlEnc(const std::string& s)
			{
				std::string o;
				char b[4];
				for (unsigned char c : s) { if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c; else { snprintf(b, sizeof b, "%%%02X", c); o += b; } }
				return o;
			}
			// a GET; "" when it fails
			std::string get(const std::string& url, long* status = nullptr)
			{
				Curl cu;
				if (!cu.load()) return "";
				void* h = cu.init();
				if (!h) return "";
				enum { WRITEDATA = 10001, URL = 10002, USERAGENT = 10018, WRITEFUNCTION = 20011, TIMEOUT = 13, NOSIGNAL = 99, RESPONSE_CODE = 0x200002 };
				std::string body;
				long st = 0;
				cu.setopt(h, URL, url.c_str());
				cu.setopt(h, USERAGENT, "BananaOS/0.5 (menu)");
				cu.setopt(h, NOSIGNAL, 1L);
				cu.setopt(h, TIMEOUT, 30L);
				cu.setopt(h, WRITEFUNCTION, onBody);
				cu.setopt(h, WRITEDATA, &body);
				bool ok = cu.perform(h) == 0;
				if (ok) cu.getinfo(h, RESPONSE_CODE, &st);
				cu.cleanup(h);
				if (status) *status = st;
				return ok && st == 200 ? body : "";
			}
			std::string api(const std::string& call, const std::string& args)
			{
				std::string b = get("https://retroachievements.org/API/" + call + ".php?y=" + urlEnc(key) + (args.empty() ? "" : "&" + args));
				if (b.empty()) netFailed = true;
				return b;
			}
			// where badges come from (tests: BANANA_RA_MEDIA, a server of their own)
			std::string mediaUrl()
			{
				const char* e = getenv("BANANA_RA_MEDIA");
				return e && *e ? e : "https://media.retroachievements.org";
			}
			bool fresh(const std::string& p, long maxAge)
			{
				struct stat st;
				return stat(p.c_str(), &st) == 0 && st.st_size > 2 && time(nullptr) - st.st_mtime < maxAge;
			}

			// a game's name reduced to its letters and digits, lower case, without its (tags) / [tags] and the word
			// "the": "Legend of Zelda, The - Spirit Tracks (USA)" and "The Legend of Zelda: Spirit Tracks" are one
			std::string normNameImpl(const std::string& n)
			{
				std::string t;
				int depth = 0;
				for (char c : n) { if (c == '(' || c == '[') depth++; else if ((c == ')' || c == ']') && depth) depth--; else if (!depth) t += c; }
				std::string o, word;
				auto flush = [&]() { if (word != "the") o += word; word.clear(); };
				for (size_t k = 0; k < t.size(); k++)
				{
					unsigned char c = (unsigned char)t[k];
					// (an accented Latin letter in UTF-8, C3 xx: its plain letter, "Pokémon" as "Pokemon")
					if (c == 0xC3 && k + 1 < t.size())
					{
						static const char fold[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
						unsigned char d = (unsigned char)t[++k];
						if (d >= 0x80 && d <= 0xBF && isalpha((unsigned char)fold[d - 0x80])) { word += (char)tolower((unsigned char)fold[d - 0x80]); continue; }
						flush();
						continue;
					}
					if (isalnum(c)) word += (char)tolower(c); else flush();
				}
				flush();
				return o;
			}
			// the console's hashes (a week)
			const std::map<std::string, int>& listOf(int console)
			{
				auto it = lists.find(console);
				if (it != lists.end()) return it->second;
				std::string p = data + "/ra/list-" + std::to_string(console) + ".json";
				std::string body = fresh(p, 7 * 86400) ? readAll(p) : "";
				if (body.empty())
				{
					body = api("API_GetGameList", "i=" + std::to_string(console) + "&h=1&f=1");
					if (!body.empty() && body[0] == '[') writeAll(p, body);
					else body = readAll(p);	// (offline: last week's)
				}
				std::map<std::string, int> map;
				std::vector<std::pair<int, std::string>> named;
				if (JPtr j = parseJson(body))
					for (const JPtr& g : j->arr)
					{
						int id = (int)g->num("ID");
						named.emplace_back(id, g->str("Title"));	// (by name too, for a file whose dump isn't the one linked)
						if (const JVal* hs = g->get("Hashes"))
							for (const JPtr& h : hs->arr) if (h->isStr()) { std::string s = h->s; for (char& c : s) c = (char)tolower((unsigned char)c); map[s] = id; }
					}
				titles[console] = nameIndex(named);
				return lists[console] = std::move(map);
			}
			void loadHashes()
			{
				std::ifstream f(data + "/ra/hashes.tsv");
				std::string ln;
				while (std::getline(f, ln)) { size_t t = ln.rfind('\t'); if (t != std::string::npos) hashes[ln.substr(0, t)] = ln.substr(t + 1); }
			}
			void saveHashes()
			{
				std::string s;
				for (auto& h : hashes) s += h.first + "\t" + h.second + "\n";
				writeAll(data + "/ra/hashes.tsv", s);
			}
			std::string badgeFile(const std::string& name, bool earned)
			{
				std::string file = name + (earned ? "" : "_lock") + ".png";
				std::string p = data + "/ra/badges/" + file;
				if (access(p.c_str(), R_OK) == 0) return p;
				std::string body = get(mediaUrl() + "/Badge/" + urlEnc(file));
				if (body.size() < 8) return "";
				writeAll(p, body);
				return p;
			}
			// a badge's name as the server gives them (digits; letters, '_' and '-' allowed): never a path
			bool badgeName(const std::string& n)
			{
				if (n.empty() || n.size() > 64) return false;
				for (unsigned char c : n) if (!isalnum(c) && c != '_' && c != '-') return false;
				return true;
			}
			void runBadges()
			{
				for (;;)
				{
					std::string file;
					{
						std::unique_lock<std::mutex> l(m);
						badgeCv.wait(l, [] { return !wanted.empty(); });
						file = wanted.front();
						wanted.pop_front();
					}
					const bool earned = file.size() < 5 || file.compare(file.size() - 5, 5, "_lock") != 0;
					const std::string got = badgeFile(earned ? file : file.substr(0, file.size() - 5), earned);
					std::lock_guard<std::mutex> l(m);
					if (got.empty()) asked[file] = time(nullptr);	// (failed: not asked again for a minute)
					else { asked.erase(file); gen++; dirty = true; }
				}
			}

			// what is known of a game, for lookup (and the menu to draw again); done: its fetch is over
			void publish(const std::string& path, const RaGame& g, bool done)
			{
				std::lock_guard<std::mutex> l(m);
				Entry& e = games[path];
				e.g = g;
				if (done) { e.fetched = time(nullptr); e.queued = false; }
				dirty = true;
				gen++;
			}

			void work(const std::string& path, const std::string& sys)
			{
				RaGame g;
				g.state = RaGame::NO_SET;
				netFailed = false;
				int console = consoleOf(sys);
				struct stat st;
				if (console && stat(path.c_str(), &st) == 0)
				{
					std::string hk = path + "|" + std::to_string((long long)st.st_size) + "|" + std::to_string((long long)st.st_mtime), hash;
					{
						std::lock_guard<std::mutex> l(m);
						auto it = hashes.find(hk);
						if (it != hashes.end()) hash = it->second;
					}
					if (hash.empty())
					{
						hash = hashFile(path, console);
						if (hash.empty()) hash = "-";
						std::lock_guard<std::mutex> l(m);
						hashes[hk] = hash;
						saveHashes();
					}
					const auto& list = listOf(console);
					auto id = list.find(hash);
					if (id != list.end()) g.gameId = id->second;
					else
					{
						std::string stem = path.substr(path.find_last_of('/') + 1);
						stem = stem.substr(0, stem.find_last_of('.'));
						auto byName = titles[console].find(normNameImpl(stem));
						if (byName != titles[console].end()) g.gameId = byName->second;
					}
					if (g.gameId)
					{
						std::string p = data + "/ra/game-" + std::to_string(g.gameId) + ".json";
						std::string body = fresh(p, 600) ? readAll(p) : "";
						if (body.empty())
						{
							body = api("API_GetGameInfoAndUserProgress", "g=" + std::to_string(g.gameId) + "&u=" + urlEnc(user));
							if (!body.empty() && body[0] == '{') writeAll(p, body); else body = readAll(p);
						}
						{
							const std::vector<RaItem> all = parseList(body).items;
							g.total = (int)all.size();
							for (const RaItem& a : all) { g.points += a.points; if (a.earned) { g.earned++; g.pointsEarned += a.points; } }
							if (g.total > 0) g.state = RaGame::OK;
							// the first badges shown (the rest stays on the server). The counts and the badges already
							// kept are shown at once; the missing ones are fetched four at a time and shown after
							// (one after another, a game seen for the first time stayed blank for seconds)
							const size_t n = std::min<size_t>(all.size(), 12);
							std::vector<std::string> paths(n);
							bool missing = false;
							for (size_t i = 0; i < n; i++)
							{
								if (!badgeName(all[i].badge)) continue;
								std::string p = data + "/ra/badges/" + all[i].badge + (all[i].earned ? "" : "_lock") + ".png";
								if (access(p.c_str(), R_OK) == 0) paths[i] = p; else missing = true;
							}
							auto shown = [&]()
							{
								g.badges.clear();
								for (size_t i = 0; i < n; i++) if (!paths[i].empty()) g.badges.push_back({ paths[i], all[i].earned, all[i].title });
							};
							if (missing)
							{
								shown();
								publish(path, g, false);
								// (libcurl's global set-up by its first easy handle isn't safe on two threads at once: done here)
								{ Curl cu; if (cu.load()) if (void* h = cu.init()) cu.cleanup(h); }
								std::atomic<size_t> next{ 0 };
								auto fetch = [&]() { for (size_t i; (i = next.fetch_add(1)) < n;) if (paths[i].empty() && badgeName(all[i].badge)) paths[i] = badgeFile(all[i].badge, all[i].earned); };
								std::vector<std::thread> th;
								for (int k = 0; k < 3; k++) th.emplace_back(fetch);
								fetch();
								for (auto& t : th) t.join();
							}
							shown();
						}
					}
				}
				if (g.state == RaGame::NO_SET && netFailed) g.offline = true;
				publish(path, g, true);
			}
			void run()
			{
				for (;;)
				{
					std::pair<std::string, std::string> job;
					{
						std::unique_lock<std::mutex> l(m);
						cv.wait(l, [] { return !queue.empty(); });
						job = queue.front();
						queue.pop_front();
					}
					work(job.first, job.second);
				}
			}
		}

		int consoleOf(const std::string& sys)
		{
			static const std::map<std::string, int> ids = {
				{ "megadrive", 1 }, { "genesis", 1 }, { "md", 1 }, { "n64", 2 }, { "snes", 3 }, { "sfc", 3 }, { "gb", 4 }, { "gba", 5 },
				{ "gbc", 6 }, { "nes", 7 }, { "famicom", 7 }, { "pcengine", 8 }, { "tg16", 8 }, { "segacd", 9 }, { "sega32x", 10 },
				{ "mastersystem", 11 }, { "sms", 11 }, { "psx", 12 }, { "ps1", 12 }, { "lynx", 13 }, { "ngp", 14 }, { "ngpc", 14 },
				{ "gamegear", 15 }, { "gg", 15 }, { "nds", 18 }, { "pokemini", 24 }, { "atari2600", 25 }, { "virtualboy", 28 },
				{ "msx", 29 }, { "coleco", 44 }, { "colecovision", 44 }, { "wonderswan", 53 }, { "wonderswancolor", 53 },
			};
			auto it = ids.find(sys);
			return it == ids.end() ? 0 : it->second;
		}

		std::string hashFile(const std::string& path, int console)
		{
			FILE* f = fopen(path.c_str(), "rb");
			if (!f) return "";
			fseek(f, 0, SEEK_END);
			long size = ftell(f);
			fseek(f, 0, SEEK_SET);
			bsync::Md5 md;
			std::string out;
			auto readAt = [&](long at, size_t n, std::vector<uint8_t>& b) { b.assign(n, 0); return fseek(f, at, SEEK_SET) == 0 && fread(b.data(), 1, n, f) == n; };
			auto u32 = [](const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; };
			if (size <= 0 || size > 64L * 1024 * 1024) { fclose(f); return ""; }
			if (console == 18)
			{
				// the DS: its header's first 0x160 bytes, the ARM9 and ARM7 code and the icon / title (rc_hash_nintendo_ds)
				std::vector<uint8_t> h, b;
				long base = 0;
				if (!readAt(0, 512, h)) { fclose(f); return ""; }
				if (h[0] == 0x2E && h[1] == 0 && h[2] == 0 && h[3] == 0xEA && h[0xB0] == 0x44 && h[0xB1] == 0x46 && h[0xB2] == 0x96 && h[0xB3] == 0)
				{ base = 512; if (!readAt(512, 512, h)) { fclose(f); return ""; } }	// (a SuperCard's loader in front)
				uint32_t a9 = u32(&h[0x20]), s9 = u32(&h[0x2C]), a7 = u32(&h[0x30]), s7 = u32(&h[0x3C]), icon = u32(&h[0x68]);
				if ((uint64_t)s9 + s7 > 16u * 1024 * 1024) { fclose(f); return ""; }
				md.add(h.data(), 0x160);
				if (!readAt(base + a9, s9, b)) { fclose(f); return ""; }
				md.add(b.data(), b.size());
				if (!readAt(base + a7, s7, b)) { fclose(f); return ""; }
				md.add(b.data(), b.size());
				b.assign(0xA00, 0);
				if (icon) { fseek(f, base + icon, SEEK_SET); size_t got = fread(b.data(), 1, b.size(), f); (void)got; }
				md.add(b.data(), b.size());
				fclose(f);
				return md.hex();
			}
			if (console == 12 || console == 9) { fclose(f); return ""; }	// (discs: not hashed here)
			std::vector<uint8_t> all((size_t)size);
			bool ok = fread(all.data(), 1, all.size(), f) == all.size();
			fclose(f);
			if (!ok) return "";
			size_t from = 0;
			if (console == 7 && size >= 16 && !memcmp(all.data(), "NES\x1a", 4)) from = 16;			// iNES header
			if (console == 7 && size >= 16 && !memcmp(all.data(), "FDS\x1a", 4)) from = 16;
			if (console == 3 && size % 8192 == 512) from = 512;										// a copier's header
			if (console == 2 && size >= 4)
			{
				// N64: hashed in its big-endian (.z64) order
				if (all[0] == 0x37 && all[1] == 0x80) for (size_t i = 0; i + 1 < all.size(); i += 2) std::swap(all[i], all[i + 1]);
				else if (all[0] == 0x40 && all[1] == 0x12) for (size_t i = 0; i + 3 < all.size(); i += 4) { std::swap(all[i], all[i + 3]); std::swap(all[i + 1], all[i + 2]); }
			}
			md.add(all.data() + from, all.size() - from);
			return md.hex();
		}

		bool enabled()
		{
			std::lock_guard<std::mutex> l(m);
			return !user.empty() && !key.empty() && !data.empty();
		}

		RaGame lookup(const std::string& path, const std::string& sys)
		{
			std::lock_guard<std::mutex> l(m);
			if (user.empty() || key.empty() || !started || path.empty()) return RaGame();
			Entry& e = games[path];
			const bool stale = e.fetched == 0 || time(nullptr) - e.fetched > 600;
			if (stale && !e.queued)
			{
				e.queued = true;
				if (e.fetched == 0) e.g.state = RaGame::WORKING;
				queue.erase(std::remove_if(queue.begin(), queue.end(), [&](const std::pair<std::string, std::string>& q) { return q.first == path; }), queue.end());
				queue.emplace_front(path, sys);
				while (queue.size() > 8) { games[queue.back().first].queued = false; if (games[queue.back().first].fetched == 0) games.erase(queue.back().first); queue.pop_back(); }
				cv.notify_one();
			}
			return e.g;
		}

		bool changed() { return dirty.exchange(false); }
		unsigned generation() { return gen.load(); }

		RaList parseList(const std::string& body)
		{
			RaList l;
			JPtr j = parseJson(body);
			if (!j || !j->get("Achievements")) return l;
			l.title = j->str("Title");
			l.gameId = (int)j->num("ID");
			for (const auto& kv : j->get("Achievements")->obj)
			{
				const JVal& a = *kv.second;
				RaItem x;
				x.badge = a.str("BadgeName");
				x.title = a.str("Title");
				x.desc = a.str("Description");
				x.order = (int)a.num("DisplayOrder");
				x.points = (int)a.num("Points");
				x.date = a.str("DateEarnedHardcore");
				x.hardcore = !x.date.empty();
				if (x.date.empty()) x.date = a.str("DateEarned");
				x.earned = !x.date.empty();
				l.points += x.points;
				if (x.earned) { l.earned++; l.pointsEarned += x.points; }
				l.items.push_back(x);
			}
			// (the top screen's badges in the same order: what was just unlocked first, then what is next in the set)
			std::stable_sort(l.items.begin(), l.items.end(), [](const RaItem& a, const RaItem& b) {
				if (a.earned != b.earned) return a.earned;
				return a.earned ? a.date > b.date : a.order < b.order;
			});
			return l;
		}

		RaList list(const std::string& path, const std::string& sys)
		{
			const RaGame g = lookup(path, sys);
			RaList l;
			l.state = g.state;
			l.offline = g.offline;
			l.gameId = g.gameId;
			if (!g.gameId) return l;
			std::string dir;
			{ std::lock_guard<std::mutex> lk(m); dir = data; }
			const std::string p = dir + "/ra/game-" + std::to_string(g.gameId) + ".json";
			// (the last one read kept while its file stays the same: the page asks on every key and frame)
			static std::mutex& cm = *new std::mutex;
			static std::string& cPath = *new std::string;
			static long long cTime = 0, cSize = -1;
			static RaList& cList = *new RaList;
			struct stat st;
			const bool have = stat(p.c_str(), &st) == 0;
			RaList r;
			{
				std::lock_guard<std::mutex> lk(cm);
				const long long t = have ? (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec : 0;
				if (have && cPath == p && cTime == t && cSize == (long long)st.st_size) r = cList;
				else
				{
					r = parseList(readAll(p));
					if (have) r.savedAt = (long long)st.st_mtime;
					cPath = p; cTime = t; cSize = have ? (long long)st.st_size : -1; cList = r;
				}
			}
			r.state = r.items.empty() ? g.state : RaGame::OK;
			r.offline = g.offline;
			r.gameId = g.gameId;
			return r;
		}

		std::string badge(const std::string& name, bool earned, bool* coming)
		{
			if (coming) *coming = false;
			if (!badgeName(name)) return "";
			const std::string file = name + (earned ? "" : "_lock");
			std::lock_guard<std::mutex> l(m);
			if (data.empty() || key.empty()) return "";
			const std::string p = data + "/ra/badges/" + file + ".png";
			if (access(p.c_str(), R_OK) == 0) return p;
			auto at = asked.find(file);
			if (at != asked.end() && at->second == 0) { if (coming) *coming = true; return ""; }
			if (at != asked.end() && time(nullptr) - at->second < 60) return "";
			if (coming) *coming = true;
			asked[file] = 0;	// (queued)
			wanted.push_front(file);
			while (wanted.size() > 24) { asked.erase(wanted.back()); wanted.pop_back(); }	// (scrolled past long ago)
			if (!badgeThread) { std::thread(runBadges).detach(); badgeThread = true; }
			badgeCv.notify_one();
			return "";
		}
		std::string normName(const std::string& n) { return normNameImpl(n); }

		std::map<std::string, int> nameIndex(const std::vector<std::pair<int, std::string>>& titles)
		{
			std::map<std::string, int> names;
			std::map<std::string, std::vector<int>> parts;	// a title's part before or after its ':' -> the sets that have it
			for (const auto& t : titles)
			{
				// (not a subset, hack, homebrew or test kit)
				const std::string& title = t.second;
				if (title.empty() || title[0] == '~' || title.find("[Subset") != std::string::npos) continue;
				names.emplace(normNameImpl(title), t.first);
				// a shared set: "Pokémon HeartGold Version | Pokémon SoulSilver Version", each name its own
				std::vector<std::string> each;
				for (size_t at = 0;;)
				{
					size_t bar = title.find(" | ", at);
					each.push_back(title.substr(at, bar == std::string::npos ? std::string::npos : bar - at));
					if (bar == std::string::npos) break;
					at = bar + 3;
				}
				for (const std::string& e : each)
				{
					if (each.size() > 1) names.emplace(normNameImpl(e), t.first);
					size_t colon = e.find(':');
					if (colon == std::string::npos) continue;
					for (const std::string& p : { e.substr(0, colon), e.substr(colon + 1) })
					{
						std::string n = normNameImpl(p);
						if (n.size() >= 4) { auto& v = parts[n]; if (std::find(v.begin(), v.end(), t.first) == v.end()) v.push_back(t.first); }
					}
				}
			}
			// (only a part no other set has: "Castlevania" alone names none of its games; a whole title always wins)
			for (const auto& p : parts) if (p.second.size() == 1) names.emplace(p.first, p.second[0]);
			return names;
		}

		void configure(const std::string& dataDir)
		{
			std::lock_guard<std::mutex> l(m);
			data = dataDir;
			std::string a = dataDir + "/accounts.conf";
			user = conf(a, "ra_user");
			key = conf(a, "ra_webkey");
			if (user.empty() || key.empty()) return;
			mkdir((data + "/ra").c_str(), 0755);
			mkdir((data + "/ra/badges").c_str(), 0755);
			if (!started) { loadHashes(); std::thread(run).detach(); started = true; }
		}
	}
}
