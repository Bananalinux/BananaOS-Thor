#!/bin/bash
# Builds the Alpine aarch64 root fs that runs Waydroid on the Thor, on an x86_64 PC, and packs it as a tar owned by
# root (unpacked on the Thor into /storage/android/host; `banana-android setup` makes busybox's links there).
#   build-host.sh <WORKDIR> <OUT.tar.gz>
# Packages from Alpine v3.23 (apk checks their signatures with alpine-keys); install scripts are not run (x86 PC).
set -euo pipefail
W=$1; OUT=$2
ALPINE=${ALPINE:-v3.23}
MIRROR=${MIRROR:-https://dl-cdn.alpinelinux.org/alpine}
PKGS="alpine-baselayout busybox musl musl-utils waydroid lxc dbus dnsmasq nftables android-tools unzip"
mkdir -p "$W/tools"
ver() {
    curl -fsS -o "$W/tools/APKINDEX-$1.tar.gz" "$MIRROR/$ALPINE/main/$1/APKINDEX.tar.gz"
    { tar -xzOf "$W/tools/APKINDEX-$1.tar.gz" APKINDEX 2>/dev/null || true; } |
        awk -v p="$2" '$0 == "P:" p { f = 1 } f && /^V:/ { v = substr($0, 3); exit } END { print v }'
}
v=$(ver x86_64 apk-tools-static)
curl -fsS -o "$W/tools/apk-tools-static.apk" "$MIRROR/$ALPINE/main/x86_64/apk-tools-static-$v.apk"
# an .apk is several gzip streams: tar reports trailing data, so check for the file instead of its status
tar -xzf "$W/tools/apk-tools-static.apk" -C "$W/tools" sbin/apk.static 2>/dev/null || true
[ -x "$W/tools/sbin/apk.static" ] || { echo "no apk.static in apk-tools-static-$v" >&2; exit 1; }
k=$(ver aarch64 alpine-keys)
curl -fsS -o "$W/tools/alpine-keys.apk" "$MIRROR/$ALPINE/main/aarch64/alpine-keys-$k.apk"
mkdir -p "$W/tools/keys"
tar -xzf "$W/tools/alpine-keys.apk" -C "$W/tools/keys" 2>/dev/null || true
R=$W/rootfs
rm -rf "$R"
mkdir -p "$R/etc/apk/keys"
cp "$W"/tools/keys/usr/share/apk/keys/aarch64/*.pub "$R/etc/apk/keys/"
printf '%s/%s/main\n%s/%s/community\n' "$MIRROR" "$ALPINE" "$MIRROR" "$ALPINE" > "$R/etc/apk/repositories"
# shellcheck disable=SC2086
"$W/tools/sbin/apk.static" --root "$R" --arch aarch64 --usermode --initdb --no-scripts --no-cache add $PKGS
mkdir -p "$R/usr/share/waydroid-extra/images" "$R/var/lib/waydroid" "$R/root/.local/share/waydroid"
sed -n 's/^P://p; s/^V:/  /p' "$R/lib/apk/db/installed" | paste - - > "$W/packages.txt"
tar -C "$R" --owner=0 --group=0 --numeric-owner -czf "$OUT" .
sha256sum "$OUT"
