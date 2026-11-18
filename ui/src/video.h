// banana-ui: a silent looping video for a theme's "video" element (the AYN Thor's top screen behind the selected game:
// its scraped video). One video at a time, decoded on its own thread by FFmpeg (libavformat / libavcodec / libswscale,
// the image's own) into opaque 0xffRRGGBB words no larger than the box asked for (the software backend's own: the menu
// hands them over without a pass over the pixels); the menu takes the newest frame when it draws.
// Built with VIDEO=1 (the Thor's build); without it, open() fails and nothing is ever shown.
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace banana
{
	class VideoPlayer
	{
	public:
		VideoPlayer() = default;
		~VideoPlayer() { close(); }
		VideoPlayer(const VideoPlayer&) = delete;
		VideoPlayer& operator=(const VideoPlayer&) = delete;

		// start `path` (stopping what played), its frames made exactly w x h, the video scaled to cover that box (its
		// middle kept, the rest cut) and its colours multiplied by `dim` (0..1: a dimmed background then costs the menu
		// a plain copy, no blend). false: no video support in this build, or the file can't be read (nothing plays)
		bool open(const std::string& path, int w, int h, float dim = 1);
		void close();
		const std::string& path() const { return cur; }
		bool playing() const { return worker.joinable() && !failed.load(); }
		// the newest frame when it is newer than `serial` (which it then advances): 0xffRRGGBB words, w x h, handed
		// over (swapped into px, not copied)
		bool take(uint64_t& serial, std::vector<uint32_t>& px, int& w, int& h);
		// ms until the next frame is due (for the menu's wake), -1 when nothing plays
		int nextFrameMs() const;
		static bool supported();
		// the decoder the last video opened with (h264_v4l2m2m: the handheld's own; else FFmpeg's)
		std::string decoderName() const { std::lock_guard<std::mutex> l(m); return hwName; }

	private:
		void run(std::string path, int outW, int outH, float dim);
		std::string cur;
		int curW = 0, curH = 0;
		float curDim = 1;
		std::thread worker;
		std::atomic<bool> stop{ false }, failed{ false };
		mutable std::mutex m;
		std::vector<uint32_t> frame;
		std::string hwName;
		int fw = 0, fh = 0;
		uint64_t frameSerial = 0;
		std::atomic<int64_t> nextDueMs{ -1 };	// monotonic ms the worker shows its next frame at
	};
}
