#!/bin/bash
# The update script's apply and switch on a made-up card (OUT/update-apply/<case>: /boot with extlinux.conf and the two
# slots' kernels, the two root partitions as files): what a failed or cut-off write leaves the next boot. A dd put
# first on PATH fails at the second 16 MB piece when DD_FAIL is set (a write error or the power going, as far as the
# card is concerned). Runs under bash or dash; the update script itself runs as POSIX sh (bash --posix, or dash if there).
HERE=$(cd "$(dirname "$0")/.." && pwd)
UPD=$HERE/../system/rootfs/usr/libexec/banana/update
OUT=${OUT:-$HERE/tests/out}/update-apply
SH=${UPDATE_SH:-"bash --posix"}; [ -z "$UPDATE_SH" ] && command -v dash >/dev/null && SH=dash
fails=0
bad() { echo "FAIL update-apply: $*"; fails=$((fails + 1)); }
REALDD=$(command -v dd)
SLOTSH=$HERE/../system/rootfs/usr/libexec/banana/slot

# card <case>: a card running slot a (DEFAULT a), both slots with a system on them
card() {
    F=$OUT/$1; rm -rf "${F:?}"; for d in boot/extlinux boot/a boot/b dev run data/banana/updates sys/class/block/mmcblk0p2 sys/class/block/mmcblk0p3 bin; do mkdir -p "$F/$d"; done
    sed 's/@DTB@/rk3568-anbernic-rg-ds-plus/g' "$HERE/../buildroot/board/rgds/extlinux.conf.in" > "$F/boot/extlinux/extlinux.conf"
    grep -q '^DEFAULT a$' "$F/boot/extlinux/extlinux.conf" || sed -i 's/^DEFAULT .*/DEFAULT a/' "$F/boot/extlinux/extlinux.conf"
    for s in a b; do echo "kernel-$s-old" > "$F/boot/$s/Image"; echo "dtb-$s-old" > "$F/boot/$s/rk3568-anbernic-rg-ds-plus.dtb"; done
    for p in 2 3; do head -c $((64 * 1048576)) /dev/zero | tr '\0' "$p" > "$F/dev/mmcblk0p$p"; echo $((64 * 2048)) > "$F/sys/class/block/mmcblk0p$p/size"; done
    echo "$F/dev/mmcblk0" > "$F/run/disk"; echo a > "$F/run/slot"
    printf '#!/bin/sh\nexit 0\n' > "$F/bin/mount"
    printf '#!/bin/sh\n# the second piece fails when DD_FAIL is set\nif [ -n "$DD_FAIL" ]; then for a in "$@"; do [ "$a" = seek=1 ] && exit 1; done; fi\nexec %s "$@"\n' "$REALDD" > "$F/bin/dd"
    chmod +x "$F/bin/mount" "$F/bin/dd"
    sed -e "s#/boot/#$F/boot/#g; s#/proc/sys/vm/drop_caches#/dev/null#; s#/sys/class/block/#$F/sys/class/block/#; s#\[ -b \"\$PART\" \]#[ -f \"\$PART\" ]#" \
        "$UPD" > "$F/update"
    # banana-slot, which writes the boot entries, on the same card (BANANA_BOOT) and under the same shell
    printf '#!/bin/sh\nexec %s %s "$@"\n' "$SH" "$SLOTSH" > "$F/bin/slot"; chmod +x "$F/bin/slot"
}
# pkg <case> <version> <fill byte>: a 40 MB package for the Plus in <case>/data/banana/updates
pkg() {
    d=$OUT/$1/pkgsrc; rm -rf "${d:?}"; U=banana-rgds-plus-$2.update; mkdir -p "$d/$U"
    echo "kernel-$2" > "$d/$U/Image"; echo "dtb-$2" > "$d/$U/rk3568-anbernic-rg-ds-plus.dtb"
    head -c $((40 * 1048576)) /dev/zero | tr '\0' "$3" > "$d/$U/rootfs.squashfs"
    echo "$2" > "$d/$U/VERSION"; echo rgds-plus > "$d/$U/board"
    (cd "$d/$U" && sha256sum Image ./*.dtb rootfs.squashfs | sed 's# \./# #' > sha256sums)
    tar -cf "$OUT/$1/data/banana/updates/$U.tar" -C "$d" "$U"; rm -rf "${d:?}"
    echo "$OUT/$1/data/banana/updates/$U.tar"
}
run() { F=$OUT/$1; shift; env PATH="$F/bin:$PATH" BANANA_RUN=$F/run BANANA_DATA=$F/data/banana BANANA_BOARD=rgds-plus BANANA_VERSION=0.5.2.2 \
    BANANA_BOOT=$F/boot BANANA_SLOT_CMD=$F/bin/slot BANANA_HW_CONF=$F/hw.conf $SH "$F/update" "$@" > "$F/out" 2>&1; }
dflt() { sed -n 's/^DEFAULT *//p' "$OUT/$1/boot/extlinux/extlinux.conf" | head -n 1; }

# 1. an apply that works: slot b gets it and is the default
card ok; P=$(pkg ok 0.5.3 x)
run ok apply "$P" || bad "a good apply failed"
[ "$(dflt ok)" = b ] || bad "after a good apply the default is $(dflt ok), not b"
[ "$(cat "$OUT/ok/boot/b/Image")" = kernel-0.5.3 ] || bad "after a good apply slot b's kernel isn't the package's"

# 2. a second apply before the restart (Updates opened again lists the package again), cut off while writing slot b,
# which is the default already: the next boot must not be the half-written slot (the running one, a, instead)
card again; P=$(pkg again 0.5.3 x); run again apply "$P" || bad "again: the first apply failed"
P2=$(pkg again 0.5.4 y)
DD_FAIL=1 run again apply "$P2" && bad "again: the cut-off apply reported success"
[ "$(dflt again)" = a ] || bad "a cut-off apply left the default on the half-written slot $(dflt again) (should be a, the running one)"

# 3. an apply cut off while writing slot b (default a), then Previous version (update switch): refused, slot b's root
# is half written
card switch; P=$(pkg switch 0.5.3 x)
DD_FAIL=1 run switch apply "$P" && bad "switch: the cut-off apply reported success"
[ "$(dflt switch)" = a ] || bad "switch: a cut-off apply moved the default to $(dflt switch)"
run switch switch && bad "Previous version after a cut-off apply switched to the half-written slot"
[ "$(dflt switch)" = a ] || bad "after a refused switch the default is $(dflt switch), not a"

# 4. the same card applied again (nothing cut off this time): slot b whole and the default
run switch apply "$P" || bad "switch: the apply after the cut-off one failed"
[ "$(dflt switch)" = b ] || bad "switch: after a good apply the default is $(dflt switch), not b"
[ "$(cat "$OUT/switch/boot/b/Image")" = kernel-0.5.3 ] || bad "switch: slot b's kernel isn't the package's after the good apply"
run switch switch a || bad "switch: back to slot a refused (it holds a system)"
[ "$(dflt switch)" = a ] || bad "switch: back to a didn't happen"

# 5. the AYN Thor's card: a Boot Loader Specification entry beside extlinux.conf (OpenABL may read either), switched
# with it: kernel, device tree and root all the new slot's, and back
card bls; mkdir -p "$OUT/bls/boot/loader/entries"
sed -e 's/@DTB@/qcs8550-ayn-thor/g' -e 's/@VERSION@/0.5.2.2/' "$HERE/../buildroot/board/thor/banana.conf.in" > "$OUT/bls/boot/loader/entries/banana.conf"
bls() { grep -c "$1" "$OUT/bls/boot/loader/entries/banana.conf"; }
run bls switch b || bad "bls: switch to b refused"
[ "$(dflt bls)" = b ] || bad "bls: extlinux's default is $(dflt bls), not b"
[ "$(bls '^linux *\/b\/Image$')$(bls '^devicetree *\/b\/qcs8550-ayn-thor.dtb$')$(bls 'root=PARTLABEL=banana-root-b ')" = 111 ] ||
    bad "bls: the entry isn't slot b's: $(tr '\n' '|' < "$OUT/bls/boot/loader/entries/banana.conf" | cut -c1-160)"
run bls switch a || bad "bls: back to a refused"
[ "$(bls '^linux *\/a\/Image$')$(bls 'root=PARTLABEL=banana-root-a ')" = 11 ] || bad "bls: the entry didn't come back to slot a"

# 6. banana-slot: a good apply puts slot b on trial from a (not the default for good); every entry gets panic=10;
# Previous version to the running slot is no trial; the version beside the kernel
# (its banana_sum line, the hash banana-slot checks it by, aside)
trial() { tr -d '\000' < "$OUT/$1/boot/banana-trial" 2>/dev/null | grep -v '^banana_sum=' | tr '\n' ' '; }
card tr; P=$(pkg tr 0.5.3 x)
run tr apply "$P" || bad "trial: the apply failed: $(cat "$OUT/tr/out")"
[ "$(trial tr)" = "banana_trial=b banana_from=a banana_tries=0 " ] || bad "trial: after apply banana-trial is '$(trial tr)'"
[ "$(grep -c 'APPEND .* panic=10$' "$OUT/tr/boot/extlinux/extlinux.conf")" = 2 ] || bad "trial: panic=10 isn't on both APPEND lines"
[ "$(cat "$OUT/tr/boot/b/VERSION" 2>/dev/null)" = 0.5.3 ] || bad "trial: no VERSION beside slot b's kernel"
grep -q '^DEFAULT a$' "$OUT/tr/boot/extlinux/fallback.conf" 2>/dev/null || bad "trial: no fallback.conf naming slot a"
run tr switch a || bad "trial: switch back to the running slot refused"
[ -e "$OUT/tr/boot/banana-trial" ] && bad "trial: the running slot made the default left a trial: '$(trial tr)'"
[ "$(dflt tr)" = a ] || bad "trial: switch a left the default on $(dflt tr)"
run tr switch b || bad "trial: Previous version (switch b) refused"
[ "$(trial tr)" = "banana_trial=b banana_from=a banana_tries=0 " ] || bad "trial: Previous version isn't on trial: '$(trial tr)'"
run tr status; grep -q '^trial: slot b' "$OUT/tr/out" && grep -q '^slot b: 0.5.3 ' "$OUT/tr/out" || bad "trial: status says $(tr '\n' '|' < "$OUT/tr/out")"
# a board whose profile turns trial boots off: the default for good, as before
echo HW_SLOT_TRIAL=no > "$OUT/tr/hw.conf"; run tr switch a; run tr switch b
[ -e "$OUT/tr/boot/banana-trial" ] && bad "trial: HW_SLOT_TRIAL=no still wrote a trial"
[ "$(dflt tr)" = b ] || bad "trial: HW_SLOT_TRIAL=no: the default is $(dflt tr), not b"

# 7. SYS-10: a package whose sha256sums doesn't list the root is refused before slot b (Previous version) is touched
card nosum; P=$(pkg nosum 0.5.3 x)
X=$OUT/nosum/x; mkdir -p "$X"; tar -xf "$P" -C "$X"; sed -i '/rootfs.squashfs$/d' "$X"/*/sha256sums; tar -cf "$P" -C "$X" .; rm -rf "$X"
run nosum apply "$P" && bad "nosum: apply without the root's hash succeeded"
grep -q "doesn't list rootfs.squashfs" "$OUT/nosum/out" || bad "nosum: said $(cat "$OUT/nosum/out")"
[ "$(cat "$OUT/nosum/boot/b/Image")" = kernel-b-old ] || bad "nosum: slot b's kernel was removed for a package that can't be checked"

# 8. SYS-04 / BR-01, the AYN Thor's card: the BLS entry follows the slot that is made the default, apply and Previous
# version alike, and the BLS version line with it (left alone for a slot with no VERSION file). The device-model
# device tree (dtbs/qcom/ as Banana's first images have it, dtbs/ flat as ROCKNIX's) is left alone (OpenABL v1.2 takes
# the entry's own: docs/review/verify-06.md BR-01), unless hw.conf says HW_SLOT_DTBS=yes; then it follows too
thor() {
    card "$1"; B=$OUT/$1/boot
    sed -e 's/@DTB@/qcs8550-ayn-thor/g' "$HERE/../buildroot/board/thor/extlinux.conf.in" > "$B/extlinux/extlinux.conf"
    mkdir -p "$B/loader/entries" "$B/dtbs/qcom"
    sed -e 's/@DTB@/qcs8550-ayn-thor/g' -e 's/@VERSION@/0.5.2.2/' "$HERE/../buildroot/board/thor/banana.conf.in" > "$B/loader/entries/banana.conf"
    rm -f "$B"/[ab]/*.dtb; for s in a b; do echo "thor-dtb-$s-old" > "$B/$s/qcs8550-ayn-thor.dtb"; done
    cp "$B/a/qcs8550-ayn-thor.dtb" "$B/dtbs/qcom/"; cp "$B/a/qcs8550-ayn-thor.dtb" "$B/dtbs/"
}
tpkg() {
    d=$OUT/$1/pkgsrc; rm -rf "${d:?}"; U=banana-thor-$2.update; mkdir -p "$d/$U"
    echo "kernel-$2" > "$d/$U/Image"; echo "thor-dtb-$2" > "$d/$U/qcs8550-ayn-thor.dtb"
    head -c $((20 * 1048576)) /dev/zero | tr '\0' z > "$d/$U/rootfs.squashfs"
    echo "$2" > "$d/$U/VERSION"; echo thor > "$d/$U/board"
    (cd "$d/$U" && sha256sum Image ./*.dtb rootfs.squashfs | sed 's# \./# #' > sha256sums)
    tar -cf "$OUT/$1/data/banana/updates/$U.tar" -C "$d" "$U"; rm -rf "${d:?}"
    echo "$OUT/$1/data/banana/updates/$U.tar"
}
trun() { F=$OUT/$1; shift; env PATH="$F/bin:$PATH" BANANA_RUN=$F/run BANANA_DATA=$F/data/banana BANANA_BOARD=thor BANANA_VERSION=0.5.2.2 \
    BANANA_BOOT=$F/boot BANANA_SLOT_CMD=$F/bin/slot BANANA_HW_CONF=$F/hw.conf $SH "$F/update" "$@" > "$F/out" 2>&1; }
thor th; P=$(tpkg th 0.5.3); B=$OUT/th/boot; BLS=$B/loader/entries/banana.conf
trun th switch b || bad "thor: switch to b refused: $(cat "$OUT/th/out")"
grep -q '^version *0.5.2.2$' "$BLS" || bad "thor: a slot with no VERSION changed the version line: $(grep version "$BLS")"
trun th apply "$P" || bad "thor: apply failed: $(cat "$OUT/th/out")"
[ "$(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb")$(cat "$B/dtbs/qcs8550-ayn-thor.dtb")" = thor-dtb-a-oldthor-dtb-a-old ] ||
    bad "thor: apply wrote dtbs/: $(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb") / $(cat "$B/dtbs/qcs8550-ayn-thor.dtb")"
grep -q '^version *0.5.3$' "$BLS" || bad "thor: the BLS version line after apply: $(grep version "$BLS")"
grep -q '^options .* panic=10$' "$BLS" || bad "thor: no panic=10 on the BLS options line"
[ "$(grep -c '^devicetree */b/qcs8550-ayn-thor.dtb$' "$BLS")" = 1 ] || bad "thor: the BLS entry's devicetree isn't slot b's"
trun th switch a || bad "thor: Previous version (switch a) refused"
grep -q '^version *0.5.3$' "$BLS" || bad "thor: slot a has no VERSION, yet the version line changed: $(grep version "$BLS")"
[ "$(grep -c '^devicetree */a/qcs8550-ayn-thor.dtb$' "$BLS")" = 1 ] || bad "thor: Previous version: the BLS devicetree isn't slot a's"
# HW_SLOT_DTBS=yes: dtbs/ follows (apply and Previous version)
echo HW_SLOT_DTBS=yes > "$OUT/th/hw.conf"
trun th switch b || bad "thor: switch b with HW_SLOT_DTBS=yes refused: $(cat "$OUT/th/out")"
[ "$(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb")$(cat "$B/dtbs/qcs8550-ayn-thor.dtb")" = thor-dtb-0.5.3thor-dtb-0.5.3 ] ||
    bad "thor: HW_SLOT_DTBS=yes: dtbs/ holds $(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb") / $(cat "$B/dtbs/qcs8550-ayn-thor.dtb")"
trun th switch a || bad "thor: Previous version (switch a) refused"
[ "$(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb")$(cat "$B/dtbs/qcs8550-ayn-thor.dtb")" = thor-dtb-a-oldthor-dtb-a-old ] ||
    bad "thor: Previous version left dtbs/ on the new device tree: $(cat "$B/dtbs/qcom/qcs8550-ayn-thor.dtb")"

# 9. SL-11, the AYN Thor's card: a switch cut between the BLS entry (b) and extlinux.conf (still a). OpenABL boots the
# BLS entry, so a second apply must treat b as the default: a moved back to first, never b's root written under it
thor cut; P=$(tpkg cut 0.5.3); B=$OUT/cut/boot; BLS=$B/loader/entries/banana.conf
sed -i -e 's|/a/|/b/|' -e 's|banana-root-a|banana-root-b|' "$BLS"
DD_FAIL=1 trun cut apply "$P" && bad "cut: the cut-off apply reported success"
grep -q 'banana-root-a' "$BLS" || bad "cut: a cut-off apply left the BLS entry on the half-written slot b"
trun cut status; grep -q '^running: a, default: a$' "$OUT/cut/out" || bad "cut: status says $(head -n 1 "$OUT/cut/out")"

[ $fails = 0 ] && echo "update-apply: all passed ($SH)"
exit $((fails > 0))
