#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# ROCKNIX's /usr/bin/start_steam_arm64.sh with one change, bind-mounted over it at boot by banana-steam-nested.service
# (the sideload; the original is ROCKNIX's, GPL-2.0-or-later, Copyright (C) 2026-present ROCKNIX): Steam's gamescope
# runs NESTED in sway (--backend wayland) on the top screen instead of on the DRM backend with sway stopped.
#
# Why: stopping sway turns both of the AYN Thor's panels off and on, and off/on cycles of the command-mode top panel
# wedge it (dpu "frame done timeout", only a reboot clears it; ~1 in 8 hand-overs on 2026-11-15). Nested, nothing is
# modeset or powered off: sway keeps the panels, the menu stays up behind Steam, and when Steam ends there's nothing to
# restart. The owner, 2026-11-29: keep the Steam app, hand the screens over without stopping sway.
#
# Everything else is ROCKNIX's own: its functions are sourced from /usr/bin/start_steam.sh and only
# steam_read_sway_geometry (the top output's size as sway lays it out, rotation applied) and steam_launch_bigpicture
# (the gamescope line, no "systemctl stop sway" / "start essway") are redefined. The x86 route isn't changed.
# BANANA_STEAM_OUTPUT: the output Steam opens on (the Thor's top, DSI-2).
#
# Where it runs: the menu starts games inside its own mount namespace (banana-ns: run-rocknix -> runemu.sh ->
# start_steam.sh, the scope's re-exec keeps the namespace), so the sideload stages this script into the menu's overlay
# as /usr/bin/start_steam_arm64.sh; banana-steam-nested.service's bind mount covers ROCKNIX's own view (EmulationStation
# when the overlay is off). Until 2026-11-30 only the bind mount existed, and Steam from the menu stopped sway.

STEAM_MAIN_SCRIPT=${0}
STEAM_FLAVOR=arm64
OUT=${BANANA_STEAM_OUTPUT:-DSI-2}

source /etc/profile
set_kill set "gamescope steam FEX"

# shellcheck source=/usr/bin/start_steam.sh
. /usr/bin/start_steam.sh

steam_read_sway_geometry() {
  # (no "focus output": moving the focus to the top panel as the menu hands it over logged DSI timeouts on the top
  # panel, 2026-11-30; the window is moved there once it is up instead: steam_window_to_output)
  eval "$(swaymsg -t get_outputs | jq -r --arg o "${OUT}" '
    .[] | select(.name == $o) |
    "W=\(.rect.width) H=\(.rect.height) TRANSFORM=0 REFRESH=\(.current_mode.refresh // 60000)"
  ')"
  REFRESH_HZ=$(((REFRESH + 500) / 1000))
}

# The Steam API links Valve's steam.sh makes (~/.steam/sdk32 and sdk64: the 32- and 64-bit x86 steamclient.so a native
# Linux game's SteamAPI_Init loads): ROCKNIX starts the client binary directly, so none were made and every such game
# quit at once ("SteamAPI_Init(): Sys_LoadModule failed to load: /storage/.steam/sdk32/steamclient.so ... Failed to
# initalize authentication interface", Half-Life on the Thor 2026-11-30). Made when missing; a real file or folder there
# is left alone. STEAM_ROOT_DIR: Steam's folder (the tests')
steam_sdk_links() {
  local root=${STEAM_ROOT_DIR:-/storage/.local/share/Steam} cfg="${HOME%/}/.steam" l
  mkdir -p "${cfg}"
  for l in sdk32:linux32 sdk64:linux64; do
    [ -d "${root}/${l#*:}" ] || continue
    [ -e "${cfg}/${l%%:*}" ] && ! [ -L "${cfg}/${l%%:*}" ] && continue
    ln -sfn "${root}/${l#*:}" "${cfg}/${l%%:*}"
  done
}

# The Thor button for Steam (steam-thorbtn.py: a tap its Quick Access menu, held its Steam menu, held 3 s Steam closes),
# started here so every way into Steam has it - the Steam tab's games and the Apps tile alike (it was the Apps tile's
# alone: from the Steam tab there was no way out of Steam but a restart). Once: a helper already running is kept.
steam_thorbtn_start() {
  local h=${BANANA_THORBTN:-/storage/.banana/steam-thorbtn.py}
  [ -f "${h}" ] || return 0
  systemctl -q is-active steam-thorbtn 2>/dev/null && return 0
  systemd-run --unit=steam-thorbtn --collect --no-block /usr/bin/python3 "${h}" >/dev/null 2>&1
}

# gamescope's window onto ${OUT} once it is up, when it opened on another output (new windows open on the focused one):
# looked for 30 s, moved once, by "move window to output" only. Found by gamescope's pid: its app_id isn't always set
# (null on the Thor 2026-11-30, the window titled after the game)
steam_window_to_output() {
  (
    local i=0 o="" p
    while [ "$i" -lt 60 ]; do
      sleep 0.5; i=$((i + 1))
      for p in $(pidof gamescope); do
        o=$(swaymsg -t get_tree -r 2>/dev/null | jq -r --argjson p "$p" '
          .. | objects | select(.type == "output") | .name as $o | .. | objects | select(.pid? == $p) | $o' | head -n 1)
        [ -n "$o" ] && break
      done
      [ -n "$o" ] || continue
      [ "$o" = "${OUT}" ] && break
      swaymsg "[pid=${p}] move window to output ${OUT}" >/dev/null 2>&1
      echo "start_steam: gamescope's window was on ${o}: moved to ${OUT}" >&2
      break
    done
  ) &
}

steam_launch_bigpicture() {
  local game_uri=""
  local gamescope_mode_file="/storage/.config/gamescope/modes.cfg"
  local steam_exit_code=0
  local gamescope_exit_code=0
  local steam_exit_code_file=""

  if [[ "$1" == *.desktop && -f "$1" && "$(basename "$1")" != "Steam.desktop" ]]; then
    local exec_line
    exec_line=$(grep -m1 '^Exec=' "$1" | cut -d'=' -f2-)
    game_uri="${exec_line#steam } -silent"
  fi

  mkdir -p "$(dirname "$gamescope_mode_file")"
  touch "$gamescope_mode_file"
  unset MESA_LOADER_DRIVER_OVERRIDE

  export STEAM_COMPAT_GRAPHICS_PROVIDER=/storage/.local/share/fex-emu/RootFS/ArchLinux/graphics_provider.json
  steam_exit_code_file=$(mktemp /tmp/steam-exit-code.XXXXXX)
  while true; do
    rm -f "${steam_exit_code_file}"
    steam_window_to_output
    # nested: sway's Wayland socket kept (WAYLAND_DISPLAY), full screen on the top output, the game at its size
    GAMESCOPE_MODE_SAVE_FILE="${gamescope_mode_file}" GAMESCOPE_FAKE_OUTPUT_MM=508x286 \
    LD_LIBRARY_PATH=/storage/.local/share/Steam/lib/aarch64-linux-gnu/ ${EMUPERF} \
    gamescope --backend wayland -f -W "$W" -H "$H" -w "$W" -h "$H" -r "$REFRESH_HZ" --xwayland-count 2 --mangoapp -e -- \
    /bin/bash -c '
      exit_file="$1"
      shift
      "$@"
      printf "%s\n" "$?" >"${exit_file}"
    ' _ "${steam_exit_code_file}" \
    /storage/.local/share/Steam/steamrtarm64/steam -deckard -steamos3 -gamepadui -noshaders ${game_uri:+"$game_uri"}
    gamescope_exit_code=$?
    if [ -f "${steam_exit_code_file}" ]; then
      steam_exit_code=$(cat "${steam_exit_code_file}")
    else
      steam_exit_code=${gamescope_exit_code}
    fi
    # (42: Steam restarting itself, an update)
    [ "${steam_exit_code}" = "42" ] || break
  done
  rm -f "${steam_exit_code_file}"
  # (sway and the menu were never stopped: nothing to start again)
  exit 0
}

steam_ensure_fex_config_template
steam_prepare_storage_and_vdf
steam_load_es_thunk_settings "$@"
steam_apply_lsfg_settings
steam_apply_fps_limit
steam_set_cpu_affinity
steam_debug_print

steam_arm64_binfmt_and_proton_prep
steam_read_sway_geometry
steam_setup_environment
steam_scope_reexec_if_needed "$@"
steam_sdk_links
steam_thorbtn_start
steam_launch_bigpicture "$@"
systemctl restart systemd-binfmt
