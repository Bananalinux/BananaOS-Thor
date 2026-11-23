#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# BananaOS's Artemis for the AYN Thor: wjbeckett/artemis (GPL-3.0, a Qt 6 Moonlight fork with Apollo's extras) at the
# commit in upstream.conf, with this folder's patches/ on top, cross-built for the Thor's aarch64 ROCKNIX against an
# Arch Linux ARM sysroot, and bundled with the libraries ROCKNIX lacks (README.md says what the patches change).
#
#   rocknix/artemis/build.sh fetch      the source: upstream at the base commit + patches/ (git am), branch bananaos/thor,
#                                       in ARTEMIS_SRC; a tree that is already there is left as it is (see check)
#   rocknix/artemis/build.sh check      does ARTEMIS_SRC's branch hold exactly patches/ (patch ids)? exit 1 when not
#   rocknix/artemis/build.sh patches    patches/ written again from ARTEMIS_SRC's commits after the base (after work there)
#   rocknix/artemis/build.sh build      qmake + make into ARTEMIS_OUT (the sysroot's Qt, clang, lld)
#   rocknix/artemis/build.sh bundle     ARTEMIS_BUNDLE_OUT: bin/artemis, lib/, plugins/, qml/, artemis.sh, the licence
#                                       and where the source is (share/), bin/decode-bench
#   rocknix/artemis/build.sh all        fetch, check, build, bundle
#   rocknix/artemis/build.sh device-libs <host>   device-libs.txt again from a Thor's /usr/lib (what is not bundled)
#
# Environment: ALARM_SYSROOT (~/Projects/thor-rocknix/alarm-sysroot: Arch Linux ARM with qt6, sdl2, ffmpeg, opus...),
# ARTEMIS_SRC (~/Projects/thor-rocknix/artemis-bananaos/src), ARTEMIS_OUT (.../out), ARTEMIS_BUNDLE_OUT (.../bundle),
# ARTEMIS_REFERENCE (an existing clone whose objects the fetch borrows: no download of what it has), JOBS.
set -euo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
. "$HERE/upstream.conf"
T=${THOR_PROJECTS:-$HOME/Projects/thor-rocknix}
SYSROOT=${ALARM_SYSROOT:-$T/alarm-sysroot}
SRC=${ARTEMIS_SRC:-$T/artemis-bananaos/src}
OUT=${ARTEMIS_OUT:-$T/artemis-bananaos/out}
BUNDLE=${ARTEMIS_BUNDLE_OUT:-$T/artemis-bananaos/bundle}
REF=${ARTEMIS_REFERENCE:-}
JOBS=${JOBS:-$(nproc)}
BRANCH=bananaos/thor
# the Thor's CPU (Snapdragon 8 Gen 2: Cortex-X3, A715, A710, A510): ARMv8.2+ with dot product and fp16; no SVE (the
# kernel doesn't enable it: an -mcpu=cortex-a510 build may use SVE2 and dies with SIGILL)
CPUFLAGS="-march=armv8.2-a+crypto+dotprod+fp16+rcpc -mtune=cortex-x3"
GIT=(git -c user.name=JorreFog -c user.email=JorreFog@users.noreply.github.com)

die() { echo "build.sh: $*" >&2; exit 1; }

fetch() {
    if [ -d "$SRC/.git" ]; then
        echo "fetch: $SRC is there ($(git -C "$SRC" rev-parse --abbrev-ref HEAD) $(git -C "$SRC" rev-parse --short HEAD)), left as it is"
        return 0
    fi
    mkdir -p "$(dirname "$SRC")"
    if [ -n "$REF" ]; then
        git clone --no-checkout --reference "$REF" "$ARTEMIS_UPSTREAM" "$SRC"
    else
        git clone --no-checkout "$ARTEMIS_UPSTREAM" "$SRC"
    fi
    git -C "$SRC" checkout -q -b "$BRANCH" "$ARTEMIS_BASE"
    local m
    for m in $ARTEMIS_SUBMODULES; do
        if [ -n "$REF" ] && [ -e "$REF/$m/.git" ]; then
            git -C "$SRC" submodule update --init --reference "$REF/$m" -- "$m"
        else
            git -C "$SRC" submodule update --init -- "$m"
        fi
    done
    # (moonlight-common-c's own: ENet)
    local mc=moonlight-common-c/moonlight-common-c
    if [ -n "$REF" ] && [ -e "$REF/$mc/enet/.git" ]; then
        git -C "$SRC/$mc" submodule update --init --reference "$REF/$mc/enet" -- enet
    else
        git -C "$SRC/$mc" submodule update --init -- enet
    fi
    local p=("$HERE"/patches/*.patch)
    [ -e "${p[0]}" ] && "${GIT[@]}" -C "$SRC" am -q --committer-date-is-author-date "${p[@]}"
    echo "fetch: $SRC at $(git -C "$SRC" rev-parse --short HEAD), $(ls "$HERE"/patches/*.patch 2>/dev/null | wc -l) patches"
}

ids_of_patches() { local f; for f in "$@"; do git patch-id --stable < "$f" | cut -d' ' -f1; done; }

check() {
    [ -d "$SRC/.git" ] || die "no source in $SRC (build.sh fetch)"
    git -C "$SRC" merge-base --is-ancestor "$ARTEMIS_BASE" HEAD || die "$SRC isn't based on $ARTEMIS_BASE"
    local t
    t=$(mktemp -d)
    git -C "$SRC" format-patch -q --zero-commit -o "$t" "$ARTEMIS_BASE..HEAD"
    local want have
    have=$(ids_of_patches "$t"/*.patch 2>/dev/null | tr '\n' ' ')
    want=$(ids_of_patches "$HERE"/patches/*.patch 2>/dev/null | tr '\n' ' ')
    rm -rf "$t"
    if [ "$have" != "$want" ]; then
        echo "check: $SRC's commits after the base are not patches/ (build.sh patches writes them)" >&2
        return 1
    fi
    [ -z "$(git -C "$SRC" status --porcelain --untracked-files=no)" ] || { echo "check: $SRC has changes not committed" >&2; return 1; }
    echo "check: $SRC = base + $(ls "$HERE"/patches/*.patch | wc -l) patches"
}

patches() {
    [ -d "$SRC/.git" ] || die "no source in $SRC"
    rm -f "$HERE"/patches/*.patch
    mkdir -p "$HERE/patches"
    git -C "$SRC" format-patch -q -N --zero-commit --no-signature -o "$HERE/patches" "$ARTEMIS_BASE..HEAD"
    ls "$HERE/patches"
}

mkspec() {
    # the cross mkspec and qt.conf with this PC's sysroot in them (qmake wants absolute paths)
    local d=$OUT/mkspecs/linux-clang-aarch64
    mkdir -p "$d"
    sed -e "s|@SYSROOT@|$SYSROOT|g" -e "s|@CPUFLAGS@|$CPUFLAGS|g" "$HERE/mkspecs/linux-clang-aarch64/qmake.conf.in" > "$d/qmake.conf"
    printf '#include "%s/usr/lib/qt6/mkspecs/linux-clang/qplatformdefs.h"\n' "$SYSROOT" > "$d/qplatformdefs.h"
    sed -e "s|@SYSROOT@|$SYSROOT|g" -e "s|@SPEC@|$d|g" "$HERE/mkspecs/qt.conf.in" > "$OUT/qt.conf"
}

build() {
    [ -d "$SRC/.git" ] || die "no source in $SRC (build.sh fetch)"
    [ -d "$SYSROOT/usr/lib/qt6" ] || die "no Qt 6 in the sysroot $SYSROOT"
    command -v qmake6 >/dev/null || die "qmake6 (the PC's Qt 6) is needed"
    mkdir -p "$OUT"
    mkspec
    export PKG_CONFIG_SYSROOT_DIR=$SYSROOT
    export PKG_CONFIG_LIBDIR=$SYSROOT/usr/lib/pkgconfig:$SYSROOT/usr/share/pkgconfig
    export PKG_CONFIG_PATH=
    (cd "$OUT" && qmake6 -qtconf "$OUT/qt.conf" -spec "$OUT/mkspecs/linux-clang-aarch64" "$SRC/artemis.pro" CONFIG+=release &&
        make -j"$JOBS" release)
    # the decode benchmark (bench/decode-bench.c: per-frame decode latency, V4L2 against software)
    clang --target=aarch64-unknown-linux-gnu --sysroot="$SYSROOT" -fuse-ld=lld -O2 $CPUFLAGS -Wall \
        -o "$OUT/decode-bench" "$HERE/bench/decode-bench.c" -lavcodec -lavutil
    # the OLED panel refresh (tools/artemis-refresh.c: both screens' colour noise; run-artemis runs it)
    clang --target=aarch64-unknown-linux-gnu --sysroot="$SYSROOT" -fuse-ld=lld -O2 $CPUFLAGS -Wall \
        -I"$SYSROOT/usr/include/SDL2" -D_REENTRANT -o "$OUT/artemis-refresh" "$HERE/tools/artemis-refresh.c" -lSDL2
    file "$OUT/app/artemis" | grep -q 'ARM aarch64' || die "no aarch64 artemis in $OUT/app"
    echo "build: $OUT/app/artemis"
}

bundle() {
    [ -x "$OUT/app/artemis" ] || die "nothing built in $OUT (build.sh build)"
    python3 -I "$HERE/bundle.py" "$SYSROOT" "$OUT/app/artemis" "$HERE/device-libs.txt" "$BUNDLE" | grep -v '^from device'
    find "$BUNDLE" -type f \( -name '*.so*' -o -name artemis \) -exec llvm-strip --strip-unneeded {} +
    install -m 0755 "$HERE/artemis.sh" "$BUNDLE/artemis.sh"
    install -m 0755 "$OUT/decode-bench" "$BUNDLE/bin/decode-bench"
    install -m 0755 "$OUT/artemis-refresh" "$BUNDLE/bin/artemis-refresh"
    llvm-strip --strip-unneeded "$BUNDLE/bin/decode-bench" "$BUNDLE/bin/artemis-refresh"
    mkdir -p "$BUNDLE/share"
    install -m 0644 "$SRC/LICENSE" "$BUNDLE/share/LICENSE"
    {
        echo "BananaOS Artemis for the AYN Thor (GPL-3.0-or-later, as upstream: share/LICENSE)"
        echo "upstream: $ARTEMIS_UPSTREAM $ARTEMIS_BASE"
        echo "source: BananaOS-Thor rocknix/artemis (build.sh, patches/), built from $(git -C "$SRC" rev-parse HEAD)"
        echo "patches:"
        git -C "$SRC" log --reverse --format='  %h %s' "$ARTEMIS_BASE..HEAD"
    } > "$BUNDLE/share/SOURCE"
    git -C "$SRC" rev-parse --short HEAD > "$BUNDLE/share/VERSION"
    # the Artemis tab's "Test stream": a synthetic clip played without a PC (ARTEMIS_LOCAL_STREAM)
    [ -f "$OUT/test-1080p60.264" ] || "$HERE/bench/make-clips.sh" --test "$OUT/test-1080p60.264"
    install -m 0644 "$OUT/test-1080p60.264" "$BUNDLE/share/test-1080p60.264"
    du -sh "$BUNDLE"
}

device_libs() {
    local h=${1:?host}
    ssh "root@$h" 'cd /usr/lib && ls | grep "\.so\."' > "$HERE/device-libs.txt"
    wc -l "$HERE/device-libs.txt"
}

case ${1:-} in
fetch) fetch ;;
check) check ;;
patches) patches ;;
build) build ;;
bundle) bundle ;;
all) fetch; check; build; bundle ;;
device-libs) device_libs "${2:-}" ;;
*) sed -n '2,/^set -euo/p' "$0" | sed '$d' >&2; exit 2 ;;
esac
