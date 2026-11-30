#!/bin/sh
# buildroot/board/{thor,rgds}/post-image.sh against a made-up images folder (a stand-in genimage and lz4): run twice, a
# while apart, the update package is the same file (BR-06: tar's owners, times and order; gzip's name and time), its
# members root's
HERE=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; fail=0
bad() { echo "FAIL post-image: $*"; fail=1; }
tar --version 2>/dev/null | grep -q 'GNU tar' || { echo "post-image test skipped (no GNU tar)"; exit 0; }
mkdir -p "$T/bin" "$T/host/bin"
printf '#!/bin/sh\nwhile [ $# -gt 0 ]; do [ "$1" = --outputpath ] && o=$2; shift; done\necho image > "$o/banana-$(cat "$o/.board").img"\n' > "$T/bin/genimage"
printf '#!/bin/sh\nfor a; do f=$a; done; cp Image "$f"\n' > "$T/host/bin/lz4"; chmod +x "$T/bin/genimage" "$T/host/bin/lz4"
run() {	# run <board dir> <board> <dtb...>
    I=$T/img-$2; rm -rf "$I"; mkdir -p "$I/openabl"; echo "$2" > "$I/.board"
    for d in $3; do echo dtb > "$I/$d.dtb"; done; echo kernel > "$I/Image"; echo root > "$I/rootfs.squashfs"; : > "$I/openabl/abl_signed-SM8550.elf"
    env -u SOURCE_DATE_EPOCH PATH="$T/bin:$PATH" BINARIES_DIR="$I" BUILD_DIR="$T/build" HOST_DIR="$T/host" TARGET_DIR="$T/target" \
        sh "$HERE/../buildroot/board/$1/post-image.sh" "$I" "$2" >/dev/null 2>&1 || bad "$2: post-image failed"
}
for b in "thor thor qcs8550-ayn-thor" "rgds rgds rk3568-anbernic-rg-ds"; do
    set -- $b
    run "$1" "$2" "$3"; a=$(sha256sum "$T/img-$2"/*.update.tar "$T/img-$2/banana-$2.img.gz" | cut -d' ' -f1 | tr '\n' ' ')
    sleep 1.1; run "$1" "$2" "$3"; b2=$(sha256sum "$T/img-$2"/*.update.tar "$T/img-$2/banana-$2.img.gz" | cut -d' ' -f1 | tr '\n' ' ')
    [ -n "$a" ] && [ "$a" = "$b2" ] || bad "BR-06: $2: two runs gave different files ($a / $b2)"
    tar --numeric-owner -tvf "$T/img-$2"/*.update.tar | awk '{ print $2 }' | grep -vqx '0/0' && bad "BR-06: $2: the update package has members not root's"
done
[ $fail = 0 ] && echo "post-image: all passed"
exit $fail
