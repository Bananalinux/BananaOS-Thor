#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# BananaOS's dual-screen menu onto a ROCKNIX that already runs (the AYN Thor), without building a ROCKNIX image:
# what the banana-frontend package installs (rocknix/packages/ui/banana-frontend) staged into /storage/.banana/root on
# the handheld, laid over ROCKNIX's read-only root by banana-root.service, and the menu started through banana-ns in
# EmulationStation's place. BananaDS comes along when its aarch64 build is there (BANANADS_BIN, its shaders from
# BANANADS_SRC: the KMS + widescreen branch); the other emulators of Banana's own (BananaFront...) need the image
# (docs/THOR-ROCKNIX.md). See rocknix/sideload/README.md.
#
#   tools/rocknix-sideload.sh build                 cross-build banana-ui (SDL=1 ALSA=1) and its helpers for aarch64
#                                                   (CROSS=<Buildroot host dir> with an aarch64 toolchain and sysroot)
#   tools/rocknix-sideload.sh install <host>        stage and copy it, set up the units, switch the frontend now
#   tools/rocknix-sideload.sh uninstall <host> [--purge]   back to EmulationStation (--purge: the menu's data too)
#   tools/rocknix-sideload.sh stage <dir>           what install copies, staged into <dir> (root/, kit/), for a look
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
PKG=$HERE/rocknix/packages/ui/banana-frontend
KIT=$HERE/rocknix/sideload
CROSS=${CROSS:-/data2/BananaLinux-thor/output/thor/host}
SSH=(ssh -o BatchMode=yes -o ConnectTimeout=8)
BANANADS_BIN=${BANANADS_BIN:-$HOME/Projects/thor-rocknix/bananads/build-wide/bananads}
BANANADS_SRC=${BANANADS_SRC:-$HOME/sd-thor-wide}
# adb over USB (Settings > Network > USB > adb: usb-debug mode adb): Buildroot's android-tools adbd (4.2.2, Apache-2.0),
# from the BananaOS Thor build's target (banana_thor_defconfig: BR2_PACKAGE_ANDROID_TOOLS_ADBD; make -C output/thor
# android-tools-rebuild)
ADBD=${ADBD:-$(dirname "$CROSS")/target/usr/bin/adbd}

cmd_build() {
    local cxx=$CROSS/bin/aarch64-linux-g++ pc=$CROSS/bin/pkg-config
    [ -x "$cxx" ] || { echo "no aarch64 g++ in $CROSS/bin (CROSS=)"; exit 1; }
    local common=(CXX="$cxx" PKG_CONFIG="$pc" CXXFLAGS=-O2 -j"$(nproc)")
    make -C "$HERE/ui" banana-ui SDL=1 ALSA=1 "${common[@]}"
    make -C "$HERE/ui" banana-scrape banana-sync banana-bshare "${common[@]}"
    # (Files' SMB: libsmb2 from the Buildroot sysroot, bundled by stage; rebuilt each time: a host or SMB=0 build of the
    # same sources would otherwise count as up to date)
    rm -f "$HERE/ui/banana-fetch"
    make -C "$HERE/ui" banana-fetch SMB=1 "${common[@]}"
    make -C "$HERE/ui" banana-bootsplash "${common[@]}"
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
             sysstat steam pc-games run-pc usb-debug tune screenshot osd-watch; do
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
    cp "$KIT/banana-ns" "$KIT/banana-libcheck" "$KIT/banana-root.service" "$KIT/bananasway.service" "$KIT/essway-banana.conf" "$KIT/099-banana" "$KIT/steam-thorbtn.py" \
       "$KIT/banana-bootsplash.service" "$R/../kit/"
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
rm -rf $B/new; mkdir -p $B/new; tar -xzf - -C $B/new
grep -q ROCKNIX /etc/os-release || { echo "not ROCKNIX"; exit 1; }
# the old overlay down before its upper directory is replaced (the menu first)
systemctl stop bananasway.service 2>/dev/null || true
systemctl stop banana-root.service 2>/dev/null || true
grep -q " /run/banana-root overlay " /proc/mounts && umount -l /run/banana-root
rm -rf $B/root $B/work $B/bin; mv $B/new/root $B/root
mkdir -p $B/bin $C/system.d/rocknix.target.wants $C/system.d/essway.service.d $C/autostart
install -m 0755 $B/new/kit/banana-ns $B/bin/banana-ns
install -m 0755 $B/new/kit/banana-libcheck $B/bin/banana-libcheck
install -m 0755 $B/new/kit/steam-thorbtn.py $B/steam-thorbtn.py
install -m 0644 $B/new/kit/banana-root.service $B/new/kit/bananasway.service $C/system.d/
install -m 0644 $B/new/kit/essway-banana.conf $C/system.d/essway.service.d/banana.conf
install -m 0755 $B/new/kit/099-banana $C/autostart/099-banana
ln -sfn /storage/.config/system.d/banana-root.service $C/system.d/rocknix.target.wants/banana-root.service
# the boot animation (when built: make banana-bootsplash for aarch64)
if [ -x $B/new/kit/banana-bootsplash ]; then
    install -m 0755 $B/new/kit/banana-bootsplash $B/bin/banana-bootsplash
    install -m 0644 $B/new/kit/banana-bootsplash.service $C/system.d/
    mkdir -p $C/system.d/sysinit.target.wants
    ln -sfn ../banana-bootsplash.service $C/system.d/sysinit.target.wants/banana-bootsplash.service
fi
[ -d $B/new/kit/bananads ] && sh $B/new/kit/bananads/bananads-install.sh $B/new/kit/bananads /storage/bananads
rm -rf $B/new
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
      \$C/system.d/banana-root.service \$C/system.d/rocknix.target.wants/banana-root.service \$C/system.d/essway.service.d/banana.conf
rm -f \$C/system.d/banana-bootsplash.service \$C/system.d/sysinit.target.wants/banana-bootsplash.service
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
build) cmd_build ;;
install) cmd_install "${2:-}" ;;
stage) [ -n "${2:-}" ] || { echo "stage <dir>"; exit 1; }; mkdir -p "$2"; stage "$2/root" ;;
uninstall) cmd_uninstall "${2:-}" "${3:-}" ;;
*) sed -n '2,13p' "$0"; exit 1 ;;
esac
