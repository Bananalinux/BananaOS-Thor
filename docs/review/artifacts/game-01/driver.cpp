// a tiny mutational driver for LLVMFuzzerTestOneInput (this host's clang has no compiler-rt): g++ + ASan/UBSan
#define main nds_rom_test_main
#include "/home/user/BananaOS-Thor/ui/tests/nds-rom-test.cpp"
#undef main
#include <sanitizer/common_interface_defs.h>
#include <chrono>
#include <random>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);

static std::vector<uint8_t> cur;
static void dump()
{
	FILE* f = fopen("/tmp/claude-0/-home-user-BananaOS-Thor/c5d75d8e-e7e9-5ee4-8ffe-4518a5235319/scratchpad/crash.bin", "wb");
	if (f) { fwrite(cur.data(), 1, cur.size(), f); fclose(f); }
	fprintf(stderr, "driver: crashing input saved (%zu bytes, mode %d)\n", cur.size(), cur.empty() ? -1 : cur[0] % 8);
}

static Bytes withMode(uint8_t m, const Bytes& b) { Bytes o{ m }; o.insert(o.end(), b.begin(), b.end()); return o; }

int main(int argc, char** argv)
{
	__sanitizer_set_death_callback(dump);
	int secs = argc > 1 ? atoi(argv[1]) : 60;
	if (argc > 2)
	{	// replay
		FILE* f = fopen(argv[2], "rb"); std::vector<uint8_t> b; int c; while ((c = fgetc(f)) != EOF) b.push_back((uint8_t)c); fclose(f);
		cur = b; LLVMFuzzerTestOneInput(b.data(), b.size()); fprintf(stderr, "replay ok\n"); return 0;
	}
	std::vector<Bytes> corpus;
	Bytes narc = makeNarc({ bytes("first"), bytes(""), bytes("third member") });
	corpus.push_back(withMode(0, narc));
	corpus.push_back(withMode(2, Bytes{ 0x10, 0x08, 0, 0, 0, 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h' }));
	corpus.push_back(withMode(2, Bytes{ 0x11, 0x20, 0, 0, 0x40, 'a', 0x10, 0x00, 'b', 'c', 'd', 'e', 'f', 'g' }));
	// a ROM whose files are NARCs (NarcFile::open over them)
	Bytes rom = makeRom();
	corpus.push_back(withMode(4, rom));
	corpus.push_back(withMode(5, withMode(2, rom)));	// (mode 5's code byte: Platinum)
	{
		// the same file system, the three files replaced by NARCs: rebuild with makeRom's layout by patching the FAT
		Bytes r2 = rom;
		size_t fatAt = nitro::rd32(&r2[0x48]);
		for (int i = 0; i < 3; i++)
		{
			uint32_t at = (uint32_t)r2.size();
			r2.insert(r2.end(), narc.begin(), narc.end());
			put32(r2, fatAt + i * 8, at); put32(r2, fatAt + i * 8 + 4, at + (uint32_t)narc.size());
		}
		corpus.push_back(withMode(4, r2));
	}
	Bytes gba(0x400, 0);
	corpus.push_back(withMode(6, withMode(0, gba)));
	corpus.push_back(withMode(7, Bytes{ 0, 0, 0x10, 0x40, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7 }));
	corpus.push_back(withMode(1, Bytes{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0x08, 0, 0, 0x08, 0x10, 0, 0, 0 }));

	std::mt19937_64 rng(12345);
	auto t0 = std::chrono::steady_clock::now();
	unsigned long execs = 0;
	static const uint32_t interesting[] = { 0, 1, 0x7f, 0x80, 0xff, 0x100, 0x7fff, 0xffff, 0x10000, 0x7fffffff, 0x80000000, 0xfffffff0, 0xffffffe0, 0xffffffff, 0x1ffffffc, 12, 16, 8 };
	while (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(secs))
	{
		cur = corpus[rng() % corpus.size()];
		int muts = 1 + rng() % 6;
		for (int k = 0; k < muts && cur.size() > 1; k++)
		{
			size_t at = 1 + rng() % (cur.size() - 1);
			switch (rng() % 6)
			{
			case 0: cur[at] ^= (uint8_t)(1u << (rng() % 8)); break;
			case 1: cur[at] = (uint8_t)rng(); break;
			case 2: if (at + 4 <= cur.size()) { uint32_t v = interesting[rng() % (sizeof interesting / 4)]; memcpy(&cur[at], &v, 4); } break;
			case 3: if (at + 2 <= cur.size()) { uint16_t v = (uint16_t)interesting[rng() % (sizeof interesting / 4)]; memcpy(&cur[at], &v, 2); } break;
			case 4: if (cur.size() > 2) cur.resize(1 + rng() % (cur.size() - 1)); break;
			case 5: { size_t n = 1 + rng() % 64; for (size_t i = 0; i < n; i++) cur.push_back((uint8_t)rng()); } break;
			}
		}
		LLVMFuzzerTestOneInput(cur.data(), cur.size());
		execs++;
		if (rng() % 64 == 0 && corpus.size() < 4096) corpus.push_back(cur);
	}
	fprintf(stderr, "driver: %lu execs in %d s, no crash\n", execs, secs);
	return 0;
}
