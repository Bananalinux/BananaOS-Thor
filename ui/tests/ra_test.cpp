// ra_test: ra_browse.h's game identification on files made here (no ROMs, no network): rcheevos' DS hash (header
// 0x160 + ARM9 + ARM7 + icon block, the icon zero-padded past the end, a SuperCard loader skipped), the whole-file
// MD5 of the Game Boy family, NES / SNES headers left out, and the names matched for a file whose dump isn't linked.
#include "ra_browse.h"
#include "sync_util.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace banana;
static void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) { for (int i = 0; i < 4; i++) b[at + i] = (uint8_t)(v >> (8 * i)); }
static std::string write(const std::string& path, const std::vector<uint8_t>& b) { FILE* f = fopen(path.c_str(), "wb"); fwrite(b.data(), 1, b.size(), f); fclose(f); return path; }
static std::string md5(const uint8_t* p, size_t n) { bsync::Md5 m; m.add(p, n); return m.hex(); }
int main(int argc, char** argv)
{
	// ra_test hash FILE SYSTEM: a file's hash (the menu test below makes the server's cached answers with it)
	if (argc == 4 && std::string(argv[1]) == "hash") { printf("%s\n", ra::hashFile(argv[2], ra::consoleOf(argv[3])).c_str()); return 0; }
	std::string dir = argc > 1 ? argv[1] : "/tmp";
	// a DS ROM: ARM9 at 0x4000 (300 bytes), ARM7 at 0x8000 (200), the icon at 0x9000 with only 0x100 bytes left
	std::vector<uint8_t> ds(0x9100);
	for (size_t i = 0; i < ds.size(); i++) ds[i] = (uint8_t)(i * 7 + 3);
	put32(ds, 0x20, 0x4000); put32(ds, 0x2C, 300); put32(ds, 0x30, 0x8000); put32(ds, 0x3C, 200); put32(ds, 0x68, 0x9000);
	std::vector<uint8_t> want(ds.begin(), ds.begin() + 0x160);
	want.insert(want.end(), ds.begin() + 0x4000, ds.begin() + 0x4000 + 300);
	want.insert(want.end(), ds.begin() + 0x8000, ds.begin() + 0x8000 + 200);
	want.insert(want.end(), ds.begin() + 0x9000, ds.end());
	want.resize(want.size() + 0xA00 - 0x100, 0);
	assert(ra::hashFile(write(dir + "/t.nds", ds), 18) == md5(want.data(), want.size()));
	// the same behind a SuperCard's 512-byte loader
	std::vector<uint8_t> sc(512, 0);
	sc[0] = 0x2E; sc[3] = 0xEA; sc[0xB0] = 0x44; sc[0xB1] = 0x46; sc[0xB2] = 0x96;
	sc.insert(sc.end(), ds.begin(), ds.end());
	assert(ra::hashFile(write(dir + "/sc.nds", sc), 18) == md5(want.data(), want.size()));
	// code sizes past 16 MB: not a DS ROM
	std::vector<uint8_t> bad = ds; put32(bad, 0x2C, 17u << 20);
	assert(ra::hashFile(write(dir + "/bad.nds", bad), 18).empty());
	// Game Boy Advance: the whole file; NES: without its 16-byte header; SNES: without a 512-byte copier header
	std::vector<uint8_t> gba(4096); for (size_t i = 0; i < gba.size(); i++) gba[i] = (uint8_t)(i ^ 0x5A);
	assert(ra::hashFile(write(dir + "/t.gba", gba), 5) == md5(gba.data(), gba.size()));
	std::vector<uint8_t> nes = gba; memcpy(nes.data(), "NES\x1a", 4);
	assert(ra::hashFile(write(dir + "/t.nes", nes), 7) == md5(nes.data() + 16, nes.size() - 16));
	std::vector<uint8_t> snes(8192 + 512, 9);
	assert(ra::hashFile(write(dir + "/t.sfc", snes), 3) == md5(snes.data() + 512, 8192));
	assert(ra::hashFile(dir + "/missing.gba", 5).empty());
	// names
	assert(ra::normName("Legend of Zelda, The - Spirit Tracks (USA) (En,Fr,Es)") == ra::normName("The Legend of Zelda: Spirit Tracks"));
	assert(ra::normName("Pokemon - Black Version 2 (USA, Europe) (NDSi Enhanced)") == ra::normName("Pok\xc3\xa9mon Black Version 2"));
	assert(ra::normName("Mario Hoops 3 on 3 (USA)") == ra::normName("Mario Hoops 3-on-3"));
	assert(ra::normName("Mario Party DS") != ra::normName("Mario Party Advance"));
	// names to sets: a shared set's "A | B" by either; the title before or after its ':' when no other has it
	{
		std::vector<std::pair<int, std::string>> t = {
			{ 7212, "Pok\xc3\xa9mon HeartGold Version | Pok\xc3\xa9mon SoulSilver Version" },
			{ 22862, "Pok\xc3\xa9mon HeartGold Version [Subset - Professor Oak Challenge (HeartGold)]" },
			{ 9496, "Flower, Sun, and Rain: Murder and Mystery in Paradise" },
			{ 999, "999: Nine Hours, Nine Persons, Nine Doors" },
			{ 1, "Castlevania: Dawn of Sorrow" }, { 2, "Castlevania: Portrait of Ruin" },
			{ 3, "~Hack~ Castlevania: Dawn of Shovel" }, { 4, "Mario Party DS" },
		};
		auto ix = ra::nameIndex(t);
		auto id = [&](const char* rom) { auto it = ix.find(ra::normName(rom)); return it == ix.end() ? 0 : it->second; };
		assert(id("Pokemon HeartGold Version") == 7212);
		assert(id("Pokemon SoulSilver Version (USA)") == 7212);
		assert(id("Flower, Sun, and Rain") == 9496);
		assert(id("Nine Hours, Nine Persons, Nine Doors") == 999);
		assert(id("Castlevania - Dawn of Sorrow (USA)") == 1);
		assert(id("Castlevania") == 0);				// (two have it before their ':')
		assert(id("Dawn of Shovel") == 0);			// (hacks never)
		assert(id("Mario Party DS (Europe)") == 4);
	}
	// a game's whole list from the server's answer (the Achievements page): every achievement, the unlocked first,
	// newest first (a hardcore unlock's date over the softcore one), then the locked in the set's DisplayOrder; the
	// totals; the description kept; nothing for an answer that isn't one
	{
		const char* js = R"({"ID": 5, "Title": "Peel Quest", "Achievements": {
			"11": {"ID": 11, "BadgeName": "b11", "Title": "Third", "Description": "Locked, order 3", "Points": 10, "DisplayOrder": 3},
			"12": {"ID": 12, "BadgeName": "b12", "Title": "Old", "Description": "Earned first", "Points": 5, "DisplayOrder": 9, "DateEarned": "2026-01-02 10:00:00"},
			"13": {"ID": 13, "BadgeName": "b13", "Title": "New", "Description": "Earned last, hardcore", "Points": 25, "DisplayOrder": 8,
			       "DateEarned": "2026-03-01 10:00:00", "DateEarnedHardcore": "2026-03-01 10:00:00"},
			"14": {"ID": 14, "BadgeName": "b14", "Title": "First", "Description": "Locked, order 1", "Points": 50, "DisplayOrder": 1},
			"15": {"ID": 15, "BadgeName": "b15", "Title": "Second", "Description": "", "Points": 0, "DisplayOrder": 1}}})";
		RaList l = ra::parseList(js);
		assert(l.title == "Peel Quest" && l.items.size() == 5);
		const char* order[] = { "New", "Old", "First", "Second", "Third" };
		for (int i = 0; i < 5; i++) assert(l.items[i].title == order[i]);
		assert(l.items[0].earned && l.items[0].hardcore && l.items[0].date == "2026-03-01 10:00:00");
		assert(l.items[1].earned && !l.items[1].hardcore && l.items[1].desc == "Earned first");
		assert(!l.items[2].earned && l.items[2].badge == "b14" && l.items[2].points == 50);
		assert(l.earned == 2 && l.points == 90 && l.pointsEarned == 30);
		assert(ra::parseList("").items.empty() && ra::parseList("[1,2]").items.empty() && ra::parseList("{\"Achievements\": []}").items.empty());
	}
	assert(ra::consoleOf("nds") == 18 && ra::consoleOf("gba") == 5 && ra::consoleOf("pico8") == 0);
	printf("ra-test: all passed\n");
	return 0;
}
