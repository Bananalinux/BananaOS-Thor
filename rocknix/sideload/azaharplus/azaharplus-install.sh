#!/bin/sh
# SPDX-License-Identifier: MIT
# The sideload's AzaharPlus (rocknix/azaharplus/build.sh's bundle: bin/azahar, lib/, plugins/; the Thor's 3DS default
# through start_azaharplus.sh): kit/azaharplus/bundle into /storage/azaharplus, whole - a new folder beside the old, then
# the two renamed - since its libraries are built for its binary. Its settings, states and the links to the shared 3DS
# saves are in /storage/.config/azaharplus (start_azaharplus.sh) and aren't touched.
#   azaharplus-install.sh <kit/azaharplus> [<dest>, default /storage/azaharplus]
set -e
K=${1:?kit dir}
D=${2:-/storage/azaharplus}
[ -f "$K/bundle/bin/azahar" ] || { echo "azaharplus-install: no bin/azahar in $K/bundle" >&2; exit 1; }
rm -rf "$D.new" "$D.old"
mkdir -p "$D.new"
cp -R -p "$K/bundle/." "$D.new/"
chmod 0755 "$D.new/bin/azahar"
[ -d "$D" ] && mv "$D" "$D.old"
mv "$D.new" "$D"
rm -rf "$D.old"
echo "azaharplus-install: $(md5sum < "$D/bin/azahar" | cut -c1-12) in $D"
