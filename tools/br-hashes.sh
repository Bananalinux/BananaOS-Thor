#!/bin/sh
# The .hash lines BananaOS's own Buildroot packages lack (BR-02), from what one complete "make source-<board>"
# downloaded: for each package of buildroot/package that the board enables and that downloads something, a
# "sha256  <hash>  <file>" line for every download its .hash doesn't list yet (appended; a new file gets a header).
# Run again, it adds nothing. These are trust-on-first-download hashes: where upstream publishes checksums, compare.
# Once "make source-<board>" no longer warns "no hash file", turn on BR2_DOWNLOAD_FORCE_CHECK_HASHES in its defconfig.
#   tools/br-hashes.sh [board]        (default thor; downloads every source first: make source-<board>)
# (tests: BR_HASHES_INFO=<show-info json> BR_HASHES_DL=<dl dir> BR_HASHES_PKG=<package dir> skip make)
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd)
BOARD=${1:-thor}
PKG=${BR_HASHES_PKG:-$HERE/buildroot/package}
INFO=${BR_HASHES_INFO:-}
DL=${BR_HASHES_DL:-}
if [ -z "$INFO" ]; then
    make -C "$HERE" "source-$BOARD"
    INFO=$(mktemp); trap 'rm -f "$INFO"' EXIT
    make -s -C "$HERE/output/$BOARD" show-info | sed -n '/^{/p' > "$INFO"
    DL=$(make -s -C "$HERE/output/$BOARD" printvars VARS=DL_DIR | sed 's/^DL_DIR=//')
fi
python3 -I - "$INFO" "$PKG" "$DL" <<'PY'
import hashlib, json, os, sys
info, ext, dl = sys.argv[1:4]
d = json.load(open(info))
for p in sorted(os.listdir(ext)):
    if p not in d or d[p].get('version') == 'local' or not d[p].get('downloads'):
        continue
    hf = os.path.join(ext, p, p + '.hash')
    have = set()
    if os.path.exists(hf):
        have = {l.split()[2] for l in open(hf) if not l.startswith('#') and len(l.split()) == 3}
    new = []
    for s in d[p]['downloads']:
        if s['source'] in have:
            continue
        f = os.path.join(dl, d[p]['dl_dir'], s['source'])
        with open(f, 'rb') as fh:
            h = hashlib.sha256(fh.read()).hexdigest()
        new.append('sha256  %s  %s' % (h, s['source']))
        have.add(s['source'])
    if new:
        with open(hf, 'a') as o:
            if not os.path.exists(hf) or os.path.getsize(hf) == 0:
                o.write('# Locally computed after make source-<board> (tools/br-hashes.sh)\n')
            o.write('\n'.join(new) + '\n')
        print('%s: %d line(s)' % (p, len(new)))
PY
