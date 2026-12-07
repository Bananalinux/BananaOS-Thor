#!/usr/bin/env bash
# test-fetch-clones.sh: host test for tools/gaming-lineage/fetch-clones.sh, offline. Local bare repositories stand
# in for GitHub (GITHUB=file://...): the manifest's projects and the three LineageOS ones are fetched to their
# paths, vendor/ trees get only their top-level makefiles, vendor/hypnos is skipped, and a second run refreshes
# the clones in place (also after the manifest renames a project).
#
#   tools/gaming-lineage/tests/test-fetch-clones.sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
SCRIPT="$HERE/../fetch-clones.sh"
W=$(mktemp -d "${TMPDIR:-/tmp}/test-fetch-clones.XXXXXX")
trap 'rm -rf "$W"' EXIT
FAILS=0
bad() { FAILS=$((FAILS + 1)); echo "FAIL: $*"; }

repo() {   # repo NAME: a one-commit repository with a makefile, a sub-folder and a branch lineage-24.0
    local d="$W/src/$1"
    mkdir -p "$d/sub"
    git -C "$d" init -q
    echo "X := $1" > "$d/a.mk"
    echo y > "$d/sub/b.txt"
    git -C "$d" add -A
    git -C "$d" -c user.email=t@example.org -c user.name=t commit -qm init
    git -C "$d" branch -q -M lineage-24.0
    mkdir -p "$(dirname "$W/gh/$1")"
    git clone -q --bare "$d" "$W/gh/$1"
}
for r in LineageOS/android_build LineageOS/android_vendor_lineage LineageOS/android_hardware_qcom-caf_common \
         Vendor/proprietary_x Vendor/proprietary_y Kernel/kernel_x; do
    repo "$r"
done
pin=$(git -C "$W/gh/Kernel/kernel_x" rev-parse HEAD)
cat > "$W/m.xml" <<EOF
<manifest>
  <project path="vendor/x" name="Vendor/proprietary_x" revision="lineage-24.0"/>
  <project path="kernel/x" name="Kernel/kernel_x" revision="lineage-24.0"/>
  <project path="vendor/hypnos" name="Nobody/hypnos"/>
</manifest>
EOF
run() { GITHUB="file://$W/gh" bash "$SCRIPT" "$W/top" "$W/m.xml" > "$W/out" 2>&1 || { bad "fetch-clones.sh failed"; cat "$W/out"; }; }

run
[ -f "$W/top/build/make/sub/b.txt" ] || bad "build/make is not a full checkout"
[ -f "$W/top/vendor/lineage/a.mk" ] || bad "vendor/lineage missing"
[ -f "$W/top/hardware/qcom-caf/common/a.mk" ] || bad "hardware/qcom-caf/common missing"
[ -f "$W/top/vendor/x/a.mk" ] || bad "vendor/x has no makefile"
[ ! -e "$W/top/vendor/x/sub" ] || bad "vendor/x is not limited to its top-level makefiles"
[ -f "$W/top/kernel/x/a.mk" ] && [ ! -e "$W/top/kernel/x/sub" ] || bad "kernel/x is not limited to top-level files"
[ "$(git -C "$W/top/kernel/x" rev-parse HEAD)" = "$pin" ] || bad "kernel/x is not at the manifest's revision"
[ ! -e "$W/top/vendor/hypnos" ] || bad "vendor/hypnos was fetched (it is this repository)"
[ ! -e "$W/top/.projects" ] || bad "the temporary project list was left behind"

# the manifest renames a project: the clone follows it
sed -i 's|Vendor/proprietary_x|Vendor/proprietary_y|' "$W/m.xml"
run
grep -q 'Vendor/proprietary_y' "$W/top/vendor/x/a.mk" || bad "vendor/x did not follow the renamed project"

echo "test-fetch-clones: $FAILS failed"
[ "$FAILS" = 0 ]
