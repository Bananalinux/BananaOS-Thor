// SPDX-License-Identifier: GPL-3.0-or-later
// decode-bench: per-frame decode latency of an Annex-B H.264/HEVC stream on the AYN Thor, the way Artemis decodes
// (low-delay flags, slice threads for software, one frame in flight for the hardware decoder).
//
//   decode-bench <file.264|file.265> <decoder> [threads] [cpus] [fps] [prime] [poll]
//     decoder  h264 / hevc (FFmpeg software) or h264_v4l2m2m / hevc_v4l2m2m (qcom-iris through V4L2)
//     threads  software slice threads (default 1); ignored for v4l2m2m
//     cpus     affinity list for the decoding thread and the slice threads it starts, e.g. 3-7 (default: all)
//     fps      submit at this rate, as a stream arrives (default 60; 0 = as fast as possible)
//     prime    1 = ask v4l2m2m for DRM_PRIME frames (zero copy, what Artemis' EGL renderer imports), 0 = NV12 copy
//     rate     >0: VIDIOC_S_PARM 1/rate on the V4L2 decoder's queues (its clock vote follows the frame rate)
//     poll     us between polls of the hardware decoder while it works (default 2000, upstream Artemis' SDL_Delay(2))
//
// Prints one summary line: frames, mean/p50/p95/p99/max latency (send -> frame out) in ms, wall fps, and with
// BENCH_COPY set the mean ms to read each frame out of the decoder's buffer once (a renderer's upload).
#define _GNU_SOURCE
#include <libavcodec/avcodec.h>
#include <libavutil/pixdesc.h>
#include <dirent.h>
#include <errno.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static void sleep_until(double t)
{
    struct timespec ts;
    ts.tv_sec = (time_t)(t / 1e3);
    ts.tv_nsec = (long)((t - ts.tv_sec * 1e3) * 1e6);
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL);
}

static int want_prime;

/* the V4L2 decoder's file descriptor that FFmpeg's v4l2m2m opened (the newest /dev/video* among ours) */
static int v4l2_fd(void)
{
    DIR *d = opendir("/proc/self/fd");
    struct dirent *e;
    char path[64], target[64];
    int fd = -1;
    while (d && (e = readdir(d))) {
        snprintf(path, sizeof path, "/proc/self/fd/%s", e->d_name);
        ssize_t n = readlink(path, target, sizeof target - 1);
        if (n <= 0)
            continue;
        target[n] = 0;
        if (strncmp(target, "/dev/video", 10) == 0 && atoi(e->d_name) > fd)
            fd = atoi(e->d_name);
    }
    if (d)
        closedir(d);
    return fd;
}

/* the frame rate the decoder is told (VIDIOC_S_PARM on its bitstream queue): the driver's clock vote follows it */
static void set_rate(int rate)
{
    int fd = v4l2_fd();
    if (fd < 0) {
        fprintf(stderr, "no V4L2 fd\n");
        return;
    }
    for (int t = 0; t < 2; t++) {
        struct v4l2_streamparm p;
        memset(&p, 0, sizeof p);
        p.type = t ? V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE : V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        p.parm.output.timeperframe.numerator = 1;
        p.parm.output.timeperframe.denominator = rate;
        int r = ioctl(fd, VIDIOC_S_PARM, &p);
        fprintf(stderr, "S_PARM %s 1/%d: %s (now %u/%u)\n", t ? "capture" : "output", rate, r ? strerror(errno) : "ok",
                p.parm.output.timeperframe.numerator, p.parm.output.timeperframe.denominator);
    }
}

static enum AVPixelFormat get_format(AVCodecContext *c, const enum AVPixelFormat *f)
{
    (void)c;
    for (int i = 0; f[i] != AV_PIX_FMT_NONE; i++)
        if (want_prime ? f[i] == AV_PIX_FMT_DRM_PRIME : f[i] != AV_PIX_FMT_DRM_PRIME)
            return f[i];
    return f[0];
}

static int set_cpus(const char *list)
{
    cpu_set_t set;
    CPU_ZERO(&set);
    const char *p = list;
    while (*p) {
        char *e;
        long a = strtol(p, &e, 10), b = a;
        if (e == p)
            return -1;
        if (*e == '-')
            b = strtol(e + 1, &e, 10);
        for (long i = a; i <= b; i++)
            CPU_SET((int)i, &set);
        p = *e == ',' ? e + 1 : e;
    }
    return sched_setaffinity(0, sizeof set, &set);
}

static int cmp(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s <file> <decoder> [threads] [cpus] [fps] [prime] [poll] [rate]\n", argv[0]);
        return 2;
    }
    int threads = argc > 3 ? atoi(argv[3]) : 1;
    const char *cpus = argc > 4 ? argv[4] : "";
    double fps = argc > 5 ? atof(argv[5]) : 60;
    want_prime = argc > 6 ? atoi(argv[6]) : 0;
    int poll_us = argc > 7 ? atoi(argv[7]) : 2000;
    int rate = argc > 8 ? atoi(argv[8]) : 0;
    if (*cpus && strcmp(cpus, "all") && set_cpus(cpus)) {
        perror("sched_setaffinity");
        return 1;
    }

    FILE *fp = fopen(argv[1], "rb");
    if (!fp) {
        perror(argv[1]);
        return 1;
    }
    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    uint8_t *buf = av_malloc(len + AV_INPUT_BUFFER_PADDING_SIZE);
    if (fread(buf, 1, len, fp) != (size_t)len)
        return 1;
    fclose(fp);
    memset(buf + len, 0, AV_INPUT_BUFFER_PADDING_SIZE);

    const AVCodec *dec = avcodec_find_decoder_by_name(argv[2]);
    if (!dec) {
        fprintf(stderr, "no decoder %s\n", argv[2]);
        return 1;
    }
    AVCodecParserContext *parser = av_parser_init(dec->id);
    AVCodecContext *ctx = avcodec_alloc_context3(dec);
    int hw = (dec->capabilities & AV_CODEC_CAP_HARDWARE) != 0;
    ctx->flags |= AV_CODEC_FLAG_LOW_DELAY | AV_CODEC_FLAG_OUTPUT_CORRUPT;
    ctx->flags2 |= AV_CODEC_FLAG2_SHOW_ALL;
    ctx->thread_type = FF_THREAD_SLICE;
    ctx->thread_count = hw ? 1 : threads;
    ctx->get_format = get_format;
    if (strstr(argv[1], "1080")) {
        ctx->width = 1920;
        ctx->height = 1080;
    } else {
        ctx->width = 1280;
        ctx->height = 720;
    }
    ctx->pix_fmt = want_prime ? AV_PIX_FMT_DRM_PRIME : AV_PIX_FMT_NV12;
    if (avcodec_open2(ctx, dec, NULL) < 0) {
        fprintf(stderr, "open %s failed\n", argv[2]);
        return 1;
    }
    if (rate > 0)
        set_rate(rate);

    /* split the Annex-B stream into access units first, so parsing isn't timed */
    int cap = 4096, n = 0;
    AVPacket **pk = calloc(cap, sizeof *pk);
    uint8_t *p = buf;
    long left = len;
    while (left > 0 || 1) {
        uint8_t *out;
        int out_size;
        int used = av_parser_parse2(parser, ctx, &out, &out_size, p, (int)left, AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
        p += used;
        left -= used;
        if (out_size) {
            AVPacket *k = av_packet_alloc();
            /* BENCH_PAD=<bytes>: trailing zero bytes after each picture (Annex-B's trailing_zero_8bits). The Iris
               driver votes its clock from the largest queued bitstream buffer at a fixed 30 fps, so a bigger buffer
               asks for a faster clock */
            int pad = getenv("BENCH_PAD") ? atoi(getenv("BENCH_PAD")) : 0;
            av_new_packet(k, out_size + pad);
            memcpy(k->data, out, out_size);
            memset(k->data + out_size, 0, pad);
            k->pts = n;
            if (n == cap)
                pk = realloc(pk, (cap *= 2) * sizeof *pk);
            pk[n++] = k;
        }
        if (left <= 0 && !out_size)
            break;
    }

    double *sent = calloc(n, sizeof *sent), *lat = calloc(n, sizeof *lat);
    int got = 0, frame_fmt = -1;
    double copy_ms = 0;
    uint8_t *copybuf = getenv("BENCH_COPY") ? malloc(4096 * 2160 * 2) : NULL;
    AVFrame *fr = av_frame_alloc();
    double t0 = now_ms() + 50;
    for (int i = 0; i < n; i++) {
        if (fps > 0)
            sleep_until(t0 + i * 1000.0 / fps);
        sent[i] = now_ms();
        int r = avcodec_send_packet(ctx, pk[i]);
        if (r < 0 && r != AVERROR(EAGAIN))
            fprintf(stderr, "send %d: %d\n", i, r);
        /* Artemis' decoder thread: receive until every frame sent so far is out; while the hardware decoder says
           EAGAIN, sleep <poll> us (upstream: SDL_Delay(2)) - until the next packet is due, then send that first */
        double due = fps > 0 ? t0 + (i + 1) * 1000.0 / fps : now_ms() + 1000;
        while (got < i + 1) {
            r = avcodec_receive_frame(ctx, fr);
            if (r == 0) {
                double t = now_ms();
                long id = fr->pts >= 0 && fr->pts < n ? fr->pts : got;
                lat[got++] = t - sent[id];
                frame_fmt = fr->format;
                if (copybuf && fr->data[0]) {
                    /* what a renderer that uploads the picture pays: reading the decoder's buffer once */
                    double c0 = now_ms();
                    size_t o = 0;
                    for (int pl = 0; pl < 2 && fr->data[pl]; pl++) {
                        size_t sz = (size_t)fr->linesize[pl] * (pl ? fr->height / 2 : fr->height);
                        memcpy(copybuf + o, fr->data[pl], sz);
                        o += sz;
                    }
                    copy_ms += now_ms() - c0;
                }
                av_frame_unref(fr);
                continue;
            }
            if (r != AVERROR(EAGAIN)) {
                fprintf(stderr, "receive %d: %d\n", i, r);
                break;
            }
            if (!hw || poll_us <= 0 || now_ms() + poll_us / 1e3 > due)
                break;
            struct timespec d = {0, poll_us * 1000L};
            nanosleep(&d, NULL);
        }
    }
    double wall = now_ms() - t0;
    avcodec_send_packet(ctx, NULL);
    while (avcodec_receive_frame(ctx, fr) == 0)
        av_frame_unref(fr);

    qsort(lat, got, sizeof *lat, cmp);
    double sum = 0;
    for (int i = 0; i < got; i++)
        sum += lat[i];
    printf("%s %s thr=%d cpus=%s fps=%g out=%s frames=%d/%d mean=%.2f p50=%.2f p95=%.2f p99=%.2f max=%.2f wallfps=%.1f copy=%.2f\n",
           argv[1], argv[2], ctx->thread_count, *cpus ? cpus : "all", fps,
           frame_fmt >= 0 ? av_get_pix_fmt_name(frame_fmt) : "-", got, n, got ? sum / got : 0,
           got ? lat[got / 2] : 0, got ? lat[got * 95 / 100] : 0, got ? lat[got * 99 / 100] : 0,
           got ? lat[got - 1] : 0, n * 1000.0 / wall, got ? copy_ms / got : 0);
    return 0;
}
