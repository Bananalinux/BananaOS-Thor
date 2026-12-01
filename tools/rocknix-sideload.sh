#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# BananaOS's dual-screen menu onto a ROCKNIX that already runs (the AYN Thor), without building a ROCKNIX image:
# what the banana-frontend package installs (rocknix/packages/ui/banana-frontend) staged into /storage/.banana/root on
# the handheld, laid over ROCKNIX's read-only root by banana-root.service, and the menu started through banana-ns in
# EmulationStation's place. BananaDS comes along when its aarch64 build is there (BANANADS_BIN, its shaders from
# BANANADS_SRC: the KMS + widescreen branch), and so do the owner's apps when their builds are on this PC: PokeDaisy
# (POKEDAISY_PKG, the package pokedaisy-build/build.sh makes) and Artemis (BananaOS' own fork for the Thor, built by
# rocknix/artemis/build.sh into ARTEMIS_FORK_BUNDLE; ARTEMIS_BUNDLE=<a bundle> stages another one, such as the ported
# ~/Projects/thor-rocknix/artemis-bundle-androidui of before); an empty value leaves one out. The other emulators of Banana's own (BananaFront...) need the image
# (docs/THOR-ROCKNIX.md). See rocknix/sideload/README.md.
#
#   tools/rocknix-sideload.sh build                 cross-build banana-ui (SDL=1 ALSA=1) and its helpers for aarch64
#                                                   (CROSS=<Buildroot host dir> with an aarch64 toolchain and sysroot)
#   tools/rocknix-sideload.sh install <host>        stage and copy it, set up the units, switch the frontend now
#   tools/rocknix-sideload.sh uninstall <host> [--purge]   back to EmulationStation (--purge: the menu's data too)
#   tools/rocknix-sideload.sh stage <dir>           what install copies, staged into <dir> (root/, kit/), for a look
#   tools/rocknix-sideload.sh package <out.tar> [--from <staged dir>]
#                                                   what install copies as an update package for the menu (Settings >
#                                                   System > Updates > Update, from banana/updates on the card): a
#                                                   manifest (version, sha256) and payload.tar.gz (root/, kit/). The
#                                                   version: SIDELOAD_VERSION, default VERSION-sideload.<UTC time>
#   BANANA_COMPOSITOR=banana-wl BANANA_WL_BIN=<banana-wl built by a ROCKNIX build> tools/rocknix-sideload.sh install ...
#                                                   also banana-wl and the chooser in sway.service, for ROCKNIX's setting
#                                                   banana.compositor (sway stays the default; docs/review/14)
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
PKG=$HERE/rocknix/packages/ui/banana-frontend
KIT=$HERE/rocknix/sideload
CROSS=${CROSS:-/data2/BananaLinux-thor/output/thor/host}
SSH=(ssh -o BatchMode=yes -o ConnectTimeout=8)
BANANADS_BIN=${BANANADS_BIN:-$HOME/Projects/thor-rocknix/bananads/build-quick/bananads}
BANANADS_SRC=${BANANADS_SRC:-$HOME/sd-thor-quick}
# the video backgrounds' FFmpeg (headers + the Thor image's .so files: its sonames, not the Buildroot sysroot's)
FFMPEG_DIR=${FFMPEG_DIR:-$HOME/Projects/thor-rocknix/ffmpeg-thor}
# adb over USB (Settings > Network > USB > adb: usb-debug mode adb): Buildroot's android-tools adbd (4.2.2, Apache-2.0),
# from the BananaOS Thor build's target (banana_thor_defconfig: BR2_PACKAGE_ANDROID_TOOLS_ADBD; make -C output/thor
# android-tools-rebuild)
ADBD=${ADBD:-$(dirname "$CROSS")/target/usr/bin/adbd}
POKEDAISY_PKG=${POKEDAISY_PKG-$HOME/Projects/thor-rocknix/pokedaisy-build/out/pkg/pokedaisy-linux-aarch64}
# Artemis: BananaOS' fork (rocknix/artemis/build.sh's bundle) when it is built, else the ported one of before
# AzaharPlus (the 3DS default: rocknix/azaharplus/build.sh's bundle; AZAHARPLUS_BUNDLE= stages without it)
AZAHARPLUS_BUNDLE=${AZAHARPLUS_BUNDLE-$HOME/Projects/thor-rocknix/azaharplus/bundle}
ARTEMIS_FORK_BUNDLE=${ARTEMIS_FORK_BUNDLE:-$HOME/Projects/thor-rocknix/artemis-bananaos/bundle}
if [ -z "${ARTEMIS_BUNDLE+set}" ]; then
    if [ -f "$ARTEMIS_FORK_BUNDLE/share/SOURCE" ]; then ARTEMIS_BUNDLE=$ARTEMIS_FORK_BUNDLE
    else ARTEMIS_BUNDLE=$HOME/Projects/thor-rocknix/artemis-bundle-androidui; fi
fi
# the staged root's /etc/banana/version (Settings shows it; the update packages are compared by it): a build after the
# release VERSION names, ranked by its time (the menu's version order: 0.5.3.4-sideload.202611181200 < 0.5.3.4)
SIDELOAD_VERSION=${SIDELOAD_VERSION:-$(cat "$HERE/VERSION")-sideload.$(date -u +%Y%m%d%H%M)}

cmd_build() {
    local cxx=$CROSS/bin/aarch64-linux-g++ pc=$CROSS/bin/pkg-config
    [ -x "$cxx" ] || { echo "no aarch64 g++ in $CROSS/bin (CROSS=)"; exit 1; }
    local common=(CXX="$cxx" PKG_CONFIG="$pc" CXXFLAGS=-O2 -j"$(nproc)")
    [ -f "$FFMPEG_DIR/include/libavcodec/avcodec.h" ] || { echo "no FFmpeg headers in $FFMPEG_DIR (FFMPEG_DIR=): the menu's video backgrounds need them"; exit 1; }
    # (all rebuilt each time: a PC build of the same sources (make test, theme-studio) or one without VIDEO=1 would
    # otherwise count as up to date and be staged)
    rm -f "$HERE/ui/banana-ui" "$HERE/ui/banana-scrape" "$HERE/ui/banana-sync" "$HERE/ui/banana-bshare" "$HERE/ui/banana-bootsplash"
    make -C "$HERE/ui" banana-ui SDL=1 ALSA=1 VIDEO=1 FFMPEG_DIR="$FFMPEG_DIR" "${common[@]}"
    make -C "$HERE/ui" banana-scrape banana-sync banana-bshare "${common[@]}"
    # (Files' SMB: libsmb2 from the Buildroot sysroot, bundled by stage; rebuilt each time: a host or SMB=0 build of the
    # same sources would otherwise count as up to date)
    rm -f "$HERE/ui/banana-fetch"
    make -C "$HERE/ui" banana-fetch SMB=1 "${common[@]}"
    make -C "$HERE/ui" banana-bootsplash "${common[@]}"
    "$cxx" -O2 -std=c++17 -o "$HERE/ui/banana-activity" "$HERE/store/apps/activity/banana-activity.cpp" -ldl
    # wowf-login (the WoW Forever sign-in, encrypted: docs/WOWF-LOGIN.md): C against the sysroot's libcrypto (ROCKNIX's
    # root has libcrypto.so.3; staged in usr/bin, where banana-libcheck checks it at boot)
    rm -f "$HERE/system/wowf-login/wowf-login"
    make -C "$HERE/system/wowf-login" wowf-login CC="$CROSS/bin/aarch64-linux-gcc" PKG_CONFIG="$pc"
    file "$HERE/ui/banana-ui" | grep -q 'ARM aarch64' || { echo "banana-ui isn't an aarch64 build"; exit 1; }
    has_video "$HERE/ui/banana-ui" || { echo "banana-ui was built without video (no libavcodec): the backgrounds wouldn't play"; exit 1; }
    # BananaOS' Artemis (rocknix/artemis: its own sysroot and clang, not Buildroot's): built when its Arch Linux ARM
    # sysroot is on this PC (ARTEMIS_BUILD=0 leaves it as it is)
    if [ "${ARTEMIS_BUILD:-1}" != 0 ] && [ -d "${ALARM_SYSROOT:-$HOME/Projects/thor-rocknix/alarm-sysroot}/usr/lib/qt6" ]; then
        ARTEMIS_BUNDLE_OUT=$ARTEMIS_FORK_BUNDLE "$HERE/rocknix/artemis/build.sh" fetch &&
        { ARTEMIS_BUNDLE_OUT=$ARTEMIS_FORK_BUNDLE "$HERE/rocknix/artemis/build.sh" check || echo "(building Artemis from a source that isn't patches/ as they are)" >&2; } &&
        ARTEMIS_BUNDLE_OUT=$ARTEMIS_FORK_BUNDLE "$HERE/rocknix/artemis/build.sh" build &&
        ARTEMIS_BUNDLE_OUT=$ARTEMIS_FORK_BUNDLE "$HERE/rocknix/artemis/build.sh" bundle || { echo "Artemis didn't build"; exit 1; }
    else
        echo "Artemis not built (no Arch Linux ARM sysroot, or ARTEMIS_BUILD=0): staged from ARTEMIS_BUNDLE=$ARTEMIS_BUNDLE" >&2
    fi
}

# a banana-ui that plays the themes' videos: linked to FFmpeg
has_video() { readelf -d "$1" 2>/dev/null | grep -q 'NEEDED.*libavcodec'; }

# the package's makeinstall_target, into $1 (the overlay's upper directory: paths as on the root)
stage() {
    local R=$1 b d f
    for b in banana-ui banana-scrape banana-sync banana-bshare banana-fetch banana-activity; do
        file "$HERE/ui/$b" | grep -q 'ARM aarch64' || { echo "ui/$b missing or not aarch64: run build first"; exit 1; }
    done
    has_video "$HERE/ui/banana-ui" || { echo "ui/banana-ui has no video (built without VIDEO=1): run build first"; exit 1; }
    file "$HERE/ui/banana-bootsplash" | grep -q 'ARM aarch64' || { echo "ui/banana-bootsplash missing or not aarch64: run build first"; exit 1; }
    mkdir -p "$R/usr/bin" "$R/usr/lib" "$R/usr/share/banana" "$R/usr/libexec/banana" "$R/etc/banana/sleep.d"
    for b in banana-ui banana-scrape banana-sync banana-bshare banana-fetch banana-activity; do cp "$HERE/ui/$b" "$R/usr/bin/"; done
    cp "$PKG/sources/start_banana.sh" "$HERE/system/rootfs/usr/bin/banana-perf" "$R/usr/bin/"
    chmod 0755 "$R"/usr/bin/*
    # banana-fetch's libraries no ROCKNIX package has as a shared library: libssh2 (Files' SFTP; ROCKNIX builds it
    # static only) and libsmb2 (Files' SMB; not a ROCKNIX package), each needing only what ROCKNIX's root has
    # (banana-libcheck checks that at boot)
    for f in libssh2.so.1 libsmb2.so.1; do cp -L "$CROSS/aarch64-buildroot-linux-gnu/sysroot/usr/lib/$f" "$R/usr/lib/"; done
    # adbd: needs ROCKNIX's libc, libz, libcrypto and libcrypt only (banana-libcheck checks it with the rest)
    file "$ADBD" 2>/dev/null | grep -q 'ARM aarch64' || { echo "no aarch64 adbd at $ADBD (ADBD=; the Thor Buildroot's android-tools)"; exit 1; }
    install -m 0755 "$ADBD" "$R/usr/bin/adbd"
    for d in rnds splash banana lang speaker-eq; do
        mkdir -p "$R/usr/share/banana/$d"; cp -a "$HERE/ui/assets/$d/." "$R/usr/share/banana/$d/"
    done
    cp -r "$HERE/system/rootfs/usr/share/banana/themes" "$HERE/system/rootfs/usr/share/banana/companions" "$HERE/system/rootfs/usr/share/banana/cursors" "$R/usr/share/banana/"
    for d in files/Files bshare/Bshare activity/Activity discord/Discord; do
        mkdir -p "$R/usr/share/banana/apps/${d%/*}"; touch "$R/usr/share/banana/apps/$d.app"
    done
    mkdir -p "$R/usr/share/banana/rocknix"
    cp "$PKG/sources/es-systems-to-banana.py" "$PKG"/sources/hw*.conf "$KIT/emulators-extra.conf" "$KIT/es_features-extra.cfg" \
       "$R/usr/share/banana/rocknix/"
    install -m 0755 "$KIT/start_bananads.sh" "$R/usr/bin/start_bananads.sh"
    install -m 0755 "$KIT/start_azaharplus.sh" "$R/usr/bin/start_azaharplus.sh"
    # the same scripts tools/rocknix-banana.sh gives the package (not "steam": its own Steam sign-in, downloader and
    # friends list are gone from the Thor - the Steam app is the way, the Steam tab; the owner, 2026-11-23)
    for f in wifi wifi-nm bluetooth bt-pair-bredr volume update ssh share sd2 sound-server hw-probe backlight run-rocknix rocknix-options azaharplus-config handheld \
             ra-reset ra-secrets ra-netcmd timezone nds-saves nds-reset nds-buttons nds-game-option nds-game-shader saves-flat systems-merge kv-env \
             run-store run-store-app run-dodakvarter run-activity run-bank \
             sysstat pc-games run-pc run-discord usb-debug tune screenshot osd-watch apps; do
        cp "$HERE/system/rootfs/usr/libexec/banana/$f" "$R/usr/libexec/banana/"
    done
    # the tools the Thor-against-Android streams added (rocknix/extra-tools.list), and the game hooks
    for f in game-hook $(grep -v '^#' "$HERE/rocknix/extra-tools.list" 2>/dev/null); do
        cp "$HERE/system/rootfs/usr/libexec/banana/$f" "$R/usr/libexec/banana/"
    done
    mkdir -p "$R/usr/libexec/banana/game.d"; cp "$HERE"/system/rootfs/usr/libexec/banana/game.d/[0-9]* "$R/usr/libexec/banana/game.d/" 2>/dev/null || true
    file "$HERE/system/wowf-login/wowf-login" | grep -q 'ARM aarch64' || { echo "system/wowf-login/wowf-login missing or not aarch64: run build first"; exit 1; }
    # (in usr/bin, which banana-libcheck checks at boot; the path guide 05's run-wow calls is a link to it)
    install -m 0755 "$HERE/system/wowf-login/wowf-login" "$R/usr/bin/wowf-login"
    ln -sf ../../bin/wowf-login "$R/usr/libexec/banana/wowf-login"
    cp "$PKG/sources/rocknix-device" "$PKG/sources/rocknix-frontend" "$R/usr/libexec/banana/"
    chmod 0755 "$R"/usr/libexec/banana/*
    cp "$HERE/system/rootfs/etc/banana/sleep.d/20-sound" "$R/etc/banana/sleep.d/"
    echo "$SIDELOAD_VERSION" > "$R/etc/banana/version"
    ln -sf /run/banana/hw.conf "$R/etc/banana/hw.conf"
    ln -sf /run/banana/board "$R/etc/banana/board"
    ln -sf /storage/.config/banana-data "$R/data"
    # the kit
    mkdir -p "$R/../kit"
    cp "$KIT/banana-ns" "$KIT/banana-libcheck" "$KIT/banana-swap" "$KIT/banana-kit-apply" "$KIT/banana-root.service" "$KIT/bananasway.service" "$KIT/essway-banana.conf" "$KIT/099-banana" "$KIT/steam-thorbtn.py" \
       "$KIT/banana-bootsplash.service" "$KIT/panel-guard.py" "$KIT/panel-guard.service" \
       "$KIT/start_steam_nested.sh" "$KIT/banana-steam-nested.service" \
       "$KIT/sshd-banana.conf" "$PKG/sources/sshd_config" "$R/../kit/"
    [ -x "$HERE/ui/banana-bootsplash" ] && file "$HERE/ui/banana-bootsplash" | grep -q 'ARM aarch64' && cp "$HERE/ui/banana-bootsplash" "$R/../kit/"
    # BananaDS (its own /storage/bananads; kit/bananads/bananads-install.sh keeps the owner's settings and saves)
    if [ -f "$BANANADS_BIN" ] && file "$BANANADS_BIN" | grep -q 'ARM aarch64' && [ -d "$BANANADS_SRC/shaders" ]; then
        local K=$R/../kit/bananads
        mkdir -p "$K/shaders" "$K/rnds/fonts" "$K/rnds/sounds"
        cp "$BANANADS_BIN" "$K/bananads"
        cp "$KIT"/bananads/bananads.sh "$KIT"/bananads/bananads-session.sh "$KIT"/bananads/vtswitch.py "$KIT"/bananads/bananads.conf \
           "$KIT"/bananads/bananads-install.sh "$K/"
        cp "$BANANADS_SRC"/shaders/*.frag "$K/shaders/"
        cp -a "$HERE/ui/assets/rnds/fonts/." "$K/rnds/fonts/"
        cp "$HERE"/ui/assets/rnds/sounds/{back,scroll,select}.wav "$K/rnds/sounds/"
    else
        echo "no BananaDS build ($BANANADS_BIN, aarch64) or its shaders ($BANANADS_SRC/shaders): staged without it" >&2
    fi
    # PokeDaisy (its own /storage/pokedaisy and a Ports script; kit/pokedaisy/pokedaisy-install.sh keeps the player's
    # games, saves, states and settings)
    if [ -n "$POKEDAISY_PKG" ] && [ -f "$POKEDAISY_PKG/pokedaisy-linux" ] && file "$POKEDAISY_PKG/pokedaisy-linux" | grep -q 'ARM aarch64'; then
        local P=$R/../kit/pokedaisy
        mkdir -p "$P/pkg"
        cp -a "$POKEDAISY_PKG/." "$P/pkg/"
        install -m 0755 "$KIT/pokedaisy/PokeDaisy.sh" "$KIT/pokedaisy/pokedaisy-rom.sh" "$KIT/pokedaisy/pokedaisy-install.sh" "$P/"
    else
        echo "no PokeDaisy package (POKEDAISY_PKG=$POKEDAISY_PKG, aarch64): staged without it" >&2
    fi
    # AzaharPlus (/storage/azaharplus as a whole; its settings and states in /storage/.config/azaharplus stay)
    if [ -n "$AZAHARPLUS_BUNDLE" ] && [ -f "$AZAHARPLUS_BUNDLE/bin/azahar" ] && file "$AZAHARPLUS_BUNDLE/bin/azahar" | grep -q 'ARM aarch64'; then
        local Z=$R/../kit/azaharplus
        mkdir -p "$Z/bundle"
        cp -a "$AZAHARPLUS_BUNDLE/." "$Z/bundle/"
        install -m 0755 "$KIT/azaharplus/azaharplus-install.sh" "$Z/"
    else
        echo "no AzaharPlus bundle (AZAHARPLUS_BUNDLE=$AZAHARPLUS_BUNDLE, aarch64): staged without it" >&2
    fi
    # Artemis (/storage/artemis as a whole and a Ports script; its settings and pairing keys in /storage/.config stay)
    if [ -n "$ARTEMIS_BUNDLE" ] && [ -f "$ARTEMIS_BUNDLE/bin/artemis" ] && [ -f "$ARTEMIS_BUNDLE/artemis.sh" ] &&
       file "$ARTEMIS_BUNDLE/bin/artemis" | grep -q 'ARM aarch64'; then
        local A=$R/../kit/artemis
        mkdir -p "$A/bundle"
        cp -a "$ARTEMIS_BUNDLE/." "$A/bundle/"
        rm -rf "$A/bundle/logs"
        if [ -f "$ARTEMIS_BUNDLE/share/SOURCE" ]; then echo "Artemis: BananaOS' fork, $(cat "$ARTEMIS_BUNDLE/share/VERSION" 2>/dev/null)" >&2
        else echo "Artemis: the ported bundle $ARTEMIS_BUNDLE (not BananaOS' fork)" >&2; fi
        install -m 0755 "$KIT/artemis/Artemis.sh" "$KIT/artemis/artemis-install.sh" "$A/"
    else
        echo "no Artemis bundle (ARTEMIS_BUNDLE=$ARTEMIS_BUNDLE, aarch64): staged without it" >&2
    fi
    # banana-wl, only when asked for, and only one a ROCKNIX build made against its own patched wlroots (a Buildroot
    # one has another struct wlr_output_state: it would corrupt memory there): beside banana-ns, outside the overlay
    if [ "${BANANA_COMPOSITOR:-sway}" = banana-wl ]; then
        local wl=${BANANA_WL_BIN:?BANANA_WL_BIN=<banana-wl from a ROCKNIX build>} w=$HERE/rocknix/packages/wayland/banana-wl
        file "$wl" | grep -q 'ARM aarch64' || { echo "$wl isn't an aarch64 build"; exit 1; }
        grep -aq "built against ROCKNIX's wlroots" "$wl" || { echo "$wl wasn't built against ROCKNIX's wlroots: not copied"; exit 1; }
        cp "$wl" "$w/sources/compositor" "$R/../kit/"
        cp "$w/system.d/sway.service.d/banana-wl.conf" "$R/../kit/sway-banana-wl.conf"
        cp "$w/system.d/bananasway.service.d/banana-wl.conf" "$R/../kit/bananasway-banana-wl.conf"
    fi
}

# package <out.tar> [<staged dir>]: the staged root/ and kit/ (stage's, or one given) as payload.tar.gz, beside a
# manifest the update script reads (rocknix/sideload/README.md, "Updates from the card")
cmd_package() {
    local out=${1:?out.tar} from=${2:-} v
    T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
    if [ -z "$from" ]; then from=$T/stage; mkdir -p "$from"; stage "$from/root"; fi
    [ -d "$from/root" ] && [ -d "$from/kit" ] || { echo "package: no root/ and kit/ in $from"; exit 1; }
    v=$(cat "$from/root/etc/banana/version" 2>/dev/null) && [ -n "$v" ] || { echo "package: no root/etc/banana/version in $from"; exit 1; }
    mkdir -p "$T/pkg"
    tar -C "$from" --owner=0 --group=0 --numeric-owner -czf "$T/pkg/payload.tar.gz" root kit
    {
        echo "format=1"
        echo "kind=banana-rocknix-sideload"
        echo "version=$v"
        echo "arch=aarch64"
        echo "commit=$(git -C "$HERE" rev-parse --short HEAD 2>/dev/null || echo unknown)"
        echo "built=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
        echo "sha256=$(sha256sum "$T/pkg/payload.tar.gz" | cut -d' ' -f1)"
        echo "size=$(stat -c %s "$T/pkg/payload.tar.gz")"
        echo "kbytes=$(du -sk "$from/root" "$from/kit" | awk '{ k += $1 } END { print k }')"
    } > "$T/pkg/manifest"
    mkdir -p "$(dirname "$out")"
    tar -C "$T/pkg" --owner=0 --group=0 --numeric-owner -cf "$out.new" manifest payload.tar.gz && mv -f "$out.new" "$out"
    echo "$out: Banana $v ($(du -h "$out" | cut -f1)); put it in banana/updates on the card (Samba: config/banana-data/banana/updates)"
}

# (not "install": a function of that name hides the install program stage() uses, and each install -m called
# this again, staging into a new temporary directory each time until /tmp was full, 2026-11-18)
cmd_install() {
    local host=${1:?host}
    T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
    stage "$T/root"
    echo "staged $(du -sh "$T/root" | cut -f1); copying to $host"
    tar -C "$T" --owner=0 --group=0 --numeric-owner -czf - root kit | "${SSH[@]}" "root@$host" '
set -e
B=/storage/.banana C=/storage/.config
# (unpacked into incoming/, not new/: new/ is what the menu staged from a package on the card, for banana-swap at boot)
rm -rf $B/incoming; mkdir -p $B/incoming; tar -xzf - -C $B/incoming
grep -q ROCKNIX /etc/os-release || { echo "not ROCKNIX"; exit 1; }
# the old overlay down before its upper directory is replaced (the menu first)
systemctl stop bananasway.service 2>/dev/null || true
systemctl stop banana-root.service 2>/dev/null || true
grep -q " /run/banana-root overlay " /proc/mounts && umount -l /run/banana-root
# the version running until now kept as prev (Settings > System > Updates > Previous version); a swap the menu had
# waiting for the next boot is dropped, this install is newer
rm -rf $B/new $B/new.tmp $B/swap $B/rollback $B/prev.tmp $B/swap.tmp
if [ -d $B/root ]; then
    rm -rf $B/prev; mkdir -p $B/prev; mv $B/root $B/prev/root; [ -d $B/kit ] && mv $B/kit $B/prev/kit
fi
rm -rf $B/work $B/kit; mv $B/incoming/root $B/root; mv $B/incoming/kit $B/kit; rm -rf $B/incoming
# the kit: /storage/.banana/bin, the units, autostart, the boot animation, BananaDS, PokeDaisy, Artemis (what
# banana-swap does at boot)
sh $B/kit/banana-kit-apply $B/kit
systemctl daemon-reload
systemctl start banana-root.service || true
grep -q " /run/banana-root overlay " /proc/mounts || { echo "overlay not mounted"; cat $B/libcheck.failed 2>/dev/null; systemctl start essway.service; exit 1; }
# what autostart does at boot: the UI_SERVICE choice, the board; then the menu in EmulationStation'"'"'s place
$C/autostart/099-banana
[ -f $C/profile.d/099-banana-ui_service ] || { echo "099-banana did not choose the menu"; exit 1; }
cat /run/banana/board
systemctl stop essway.service 2>/dev/null || true
systemctl start bananasway.service
sleep 4
systemctl is-active bananasway.service
'
}

cmd_uninstall() {
    local host=${1:?host} purge=${2:-}
    "${SSH[@]}" "root@$host" "
set -e
C=/storage/.config
# adb's gadget and adbd down first (they run from the overlay's files, outside the menu)
[ -d /sys/kernel/config/usb_gadget/banana-adb ] && BANANA_HW_CONF=/run/banana/hw.conf BANANA_DATA=\$C/banana-data/banana \
    sh /storage/.banana/root/usr/libexec/banana/usb-debug mode disabled || true
systemctl stop bananasway.service 2>/dev/null || true
rm -f \$C/profile.d/099-banana-ui_service \$C/autostart/099-banana \$C/system.d/bananasway.service \
      \$C/system.d/banana-root.service \$C/system.d/rocknix.target.wants/banana-root.service \$C/system.d/essway.service.d/banana.conf \
      \$C/system.d/sway.service.d/banana-wl.conf \$C/system.d/bananasway.service.d/banana-wl.conf \
      \$C/system.d/sshd@.service.d/banana.conf \$C/banana/sshd_config
rm -f \$C/system.d/banana-bootsplash.service \$C/system.d/sysinit.target.wants/banana-bootsplash.service
# the panel guard, Steam nested (its bind mount over ROCKNIX's script first), the sway-touch mask
systemctl stop panel-guard.service banana-steam-nested.service 2>/dev/null || true
grep -q ' /usr/bin/start_steam_arm64.sh ' /proc/mounts && umount -l /usr/bin/start_steam_arm64.sh
rm -f \$C/system.d/panel-guard.service \$C/system.d/multi-user.target.wants/panel-guard.service \
      \$C/system.d/banana-steam-nested.service \$C/system.d/rocknix.target.wants/banana-steam-nested.service
[ \"\$(readlink \$C/system.d/sway-touch.service 2>/dev/null)\" = /dev/null ] && rm -f \$C/system.d/sway-touch.service
# (ROCKNIX's own smb.conf back, which the menu's share replaced)
[ -f \$C/smb.conf.rocknix ] && mv -f \$C/smb.conf.rocknix \$C/smb.conf
rmdir \$C/system.d/essway.service.d \$C/system.d/sshd@.service.d \$C/banana 2>/dev/null || true
grep -q ' /run/banana-root overlay ' /proc/mounts && umount -l /run/banana-root
rm -rf /storage/.banana
[ '$purge' = --purge ] && rm -rf \$C/banana-data
systemctl daemon-reload
systemctl start essway.service
echo 'EmulationStation is back'
"
}

case ${1:-} in
build) cmd_build ;;
install) cmd_install "${2:-}" ;;
stage) [ -n "${2:-}" ] || { echo "stage <dir>"; exit 1; }; mkdir -p "$2"; stage "$2/root" ;;
package) [ -n "${2:-}" ] || { echo "package <out.tar> [--from <staged dir>]"; exit 1; }
    [ "${3:-}" = --from ] && { [ -n "${4:-}" ] || { echo "package <out.tar> --from <staged dir>"; exit 1; }; }
    cmd_package "$2" "${4:-}" ;;
uninstall) cmd_uninstall "${2:-}" "${3:-}" ;;
*) sed -n '2,/^set -euo/p' "$0" | sed '$d'; exit 1 ;;
esac
