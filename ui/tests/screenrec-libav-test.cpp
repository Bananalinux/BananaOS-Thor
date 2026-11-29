// ScreenRec's in-process encoder (BANANA_VIDEO builds: libavcodec's mpeg4 into an MP4, the Thor's sideload, where
// ROCKNIX has FFmpeg's libraries and no ffmpeg program): a few frames of a red top screen and a blue bottom one
// recorded with BANANA_SCREENREC_LIBAV=1, stopped, "ok", and the file's path printed for the shell test to probe
// (tests/thor-a.sh). Built with -DBANANA_VIDEO and FFmpeg's libraries.
#include "screenrec.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>
using namespace banana;

int main(int argc, char** argv)
{
	if (argc < 2) { printf("usage: screenrec-libav-test <roms dir>\n"); return 2; }
	setenv("BANANA_SCREENREC_LIBAV", "1", 1);
	setenv("BANANA_FFMPEG", "/nonexistent/ffmpeg", 1);	// (the program mustn't be what records)
	const int tw = 640, th = 360, bw = 400, bh = 360;
	std::vector<uint32_t> top((size_t)tw * th, 0xffff0000u), bot((size_t)bw * bh, 0xff0000ffu);
	ScreenRec rec;
	std::string path, why;
	if (!rec.start(argv[1], tw, th, bw, bh, path, why)) { printf("FAIL: start: %s\n", why.c_str()); return 1; }
	if (!rec.on()) { printf("FAIL: not on after start\n"); return 1; }
	double t = 0;
	for (int i = 0; i < 12; i++) { rec.offer(top.data(), bot.data(), t); t += 100; std::this_thread::sleep_for(std::chrono::milliseconds(100)); }
	const long n = rec.stop();
	if (n <= 0) { printf("FAIL: %ld frames written\n", n); return 1; }
	if (!rec.ok()) { printf("FAIL: not ok after stop\n"); return 1; }
	printf("screenrec-libav-test: %ld frames, %dx%d, %s\n", n, rec.width(), rec.height(), path.c_str());
	return 0;
}
