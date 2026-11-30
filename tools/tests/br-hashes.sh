#!/bin/sh
# tools/br-hashes.sh against a made-up show-info and download folder (BR-02): a line for each download a package's
# .hash lacks, appended (an existing file keeps its lines: vita3k's git archive), none for local packages or ones with
# nothing to download, nothing more on a second run; and the Thor kernel's hash file agrees with board/thor/ROCKNIX
HERE=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; fail=0
bad() { echo "FAIL br-hashes: $*"; fail=1; }
mkdir -p "$T/pkg/newpkg" "$T/pkg/haspkg" "$T/pkg/localpkg" "$T/pkg/nodl" "$T/dl/newpkg" "$T/dl/haspkg"
echo a > "$T/dl/newpkg/newpkg-1.tar.gz"; echo b > "$T/dl/newpkg/extra.zip"; echo c > "$T/dl/haspkg/haspkg-2.tar.gz"; echo d > "$T/dl/haspkg/git4.tar.gz"
printf '# upstream\nsha256  %s  haspkg-2.tar.gz\n' "$(sha256sum "$T/dl/haspkg/haspkg-2.tar.gz" | cut -d' ' -f1)" > "$T/pkg/haspkg/haspkg.hash"
cat > "$T/info.json" <<J
{"newpkg": {"version": "1", "dl_dir": "newpkg", "downloads": [{"source": "newpkg-1.tar.gz"}, {"source": "extra.zip"}]},
 "haspkg": {"version": "2", "dl_dir": "haspkg", "downloads": [{"source": "haspkg-2.tar.gz"}, {"source": "git4.tar.gz"}]},
 "localpkg": {"version": "local", "dl_dir": "localpkg", "downloads": [{"source": "localpkg-local.tar.gz"}]},
 "nodl": {"version": "1", "dl_dir": "nodl", "downloads": []}}
J
r() { BR_HASHES_INFO="$T/info.json" BR_HASHES_DL="$T/dl" BR_HASHES_PKG="$T/pkg" sh "$HERE/tools/br-hashes.sh" >/dev/null || bad "it failed"; }
r
grep -qx "sha256  $(sha256sum "$T/dl/newpkg/newpkg-1.tar.gz" | cut -d' ' -f1)  newpkg-1.tar.gz" "$T/pkg/newpkg/newpkg.hash" &&
    grep -q '  extra.zip$' "$T/pkg/newpkg/newpkg.hash" && head -n 1 "$T/pkg/newpkg/newpkg.hash" | grep -q '^#' || bad "newpkg: $(cat "$T/pkg/newpkg/newpkg.hash")"
[ "$(grep -c '^sha256' "$T/pkg/haspkg/haspkg.hash")" = 2 ] && grep -q '  git4.tar.gz$' "$T/pkg/haspkg/haspkg.hash" &&
    grep -qx '# upstream' "$T/pkg/haspkg/haspkg.hash" || bad "a package with a .hash didn't get its missing line: $(cat "$T/pkg/haspkg/haspkg.hash")"
[ -e "$T/pkg/localpkg/localpkg.hash" ] || [ -e "$T/pkg/nodl/nodl.hash" ] && bad "a hash file for a local package or one with no downloads"
cp -r "$T/pkg" "$T/first"; r
diff -r "$T/first" "$T/pkg" >/dev/null || bad "a second run changed the hash files"
# the kernel: Buildroot's check needs the tarball listed; the same hash as the pin ROCKNIX's sync writes
k=$(sed -n 's/^linux_sha256=//p' "$HERE/buildroot/board/thor/ROCKNIX"); v=$(sed -n 's/^linux=//p' "$HERE/buildroot/board/thor/ROCKNIX")
grep -qx "sha256  $k  linux-$v.tar.xz" "$HERE/buildroot/patches/linux/linux.hash" 2>/dev/null || bad "linux.hash doesn't list linux-$v.tar.xz with board/thor/ROCKNIX's hash"
grep -q "linux-$v.tar.xz\"" "$HERE/buildroot/configs/banana_thor_defconfig" || bad "the defconfig's kernel tarball isn't linux-$v.tar.xz"
[ $fail = 0 ] && echo "br-hashes: all passed"
exit $fail
