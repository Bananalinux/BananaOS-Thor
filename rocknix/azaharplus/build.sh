#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# BananaOS's AzaharPlus for the AYN Thor: AzaharPlus (GPL-3.0-or-later, the Azahar 3DS emulator fork that loads every
# game file a Citra fork loads) at the release in upstream.conf, with this folder's patches/ on top (ROCKNIX's own
# azahar-sa patches, fitted), cross-built for the Thor's aarch64 ROCKNIX against an Arch Linux ARM sysroot and bundled
# with the libraries ROCKNIX lacks (README.md says why and what).
#
#   rocknix/azaharplus/build.sh fetch     the source: the release's unified-source tarball (sha256 checked) as the
#                                         commit "upstream", + patches/ (git am), branch bananaos/thor, in
#                                         AZAHARPLUS_SRC (its git folder beside it: AZAHARPLUS_SRC.git, since the
#                                         source's CMake treats a .git folder in it as a submodule checkout)
#   rocknix/azaharplus/build.sh check     does the branch hold exactly patches/ (patch ids)? exit 1 when not
#   rocknix/azaharplus/build.sh patches   patches/ written again from the branch's commits after "upstream"
#   rocknix/azaharplus/build.sh build     CMake + Ninja into AZAHARPLUS_OUT (the sysroot's Qt 6, clang, lld)
#   rocknix/azaharplus/build.sh bundle    AZAHARPLUS_BUNDLE_OUT: bin/azahar, lib/, plugins/, the licence and source note
#   rocknix/azaharplus/build.sh all       fetch, check, build, bundle
#
# Environment: ALARM_SYSROOT (~/Projects/thor-rocknix/alarm-sysroot; qt6-multimedia is added from ALARM_PKGS,
# ~/Projects/thor-rocknix/alarm-dl/pkgs, or the Arch Linux ARM mirror when it lacks it), AZAHARPLUS_SRC
# (~/Projects/thor-rocknix/azaharplus/src), AZAHARPLUS_OUT (.../out), AZAHARPLUS_BUNDLE_OUT (.../bundle), AZAHARPLUS_DL
# (where the tarball is kept, .../src-dl), DEVICE_LIBS (the Thor's /usr/lib list, rocknix/artemis/device-libs.txt), JOBS.
set -euo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
. "$HERE/upstream.conf"
T=${THOR_PROJECTS:-$HOME/Projects/thor-rocknix}
SYSROOT=${ALARM_SYSROOT:-$T/alarm-sysroot}
SRC=${AZAHARPLUS_SRC:-$T/azaharplus/src}
OUT=${AZAHARPLUS_OUT:-$T/azaharplus/out}
BUNDLE=${AZAHARPLUS_BUNDLE_OUT:-$T/azaharplus/bundle}
DL=${AZAHARPLUS_DL:-$T/azaharplus/src-dl}
PKGS=${ALARM_PKGS:-$T/alarm-dl/pkgs}
DEVICE_LIBS=${DEVICE_LIBS:-$HERE/../artemis/device-libs.txt}
JOBS=${JOBS:-$(nproc)}
BRANCH=bananaos/thor
# the Thor's CPU (Snapdragon 8 Gen 2): ARMv8.2+ with dot product and fp16; no SVE (rocknix/artemis/README.md)
CPUFLAGS="-march=armv8.2-a+crypto+dotprod+fp16+rcpc -mtune=cortex-x3"
G() { git -c user.name=JorreFog -c user.email=JorreFog@users.noreply.github.com --git-dir="$SRC.git" --work-tree="$SRC" "$@"; }

die() { echo "build.sh: $*" >&2; exit 1; }

fetch() {
    if [ -d "$SRC.git" ]; then
        echo "fetch: $SRC is there ($(G rev-parse --abbrev-ref HEAD) $(G rev-parse --short HEAD)), left as it is"
        return 0
    fi
    local tb=$DL/${AZAHARPLUS_URL##*/}
    mkdir -p "$DL"
    if [ ! -f "$tb" ]; then curl -fL --retry 3 -o "$tb.part" "$AZAHARPLUS_URL" && mv "$tb.part" "$tb"; fi
    echo "$AZAHARPLUS_SHA256  $tb" | sha256sum -c --quiet - || die "$tb: not the sha256 upstream.conf names"
    rm -rf "$SRC"
    mkdir -p "$SRC"
    tar -xJf "$tb" -C "$SRC" --strip-components=1
    git init -q --bare "$SRC.git"
    git --git-dir="$SRC.git" config core.bare false
    G symbolic-ref HEAD "refs/heads/$BRANCH"
    G add -A -f .
    # (a fixed date: the same tarball gives the same commit)
    GIT_AUTHOR_DATE="2026-10-09T10:12:07Z" GIT_COMMITTER_DATE="2026-10-09T10:12:07Z" \
        G commit -q -m "AzaharPlus $AZAHARPLUS_VERSION unified source (${AZAHARPLUS_URL##*/})"
    G tag -f upstream >/dev/null
    local p=("$HERE"/patches/*.patch)
    [ -e "${p[0]}" ] && G am -q --committer-date-is-author-date "${p[@]}"
    echo "fetch: $SRC at $(G rev-parse --short HEAD), $(ls "$HERE"/patches/*.patch 2>/dev/null | wc -l) patches"
}

ids_of_patches() { local f; for f in "$@"; do git patch-id --stable < "$f" | cut -d' ' -f1; done; }

check() {
    [ -d "$SRC.git" ] || die "no source in $SRC (build.sh fetch)"
    local t have want
    t=$(mktemp -d)
    G format-patch -q --zero-commit -o "$t" upstream..HEAD
    have=$(ids_of_patches "$t"/*.patch 2>/dev/null | tr '\n' ' ')
    want=$(ids_of_patches "$HERE"/patches/*.patch 2>/dev/null | tr '\n' ' ')
    rm -rf "$t"
    if [ "$have" != "$want" ]; then
        echo "check: $SRC's commits after upstream are not patches/ (build.sh patches writes them)" >&2
        return 1
    fi
    # (CMake's configure copies hooks/pre-commit into .git/hooks of the source: not a change)
    [ -z "$(G status --porcelain --untracked-files=no)" ] || { echo "check: $SRC has changes not committed" >&2; return 1; }
    echo "check: $SRC = upstream + $(ls "$HERE"/patches/*.patch | wc -l) patches"
}

patches() {
    [ -d "$SRC.git" ] || die "no source in $SRC"
    rm -f "$HERE"/patches/*.patch
    mkdir -p "$HERE/patches"
    G format-patch -q --zero-commit --no-signature -o "$HERE/patches" upstream..HEAD
    ls "$HERE/patches"
}

sysroot_pkgs() {
    # Qt Multimedia (Azahar's camera links it) isn't in the Artemis sysroot: its Arch Linux ARM package, checked
    [ -f "$SYSROOT/usr/lib/libQt6Multimedia.so.6" ] && return 0
    local p=$AZAHARPLUS_ALARM_PKGS f=$PKGS/$AZAHARPLUS_ALARM_PKGS
    mkdir -p "$PKGS"
    [ -f "$f" ] || curl -fL -o "$f" "http://mirror.archlinuxarm.org/aarch64/extra/$p"
    echo "$AZAHARPLUS_ALARM_SHA256  $f" | sha256sum -c --quiet - || die "$f: not the sha256 upstream.conf names"
    tar -xJf "$f" -C "$SYSROOT" --exclude=.PKGINFO --exclude=.BUILDINFO --exclude=.MTREE --exclude=.INSTALL
}

build() {
    [ -d "$SRC/src" ] || die "no source in $SRC (build.sh fetch)"
    [ -d "$SYSROOT/usr/lib/qt6" ] || die "no Qt 6 in the sysroot $SYSROOT"
    command -v ninja >/dev/null && command -v clang++ >/dev/null || die "ninja and clang are needed"
    sysroot_pkgs
    mkdir -p "$OUT"
    sed -e "s|@SYSROOT@|$SYSROOT|g" -e "s|@CPUFLAGS@|$CPUFLAGS|g" "$HERE/aarch64-thor.cmake.in" > "$OUT/toolchain.cmake"
    # ROCKNIX's azahar-sa options (package.mk) + what the cross build needs: Qt from the sysroot, no FFmpeg (video
    # dumping wants FFmpeg 7; ROCKNIX's build has none either), no libusb (the GameCube adapter), libzip without zstd (the
    # sysroot's zstd has no static library), no LTO, and DT_RPATH $ORIGIN/../lib (bundle.py's lib/, for the
    # program and every plugin it loads)
    cmake -G Ninja -S "$SRC" -B "$OUT" -DCMAKE_TOOLCHAIN_FILE="$OUT/toolchain.cmake" -DCMAKE_BUILD_TYPE=Release \
        -DUSE_SYSTEM_QT=ON -DENABLE_QT=ON -DENABLE_QT_TRANSLATION=OFF -DENABLE_OPENGL=ON -DENABLE_VULKAN=ON \
        -DENABLE_SDL2=ON -DENABLE_TESTS=OFF -DENABLE_ROOM=OFF -DUSE_DISCORD_PRESENCE=OFF \
        -DENABLE_FFMPEG=OFF -DENABLE_LIBUSB=OFF -DENABLE_ZSTD=OFF -DENABLE_LTO=OFF -DCITRA_WARNINGS_AS_ERRORS=OFF \
        -DCMAKE_SKIP_RPATH=ON "-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -Wl,--disable-new-dtags,-rpath,'\$ORIGIN/../lib'" >/dev/null
    ninja -C "$OUT" -j"$JOBS" citra_meta
    local b=$OUT/bin/Release/azahar
    file "$b" | grep -q 'ARM aarch64' || die "no aarch64 azahar in $OUT/bin/Release"
    readelf -dW "$b" | grep -q 'RPATH.*\$ORIGIN/../lib' || die "$b has no DT_RPATH \$ORIGIN/../lib"
    echo "build: $b"
}

bundle() {
    local b=$OUT/bin/Release/azahar
    [ -x "$b" ] || die "nothing built in $OUT (build.sh build)"
    python3 -I "$HERE/bundle.py" "$SYSROOT" "$b" "$DEVICE_LIBS" "$BUNDLE" | grep -v '^from device'
    find "$BUNDLE" -type f \( -name '*.so*' -o -name azahar \) -exec llvm-strip --strip-unneeded {} +
    mkdir -p "$BUNDLE/share"
    install -m 0644 "$SRC/LICENSE.txt" "$BUNDLE/share/LICENSE"
    # AzaharPlus' built-in 3DS cheat list as a file: banana-cheats (the menu's Cheats page) lists it as AzaharPlus does
    python3 -I "$HERE/cheats-builtin.py" "$SRC" "$BUNDLE/share/cheats-builtin.json"
    {
        echo "BananaOS AzaharPlus for the AYN Thor (GPL-3.0-or-later, as upstream: share/LICENSE)"
        echo "upstream: AzaharPlus $AZAHARPLUS_VERSION ($AZAHARPLUS_URL, sha256 $AZAHARPLUS_SHA256, commit $AZAHARPLUS_COMMIT)"
        echo "source: BananaOS-Thor rocknix/azaharplus (build.sh, patches/), built from $(G rev-parse HEAD)"
        echo "patches:"
        G log --reverse --format='  %h %s' upstream..HEAD
    } > "$BUNDLE/share/SOURCE"
    echo "$AZAHARPLUS_VERSION+$(G rev-parse --short HEAD)" > "$BUNDLE/share/VERSION"
    du -sh "$BUNDLE"
}

case ${1:-} in
fetch) fetch ;;
check) check ;;
patches) patches ;;
build) build ;;
bundle) bundle ;;
all) fetch; check; build; bundle ;;
*) sed -n '2,/^set -euo/p' "$0" | sed '$d' >&2; exit 2 ;;
esac
