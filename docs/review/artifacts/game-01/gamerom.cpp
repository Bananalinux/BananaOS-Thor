// Fuzz target: the DS Pokémon companion's ROM readers (src/nds/nitro.cpp, src/nds/rom.cpp) and the GBA one
// (src/gba/gen3rom.cpp, src/gba/expansion.cpp's picture decoder). The first byte picks the reader, the rest is its input:
//   0  Narc::parse, then each member as Gen IV text, Gen V text and LZ
//   1  blzDecompress            2  lzDecompress            3  arm9Unpack (the next 4 bytes: its RAM address)
//   4  Rom::openMemory, then arm9, overlays9, overlay9(0..3), and every file read whole and opened as a NarcFile
//      (members 0..3 read)
//   5  loadRom on the input as a .nds (no cache; the next byte picks one of the nine games' codes, written at 0x0C),
//      then ramHints and a few sprites
//   6  a GBA ROM: the next byte picks one of the five codes, written at 0xAC; findTables, readGame, a few sprites
//   7  decompressPic from offset 0 (the next 2 bytes: where in the input)
// Each input's .nds gets a path of its own (loadRom opens a file).
#include "../src/gba/expansion.h"
#include "../src/gba/gen3rom.h"
#include "../src/nds/nitro.h"
#include "../src/nds/rom.h"
#include "../src/pokemon.h"
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <unistd.h>
#include <vector>

using namespace banana;
using namespace banana::nds;
using nitro::Bytes;

static void put(const std::string& path, const uint8_t* data, size_t size)
{
	if (FILE* f = fopen(path.c_str(), "wb")) { fwrite(data, 1, size, f); fclose(f); }
}

static void members(const nitro::Narc& n)
{
	for (size_t i = 0; i < n.size(); i++)
	{
		nitro::Span s = n[i];
		nitro::gen4Text(s.p, s.n);
		nitro::gen5Text(s.p, s.n);
		Bytes out;
		nitro::lzDecompress(s.p, s.n, out);
	}
}

static void rom(const Bytes& image)
{
	nitro::Rom r;
	if (!r.openMemory(image)) return;
	Bytes b;
	r.arm9(b);
	r.overlays9();
	for (int i = 0; i < 4; i++) r.overlay9(i, b);
	for (auto& p : r.paths())
	{
		if (r.read(p.second, b))
		{
			nitro::Narc n;
			if (n.parse(b)) members(n);
		}
		nitro::NarcFile f;
		if (f.open(r, p.first))
			for (size_t i = 0; i < 4 && i < f.size(); i++) f[i];
	}
}

static void loadNds(const uint8_t* data, size_t size)
{
	static const char* codes[] = { "ADAE", "APAE", "CPUE", "IPKE", "IPGE", "IRBO", "IRAO", "IREO", "IRDO" };
	if (size < 1) return;
	Bytes img(data + 1, data + size);
	if (img.size() < 0x200) img.resize(0x200);
	memcpy(&img[12], codes[data[0] % 9], 4);
	static unsigned long n = 0;
	std::string path = "/tmp/banana-fuzz-nds-" + std::to_string(getpid()) + "-" + std::to_string(n++ % 4096) + ".nds";
	put(path, img.data(), img.size());
	std::string err;
	if (auto r = loadRom(path, "", &err))
	{
		ramHints(*r);
		for (uint16_t sp : { 1, 25, 151, 493, 649 }) r->sprite(sp, false, 0), r->sprite(sp, true, 1);
	}
	unlink(path.c_str());
}

static void gbaRom(const uint8_t* data, size_t size)
{
	static const char* codes[] = { "AXVE", "AXPE", "BPEE", "BPRE", "BPGE" };
	if (size < 1) return;
	auto img = std::make_shared<std::vector<uint8_t>>(data + 1, data + size);
	if (img->size() < 0x200) img->resize(0x200);
	memcpy(img->data() + 0xac, codes[data[0] % 5], 4);
	pkmn::RomTables t = pkmn::findTables(img->data(), img->size(), pkmn::detectGame(img->data(), img->size()));
	t.rom = img;
	nds::Game g;
	bool unsupported = false;
	if (auto r = gba::readGame(t, &g, &unsupported))
		for (uint16_t sp : { 1, 25, 151, 386, 412 }) r->sprite(sp, false, 0);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	if (size < 1) return 0;
	const uint8_t which = data[0] % 8;
	data++; size--;
	switch (which)
	{
	case 0: { nitro::Narc n; if (n.parse(data, size)) members(n); break; }
	case 1: { Bytes in(data, data + size), out; nitro::blzDecompress(in, out); break; }
	case 2: { Bytes out; nitro::lzDecompress(data, size, out); break; }
	case 3:
		if (size >= 4)
		{
			Bytes in(data + 4, data + size), out;
			nitro::arm9Unpack(in, nitro::rd32(data), out);
		}
		break;
	case 4: rom(Bytes(data, data + size)); break;
	case 5: loadNds(data, size); break;
	case 6: gbaRom(data, size); break;
	case 7:
		if (size >= 2)
		{
			std::vector<uint8_t> out;
			gba::decompressPic(data + 2, size - 2, nitro::rd16(data) % (size - 1), out, 64 * 64 * 4);
		}
		break;
	}
	return 0;
}
