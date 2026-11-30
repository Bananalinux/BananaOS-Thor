#!/bin/sh
# Buildroot post-image for the AYN Thor: the SD card image and the update package, as board/rgds/post-image.sh makes
# the RG DS's (the same partitions, slots and package; see there). What differs: no U-Boot on the card (OpenABL, on
# the Thor's own flash, reads the boot partition), the kernel an uncompressed EFI-stub Image (OpenABL starts it as an
# EFI application; no LZ4), the boot entry both as extlinux.conf and as a Boot Loader Specification entry
# (loader/entries/banana.conf: OpenABL v1.2 tries BLS entries first, then extlinux.conf), and the device tree a second
# time in dtbs/ for OpenABL's device-model menu. Both entries name the slot's own device tree, which OpenABL takes over
# that menu (docs/review/verify-06.md BR-01), so banana-slot no longer rewrites the dtbs/ copy at each switch (unless
# hw.conf says HW_SLOT_DTBS=yes); the copy stays on new cards until THOR-PORT M0 has confirmed BR-01 on the device.
#   post-image.sh <images dir> thor
set -e
BOARD=${2:-thor}
DTB=qcs8550-ayn-thor
HERE=$(dirname "$0")
# (the update package the same for the same commit, wherever it is built: its files' times the commit's, or Buildroot's
# SOURCE_DATE_EPOCH with BR2_REPRODUCIBLE; owner root; names in order. The card image also needs BR2_REPRODUCIBLE)
T=${SOURCE_DATE_EPOCH:-$(git -C "$HERE" log -1 --format=%ct 2>/dev/null || echo 0)}
VERSION=$(cat "$HERE/../../../VERSION")
cd "$BINARIES_DIR"
[ -f "$DTB.dtb" ] || { echo "post-image: no $DTB.dtb in $BINARIES_DIR"; exit 1; }
[ -f openabl/abl_signed-SM8550.elf ] || { echo "post-image: no OpenABL (BR2_PACKAGE_OPENABL)"; exit 1; }
sed "s/@DTB@/$DTB/g" "$HERE/extlinux.conf.in" > extlinux.conf
sed -e "s/@DTB@/$DTB/g" -e "s/@VERSION@/$VERSION/g" "$HERE/banana.conf.in" > banana.conf
cp "$HERE/openabl-README.txt" openabl-README.txt
# (a/VERSION: the slot's version beside its kernel, as update apply writes it for the other slot; banana-slot's status
# and the BLS entry's version line read it)
echo "$VERSION" > slot-VERSION
FILES="\t\tfile a/$DTB.dtb { image = \"$DTB.dtb\" }\n\t\tfile a/VERSION { image = \"slot-VERSION\" }\n\t\tfile dtbs/qcom/$DTB.dtb { image = \"$DTB.dtb\" }\n"
sed -e "s|^.*@DTBFILES@.*$|$FILES|" -e "s/@BOARD@/$BOARD/g" "$HERE/genimage.cfg.in" > genimage.cfg
rm -rf "$BUILD_DIR/genimage.tmp"
genimage --rootpath "$TARGET_DIR" --tmppath "$BUILD_DIR/genimage.tmp" --inputpath "$BINARIES_DIR" \
    --outputpath "$BINARIES_DIR" --config genimage.cfg
gzip -nkf9 "banana-$BOARD.img"
# the update package: the same files as the RG DS's (update apply copies Image and the .dtb to the other slot)
U=banana-$BOARD-$VERSION.update
rm -rf "$U"; mkdir "$U"
cp Image rootfs.squashfs "$DTB.dtb" "$U/"
echo "$VERSION" > "$U/VERSION"; echo "$BOARD" > "$U/board"
(cd "$U" && sha256sum Image *.dtb rootfs.squashfs > sha256sums)
tar --sort=name --owner=0 --group=0 --numeric-owner --mtime=@$T -cf "$U.tar" "$U"
rm -rf "$U"
echo "SD card image: $BINARIES_DIR/banana-$BOARD.img(.gz); update package: $BINARIES_DIR/$U.tar"
