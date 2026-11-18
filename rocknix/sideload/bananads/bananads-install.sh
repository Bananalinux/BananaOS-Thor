#!/bin/sh
# SPDX-License-Identifier: MIT
# The sideload's BananaDS (tools/rocknix-sideload.sh install): kit/bananads into /storage/bananads. The binary, its
# launchers, shaders and the in-game menu's fonts and sounds are replaced; the owner's bananads.conf, saves, states and
# logs are kept (the kit's bananads.conf is only the first one). The binary it replaces stays as bananads.prev.
#   bananads-install.sh <kit/bananads> [<dest>, default /storage/bananads]
set -e
K=${1:?kit dir}
D=${2:-/storage/bananads}
[ -x "$K/bananads" ] || { echo "bananads-install: no bananads in $K" >&2; exit 1; }
mkdir -p "$D" "$D/logs" "$D/saves" "$D/states" "$D/shaders" "$D/rnds"
if [ -f "$D/bananads" ] && ! cmp -s "$K/bananads" "$D/bananads"; then cp -p "$D/bananads" "$D/bananads.prev"; fi
# (a new name, then a rename: a game may be running the old file)
cp "$K/bananads" "$D/bananads.new" && chmod 0755 "$D/bananads.new" && mv -f "$D/bananads.new" "$D/bananads"
for f in bananads.sh bananads-session.sh; do cp "$K/$f" "$D/$f.new" && chmod 0755 "$D/$f.new" && mv -f "$D/$f.new" "$D/$f"; done
cp "$K/vtswitch.py" "$D/vtswitch.py"
cp "$K"/shaders/* "$D/shaders/"
cp -R "$K/rnds/." "$D/rnds/"
[ -f "$D/bananads.conf" ] || cp "$K/bananads.conf" "$D/bananads.conf"
echo "bananads-install: $(md5sum < "$D/bananads" | cut -c1-12) in $D"
