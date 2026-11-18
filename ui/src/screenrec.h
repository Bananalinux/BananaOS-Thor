// banana-ui: a recording of both screens for a demo (BANANA_RECORD=<a fifo>: off without it). Each frame shown goes
// in, both screens side by side at half size (0xXXRRGGBB words, "bgr0" to FFmpeg), and a thread writes the latest one
// to the fifo 30 times a second (a still menu repeats its frame: the video keeps its time). Read with
//   ffmpeg -f rawvideo -pix_fmt bgr0 -s <W>x<H> -r 30 -i <fifo> ...   (W x H: in the log, "screenrec: W x H")
#pragma once
#include <cstdint>

namespace banana
{
	namespace screenrec
	{
		bool active();
		// both screens as presented (rows of w words each)
		void frame(const uint32_t* top, int tw, int th, const uint32_t* bot, int bw, int bh);
	}
}
