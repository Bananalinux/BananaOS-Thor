#!/bin/bash
# Build Wine 11.0's x86-64 winewayland.so with the patch, as a drop-in for the Wine the Thor's PC games use
# (pc-games: Kron4ek's wine-11.0-amd64-wow64, run by Box64; its lib/wine/x86_64-unix/winewayland.so).
#
#   build-winewayland-11.0.sh <work dir>      -> <work dir>/winewayland.so (stripped) + its SHA-256
#
# Only the driver and what it links against (ntdll.so, win32u.so, the build tools) are built: about a minute on 4
# cores. Needs an x86-64 Linux host with gcc, flex, bison, git, libwayland-dev, wayland-protocols, libxkbcommon-dev,
# libxkbregistry-dev, libegl-dev, libfreetype-dev. Wine is LGPL-2.1+: the patch next to this script and Wine's
# wine-11.0 tag are the source of the binary.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mkdir -p "$1" && cd "$1" && pwd)
cd "$WORK"
[ -d wine-11.0/.git ] || git clone -q --depth 1 --branch wine-11.0 https://gitlab.winehq.org/wine/wine.git wine-11.0
git -C wine-11.0 checkout -q -f wine-11.0
git -C wine-11.0 apply "$HERE"/0001-winewayland-*.patch
mkdir -p build && cd build
../wine-11.0/configure --enable-win64 --without-mingw --without-x --with-wayland --without-vulkan --without-opencl \
    --without-gstreamer --without-cups --without-sane --without-krb5 --without-pcap --without-oss --without-alsa \
    --without-pulse --without-gphoto --without-v4l2 --without-usb --without-netapi --without-capi --without-sdl \
    > configure.log 2>&1
make -j"$(nproc)" __tooldeps__ dlls/winewayland.drv/winewayland.so > make.log 2>&1
strip -o "$WORK/winewayland.so" dlls/winewayland.drv/winewayland.so
cd "$WORK" && sha256sum winewayland.so
