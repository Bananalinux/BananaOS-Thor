#!/bin/bash
# SPDX-License-Identifier: MIT
# PokeDaisy (by Lidor Itzhari, GPL-3.0, https://github.com/lidor30/pokedaisy) on the AYN Thor, ROCKNIX.
# Upstream's Linux host (SDL2) over its three libretro cores (armGBA for .gba, mGBA for .gb/.gbc, DSperate for .nds),
# under sway on both panels: the game fullscreen on the top one (DSI-2), the companion on the bottom one (DSI-1,
# "PokeDaisy Bottom": POCKET_SCREENS=two). Tap the companion; X gives it the buttons (the game waits), Y the quick
# menu, START+SELECT (or the pad's Guide/Home) the host menu with QUIT.
#   PokeDaisy.sh [rom]      (no rom: PokeDaisy's own game list)
. /etc/profile
GAMEDIR=/storage/pokedaisy
cd "$GAMEDIR" || exit 1
mkdir -p roms saves states
[ -f log.txt ] && mv -f log.txt log.1.txt
exec > "$GAMEDIR/log.txt" 2>&1
echo "PokeDaisy launcher $(date)"
export POCKET_FULLSCREEN=1
export SDL_VIDEO_WAYLAND_WMCLASS=pokedaisy        # the windows' app_id, for the sway rules below
export POCKET_SCREENS=${POCKET_SCREENS:-two}
TOP=${WLR_CON:-DSI-2}
BOTTOM=$(swaymsg -t get_outputs 2>/dev/null | jq -r ".[] | select(.name != \"$TOP\") | .name" | head -n 1)
BOTTOM=${BOTTOM:-DSI-1}
export POCKET_SCREEN2=$(swaymsg -t get_outputs 2>/dev/null | jq -r ".[] | select(.name == \"$BOTTOM\") | \"\(.rect.width)x\(.rect.height)\"" | head -n 1)
ROM_DIRS=""
for d in gba gb gbc nds; do
  [ -d "/storage/roms/$d" ] && ROM_DIRS="$ROM_DIRS${ROM_DIRS:+:}/storage/roms/$d"
done
export POCKET_ROM_DIRS="$ROM_DIRS"
# the second output on (ROCKNIX's sway config keeps it off for EmulationStation; the BananaOS menu has it on already),
# and whether to turn it off again after
BOTTOM_WAS=$(swaymsg -t get_outputs 2>/dev/null | jq -r ".[] | select(.name == \"$BOTTOM\") | .power")
if [ "$POCKET_SCREENS" = two ]; then
  swaymsg "output $BOTTOM power on" >/dev/null 2>&1
  swaymsg "input \"0:0:bottom_touchscreen\" events enabled" >/dev/null 2>&1
fi
# each window fullscreen on its output (sway puts new windows on the focused one); the game's keeps the focus
( for i in $(seq 1 20); do
    sleep 0.25
    swaymsg "[app_id=\"pokedaisy\" title=\"^PokeDaisy Bottom\$\"] move window to output $BOTTOM, fullscreen enable" >/dev/null 2>&1
    swaymsg "[app_id=\"pokedaisy\" title=\"^PokeDaisy Linux\$\"] move window to output $TOP, fullscreen enable, focus" >/dev/null 2>&1 && \
      [ "$POCKET_SCREENS" != two ] && break
  done ) &
# SHARED_SAVES=yes in launcher.conf: a GB / GBC / GBA game keeps its save where RetroArch does on ROCKNIX (beside the
# ROM, <name>.srm: savefiles_in_content_dir), so one save works in both. The first time, PokeDaisy's own save
# (saves/<rom>.sav) is copied there when RetroArch has none; the host keeps its 10 backups of it either way.
SHARED_SAVES=no
[ -f "$GAMEDIR/launcher.conf" ] && . "$GAMEDIR/launcher.conf"
SAVE_ARGS=()
if [ "$SHARED_SAVES" = yes ] && [ -n "$1" ]; then
  case "${1,,}" in
  *.gba|*.gb|*.gbc)
    SRM="${1%.*}.srm"
    OWN="$GAMEDIR/saves/$(basename "$1").sav"
    if [ ! -f "$SRM" ] && [ -f "$OWN" ]; then cp -p "$OWN" "$SRM" && echo "shared save: $OWN -> $SRM"; fi
    SAVE_ARGS=(--save "$SRM")
    echo "shared save: $SRM" ;;
  esac
fi
./pokedaisy-linux --data "$GAMEDIR" "${SAVE_ARGS[@]}" "$@"
rc=$?
echo "exit $rc"
# the second output as it was: off again under EmulationStation (the BananaOS menu keeps it on for its own window)
if [ "$POCKET_SCREENS" = two ] && [ "$BOTTOM_WAS" = false ] && ! systemctl is-active -q bananasway; then
  swaymsg "output $BOTTOM power off" >/dev/null 2>&1
fi
exit $rc
