#!/bin/bash
# Puts the Android runtime on a Thor running ROCKNIX, from the PC. Everything goes to /storage/android; nothing in
# ROCKNIX's system, /flash or the bootloader is touched. Remove with `banana-android purge --yes` + reboot.
#   install.sh <thor-ip> <host.tar.gz> <images-dir> <kmod-dir>
# images-dir: system.img + vendor.img (+ images.sha256 from `sha256sum system.img vendor.img`)
# kmod-dir:   <BUILD_ID>/binder_linux.ko + binder_linux.id (binder/build.sh's output)
set -euo pipefail
shopt -s nullglob
IP=$1; HOSTTAR=$2; IMAGES=$3; KMOD=$4
HERE=$(cd "$(dirname "$0")" && pwd)
D=/storage/android
SSH="ssh -o BatchMode=yes root@$IP"
$SSH "mkdir -p $D/bin $D/images $D/kmod $D/host"
copy() { # local remote: skip when the checksum on the Thor matches
    want=$(sha256sum "$1" | cut -d' ' -f1)
    have=$($SSH "sha256sum '$2' 2>/dev/null | cut -d' ' -f1" || true)
    [ "$want" = "$have" ] && { echo "same: $2"; return 0; }
    $SSH "cat > '$2.new'" < "$1"
    have=$($SSH "sha256sum '$2.new' | cut -d' ' -f1")
    [ "$want" = "$have" ] || { echo "checksum mismatch for $2" >&2; exit 1; }
    $SSH "mv '$2.new' '$2'"
    echo "copied: $2"
}
copy "$HERE/banana-android" "$D/bin/banana-android"
copy "$HERE/binder-load" "$D/bin/binder-load"
$SSH "chmod 755 $D/bin/banana-android $D/bin/binder-load"
for i in system.img vendor.img; do copy "$IMAGES/$i" "$D/images/$i"; done
for dir in "$KMOD"/*/; do
    b=$(basename "$dir")
    $SSH "mkdir -p $D/kmod/$b"
    copy "$dir/binder_linux.ko" "$D/kmod/$b/binder_linux.ko"
    copy "$dir/binder_linux.id" "$D/kmod/$b/binder_linux.id"
done
copy "$HOSTTAR" "$D/host.tar.gz"
# unpack only into an empty host/ (an update goes through purge or a fresh folder)
$SSH "[ -x $D/host/usr/bin/waydroid ] || tar -xzf $D/host.tar.gz -C $D/host"
$SSH "rm -f $D/host.tar.gz"
echo "done: run '$D/bin/banana-android setup' then 'start' on the Thor"
