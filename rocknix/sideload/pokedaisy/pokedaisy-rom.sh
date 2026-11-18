#!/bin/bash
# SPDX-License-Identifier: MIT
# A game opened in PokeDaisy from EmulationStation or the BananaOS menu (es_systems_custom.cfg's pokedaisy-* systems):
# PokeDaisy.sh with the ROM, under sway's environment however it was started.
#   pokedaisy-rom.sh <rom>
. /etc/profile
export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/0-runtime-dir}
export WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-wayland-1}
[ -n "$SWAYSOCK" ] || export SWAYSOCK=$(ls /run/0-runtime-dir/sway-ipc.*.sock 2>/dev/null | head -n 1)
exec /storage/roms/ports/PokeDaisy.sh "$@"
