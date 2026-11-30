#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# BananaOS's dual-screen menu onto a ROCKNIX that already runs (the AYN Thor), without building a ROCKNIX image:
# what the banana-frontend package installs (rocknix/packages/ui/banana-frontend) staged into /storage/.banana/root on
# the handheld, laid over ROCKNIX's read-only root by banana-root.service, and the menu started through banana-ns in
# EmulationStation's place. Banana's own emulators (BananaDS, BananaFront...) are not part of it: those need the image
# (docs/THOR-ROCKNIX.md). See rocknix/sideload/README.md.
#
#   tools/rocknix-sideload.sh build                 cross-build banana-ui (SDL=1 ALSA=1) and its helpers for aarch64
#                                                   (CROSS=<Buildroot host dir> with an aarch64 toolchain and sysroot)
#   tools/rocknix-sideload.sh install <host>        stage and copy it, set up the units, switch the frontend now
#   tools/rocknix-sideload.sh uninstall <host> [--purge]   back to EmulationStation (--purge: the menu's data too)
#   BANANA_COMPOSITOR=banana-wl BANANA_WL_BIN=<banana-wl built by a ROCKNIX build> tools/rocknix-sideload.sh install ...
#                                                   also banana-wl and the chooser in sway.service, for ROCKNIX's setting
#                                                   banana.compositor (sway stays the default; docs/review/14)
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
PKG=$HERE/rocknix/packages/ui/banana-frontend
KIT=$HERE/rocknix/sideload
CROSS=${CROSS:-/data2/BananaLinux-thor/output/thor/host}
SSH=(ssh -o BatchMode=yes -o ConnectTimeout=8)

build() {
    local cxx=$CROSS/bin/aarch64-linux-g++ pc=$CROSS/bin/pkg-config
    [ -x "$cxx" ] || { echo "no aarch64 g++ in $CROSS/bin (CROSS=)"; exit 1; }
    local common=(CXX="$cxx" PKG_CONFIG="$pc" CXXFLAGS=-O2 -j"$(nproc)")
    make -C "$HERE/ui" banana-ui SDL=1 ALSA=1 "${common[@]}"
    make -C "$HERE/ui" banana-scrape banana-sync banana-bshare "${common[@]}"
    make -C "$HERE/ui" banana-fetch SMB=0 "${common[@]}"
    "$cxx" -O2 -std=c++17 -o "$HERE/ui/banana-activity" "$HERE/store/apps/activity/banana-activity.cpp" -ldl
    file "$HERE/ui/banana-ui" | grep -q 'ARM aarch64' || { echo "banana-ui isn't an aarch64 build"; exit 1; }
}

# the package's makeinstall_target, into $1 (the overlay's upper directory: paths as on the root)
stage() {
    local R=$1 b d f
    for b in banana-ui banana-scrape banana-sync banana-bshare banana-fetch banana-activity; do
        file "$HERE/ui/$b" | grep -q 'ARM aarch64' || { echo "ui/$b missing or not aarch64: run build first"; exit 1; }
    done
    mkdir -p "$R/usr/bin" "$R/usr/lib" "$R/usr/share/banana" "$R/usr/libexec/banana" "$R/etc/banana/sleep.d"
    for b in banana-ui banana-scrape banana-sync banana-bshare banana-fetch banana-activity; do cp "$HERE/ui/$b" "$R/usr/bin/"; done
    cp "$PKG/sources/start_banana.sh" "$HERE/system/rootfs/usr/bin/banana-perf" "$R/usr/bin/"
    chmod 0755 "$R"/usr/bin/*
    # ROCKNIX builds libssh2 as a static library only; banana-fetch (Files' SFTP) links the shared one
    cp -L "$CROSS/aarch64-buildroot-linux-gnu/sysroot/usr/lib/libssh2.so.1" "$R/usr/lib/"
    for d in rnds splash banana lang speaker-eq; do
        mkdir -p "$R/usr/share/banana/$d"; cp -a "$HERE/ui/assets/$d/." "$R/usr/share/banana/$d/"
    done
    cp -r "$HERE/system/rootfs/usr/share/banana/themes" "$HERE/system/rootfs/usr/share/banana/companions" "$R/usr/share/banana/"
    for d in files/Files bshare/Bshare activity/Activity; do
        mkdir -p "$R/usr/share/banana/apps/${d%/*}"; touch "$R/usr/share/banana/apps/$d.app"
    done
    mkdir -p "$R/usr/share/banana/rocknix"
    cp "$PKG/sources/es-systems-to-banana.py" "$PKG"/sources/hw*.conf "$KIT/emulators-extra.conf" "$R/usr/share/banana/rocknix/"
    install -m 0755 "$KIT/start_bananads.sh" "$R/usr/bin/start_bananads.sh"
    # the same scripts tools/rocknix-banana.sh gives the package
    for f in wifi wifi-nm bluetooth volume update ssh share sd2 sound-server hw-probe backlight run-rocknix rocknix-options handheld \
             ra-reset ra-secrets ra-netcmd timezone nds-saves nds-reset nds-buttons nds-game-option nds-game-shader saves-flat systems-merge kv-env \
             run-store run-store-app run-dodakvarter run-activity run-bank \
             sysstat steam pc-games run-pc usb-debug tune; do
        cp "$HERE/system/rootfs/usr/libexec/banana/$f" "$R/usr/libexec/banana/"
    done
    cp "$PKG/sources/rocknix-device" "$PKG/sources/rocknix-frontend" "$R/usr/libexec/banana/"
    chmod 0755 "$R"/usr/libexec/banana/*
    cp "$HERE/system/rootfs/etc/banana/sleep.d/20-sound" "$R/etc/banana/sleep.d/"
    ln -sf /run/banana/hw.conf "$R/etc/banana/hw.conf"
    ln -sf /run/banana/board "$R/etc/banana/board"
    ln -sf /storage/.config/banana-data "$R/data"
    # the kit
    mkdir -p "$R/../kit"
    cp "$KIT/banana-ns" "$KIT/banana-root.service" "$KIT/bananasway.service" "$KIT/essway-banana.conf" "$KIT/099-banana" "$KIT/steam-thorbtn.py" "$R/../kit/"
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

install() {
    local host=${1:?host}
    T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
    stage "$T/root"
    echo "staged $(du -sh "$T/root" | cut -f1); copying to $host"
    tar -C "$T" --owner=0 --group=0 --numeric-owner -czf - root kit | "${SSH[@]}" "root@$host" '
set -e
B=/storage/.banana C=/storage/.config
rm -rf $B/new; mkdir -p $B/new; tar -xzf - -C $B/new
grep -q ROCKNIX /etc/os-release || { echo "not ROCKNIX"; exit 1; }
# the old overlay down before its upper directory is replaced (the menu first)
systemctl stop bananasway.service 2>/dev/null || true
systemctl stop banana-root.service 2>/dev/null || true
grep -q " /run/banana-root overlay " /proc/mounts && umount -l /run/banana-root
rm -rf $B/root $B/work $B/bin; mv $B/new/root $B/root
mkdir -p $B/bin $C/system.d/rocknix.target.wants $C/system.d/essway.service.d $C/autostart
install -m 0755 $B/new/kit/banana-ns $B/bin/banana-ns
install -m 0755 $B/new/kit/steam-thorbtn.py $B/steam-thorbtn.py
install -m 0644 $B/new/kit/banana-root.service $B/new/kit/bananasway.service $C/system.d/
install -m 0644 $B/new/kit/essway-banana.conf $C/system.d/essway.service.d/banana.conf
install -m 0755 $B/new/kit/099-banana $C/autostart/099-banana
ln -sfn /storage/.config/system.d/banana-root.service $C/system.d/rocknix.target.wants/banana-root.service
# banana-wl (BANANA_COMPOSITOR=banana-wl): the chooser in sway.service, used at sway'"'"'s next start
rm -f $C/system.d/sway.service.d/banana-wl.conf $C/system.d/bananasway.service.d/banana-wl.conf
if [ -f $B/new/kit/banana-wl ]; then
  install -m 0755 $B/new/kit/banana-wl $B/new/kit/compositor $B/bin/
  mkdir -p $C/system.d/sway.service.d $C/system.d/bananasway.service.d
  sed "s|/usr/libexec/banana/compositor|$B/bin/compositor|" $B/new/kit/sway-banana-wl.conf > $C/system.d/sway.service.d/banana-wl.conf
  sed "s|/usr/libexec/banana/compositor|$B/bin/compositor|" $B/new/kit/bananasway-banana-wl.conf > $C/system.d/bananasway.service.d/banana-wl.conf
fi
rm -rf $B/new
systemctl daemon-reload
systemctl start banana-root.service
grep -q " /run/banana-root overlay " /proc/mounts || { echo "overlay not mounted"; exit 1; }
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

uninstall() {
    local host=${1:?host} purge=${2:-}
    "${SSH[@]}" "root@$host" "
set -e
C=/storage/.config
systemctl stop bananasway.service 2>/dev/null || true
rm -f \$C/profile.d/099-banana-ui_service \$C/autostart/099-banana \$C/system.d/bananasway.service \
      \$C/system.d/banana-root.service \$C/system.d/rocknix.target.wants/banana-root.service \$C/system.d/essway.service.d/banana.conf \
      \$C/system.d/sway.service.d/banana-wl.conf \$C/system.d/bananasway.service.d/banana-wl.conf
rmdir \$C/system.d/essway.service.d 2>/dev/null || true
grep -q ' /run/banana-root overlay ' /proc/mounts && umount -l /run/banana-root
rm -rf /storage/.banana
[ '$purge' = --purge ] && rm -rf \$C/banana-data
systemctl daemon-reload
systemctl start essway.service
echo 'EmulationStation is back'
"
}

case ${1:-} in
build) build ;;
install) install "${2:-}" ;;
uninstall) uninstall "${2:-}" "${3:-}" ;;
*) sed -n '2,16p' "$0"; exit 1 ;;
esac
