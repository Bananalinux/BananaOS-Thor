#include "screenrec.h"
#ifdef BANANA_VIDEO
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
}
#endif
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	void ScreenRec::halfCompose(const uint32_t* top, int tw, int th, const uint32_t* bottom, int bw, int bh, int gap, int W, int H, uint32_t* out)
	{
		const int CW = std::max(tw, bw);	// (the composition's full size, as composeShot lays it out)
		for (int y = 0; y < H; y++)
		{
			const int fy = y * 2;
			uint32_t* d = out + (size_t)y * W;
			const uint32_t* src = nullptr;
			int sw = 0, x0 = 0;
			if (fy < th) { src = top + (size_t)fy * tw; sw = tw; x0 = (CW - tw) / 2; }
			else if (fy >= th + gap && fy < th + gap + bh) { src = bottom + (size_t)(fy - th - gap) * bw; sw = bw; x0 = (CW - bw) / 2; }
			for (int x = 0; x < W; x++)
			{
				const int fx = x * 2 - x0;
				d[x] = src && fx >= 0 && fx < sw ? (src[fx] | 0xff000000u) : 0xff000000u;
			}
		}
	}

	void ScreenRec::toYuv420(const uint32_t* rgb, int W, int H, uint8_t* yuv)
	{
		uint8_t* Y = yuv;
		uint8_t* U = yuv + (size_t)W * H;
		uint8_t* V = U + (size_t)(W / 2) * (H / 2);
		for (int y = 0; y < H; y++)
			for (int x = 0; x < W; x++)
			{
				const uint32_t p = rgb[(size_t)y * W + x];
				const int r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
				Y[(size_t)y * W + x] = (uint8_t)(((66 * r + 129 * g + 25 * b + 128) >> 8) + 16);
			}
		for (int y = 0; y < H / 2; y++)
			for (int x = 0; x < W / 2; x++)
			{
				int r = 0, g = 0, b = 0;
				for (int k = 0; k < 4; k++)
				{
					const uint32_t p = rgb[(size_t)(y * 2 + k / 2) * W + x * 2 + k % 2];
					r += p >> 16 & 255; g += p >> 8 & 255; b += p & 255;
				}
				r /= 4; g /= 4; b /= 4;
				U[(size_t)y * (W / 2) + x] = (uint8_t)(((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128);
				V[(size_t)y * (W / 2) + x] = (uint8_t)(((112 * r - 94 * g - 18 * b + 128) >> 8) + 128);
			}
	}

	bool ScreenRec::start(const std::string& roms, int tw_, int th_, int bw_, int bh_, std::string& path, std::string& why)
	{
		stop();
		tw = tw_; th = th_; bw = bw_; bh = bh_;
		gap = std::max(th, 1) / 20;
		W = (std::max(tw, bw) / 2) & ~1;
		H = ((th + gap + bh) / 2) & ~1;
		if (W <= 0 || H <= 0) { why = "no screens"; return false; }
		std::string root = roms;
		while (root.size() > 1 && root.back() == '/') root.pop_back();
		root = root.find('/') == std::string::npos ? "." : root.substr(0, std::max<size_t>(1, root.find_last_of('/')));
		time_t t = time(nullptr);
		if (const char* n = getenv("BANANA_NOW")) if (*n) t = (time_t)atoll(n);
		// (as a screenshot is named: the time, a name taken numbered)
		const std::string dir = root + "/recordings";
		if (mkdir(dir.c_str(), 0755) != 0 && errno != EEXIST) { why = "the card's recordings folder can't be made"; return false; }
		struct tm tm;
		localtime_r(&t, &tm);
		char stamp[32];
		strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
		const std::string base = dir + "/menu-" + stamp;
		path = base + ".mp4";
		for (int n = 2; access(path.c_str(), F_OK) == 0 && n < 100; n++) path = base + "-" + std::to_string(n) + ".mp4";
		const char* ff = getenv("BANANA_FFMPEG");
		const std::string bin = ff && *ff ? ff : "ffmpeg";
		// (no ffmpeg program to run and a build that has FFmpeg's libraries: encoded here - the Thor's sideload)
		{
			const char* forced = getenv("BANANA_SCREENREC_LIBAV");
			bool program = false;
			if (bin.find('/') != std::string::npos) program = access(bin.c_str(), X_OK) == 0;
			else if (const char* pathEnv = getenv("PATH"))
			{
				std::string ps = pathEnv;
				for (size_t a = 0; a <= ps.size() && !program;)
				{
					size_t b = ps.find(':', a); if (b == std::string::npos) b = ps.size();
					if (b > a && access((ps.substr(a, b - a) + "/" + bin).c_str(), X_OK) == 0) program = true;
					a = b + 1;
				}
			}
			if ((forced && *forced == '1') || (!program && !(ff && *ff)))
			{
				if (libOpen(path, why))
				{
					signal(SIGPIPE, SIG_IGN);
					latest.assign((size_t)W * H, 0xff000000u);
					fresh = false; have = false; quit = false; written = 0; lastTaken = -1e18; writeFailed = false; okLast = false; workerDone = false;
					{ const char* r = getenv("BANANA_RUN"); gamePid = std::string(r && *r ? r : "/run/banana") + "/game.pid"; }
					worker = std::thread([this] { run(); });
					return true;
				}
				// (a build without FFmpeg's libraries: as the program's exec would say)
				if (why.empty()) why = bin + ": " + strerror(ENOENT);
				return false;
			}
		}
		int p[2], ex[2];
		if (pipe2(p, O_CLOEXEC) != 0) { why = strerror(errno); return false; }
		// (a second pipe that the exec closes: FFmpeg that can't be run says so through it, errno, before anything waits)
		if (pipe2(ex, O_CLOEXEC) != 0) { ::close(p[0]); ::close(p[1]); why = strerror(errno); return false; }
		const std::string size = std::to_string(W) + "x" + std::to_string(H);
		pid = fork();
		if (pid == 0)
		{
			dup2(p[0], 0);
			int nul = ::open("/dev/null", O_WRONLY);
			if (nul >= 0) { dup2(nul, 1); }
			execlp(bin.c_str(), bin.c_str(), "-hide_banner", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "yuv420p", "-s", size.c_str(), "-r", "10",
				"-i", "-", "-c:v", "mpeg4", "-q:v", "6", "-y", path.c_str(), (char*)nullptr);
			const int e = errno;
			if (write(ex[1], &e, sizeof e) < 0) {}
			_exit(127);
		}
		::close(p[0]);
		::close(ex[1]);
		if (pid < 0) { ::close(p[1]); ::close(ex[0]); why = strerror(errno); pid = -1; return false; }
		{
			int e = 0;
			ssize_t n;
			while ((n = read(ex[0], &e, sizeof e)) < 0 && errno == EINTR) {}
			::close(ex[0]);
			if (n == (ssize_t)sizeof e)
			{
				why = bin + ": " + strerror(e);
				::close(p[1]);
				while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
				pid = -1;
				return false;
			}
		}
		fd = p[1];
		signal(SIGPIPE, SIG_IGN);	// (FFmpeg gone: a write fails, the menu goes on)
		latest.assign((size_t)W * H, 0xff000000u);
		fresh = false; have = false; quit = false; written = 0; lastTaken = -1e18; writeFailed = false; okLast = false; workerDone = false;
		{ const char* r = getenv("BANANA_RUN"); gamePid = std::string(r && *r ? r : "/run/banana") + "/game.pid"; }
		worker = std::thread([this] { run(); });
		return true;
	}

	void ScreenRec::offer(const uint32_t* top, const uint32_t* bottom, double nowMs)
	{
		if (!active() || nowMs - lastTaken < 100) return;
		std::unique_lock<std::mutex> l(mu, std::try_to_lock);
		if (!l.owns_lock()) return;	// (the worker is reading the last one: this frame is skipped, the next taken)
		lastTaken = nowMs;
		halfCompose(top, tw, th, bottom, bw, bh, gap, W, H, latest.data());
		fresh = true;
	}

	void ScreenRec::run()
	{
		std::vector<uint32_t> rgb((size_t)W * H);
		std::vector<uint8_t> yuv((size_t)W * H * 3 / 2);
		auto next = std::chrono::steady_clock::now();
		for (;;)
		{
			{
				std::unique_lock<std::mutex> l(mu);
				cv.wait_until(l, next, [this] { return quit; });
				// (stopped with a frame handed over and not written yet, the last one or the only one: written once)
				if (quit && !(fresh && (fd >= 0 || lib))) break;
				if (fresh) { rgb = latest; fresh = false; have = true; toYuv420(rgb.data(), W, H, yuv.data()); }
			}
			if (!have) { next += std::chrono::milliseconds(100); continue; }	// (nothing drawn yet: the video starts with the first frame)
			// (a game running: nothing written, the recording goes on after it; a game is never recorded)
			if (access(gamePid.c_str(), F_OK) == 0) { { std::lock_guard<std::mutex> l(mu); if (quit) break; } next += std::chrono::milliseconds(100); continue; }
			// (ten a second, the last frame again while nothing new came: the video keeps the menu's time)
			if (lib)
			{
				if (libWrite(yuv.data())) written++;
				else { std::lock_guard<std::mutex> l(mu); quit = true; writeFailed = true; }
			}
			else
			{
				size_t off = 0;
				while (off < yuv.size())
				{
					const ssize_t n = write(fd, yuv.data() + off, yuv.size() - off);
					if (n < 0 && errno == EINTR) continue;
					if (n <= 0) { std::lock_guard<std::mutex> l(mu); quit = true; writeFailed = true; break; }
					off += (size_t)n;
				}
				if (off == yuv.size()) written++;
			}
			{ std::lock_guard<std::mutex> l(mu); if (quit) break; }
			next += std::chrono::milliseconds(100);
		}
		workerDone = true;
	}

	long ScreenRec::stop()
	{
		if (lib)
		{
			{
				std::lock_guard<std::mutex> l(mu);
				quit = true;
			}
			cv.notify_all();
			if (worker.joinable()) worker.join();
			const bool closed = libClose();
			okLast = !writeFailed && closed;
			return written;
		}
		if (pid <= 0) return 0;
		{
			std::lock_guard<std::mutex> l(mu);
			quit = true;
		}
		cv.notify_all();
		if (worker.joinable()) worker.join();
		::close(fd);
		fd = -1;
		int st = 0;
		pid_t w;
		while ((w = waitpid(pid, &st, 0)) < 0 && errno == EINTR) {}
		// (whole only when every frame went to FFmpeg and it ended well: a full card or an encoder's error is a failure)
		okLast = !writeFailed && w == pid && WIFEXITED(st) && WEXITSTATUS(st) == 0;
		pid = -1;
		return written;
	}

#ifdef BANANA_VIDEO
	struct ScreenRec::Lib
	{
		AVFormatContext* fmt = nullptr;
		AVCodecContext* enc = nullptr;
		AVStream* st = nullptr;
		AVFrame* frame = nullptr;
		AVPacket* pkt = nullptr;
		int64_t pts = 0;
		bool ok = true;
	};
	// the packets the encoder has ready, into the file
	static bool drain(AVCodecContext* enc, AVFormatContext* fmt, AVStream* st, AVPacket* pkt)
	{
		for (;;)
		{
			int r = avcodec_receive_packet(enc, pkt);
			if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) return true;
			if (r < 0) return false;
			av_packet_rescale_ts(pkt, enc->time_base, st->time_base);
			pkt->stream_index = st->index;
			r = av_interleaved_write_frame(fmt, pkt);
			av_packet_unref(pkt);
			if (r < 0) return false;
		}
	}
	bool ScreenRec::libOpen(const std::string& path, std::string& why)
	{
		Lib* L = new Lib();
		const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_MPEG4);
		auto fail = [&](const char* w) { why = w; if (L->enc) avcodec_free_context(&L->enc); if (L->frame) av_frame_free(&L->frame); if (L->pkt) av_packet_free(&L->pkt);
			if (L->fmt) { if (L->fmt->pb) avio_closep(&L->fmt->pb); avformat_free_context(L->fmt); } delete L; unlink(path.c_str()); return false; };
		if (!codec) return fail("FFmpeg's libraries have no MPEG-4 encoder");
		if (avformat_alloc_output_context2(&L->fmt, nullptr, "mp4", path.c_str()) < 0 || !L->fmt) return fail("no MP4 writer in FFmpeg's libraries");
		L->st = avformat_new_stream(L->fmt, nullptr);
		L->enc = avcodec_alloc_context3(codec);
		if (!L->st || !L->enc) return fail("out of memory");
		L->enc->width = W; L->enc->height = H; L->enc->pix_fmt = AV_PIX_FMT_YUV420P;
		L->enc->time_base = AVRational{ 1, 10 }; L->enc->framerate = AVRational{ 10, 1 };
		L->enc->gop_size = 50;
		// (the same quality as the ffmpeg program's -q:v 6)
		L->enc->flags |= AV_CODEC_FLAG_QSCALE; L->enc->global_quality = FF_QP2LAMBDA * 6;
		if (L->fmt->oformat->flags & AVFMT_GLOBALHEADER) L->enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
		if (avcodec_open2(L->enc, codec, nullptr) < 0) return fail("the MPEG-4 encoder didn't open");
		if (avcodec_parameters_from_context(L->st->codecpar, L->enc) < 0) return fail("the MPEG-4 encoder's parameters");
		L->st->time_base = L->enc->time_base;
		if (avio_open(&L->fmt->pb, path.c_str(), AVIO_FLAG_WRITE) < 0) return fail("the card's recordings file can't be written");
		if (avformat_write_header(L->fmt, nullptr) < 0) return fail("the MP4 file's header can't be written");
		L->frame = av_frame_alloc(); L->pkt = av_packet_alloc();
		if (!L->frame || !L->pkt) return fail("out of memory");
		L->frame->format = AV_PIX_FMT_YUV420P; L->frame->width = W; L->frame->height = H;
		if (av_frame_get_buffer(L->frame, 0) < 0) return fail("out of memory");
		lib = L;
		return true;
	}
	bool ScreenRec::libWrite(const uint8_t* yuv)
	{
		Lib* L = lib;
		if (!L || !L->ok) return false;
		if (av_frame_make_writable(L->frame) < 0) return L->ok = false;
		const uint8_t* src[3] = { yuv, yuv + (size_t)W * H, yuv + (size_t)W * H + (size_t)(W / 2) * (H / 2) };
		const int ls[3] = { W, W / 2, W / 2 };
		for (int pl = 0; pl < 3; pl++)
		{
			const int rows = pl ? H / 2 : H;
			for (int y = 0; y < rows; y++) memcpy(L->frame->data[pl] + (size_t)y * L->frame->linesize[pl], src[pl] + (size_t)y * ls[pl], (size_t)ls[pl]);
		}
		L->frame->pts = L->pts++;
		if (avcodec_send_frame(L->enc, L->frame) < 0) return L->ok = false;
		return L->ok = drain(L->enc, L->fmt, L->st, L->pkt);
	}
	bool ScreenRec::libClose()
	{
		Lib* L = lib;
		if (!L) return false;
		lib = nullptr;
		bool ok = L->ok;
		if (avcodec_send_frame(L->enc, nullptr) < 0) ok = false;
		if (!drain(L->enc, L->fmt, L->st, L->pkt)) ok = false;
		if (av_write_trailer(L->fmt) < 0) ok = false;
		if (avio_closep(&L->fmt->pb) < 0) ok = false;
		avcodec_free_context(&L->enc); av_frame_free(&L->frame); av_packet_free(&L->pkt); avformat_free_context(L->fmt);
		delete L;
		return ok;
	}
#else
	struct ScreenRec::Lib {};
	bool ScreenRec::libOpen(const std::string&, std::string& why) { why.clear(); return false; }
	bool ScreenRec::libWrite(const uint8_t*) { return false; }
	bool ScreenRec::libClose() { return false; }
#endif
}
