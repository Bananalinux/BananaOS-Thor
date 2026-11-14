#!/bin/sh
# runemu.sh's standalone "bananads-sa" (its default branch: /usr/bin/start_<core>.sh), the sideload's: BananaDS
# (/storage/bananads, its own launcher), waited for so the menu and runemu.sh see the game end when it ends.
exec /storage/bananads/bananads.sh --wait "$1"
