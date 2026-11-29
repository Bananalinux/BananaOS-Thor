// banana-ui: themesync.h. The card's banana/themes was a copy made once, so a theme the image brought later (the
// Thor's OLED theme's transitions, 2026-11-18) never reached a handheld already set up: the menu read the card's old
// copy first. Each file the image gave is noted in card/.shipped (its content's hash); a file still as given follows
// the image, one changed on the card is the owner's and stays.
#include "themesync.h"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <system_error>

namespace banana
{
	namespace fs = std::filesystem;

	static bool readFile(const fs::path& p, std::string& out)
	{
		std::ifstream f(p, std::ios::binary);
		if (!f) return false;
		std::ostringstream s;
		s << f.rdbuf();
		out = s.str();
		return true;
	}

	// FNV-1a, 64 bits: telling "as given" from "changed", not security
	static std::string hashOf(const std::string& s)
	{
		uint64_t h = 1469598103934665603ull;
		for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
		char b[17];
		snprintf(b, sizeof b, "%016llx", (unsigned long long)h);
		return b;
	}

	static bool writeFile(const fs::path& p, const std::string& data)
	{
		std::error_code ec;
		fs::create_directories(p.parent_path(), ec);
		fs::path tmp = p; tmp += ".new";
		{
			std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
			if (!f || !(f << data)) return false;
		}
		fs::rename(tmp, p, ec);
		return !ec;
	}

	int syncThemes(const std::string& card, const std::string& image)
	{
		std::error_code ec;
		if (!fs::is_directory(image, ec)) return 0;
		const fs::path man = fs::path(card) / ".shipped";
		const bool first = !fs::exists(card, ec);
		// what the image gave before: relative path -> hash
		std::map<std::string, std::string> given;
		{
			std::ifstream f(man);
			std::string h, rel;
			while (f >> h && std::getline(f >> std::ws, rel)) given[rel] = h;
		}
		const bool noManifest = given.empty() && !first;
		std::map<std::string, std::string> now;
		int written = 0;
		for (auto it = fs::recursive_directory_iterator(image, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
		{
			if (!it->is_regular_file(ec)) continue;
			const std::string rel = fs::relative(it->path(), image, ec).generic_string();
			if (ec || rel.empty()) continue;
			std::string shipped;
			if (!readFile(it->path(), shipped)) continue;
			const std::string hs = hashOf(shipped);
			const fs::path dst = fs::path(card) / rel;
			std::string mine;
			const bool have = readFile(dst, mine);
			bool write = false;
			if (!have) write = true;										// new from the image (or the first time)
			else if (hashOf(mine) == hs) write = false;						// already the image's
			else if (!noManifest && given.count(rel) && given[rel] == hashOf(mine)) write = true;	// as given: follow the image
			// (else: changed on the card, or a card from before the manifest whose copy differs: the owner's; left)
			if (write)
			{
				if (!writeFile(dst, shipped)) continue;
				written++;
				now[rel] = hs;
			}
			else if (have && hashOf(mine) == hs) now[rel] = hs;
			else if (given.count(rel)) now[rel] = given[rel];				// (still the owner's: what was given stays noted)
		}
		std::ostringstream o;
		for (auto& kv : now) o << kv.second << " " << kv.first << "\n";
		writeFile(man, o.str());
		return written;
	}
}
