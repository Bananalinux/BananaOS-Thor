// SPDX-License-Identifier: MIT
#pragma once
// The menu's typeface: Creato Display (Anugrah Pasau, SIL OFL 1.1; rnds/fonts/CreatoDisplay-*.otf and
// CreatoDisplay-OFL.txt) for every word the menu draws, in place of Pixelify Sans and Inter (the owner, 2026-12-01),
// and its Black Italic for the BANANAOS wordmark. Creato has Latin only: Inter (banana/fonts) is the fallback drawn at
// the text's own size for what it lacks (Cyrillic, arrows, stars), and Fusion Pixel the one for Chinese (main.cpp).
// The theme names stay: "pixel" and "inter" are Creato Regular, "pixel-medium" and "inter-medium" Medium,
// "inter-semibold" Bold, "inter-bold" ExtraBold; "logo" is the wordmark's.
#include <string>

namespace banana
{
	namespace fonts
	{
		constexpr const char* LIGHT = "CreatoDisplay-Light.otf";
		constexpr const char* REGULAR = "CreatoDisplay-Regular.otf";
		constexpr const char* MEDIUM = "CreatoDisplay-Medium.otf";
		constexpr const char* BOLD = "CreatoDisplay-Bold.otf";
		constexpr const char* EXTRABOLD = "CreatoDisplay-ExtraBold.otf";
		constexpr const char* BLACK = "CreatoDisplay-Black.otf";
		constexpr const char* LOGO = "CreatoDisplay-BlackItalic.otf";	// the BANANAOS wordmark
		constexpr const char* FALLBACK = "Inter-Regular.ttf";			// (in banana/fonts: what Creato has no glyph for)

		// a font's file in the rnds assets folder (where Creato is): rnds("/usr/share/banana/rnds", REGULAR)
		inline std::string rnds(const std::string& rndsAssets, const char* file) { return rndsAssets + "/fonts/" + file; }
		// the same from the banana assets folder or its fonts folder (".../banana" or ".../banana/fonts": rnds is its
		// sibling, as /usr/share/banana/{banana,rnds} on a handheld and ui/assets/{banana,rnds} in the tree)
		inline std::string fromBanana(std::string dir, const char* file)
		{
			while (!dir.empty() && dir.back() == '/') dir.pop_back();
			if (dir.size() >= 6 && dir.compare(dir.size() - 6, 6, "/fonts") == 0) dir.erase(dir.size() - 6);
			const size_t s = dir.rfind('/');
			return (s == std::string::npos ? std::string(".") : dir.substr(0, s)) + "/rnds/fonts/" + file;
		}
	}
}
