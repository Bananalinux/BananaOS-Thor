#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Synthetic test clips for decode-bench and Artemis' local stream (ARTEMIS_LOCAL_STREAM): ffmpeg's testsrc2 with noise
# (moving, detailed, nothing of anyone's), encoded as a Moonlight host does - NVENC P1, ultra-low-latency, CBR, no
# B-frames, one IDR then P-frames only - as Annex-B H.264 and HEVC, 1080p60 at 30 Mbps and 720p60 at 15 Mbps, 10 s.
# Without an NVIDIA GPU: libx264/libx265 with zero-latency tuning.
#   make-clips.sh <out dir>             the benchmark set (8 clips, about 220 MB)
#   make-clips.sh --test <file.264>     the bundle's test stream (6 s of 1080p60 H.264 at 10 Mbps, about 7 MB): the
#                                       Artemis tab's "Test stream" tile plays it without a PC
set -euo pipefail
if [ "${1:-}" = --test ]; then out=$(dirname "${2:?file}"); test_file=$2; else out=${1:?out dir}; test_file=; fi
mkdir -p "$out"
nv=0; ffmpeg -hide_banner -encoders 2>/dev/null | grep -q h264_nvenc && nv=1
enc() { # <file> <size> <h264|hevc> <bitrate> <slices>
    local src="testsrc2=size=$2:rate=60,noise=alls=12:allf=t+u,format=nv12" args
    if [ $nv = 1 ]; then
        args=(-c:v "$3_nvenc" -preset p1 -tune ull -rc cbr -b:v "$4" -maxrate "$4" -bufsize 1M -bf 0 -g 9999 -slices "$5")
    elif [ "$3" = h264 ]; then
        args=(-c:v libx264 -preset veryfast -tune zerolatency -b:v "$4" -maxrate "$4" -bufsize 1M -bf 0 -g 9999 -slices "$5")
    else
        args=(-c:v libx265 -preset veryfast -tune zerolatency -b:v "$4" -x265-params "bframes=0:keyint=9999:slices=$5")
    fi
    ffmpeg -v error -y -f lavfi -i "$src" -t "${secs:-10}" "${args[@]}" -f "$3" "$out/$1"
}
if [ -n "$test_file" ]; then
    secs=6 enc .test.264 1920x1080 h264 10M 1
    mv "$out/.test.264" "$test_file"
    exit 0
fi
for s in 1 4; do
    enc "h264-1080-${s}s.264" 1920x1080 h264 30M $s; enc "hevc-1080-${s}s.265" 1920x1080 hevc 30M $s
    enc "h264-720-${s}s.264" 1280x720 h264 15M $s; enc "hevc-720-${s}s.265" 1280x720 hevc 15M $s
done
ls -la "$out"
