#pragma once
// banana-ui: recording the menu's own picture (both screens, laid out as a screenshot is: top above bottom, centred)
// to an MPEG-4 file on the card (recordings/), at half size and 10 frames a second, by FFmpeg's own mpeg4 encoder (the
// image's FFmpeg has every native encoder but no libswscale: the frames go to it as YUV 4:2:0 made here).
// The menu hands a frame over only when it drew one, at most ten a second, by a half-size copy; a thread of this one
// turns the latest into YUV and writes it to FFmpeg's stdin ten times a second (the same frame again while the menu
// is still), so the menu's own frames wait for nothing and the video keeps time. A game is never recorded: its
// picture is in buffers the menu only lends (and on the Thor's GPU likely compressed, UBWC).
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <sys/types.h>
#include <thread>
#include <vector>

namespace banana
{
	class ScreenRec
	{
	public:
		~ScreenRec() { stop(); }
		// a recording of screens of these sizes into a new file under <roms' parent>/recordings; false and why when FFmpeg
		// can't be started (BANANA_FFMPEG: another ffmpeg, the tests')
		bool start(const std::string& roms, int tw, int th, int bw, int bh, std::string& path, std::string& why);
		// the end: the file finished (FFmpeg waited for); the frames written
		long stop();
		// recording: started and not stopped, its writer still going (FFmpeg gone - a full card, an error - ends it)
		bool on() const { return active() && !workerDone; }
		// FFmpeg went away while recording: stop() it and say so
		bool dead() const { return active() && workerDone; }
		// after stop(): whether the file is whole (every frame written, FFmpeg ended with 0)
		bool ok() const { return okLast; }
		// a frame the menu drew (both screens' composed pixels), taken when the last was taken 100 ms ago or more
		void offer(const uint32_t* top, const uint32_t* bottom, double nowMs);
		// the picture's size (even), for the tests
		int width() const { return W; }
		int height() const { return H; }
		long framesWritten() const { return written; }

		// the half-size composition of two screens (as composeShot, every second pixel), rows of W words; and RGB to
		// YUV 4:2:0 (BT.601, limited range) for W x H (even): pure, unit-tested
		static void halfCompose(const uint32_t* top, int tw, int th, const uint32_t* bottom, int bw, int bh, int gap, int W, int H, uint32_t* out);
		static void toYuv420(const uint32_t* rgb, int W, int H, uint8_t* yuv);

	private:
		bool active() const { return pid > 0 || lib != nullptr; }
		// (the in-process encoder, libavcodec's mpeg4 into an MP4: a build with BANANA_VIDEO and no ffmpeg program to run -
		// ROCKNIX on the Thor has FFmpeg's libraries, which the menu already uses for its videos, but no ffmpeg program;
		// BANANA_SCREENREC_LIBAV=1 takes it always, for the tests)
		struct Lib;
		Lib* lib = nullptr;
		bool libOpen(const std::string& path, std::string& why);
		bool libWrite(const uint8_t* yuv);
		bool libClose();
		pid_t pid = -1;
		int fd = -1, W = 0, H = 0, tw = 0, th = 0, bw = 0, bh = 0, gap = 0;
		double lastTaken = -1e18;
		std::vector<uint32_t> latest;	// (the half-size frame the menu last handed over)
		bool fresh = false, quit = false, have = false, writeFailed = false, okLast = false;
		std::atomic<bool> workerDone{ false };
		long written = 0;
		std::string gamePid;	// (the menu's mark of a running game: no frames while it is there)
		std::mutex mu;
		std::condition_variable cv;
		std::thread worker;
		void run();
	};
}
