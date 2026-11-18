// themesync-test <dir>: banana/themes on the card following the image's themes (src/themesync.cpp): the first time
// all copied; a theme the image changes later replaces the card's copy still as given; one changed on the card stays;
// a file new in the image is added; a card from before the manifest keeps what differs.
#include "themesync.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
using namespace banana;
namespace fs = std::filesystem;
static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { fprintf(stderr, "FAIL themesync: %s\n", m); fails++; } } while (0)
static void put(const fs::path& p, const std::string& s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
static std::string get(const fs::path& p) { std::ifstream f(p, std::ios::binary); std::ostringstream s; s << f.rdbuf(); return s.str(); }
int main(int argc, char** argv)
{
	fs::path d = fs::path(argc > 1 ? argv[1] : "/tmp") / "themesync";
	fs::remove_all(d);
	fs::path img = d / "image", card = d / "card";
	put(img / "README.txt", "readme v1");
	put(img / "thor-oled.json", "theme v1");
	put(img / "thor-oled/ui/power-32.png", "png v1");
	put(img / "mine.json", "image's mine v1");
	CHECK(syncThemes(card.string(), img.string()) == 4, "first time: not all copied");
	CHECK(get(card / "thor-oled.json") == "theme v1" && get(card / "thor-oled/ui/power-32.png") == "png v1", "first time: copies differ");
	// the owner changes one; the image changes two and adds one
	put(card / "mine.json", "owner's own");
	put(img / "thor-oled.json", "theme v2");
	put(img / "mine.json", "image's mine v2");
	put(img / "thor-oled/ui/camera-32.png", "camera");
	syncThemes(card.string(), img.string());
	CHECK(get(card / "thor-oled.json") == "theme v2", "a copy still as given didn't follow the image");
	CHECK(get(card / "mine.json") == "owner's own", "the owner's changed theme was replaced");
	CHECK(get(card / "thor-oled/ui/camera-32.png") == "camera", "a file new in the image wasn't added");
	// the next image: still the owner's, and the followed one follows again
	put(img / "thor-oled.json", "theme v3");
	syncThemes(card.string(), img.string());
	CHECK(get(card / "thor-oled.json") == "theme v3", "the second update didn't follow");
	CHECK(get(card / "mine.json") == "owner's own", "the owner's theme was replaced on the second update");
	CHECK(syncThemes(card.string(), img.string()) == 0, "nothing new, but files written");
	// a card set up before the manifest: what differs is left (it can't be told from the owner's), what's equal noted
	fs::path old = d / "old";
	put(old / "thor-oled.json", "theme v0");
	put(old / "README.txt", "readme v1");
	syncThemes(old.string(), img.string());
	CHECK(get(old / "thor-oled.json") == "theme v0", "a pre-manifest card's differing copy was replaced");
	CHECK(fs::exists(old / "thor-oled/ui/camera-32.png"), "a pre-manifest card didn't get the new files");
	fs::remove_all(d);
	if (fails) return 1;
	fprintf(stderr, "themesync: all passed\n");
	return 0;
}
