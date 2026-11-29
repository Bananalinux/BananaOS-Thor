// banana-ui: VideoPlayer (video.h). FFmpeg only with VIDEO=1 (-DBANANA_VIDEO); otherwise a stub that never plays.
#include "video.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <chrono>
#include <time.h>

#ifdef BANANA_VIDEO
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}
#endif

namespace banana
{
	static int64_t monoNowMs()
	{
		timespec t;
		clock_gettime(CLOCK_MONOTONIC, &t);
		return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
	}

	bool VideoPlayer::supported()
	{
#ifdef BANANA_VIDEO
		return true;
#else
		return false;
#endif
	}

	bool VideoPlayer::open(const std::string& path, int w, int h, float dim)
	{
		dim = std::max(0.0f, std::min(1.0f, dim));
		if (path == cur && w == curW && h == curH && dim == curDim && worker.joinable()) return !failed.load();
		close();
		cur = path;
		curW = w;
		curH = h;
		curDim = dim;
		if (!supported() || path.empty() || w <= 0 || h <= 0 || (size_t)w * h > 4096u * 4096u) return false;
		stop = false;
		failed = false;
		worker = std::thread(&VideoPlayer::run, this, path, w, h, dim);
		return true;
	}

	void VideoPlayer::close()
	{
		stop = true;
		if (worker.joinable()) worker.join();
		std::lock_guard<std::mutex> l(m);
		std::vector<uint32_t>().swap(frame);	// (its memory too: clear() kept it)
		fw = fh = 0;
		cur.clear();
		curW = curH = 0;
		nextDueMs = -1;
	}

	bool VideoPlayer::take(uint64_t& serial, std::vector<uint32_t>& px, int& w, int& h)
	{
		std::lock_guard<std::mutex> l(m);
		if (frameSerial == serial || frame.empty()) return false;
		px.swap(frame);	// (the worker's next frame replaces it whole: nothing of it is read again)
		frame.clear();
		w = fw;
		h = fh;
		serial = frameSerial;
		return true;
	}

	int VideoPlayer::nextFrameMs() const
	{
		int64_t due = nextDueMs.load();
		if (due < 0 || !worker.joinable() || failed.load()) return -1;
		return (int)std::max<int64_t>(0, due - monoNowMs());
	}

#ifdef BANANA_VIDEO
	void VideoPlayer::run(std::string path, int outW, int outH, float dim)
	{
		AVFormatContext* fmt = nullptr;
		AVCodecContext* dec = nullptr;
		SwsContext* sws = nullptr;
		AVPacket* pkt = av_packet_alloc();
		AVFrame* fr = av_frame_alloc();
		int vs = -1;
		auto fail = [&]() { failed = true; };
		do
		{
			if (!pkt || !fr) { fail(); break; }
			if (avformat_open_input(&fmt, path.c_str(), nullptr, nullptr) < 0) { fail(); break; }
			if (avformat_find_stream_info(fmt, nullptr) < 0) { fail(); break; }
			vs = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
			if (vs < 0) { fail(); break; }
			AVStream* st = fmt->streams[vs];
			// FFmpeg's decoder, without the deblocking filter (a dimmed background: the picture barely changes, the decoding
			// costs a good part less); the handheld's own V4L2 one (the AYN Thor: qcom-iris, h264_v4l2m2m) only when asked
			const AVCodec* codec = nullptr;
			// (opt-in, BANANA_VIDEO_HW=1: on the Thor its frames turned some games' backgrounds green at a video's start,
			// 2026-11-18, and the decoding wasn't the cost - drawing the screen over each frame is)
			if (getenv("BANANA_VIDEO_HW") && !strcmp(getenv("BANANA_VIDEO_HW"), "1"))
			{
				const char* hw = st->codecpar->codec_id == AV_CODEC_ID_H264 ? "h264_v4l2m2m" : st->codecpar->codec_id == AV_CODEC_ID_HEVC ? "hevc_v4l2m2m" :
					st->codecpar->codec_id == AV_CODEC_ID_VP9 ? "vp9_v4l2m2m" : nullptr;
				if (hw && (codec = avcodec_find_decoder_by_name(hw)))
				{
					dec = avcodec_alloc_context3(codec);
					if (!dec || avcodec_parameters_to_context(dec, st->codecpar) < 0 || avcodec_open2(dec, codec, nullptr) < 0)
					{
						if (dec) avcodec_free_context(&dec);
						codec = nullptr;
					}
				}
			}
			if (!codec)
			{
				codec = avcodec_find_decoder(st->codecpar->codec_id);
				if (!codec) { fail(); break; }
				dec = avcodec_alloc_context3(codec);
				if (!dec || avcodec_parameters_to_context(dec, st->codecpar) < 0) { fail(); break; }
				dec->thread_count = 2;
				dec->skip_loop_filter = AVDISCARD_ALL;
				if (avcodec_open2(dec, codec, nullptr) < 0) { fail(); break; }
			}
			{ std::lock_guard<std::mutex> l(m); hwName = codec->name; }
			// every other stream dropped as it is read (the sound: the background is silent)
			for (unsigned i = 0; i < fmt->nb_streams; i++) if ((int)i != vs) fmt->streams[i]->discard = AVDISCARD_ALL;
			const double tb = av_q2d(st->time_base);
			int64_t start = -1;				// monotonic ms the loop's first frame was shown at
			double firstPts = -1, lastPts = 0, shownPts = -1;	// (shownPts: the last frame let through, the 30 a second cap)
			// the part of the frame that covers outW x outH (its middle, the rest cut), scaled straight into the menu's
			// words: no frame-sized copy of the whole scaled picture (11 MB at the AYN Thor's top screen) and no pass to
			// cut it out
			int cropW = 0, cropH = 0, srcW = 0, srcH = 0, useH = 0;
			std::vector<uint32_t> buf;
			const unsigned mul = (unsigned)(dim * 256 + 0.5f);
			while (!stop)
			{
				int r = av_read_frame(fmt, pkt);
				if (r < 0)
				{
					// the end: from the start again (a short clip loops), the clock with it
					avcodec_send_packet(dec, nullptr);
					while (avcodec_receive_frame(dec, fr) == 0) {}
					avcodec_flush_buffers(dec);
					if (av_seek_frame(fmt, vs, st->start_time != AV_NOPTS_VALUE ? st->start_time : 0, AVSEEK_FLAG_BACKWARD) < 0) { fail(); break; }
					start = -1;
					firstPts = -1;
					shownPts = -1;
					continue;
				}
				if (pkt->stream_index != vs) { av_packet_unref(pkt); continue; }
				r = avcodec_send_packet(dec, pkt);
				av_packet_unref(pkt);
				if (r < 0 && r != AVERROR(EAGAIN)) continue;
				while (!stop && avcodec_receive_frame(dec, fr) == 0)
				{
					// at most 30 a second (a dimmed background: a 60 fps clip drew the whole top screen 60 times a second,
					// ~60% of a core on the Thor): a frame sooner than 1/30 s after the last one shown is left out before
					// it is scaled
					{
						int64_t ft = fr->best_effort_timestamp;
						if (ft != AV_NOPTS_VALUE && shownPts >= 0 && ft * tb - shownPts < 1.0 / 30 - 0.002 && ft * tb >= shownPts)
						{
							// (the menu waits for nextDueMs: left at the shown frame's time, already past, it woke and drew
							// again at once, all the time; the next frame shown is 1/30 s after the last)
							if (firstPts >= 0) nextDueMs = start + (int64_t)((shownPts + 1.0 / 30 - firstPts) * 1000);
							continue;
						}
						if (ft != AV_NOPTS_VALUE) shownPts = ft * tb;
					}
					if (fr->width <= 0 || fr->height <= 0) continue;
					if (fr->width != srcW || fr->height != srcH)
					{
						srcW = fr->width; srcH = fr->height;
						// (a clip taller than it is wide is two screens stacked - a DS game's 256x384 or 320x480, a 3DS
						// game's 400x480 -: its top screen alone, the upper half, is the picture. Its middle took half of
						// each screen: the owner's Thor, 2026-11-23)
						useH = srcH > srcW ? srcH / 2 : srcH;
						const double k = std::max((double)outW / srcW, (double)outH / useH);
						cropW = std::min(srcW, std::max(1, (int)std::lround(outW / k)));
						cropH = std::min(useH, std::max(1, (int)std::lround(outH / k)));
						buf.assign((size_t)outW * outH, 0xff000000u);
					}
					fr->crop_left = (size_t)(srcW - cropW) / 2; fr->crop_right = (size_t)(srcW - cropW) - fr->crop_left;
					fr->crop_top = (size_t)(useH - cropH) / 2; fr->crop_bottom = (size_t)(srcH - cropH) - fr->crop_top;
					if (av_frame_apply_cropping(fr, AV_FRAME_CROP_UNALIGNED) < 0) continue;
					sws = sws_getCachedContext(sws, fr->width, fr->height, (AVPixelFormat)fr->format, outW, outH, AV_PIX_FMT_BGRA,
											   SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
					if (!sws) { fail(); break; }
					// (the buffer the menu took last time came back empty: made again)
					buf.resize((size_t)outW * outH);
					uint8_t* dst[4] = { (uint8_t*)buf.data(), nullptr, nullptr, nullptr };
					int dstStride[4] = { outW * 4, 0, 0, 0 };
					sws_scale(sws, fr->data, fr->linesize, 0, fr->height, dst, dstStride);
					// dimmed, opaque, as 0xffRRGGBB words (BGRA's bytes, B G R A, are those words on a little-endian CPU)
					uint32_t* dp = buf.data();
					const size_t n = (size_t)outW * outH;
					if (mul >= 256) for (size_t i = 0; i < n; i++) dp[i] |= 0xff000000u;
					else
						for (size_t i = 0; i < n; i++)
						{
							const uint32_t v = dp[i];
							dp[i] = 0xff000000u | ((((v >> 16) & 255) * mul >> 8) << 16) | ((((v >> 8) & 255) * mul >> 8) << 8) | ((v & 255) * mul >> 8);
						}
					// shown at its time from the loop's first frame (no timestamp: 30 a second after the last)
					int64_t bt = fr->best_effort_timestamp;
					double pts = bt != AV_NOPTS_VALUE ? bt * tb : lastPts + 1.0 / 30;
					if (firstPts < 0) { firstPts = pts; start = monoNowMs(); }
					lastPts = pts;
					int64_t due = start + (int64_t)((pts - firstPts) * 1000);
					nextDueMs = due;
					for (int64_t now = monoNowMs(); !stop && now < due; now = monoNowMs())
						std::this_thread::sleep_for(std::chrono::milliseconds(std::min<int64_t>(20, due - now)));
					if (monoNowMs() - due > 1000) { start += monoNowMs() - due; }	// (fell behind: no rush to catch up)
					// (until the next frame is decoded and its time known, the menu's wake is a frame on from this one: left at
					// this one's time, already past, the menu woke and drew again and again while the decoder worked)
					nextDueMs = due + 1000 / 30;
					std::lock_guard<std::mutex> l(m);
					frame.swap(buf);
					fw = outW;
					fh = outH;
					frameSerial++;
				}
				if (failed) break;
			}
		} while (false);
		nextDueMs = -1;
		if (sws) sws_freeContext(sws);
		if (dec) avcodec_free_context(&dec);
		if (fmt) avformat_close_input(&fmt);
		av_frame_free(&fr);
		av_packet_free(&pkt);
	}
#else
	void VideoPlayer::run(std::string, int, int, float) { failed = true; }
#endif
}
