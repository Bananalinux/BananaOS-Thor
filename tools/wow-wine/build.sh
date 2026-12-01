#!/bin/bash
# Build the aarch64 Wine for WoW Forever on the AYN Thor: GE-Proton11-12's Wine (Valve's Wine 11.0 + wine-staging +
# GE's patches, prepared exactly as GE's own protonprep script does it) plus BananaOS's patches in patches/.
#
# Cross build on an x86_64 Linux host (Ubuntu 24.04 tested): the unix side with clang against a pinned Debian 12
# (bookworm, glibc 2.36) arm64 sysroot, the PE side with llvm-mingw's aarch64-w64-mingw32. Output: a GE-style files/
# tree (bin/, lib/wine/aarch64-unix/, lib/wine/aarch64-windows/, share/wine/) packed as a .tar.zst with its SHA-256.
#
# Usage: tools/wow-wine/build.sh [step...]     steps: fetch sysroot prep tools configure build install package
#                                              (none = all, in that order)
# Env:   WORK=dir    work tree (default: ./wow-wine-work, about 10 GB)
#        STOCK=1     leave out patches/ (GE's Wine as shipped: the "before" side of the regression test)
#        JOBS=n      parallel jobs (default: nproc)
# Needs: git curl zstd clang lld llvm flex bison autoconf automake gettext python3 pkg-config mmdebstrap
#        debian-archive-keyring libfreetype-dev (host tools) libwayland-bin (host wayland-scanner), sudo for mmdebstrap unless run as root.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(realpath -m "${WORK:-$PWD/wow-wine-work}")
STOCK=${STOCK:-0}
JOBS=${JOBS:-$(nproc)}

# ---- pinned sources ------------------------------------------------------------------------------------------------
GE_URL=https://github.com/GloriousEggroll/proton-ge-custom
GE_TAG=GE-Proton11-12
GE_COMMIT=f85547f0ea51ac356ab42b4de57b927b0044cc85
WINE_URL=https://github.com/ValveSoftware/wine            # GE's 'wine' submodule at GE_TAG
WINE_COMMIT=fda79a585939fb7512dc220a11249f9ffe825fcf
WINE_REVERTED=e813ca5771658b00875924ab88d525322e50d39f    # protonprep reverts it ("Remove configure"), so fetch it
STAGING_URL=https://github.com/wine-staging/wine-staging  # GE's 'wine-staging' submodule at GE_TAG
STAGING_COMMIT=6cc805ea57132eeaf44764e9213823c9b8d0d300
LLVM_MINGW_TAG=20261104
LLVM_MINGW_FILE=llvm-mingw-$LLVM_MINGW_TAG-ucrt-ubuntu-22.04-x86_64.tar.xz
LLVM_MINGW_SHA256=919380403de87dca3c581c2053230cd298af5e891286628ba0613b7fed370926
DEBIAN_SNAPSHOT=20261101T000000Z
DEBIAN_SUITE=bookworm
SYSROOT_PKGS="libc6-dev,libgcc-12-dev,linux-libc-dev,libx11-dev,libxext-dev,libxrandr-dev,libxi-dev,libxcursor-dev,\
libxfixes-dev,libxinerama-dev,libxcomposite-dev,libxrender-dev,libxxf86vm-dev,libxkbfile-dev,libxkbregistry-dev,\
libfreetype-dev,libfontconfig-dev,libvulkan-dev,libsdl2-dev,libpulse-dev,libasound2-dev,libgnutls28-dev,libdbus-1-dev,\
libudev-dev,libwayland-dev,libxkbcommon-dev,libegl-dev,libgl-dev,libunwind-dev,libpcsclite-dev,libosmesa6-dev"

# GE's own aarch64 flags (proton-ge-custom Makefile.in: aarch64_CFLAGS)
ARCH_CFLAGS="-march=armv8.2-a -mtune=cortex-x3"
# reproducible output: no work-dir paths in the binaries (assert strings), PE time stamps from SOURCE_DATE_EPOCH
# (lld), here GE_COMMIT's commit time
PREFIX_MAP="-ffile-prefix-map=$WORK=/wow-wine-work"
export SOURCE_DATE_EPOCH=1793686751

SRC=$WORK/proton-ge-custom
WINE=$SRC/wine
SYSROOT=$WORK/sysroot-$DEBIAN_SUITE-arm64
TOOLCHAIN=$WORK/llvm-mingw-$LLVM_MINGW_TAG
TOOLS=$WORK/build-tools
if [ "$STOCK" = 1 ]; then FLAVOUR=stock; else FLAVOUR=wow; fi
BUILD=$WORK/build-aarch64-$FLAVOUR
DEST=$WORK/dest-$FLAVOUR
VERSION=$GE_TAG-aarch64-$FLAVOUR

log() { printf '\n== %s\n' "$*" >&2; }
as_root() { if [ "$(id -u)" = 0 ]; then "$@"; else sudo "$@"; fi; }

git_at() {  # dir url commit: a shallow checkout of exactly that commit
    local dir=$1 url=$2 commit=$3
    if [ "$(git -C "$dir" rev-parse HEAD^{commit} 2>/dev/null)" != "$commit" ]; then
        rm -rf "$dir"; git init -q "$dir"
        git -C "$dir" fetch -q --depth 1 "$url" "$commit"
        git -C "$dir" checkout -q FETCH_HEAD
    fi
    [ "$(git -C "$dir" rev-parse HEAD)" = "$commit" ]
}

step_fetch() {
    log "fetch: $GE_TAG, Valve wine $WINE_COMMIT, wine-staging $STAGING_COMMIT, llvm-mingw $LLVM_MINGW_TAG"
    mkdir -p "$WORK"
    git_at "$SRC" "$GE_URL" "$GE_COMMIT"
    # the submodule pins of the tag must be the ones above
    [ "$(git -C "$SRC" ls-tree HEAD wine | awk '{print $3}')" = "$WINE_COMMIT" ]
    [ "$(git -C "$SRC" ls-tree HEAD wine-staging | awk '{print $3}')" = "$STAGING_COMMIT" ]
    git_at "$SRC/wine-staging" "$STAGING_URL" "$STAGING_COMMIT"
    if git -C "$WINE" cat-file -e "$WINE_COMMIT^{commit}" 2>/dev/null; then
        git -C "$WINE" checkout -q --detach "$WINE_COMMIT"
    else
        git_at "$WINE" "$WINE_URL" "$WINE_COMMIT"
    fi
    [ "$(git -C "$WINE" rev-parse HEAD)" = "$WINE_COMMIT" ]
    git -C "$WINE" cat-file -e "$WINE_REVERTED^" 2>/dev/null ||
        git -C "$WINE" fetch -q --depth 2 "$WINE_URL" "$WINE_REVERTED"

    if [ ! -x "$TOOLCHAIN/bin/aarch64-w64-mingw32-clang" ]; then
        curl -fsSL -o "$WORK/$LLVM_MINGW_FILE" \
            "https://github.com/mstorsjo/llvm-mingw/releases/download/$LLVM_MINGW_TAG/$LLVM_MINGW_FILE"
        echo "$LLVM_MINGW_SHA256  $WORK/$LLVM_MINGW_FILE" | sha256sum -c -
        rm -rf "$TOOLCHAIN.tmp"; mkdir -p "$TOOLCHAIN.tmp"
        tar -C "$TOOLCHAIN.tmp" --strip-components=1 -xf "$WORK/$LLVM_MINGW_FILE"
        mv "$TOOLCHAIN.tmp" "$TOOLCHAIN"
    fi
}

step_sysroot() {
    [ -e "$SYSROOT/.complete" ] && return 0
    log "sysroot: Debian $DEBIAN_SUITE arm64 from snapshot $DEBIAN_SNAPSHOT"
    # built aside and moved into place when complete, so an interrupted run is never taken for a finished one
    local tmp=$SYSROOT.tmp
    as_root rm -rf "$SYSROOT" "$tmp"
    as_root mmdebstrap --variant=extract --architectures=arm64 \
        --keyring=/usr/share/keyrings/debian-archive-keyring.gpg \
        --aptopt='Acquire::Check-Valid-Until "false"' \
        --include="$SYSROOT_PKGS" "$DEBIAN_SUITE" "$tmp" \
        "http://snapshot.debian.org/archive/debian/$DEBIAN_SNAPSHOT/"
    as_root chown -R "$(id -u):$(id -g)" "$tmp"
    # Debian's lib*.so dev links point at /lib/...: make them relative so they resolve inside the sysroot
    find "$tmp/usr/lib" -type l -lname '/*' | while read -r l; do
        ln -sfn "$(realpath -m --relative-to="$(dirname "$l")" "$tmp$(readlink "$l")")" "$l"
    done
    touch "$tmp/.complete"
    mv "$tmp" "$SYSROOT"
}

step_prep() {
    log "prep: GE's protonprep wine section, then patches/ (STOCK=$STOCK)"
    # GE's script: the patch helpers (lines before the first section) and section "(2) WINE PATCHING", which starts by
    # resetting and cleaning the wine tree, so this step can be run again.
    local prep=$WORK/ge-wine-prep.sh script=$SRC/patches/protonprep-valve-staging.sh marker
    for marker in '### (1) PREP SECTION ###' '### (2) WINE PATCHING ###' '### END WINE PATCHING ###'; do
        grep -qxF "$marker" "$script" || { echo "GE's prep script has no '$marker' line" >&2; exit 1; }
    done
    { sed -n '1,/^### (1) PREP SECTION ###/p' "$script" | sed '$d'
      sed -n '/^### (2) WINE PATCHING ###/,/^### END WINE PATCHING ###/p' "$script"; } > "$prep"
    grep -q 'git reset --hard HEAD' "$prep"
    (cd "$SRC" && bash "$prep") > "$WORK/ge-wine-prep.log" 2>&1 ||
        { tail -30 "$WORK/ge-wine-prep.log"; exit 1; }
    # patch, git apply and wine-staging's patchinstall.py each word a failure differently
    if grep -Ei 'failed|^reversed|malformed patch|no file to patch|can.t find file|^error' "$WORK/ge-wine-prep.log"; then
        echo "GE's patches did not apply cleanly (see $WORK/ge-wine-prep.log)" >&2; exit 1
    fi
    # GE's Makefile.in (.wine-post-source): generate the Vulkan thunks and the spec-derived files (syscall tables)
    (cd "$WINE" && XDG_CACHE_HOME="$WORK/cache" dlls/winevulkan/make_vulkan -x vk.xml -X video.xml &&
     tools/make_specfiles) >> "$WORK/ge-wine-prep.log" 2>&1 || { tail -30 "$WORK/ge-wine-prep.log"; exit 1; }
    if [ "$STOCK" != 1 ]; then
        for p in "$HERE"/patches/*.patch; do
            echo "applying $(basename "$p")" >&2
            patch -d "$WINE" -Np1 --no-backup-if-mismatch < "$p"
        done
    fi
    git -C "$WINE" diff --stat HEAD -- include/wine/asm.h dlls/ntdll/unix/signal_arm64.c >&2 || true
}

step_tools() {
    [ -x "$TOOLS/tools/winebuild/winebuild" ] && [ "$TOOLS/Makefile" -nt "$WINE/configure" ] && return 0
    log "tools: host (x86_64) build tools"
    rm -rf "$TOOLS"; mkdir -p "$TOOLS"
    (cd "$TOOLS" && "$WINE/configure" --enable-win64 --without-mingw --disable-tests --without-x --without-wayland \
        --without-vulkan --without-ffmpeg CFLAGS="-O2" > configure.log 2>&1 &&
     make -j"$JOBS" __tooldeps__ > make.log 2>&1) || { tail -30 "$TOOLS"/*.log; exit 1; }
}

step_configure() {
    log "configure: aarch64-linux-gnu unix side, aarch64 PE side ($FLAVOUR)"
    rm -rf "$BUILD"; mkdir -p "$BUILD"
    # every aarch64 link through lld, also the ones that don't take LDFLAGS (wine-preloader): clang looks for
    # aarch64-linux-gnu-ld on PATH first
    mkdir -p "$WORK/bin"; ln -sfn "$(command -v ld.lld)" "$WORK/bin/aarch64-linux-gnu-ld"
    export PATH="$WORK/bin:$TOOLCHAIN/bin:$PATH"
    export PKG_CONFIG_LIBDIR="$SYSROOT/usr/lib/aarch64-linux-gnu/pkgconfig:$SYSROOT/usr/share/pkgconfig"
    export PKG_CONFIG_SYSROOT_DIR="$SYSROOT"
    (cd "$BUILD" && "$WINE/configure" \
        --host=aarch64-linux-gnu --build=x86_64-linux-gnu \
        --prefix=/usr --enable-archs=aarch64 --with-mingw=clang --disable-tests \
        --with-wine-tools="$TOOLS" \
        --with-x --without-wayland --with-vulkan --with-sdl --with-pulse --with-alsa --with-gnutls --with-freetype \
        --with-fontconfig --with-dbus --with-udev --with-opengl --with-unwind \
        --without-ffmpeg --disable-winedmo --disable-wineopenxr --without-cups --without-sane --without-gphoto --without-v4l2 \
        --without-krb5 --without-netapi --without-pcap --without-capi --without-oss --without-usb --without-xshape \
        PKG_CONFIG=pkg-config CC="clang --target=aarch64-linux-gnu --sysroot=$SYSROOT" \
        CFLAGS="-O2 $ARCH_CFLAGS $PREFIX_MAP" \
        LDFLAGS="-fuse-ld=lld -Wl,--allow-shlib-undefined" \
        WAYLAND_SCANNER="$(command -v wayland-scanner)" \
        CROSSCFLAGS="-O2 $ARCH_CFLAGS $PREFIX_MAP" \
        > configure.log 2>&1) || { tail -40 "$BUILD/configure.log"; exit 1; }
    grep -E '^configure: (WARNING|.* not found|Finished)' "$BUILD/configure.log" >&2 || true
}

step_build() {
    log "build ($FLAVOUR, -j$JOBS)"
    export PATH="$WORK/bin:$TOOLCHAIN/bin:$PATH"
    make -C "$BUILD" -j"$JOBS" > "$BUILD/make.log" 2>&1 || { grep -n 'error' "$BUILD/make.log" | tail -30; exit 1; }
}

step_install() {
    log "install: GE files/ layout in $DEST/files"
    export PATH="$WORK/bin:$TOOLCHAIN/bin:$PATH"
    rm -rf "$DEST"; mkdir -p "$DEST"
    make -C "$BUILD" install DESTDIR="$DEST/stage" > "$BUILD/install.log" 2>&1
    mv "$DEST/stage/usr" "$DEST/files"; rmdir "$DEST/stage"
    # a cross install leaves the loader in lib/wine/aarch64-unix only; bin/wine as in a native install and GE's tree
    [ -e "$DEST/files/bin/wine" ] || ln -s ../lib/wine/aarch64-unix/wine "$DEST/files/bin/wine"
    rm -rf "$DEST/files/include" "$DEST/files/share/man" "$DEST/files/share/applications"
    # import/static libraries are for building against Wine, not for running it (GE ships none either)
    find "$DEST/files/lib/wine" -name '*.a' -delete
    # debug info out (GE ships stripped files too); PE files keep their export/import tables
    find "$DEST/files" -type f \( -path '*/aarch64-unix/*' -o -path '*/bin/*' \) -exec sh -c \
        'for f; do if head -c4 "$f" | grep -q ELF; then llvm-strip --strip-unneeded "$f"; fi; done' sh {} +
    find "$DEST/files/lib/wine/aarch64-windows" -type f -exec llvm-strip --strip-debug {} + 2>/dev/null || true
    # licences (LGPL-2.1+: the source is the pinned revisions + patches above; see tools/wow-wine/README.md)
    mkdir -p "$DEST/files/share/doc/wine"
    cp "$WINE/COPYING.LIB" "$WINE/LICENSE" "$WINE/AUTHORS" "$DEST/files/share/doc/wine/"
    mkdir -p "$DEST/files/share/doc/wine/patches"
    if [ "$STOCK" != 1 ]; then cp "$HERE"/patches/*.patch "$DEST/files/share/doc/wine/patches/"; fi
    cp "$0" "$DEST/files/share/doc/wine/build.sh"
    printf '%s\n' "$VERSION" "GE: $GE_URL $GE_TAG ($GE_COMMIT)" "wine: $WINE_URL $WINE_COMMIT" \
        "wine-staging: $STAGING_URL $STAGING_COMMIT" "llvm-mingw: $LLVM_MINGW_TAG" \
        "sysroot: debian $DEBIAN_SUITE arm64 snapshot $DEBIAN_SNAPSHOT" > "$DEST/files/share/doc/wine/BUILD-INFO"
    # shared libraries the tree needs from the device (dlopen()ed ones like libvulkan, libSDL2, libXrandr are not here)
    (cd "$DEST/files" && "$TOOLCHAIN/bin/llvm-readelf" -d bin/wineserver lib/wine/aarch64-unix/* 2>/dev/null |
        sed -n 's/.*Shared library: \[\(.*\)\]/\1/p' | sort | uniq -c | sort -rn) > "$DEST/files/share/doc/wine/NEEDED"
}

step_package() {
    log "package"
    local tarball=$WORK/wine-$VERSION.tar.zst
    # reproducible archive: fixed order, owner and times
    # unpacks as wine-wow/files/... (stock: wine-stock/files/...), e.g. tar -C /data/pc/runtime -xf <tarball>
    tar -C "$DEST" --sort=name --owner=0 --group=0 --numeric-owner --mtime='2026-12-01 00:00:00Z' \
        --transform "s,^files,wine-$FLAVOUR/files," -cf - files | zstd -19 -T"$JOBS" -q -o "$tarball" -f
    (cd "$WORK" && sha256sum "$(basename "$tarball")" | tee "$tarball.sha256")
}

steps=${*:-fetch sysroot prep tools configure build install package}
for s in $steps; do "step_$s"; done
