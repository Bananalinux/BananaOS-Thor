#!/bin/sh
# The ROCKNIX boot logo's removal (rocknix/sideload/bootlogo), on a made-up boot partition: make-cpio.sh gives the
# same bytes each time, with only usr/bin/rocknix-splash (root, 0755) in it, and the stand-in runs cleanly;
# banana-bootlogo install adds banana.conf (rocknix.conf's lines + the initrd), loader.conf and the cpio, backs up
# loader/, never changes rocknix.conf, refuses a wrong md5 or someone else's loader.conf; status notices a changed
# rocknix.conf; uninstall leaves the partition as it was. And the cpio unpacked over a stand-in initramfs (as the
# kernel does: built-in first, the initrd over it) replaces rocknix-splash and nothing else.
HERE=$(cd "$(dirname "$0")/.." && pwd)
D=$HERE/sideload/bootlogo
fail=0
f() { echo "FAIL bootlogo: $*"; fail=1; }
command -v dash >/dev/null && { dash -n "$D/banana-bootlogo" || f "banana-bootlogo isn't POSIX sh"; dash -n "$D/rocknix-splash" || f "rocknix-splash isn't POSIX sh"; }
T=$(mktemp -d)
bash "$D/make-cpio.sh" "$T/a.cpio" > "$T/a.sum" || f "make-cpio.sh failed"
bash "$D/make-cpio.sh" "$T/b.cpio" > /dev/null
cmp -s "$T/a.cpio" "$T/b.cpio" || f "make-cpio.sh isn't reproducible"
bash "$D/make-cpio.sh" --top black "$T/k.cpio" > /dev/null || f "make-cpio.sh --top black failed"
bash "$D/make-cpio.sh" --top grey "$T/g.cpio" > /dev/null 2>&1 && f "make-cpio.sh took --top grey"
[ "$(cpio -it --quiet < "$T/a.cpio")" = usr/bin/rocknix-splash ] || f "the cpio holds more than usr/bin/rocknix-splash"
cpio -itv --quiet < "$T/a.cpio" | grep -q '^-rwxr-xr-x .* root  *root ' || f "the stand-in isn't root's, 0755"
mkdir -p "$T/x" && (cd "$T/x" && cpio -id --quiet < "$T/k.cpio")
grep -qx 'BANANA_TOP=black' "$T/x/usr/bin/rocknix-splash" || f "--top black didn't reach the script"
sh "$T/x/usr/bin/rocknix-splash" >/dev/null 2>&1 || f "the stand-in exits non-zero"
# the kernel's order: the built-in initramfs, then the initrd over it
mkdir -p "$T/ramfs/usr/bin" "$T/ramfs/bin"
printf 'ROCKNIX-ELF' > "$T/ramfs/usr/bin/rocknix-splash"; printf 'busybox' > "$T/ramfs/bin/busybox"
(cd "$T/ramfs" && cpio -idu --quiet < "$T/a.cpio")
head -1 "$T/ramfs/usr/bin/rocknix-splash" | grep -q '^#!/bin/sh' || f "the cpio didn't replace rocknix-splash"
[ "$(cat "$T/ramfs/bin/busybox")" = busybox ] || f "the cpio touched another file"
# the boot partition
P=$T/flash; mkdir -p "$P/loader/entries"
cat > "$P/loader/entries/rocknix.conf" <<'EOF'
title      ROCKNIX
version    20261113
linux      /KERNEL
options    boot=LABEL=ROCKNIX disk=LABEL=STORAGE quiet rootwait console=tty3 logo.nologo gpt
EOF
cp "$P/loader/entries/rocknix.conf" "$T/rocknix.orig"
(cd "$P" && find . -type f | sort | xargs md5sum) > "$T/before"
run() { FLASH=$P BAK=$T/bak BOOTLOGO_NO_REMOUNT=1 sh "$D/banana-bootlogo" "$@"; }
sum=$(md5sum "$T/a.cpio" | cut -d' ' -f1)
run install "$T/a.cpio" 0123456789abcdef0123456789abcdef >/dev/null 2>&1 && f "install took a wrong md5"
[ -e "$P/loader/entries/banana.conf" ] && f "a refused install wrote banana.conf"
run install "$T/a.cpio" "$sum" > "$T/out" 2>&1 || { f "install failed"; cat "$T/out"; }
cmp -s "$T/rocknix.orig" "$P/loader/entries/rocknix.conf" || f "install changed rocknix.conf"
cmp -s "$T/a.cpio" "$P/banana/nologo.cpio" || f "the cpio on the partition isn't the one given"
B=$P/loader/entries/banana.conf
grep -qx 'title      BananaOS' "$B" || f "banana.conf: no BananaOS title"
grep -qx 'initrd     /banana/nologo.cpio' "$B" || f "banana.conf: no initrd"
[ "$(grep -A1 '^linux' "$B" | tail -1)" = 'initrd     /banana/nologo.cpio' ] || f "banana.conf: the initrd isn't after linux"
grep -qxF "$(grep '^options' "$T/rocknix.orig")" "$B" || f "banana.conf: options differ from rocknix.conf"
grep -qx 'version    20261113' "$B" || f "banana.conf: no version"
grep -c . "$B" | grep -qx 6 || f "banana.conf: not 6 lines: $(cat "$B")"
grep -qx 'default banana\*' "$P/loader/loader.conf" || f "loader.conf: no default"
ls "$T/bak"/bootlogo-*/loader/entries/rocknix.conf >/dev/null 2>&1 || f "no backup of loader/"
ls "$P/loader/entries"/*.new "$P/banana"/*.new "$P/loader"/*.new 2>/dev/null && f ".new files left behind"
run status | grep -q 'the same as rocknix.conf' || f "status: entry not seen as current"
run install "$T/a.cpio" "$sum" >/dev/null 2>&1 || f "a second install failed"
echo 'options    boot=LABEL=ROCKNIX quiet newoption' > "$T/new.conf"
sed -i 's/^options.*/options    boot=LABEL=ROCKNIX quiet newoption/' "$P/loader/entries/rocknix.conf"
run status | grep -q 'has changed since install' || f "status: a changed rocknix.conf not noticed"
cp "$T/rocknix.orig" "$P/loader/entries/rocknix.conf"
run uninstall >/dev/null || f "uninstall failed"
(cd "$P" && find . -type f | sort | xargs md5sum) > "$T/after"
cmp -s "$T/before" "$T/after" || { f "uninstall didn't leave the partition as it was"; diff "$T/before" "$T/after"; }
[ -d "$P/banana" ] && f "uninstall left /flash/banana"
# someone else's loader.conf: install refuses, uninstall keeps it
echo 'default other*' > "$P/loader/loader.conf"
run install "$T/a.cpio" "$sum" >/dev/null 2>&1 && f "install replaced someone else's loader.conf"
run uninstall >/dev/null
[ -f "$P/loader/loader.conf" ] || f "uninstall removed someone else's loader.conf"
rm -rf "$T"
[ $fail = 0 ] && echo "ok bootlogo"
exit $fail
