#!/bin/bash
# fetch-clones.sh: lay out a small, partial LineageOS tree for check-product.sh, from shallow clones.
#
#   tools/gaming-lineage/fetch-clones.sh TOP [MANIFEST]
#
# For every <project> of the local manifest (default android/manifest/hypnos.xml) except vendor/hypnos, it fetches
# the pinned commit (one commit, no history) into TOP/<path>. Kernel trees get only their top-level files and
# TheMuppets' vendor trees only their makefiles (their firmware images are Git LFS and hundreds of MB). It also
# fetches the LineageOS repositories the product's makefiles inherit from: build/make, vendor/lineage and
# hardware/qcom-caf/common, at the tip of BRANCH (default lineage-24.0).
#
# About 150 MB in all. Re-running refreshes each clone to its pin. Nothing is built; see check-product.sh.
set -euo pipefail

TOP=${1:?usage: fetch-clones.sh TOP [MANIFEST]}
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
MANIFEST=${2:-$REPO/android/manifest/hypnos.xml}
BRANCH=${BRANCH:-lineage-24.0}
GITHUB=${GITHUB:-https://github.com}
mkdir -p "$TOP"

# fetch PATH NAME REV MODE: MODE is full, top (top-level files only) or mk (top-level makefiles only)
fetch() {
    local path=$1 name=$2 rev=$3 mode=$4 dir="$TOP/$1"
    mkdir -p "$dir"
    if [ ! -d "$dir/.git" ]; then
        git -C "$dir" init -q
        git -C "$dir" remote add origin "$GITHUB/$name"
    else
        git -C "$dir" remote set-url origin "$GITHUB/$name"   # the manifest may have renamed the project
    fi
    local try
    for try in 1 2 3; do
        git -C "$dir" fetch -q --depth 1 --filter=blob:none origin "$rev" && break
        [ "$try" = 3 ] && { echo "fetch-clones.sh: could not fetch $name $rev into $path" >&2; return 1; }
        sleep $((try * 5))
    done
    case $mode in
        top) git -C "$dir" sparse-checkout set --no-cone '/*' '!/*/' ;;
        mk)  git -C "$dir" sparse-checkout set --no-cone '/*.mk' '/Android.bp' '/*.txt' ;;
        *)   git -C "$dir" sparse-checkout disable 2>/dev/null || true ;;
    esac
    GIT_LFS_SKIP_SMUDGE=1 git -C "$dir" -c advice.detachedHead=false checkout -q --force FETCH_HEAD
    printf '%-40s %s\n' "$path" "$(git -C "$dir" rev-parse --short HEAD)"
}

python3 -I - "$MANIFEST" <<'EOF' > "$TOP/.projects"
import sys, xml.etree.ElementTree as ET
for p in ET.parse(sys.argv[1]).getroot().findall("project"):
    if p.get("path") == "vendor/hypnos":
        continue
    print(p.get("path"), p.get("name"), p.get("revision") or "")
EOF

while read -r path name rev; do
    [ -n "$rev" ] || rev=$BRANCH
    case $path in
        kernel/*) mode=top ;;
        vendor/*) mode=mk ;;
        *) mode=full ;;
    esac
    fetch "$path" "$name" "$rev" "$mode"
done < "$TOP/.projects"
rm -f "$TOP/.projects"

fetch build/make LineageOS/android_build "$BRANCH" full
fetch vendor/lineage LineageOS/android_vendor_lineage "$BRANCH" full
fetch hardware/qcom-caf/common LineageOS/android_hardware_qcom-caf_common "$BRANCH" full
