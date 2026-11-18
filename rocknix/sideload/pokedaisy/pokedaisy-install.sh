#!/bin/sh
# SPDX-License-Identifier: MIT
# The sideload's PokeDaisy (by Lidor Itzhari, GPL-3.0; tools/rocknix-sideload.sh stages it from POKEDAISY_PKG, the
# package ~/Projects/thor-rocknix/pokedaisy-build/build.sh makes): kit/pokedaisy into /storage/pokedaisy, its Ports
# script into roms/ports (the Thor menu's Apps tile: PokeDaisy's own game list), the launcher that opens a ROM in it
# beside the host. The package's files are replaced (each under a new name, then renamed over the old one: a running
# PokeDaisy keeps its open files); the player's games, saves, states, host.ini, launcher.conf and DATA/ (unzipped and
# patched ROMs, the list cache) are never in the package and stay. The host it replaces stays as pokedaisy-linux.prev.
#   pokedaisy-install.sh <kit/pokedaisy> [<dest>, default /storage/pokedaisy] [<ports>, default /storage/roms/ports]
set -e
K=${1:?kit dir}
D=${2:-/storage/pokedaisy}
P=${3:-/storage/roms/ports}
[ -x "$K/pkg/pokedaisy-linux" ] || { echo "pokedaisy-install: no pokedaisy-linux in $K/pkg" >&2; exit 1; }
mkdir -p "$D/roms" "$D/saves" "$D/states" "$P"
if [ -f "$D/pokedaisy-linux" ] && ! cmp -s "$K/pkg/pokedaisy-linux" "$D/pokedaisy-linux"; then cp -p "$D/pokedaisy-linux" "$D/pokedaisy-linux.prev"; fi
# put <src> <dest>: a new name, then the rename (the mode kept)
put() { cp -p "$1" "$2.new" && mv -f "$2.new" "$2"; }
( cd "$K/pkg" && find . -type d ) | while IFS= read -r d; do mkdir -p "$D/$d"; done
( cd "$K/pkg" && find . -type f ) | while IFS= read -r f; do put "$K/pkg/$f" "$D/$f"; done
put "$K/pokedaisy-rom.sh" "$D/pokedaisy-rom.sh"; chmod 0755 "$D/pokedaisy-rom.sh"
put "$K/PokeDaisy.sh" "$P/PokeDaisy.sh"; chmod 0755 "$P/PokeDaisy.sh"
echo "pokedaisy-install: $(md5sum < "$D/pokedaisy-linux" | cut -c1-12) in $D, $P/PokeDaisy.sh"
