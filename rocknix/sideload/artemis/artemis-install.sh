#!/bin/sh
# SPDX-License-Identifier: MIT
# The sideload's Artemis (the Moonlight fork for Apollo/Vibepollo hosts; tools/rocknix-sideload.sh stages it from
# ARTEMIS_BUNDLE, the self-contained bundle ~/Projects/thor-rocknix/artemis-build makes: bin/artemis, its Qt and other
# libraries, qml/, plugins/, artemis.sh): kit/artemis/bundle into /storage/artemis, its Ports script into roms/ports (the
# Thor menu's Apps tile). The bundle goes in whole - a new folder beside the old, then the two renamed - since its
# libraries are built for its binary; what else is in the old folder (logs/, anything of the user's) moves into the new
# one. Its settings and pairing keys are in /storage/.config/Artemis Desktop Project and aren't touched.
#   artemis-install.sh <kit/artemis> [<dest>, default /storage/artemis] [<ports>, default /storage/roms/ports]
set -e
K=${1:?kit dir}
D=${2:-/storage/artemis}
P=${3:-/storage/roms/ports}
[ -x "$K/bundle/bin/artemis" ] || { echo "artemis-install: no bin/artemis in $K/bundle" >&2; exit 1; }
rm -rf "$D.new" "$D.old"
mkdir -p "$D.new" "$P"
cp -R -p "$K/bundle/." "$D.new/"
chmod 0755 "$D.new/bin/artemis" "$D.new/artemis.sh" 2>/dev/null || true
if [ -d "$D" ]; then
    for e in "$D"/* "$D"/.[!.]*; do
        [ -e "$e" ] || continue
        n=${e##*/}
        [ -e "$K/bundle/$n" ] || mv "$e" "$D.new/$n"
    done
    mv "$D" "$D.old"
fi
mv "$D.new" "$D"
rm -rf "$D.old"
cp "$K/Artemis.sh" "$P/Artemis.sh.new" && chmod 0755 "$P/Artemis.sh.new" && mv -f "$P/Artemis.sh.new" "$P/Artemis.sh"
echo "artemis-install: $(md5sum < "$D/bin/artemis" | cut -c1-12) in $D, $P/Artemis.sh"
