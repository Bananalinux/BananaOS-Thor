// banana-ui: banana/themes on the card kept up with the image's themes (themesync.cpp)
#pragma once
#include <string>

namespace banana
{
	// card: banana/themes on the card; image: the image's themes (/usr/share/banana/themes). The first time, everything
	// is copied (the README and the themes to start from). After that, each file the image has: copied when the card
	// hasn't got it, replaced when the card's is still the one the image gave (the manifest card/.shipped holds what
	// was given), left alone when it was changed on the card (someone's own theme). Returns the files written.
	int syncThemes(const std::string& card, const std::string& image);
}
