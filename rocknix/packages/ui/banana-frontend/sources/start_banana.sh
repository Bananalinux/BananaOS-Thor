#!/bin/bash
# SPDX-License-Identifier: MIT
# BananaOS's menu as ROCKNIX's frontend (bananasway.service, under sway as essway's EmulationStation is): ROCKNIX's
# systems (EmulationStation's es_systems.cfg) as the menu's shelves, its games through runemu.sh, both screens as
# windows on sway's two outputs. The menu's data (settings, play stats, favourites) in /storage/.config/banana-data.

# the same setup EmulationStation's start gets (sway's outputs, the device's quirks)
[ -x /usr/bin/es_settings ] && . /usr/bin/es_settings
# and what start_es.sh does after it: an output scale a game left (ROCKNIX's scanout scaling on SM8550) put back, unless
# a game is still running
type scanout_reset_stale >/dev/null 2>&1 && scanout_reset_stale

# /data (the package's link to /storage/.config/banana-data): the menu's and its apps' folders, ROCKNIX's roms and bios
D=/storage/.config/banana-data
mkdir -p "${D}/banana" "${D}/store" "${D}/apps" "${D}/home" /storage/roms/bios /storage/roms/screenshots
for l in roms:/storage/roms bios:/storage/roms/bios screenshots:/storage/roms/screenshots saves:/storage/roms/savestates; do
  [ -e "${D}/${l%%:*}" ] || ln -sfn "${l#*:}" "${D}/${l%%:*}"
done
DATA=/data/banana
RUN=/run/banana
export BANANA_DATA=$DATA BANANA_RUN=$RUN
mkdir -p "${DATA}/logs" "${RUN}"
# the handheld's board and hardware profile (/etc/banana/board and hw.conf link to /run/banana's): board thor on the
# AYN Thor, which gives the menu the Thor's defaults (the Thor OLED theme, its name, the setup's Controls, Home server
# and Steam slides) and hw-thor.conf's lines (the Thor button: HW_HOME, HW_HOME_KEY; the fan and lights; USB debugging)
BOARD=$(/usr/libexec/banana/rocknix-device 2>/dev/null)
# ROCKNIX's own bottom-screen app (lowerdeck, which vertical-check starts with a game on a two-screen handheld when
# rocknix.bottomscreen.type is "vc", its default) covered the menu's game panel there: off while the menu is the frontend
# (rocknix-frontend puts "vc" back for EmulationStation)
( . /etc/profile.d/001-functions 2>/dev/null
  [ "$(get_setting rocknix.bottomscreen.type 2>/dev/null)" = banana ] || set_setting rocknix.bottomscreen.type banana ) >/dev/null 2>&1
# the volume keys' and Settings' volume: the server's default sink (the volume script's PipeWire branch)
echo "pipewire @DEFAULT_AUDIO_SINK@" > "$RUN/mixer"
LOG=${DATA}/logs/banana-ui.log
[ -f "${LOG}" ] && mv -f "${LOG}" "${LOG}.1"

# BananaDS's settings (the AYN Thor: BananaDS in /storage/bananads, which it reads its bananads.conf from): the menu's
# BananaDS page and its game options write /data/bananads, the folder made BananaDS's own. What was written to the menu's
# separate folder before is merged in first (its keys win: the owner's choices there never reached BananaDS)
if [ -d /storage/bananads ] && [ ! -L "${D}/bananads" ]; then
  if [ -f "${D}/bananads/bananads.conf" ]; then
    touch /storage/bananads/bananads.conf
    while IFS= read -r line; do
      key=$(echo "${line%%=*}" | sed 's/[[:space:]]*$//'); [ -n "$key" ] || continue
      case "$key" in \#*) continue ;; esac
      grep -v "^[[:space:]]*${key}[[:space:]]*=" /storage/bananads/bananads.conf > /storage/bananads/bananads.conf.new
      echo "$line" >> /storage/bananads/bananads.conf.new
      mv -f /storage/bananads/bananads.conf.new /storage/bananads/bananads.conf
    done < "${D}/bananads/bananads.conf"
  fi
  rm -rf "${D}/bananads"
  ln -s /storage/bananads "${D}/bananads"
fi

# the menu's own app launchers (the Apps tab of the Thor's tabs home: Library::inApps "banana-apps"): ROCKNIX's Steam
# (Big Picture; its Install Steam tool in a terminal while it isn't installed)
mkdir -p "${D}/apps"
cat > "${D}/apps/Steam.sh.new" <<'EOF2'
#!/bin/bash
# Steam: ROCKNIX's Steam app (start_steam.sh, Big Picture), or its installer while Steam isn't there
. /etc/profile
# (outside the menu's namespace, as a unit of its own, in ROCKNIX's view: there banana-steam-nested.service has put
# start_steam_nested.sh over start_steam_arm64.sh, so gamescope runs nested in sway on the top screen and the menu stays
# up behind it; ROCKNIX's own script, without that unit, stops sway and starts essway again after)
if [ -x /storage/.local/share/Steam/steamrtarm64/steam ]; then
  # (the Thor button for Steam: a tap its Quick Access menu, held its Steam menu - InputPlumber doesn't forward it. The
  # sideload's copy first: systemd-run starts it outside banana-ns, where the sideload's /usr overlay isn't there)
  T=/storage/.banana/steam-thorbtn.py; [ -f "$T" ] || T=/usr/share/banana/rocknix/steam-thorbtn.py
  [ -f "$T" ] &&
    systemd-run --unit=steam-thorbtn --collect --no-block /usr/bin/python3 "$T" >/dev/null 2>&1
  # (--wait: the menu runs this as a game and waits for it - Steam is nested in sway now and the menu stays up behind
  # it, so a launch that returned at once had the menu take the top screen back over Steam)
  exec systemd-run --unit=steam-launch --collect --wait --quiet -E HOME=/storage /usr/bin/start_steam.sh
fi
exec /usr/bin/foot bash "/storage/.config/modules/Install Steam.sh"
EOF2
mv -f "${D}/apps/Steam.sh.new" "${D}/apps/Steam.sh"

# ROCKNIX's systems: the user's es_systems.cfg if there is one, else the image's
ES=/storage/.config/emulationstation/es_systems.cfg
[ -f "${ES}" ] || ES=/usr/config/emulationstation/es_systems.cfg
python3 /usr/share/banana/rocknix/es-systems-to-banana.py "${ES}" "${RUN}/systems.conf" 2>>"${LOG}"

# the two screens' backlights (which is the top: the DSI hosts' order, usr/libexec/banana/backlight), each at the
# level the menu keeps for it
set -- $(BANANA_TOP="${WLR_CON:-DSI-2}" /usr/libexec/banana/backlight names)
[ "$1" != - ] && export BANANA_BACKLIGHT_TOP="$1"
[ "$2" != - ] && export BANANA_BACKLIGHT_BOTTOM="$2"
/usr/libexec/banana/backlight restore 2>>"${LOG}"

# the stick lights and the GPU boost as Settings > Sleep & power > Fan, lights & speed keeps them (the fan's profile is
# ROCKNIX's own setting, which its fancontrol reads at boot)
conf() { sed -n "s/^[[:space:]]*$1[[:space:]]*=[[:space:]]*//p" "${DATA}/settings.conf" 2>/dev/null | tail -n 1; }
/usr/libexec/banana/handheld leds "$(conf leds || true)" >/dev/null 2>&1
[ "$(conf gpu_boost)" = on ] && /usr/libexec/banana/handheld gpu on >/dev/null 2>&1
# the charge limit Settings keeps, where the kernel has one (usr/libexec/banana/battery: nothing without the node)
/usr/libexec/banana/battery limit >/dev/null 2>&1
# Sleep & power's one row here: asleep this long, the handheld turns off (ROCKNIX's timed shutdown, 15 minutes as it
# ships: the menu's row starts there)
if [ -z "$(conf poweroff_after_sleep_minutes)" ]; then
  echo "poweroff_after_sleep_minutes = 15" >> "${DATA}/settings.conf"
else
  /usr/libexec/banana/handheld poweroff-after "$(conf poweroff_after_sleep_minutes)" >/dev/null 2>&1
fi
# Battery > Charge limit (the kernel's threshold may not outlive a reboot): put back when one was chosen
[ -n "$(conf charge_limit)" ] && /usr/libexec/banana/handheld charge-limit "$(conf charge_limit)" >/dev/null 2>&1
# the buttons and touch: the bottom touchscreen by its name (the Thor's device tree labels); the face buttons as
# Settings > System > Confirm button says (the right one, as on the RG DS, or the bottom one); while ROCKNIX's
# InputPlumber merges the pad and the AYN key into its virtual pad, the menu reads that one only
export BANANA_TOUCH=bottom_touchscreen
# (on the Thor, ROCKNIX's sway maps each touchscreen to its output, both turned 90: wlroots turns their touches with
# them, and the menu, reading the same evdev numbers, turns them the same way - kms_sdl.cpp)
[ "${BOARD}" = thor ] && export BANANA_TOUCH_OUTPUT_TURN=1
[ "$(conf confirm_button)" = bottom ] && export BANANA_CONFIRM=south
# Settings > System > Controls' face buttons (A/B and X/Y swapped by an InputPlumber profile: handheld face-buttons)
# put back at every start, InputPlumber forgetting a loaded profile when it restarts; at boot its composite device can
# come after the menu's start, so it is tried for 20 s in the background
if [ "$(conf face_buttons)" = swapped ]; then
  ( i=0
    until /usr/libexec/banana/handheld face-buttons swapped >/dev/null 2>&1 || [ $i -ge 20 ]; do sleep 1; i=$((i + 1)); done ) &
fi
# (not gpio-keys-ayn: on the AYN Thor, ROCKNIX 20261113, InputPlumber doesn't pass the AYN key on - its keyboard and
# virtual pad stay silent - so the Thor button, KEY_F24 there, is read from its own device)
systemctl is-active -q inputplumber 2>/dev/null && export BANANA_INPUT_IGNORE="rsinput-gamepad"
# Settings' rows for a frontend whose games run through run-rocknix
export BANANA_ROCKNIX=1

# Banana's emulators' and apps' windows full screen, each on its screen (their bottom windows' titles end in "Bottom":
# ROCKNIX's own rule moves those to the second output)
# no pointer, ever: ROCKNIX's sway hides it only after 1 s still (seat * hide_cursor 1000), and between a game's window
# closing and the menu's coming back sway drew its arrow on the empty output. A theme whose every cursor is a
# transparent pixel (sway, outside the menu's root, finds it in its HOME's .icons: /storage/.icons)
if [ -d /usr/share/banana/cursors/banana-none ]; then
  mkdir -p /storage/.icons
  cmp -s /usr/share/banana/cursors/banana-none/cursors/default /storage/.icons/banana-none/cursors/default 2>/dev/null ||
    { rm -rf /storage/.icons/banana-none; cp -a /usr/share/banana/cursors/banana-none /storage/.icons/; }
  swaymsg "seat * xcursor_theme banana-none 24" >/dev/null 2>&1
fi
swaymsg 'for_window [title="^(BananaDS|BananaFront|Activity|Store|Döda Kvarter)( Bottom)?$"] fullscreen enable' >/dev/null 2>&1
# a RetroArch game on the top screen, while the menu keeps the bottom one for its game panel
swaymsg "for_window [app_id=\"(?i)retroarch\"] move window to output ${WLR_CON:-DSI-2}" >/dev/null 2>&1
# Steam's gamescope, nested in sway (start_steam_nested.sh over ROCKNIX's start_steam_arm64.sh: sway isn't stopped for
# Steam any more), full screen on the top screen
swaymsg "for_window [app_id=\"^gamescope\$\"] move window to output ${WLR_CON:-DSI-2}, fullscreen enable" >/dev/null 2>&1

# PC games (pc-games, steam, run-pc): their entries and folders in roms/windows (ROCKNIX's roms/pc is DOS's), Wine's
# runtime and prefix in /data/pc on /storage's ext4 (pc-games' folder mode: no image to mount)
export BANANA_PC_ROMS=/storage/roms/windows
mkdir -p /storage/roms/windows "${D}/pc"
# a PC game's window (Wine names it after its program) and the terminal the PC games' setup and Steam downloads show
# in (run-pc), full screen on the top screen
swaymsg "for_window [app_id=\"(?i)(.*\\.exe|foot)\$\"] move window to output ${WLR_CON:-DSI-2}, fullscreen enable" >/dev/null 2>&1

# the second output: ROCKNIX's sway config for the AYN Thor starts it powered off and its touchscreen ignored, for
# EmulationStation's bottom app to wake (a window titled "...Bottom..."); the menu is on it from the start
SECOND=${SDL_VIDEO_DISPLAY_PRIORITY#*,}
[ "${SECOND}" = "${SDL_VIDEO_DISPLAY_PRIORITY}" ] && SECOND=
[ -n "${SECOND}" ] || SECOND=$(swaymsg -t get_outputs 2>/dev/null | jq -r ".[] | select(.name != \"${WLR_CON:-DSI-2}\") | .name" 2>/dev/null | head -n 1)
if [ -n "${SECOND}" ]; then
  # ...and, just after sway's start, rotates it in the background: an exec in that config turns it on, sets transform
  # 90 and powers it off again (a second apart). The menu waits for that to finish, so its bottom window isn't opened on
  # the output before it is turned upright, nor the output powered off under it
  SWAYCFG=${BANANA_SWAY_CONFIG:-/storage/.config/sway/config}
  if grep -qF "swaymsg output ${SECOND} transform 90; sleep 1; swaymsg output ${SECOND} power off" "${SWAYCFG}" 2>/dev/null; then
    i=0
    while [ $i -lt 40 ] && [ "$(swaymsg -t get_outputs 2>/dev/null | jq -r ".[] | select(.name == \"${SECOND}\") | .transform" 2>/dev/null)" != 90 ]; do
      sleep 0.25; i=$((i + 1))
    done
    sleep 1.5
  fi
  swaymsg "output ${SECOND} power on" >/dev/null 2>&1
  # (at boot the menu and sway start together, and the transform can read 90 before that exec's last step: its
  # "power off" then came after ours and left the bottom panel dark. For the first 10 s, a panel turned off goes on again)
  ( i=0
    while [ $i -lt 20 ]; do
      sleep 0.5; i=$((i + 1))
      [ "$(swaymsg -t get_outputs 2>/dev/null | jq -r ".[] | select(.name == \"${SECOND}\") | .power" 2>/dev/null)" = false ] &&
        swaymsg "output ${SECOND} power on" >/dev/null 2>&1
    done ) &
  swaymsg 'input "0:0:bottom_touchscreen" events enabled' >/dev/null 2>&1
  export BANANA_BOTTOM_OUTPUT="${SECOND}"
fi

# Hooks for the Thor button over a game (banana-ui): hw.conf's HW_HOME=yes and HW_HOME_KEY (the AYN Thor's lines,
# hw-thor.conf) turn it on and name the keys; BANANA_HOME_KEY=1 here would force it on for another board. A game's
# processes are not under this unit: runemu.sh moves each into a scope of ROCKNIX's games.slice (hw.conf's
# HW_GAME_CGROUP); BANANA_GAME_CG would name the group the menu freezes. BANANA_BOTTOM_OUTPUT names the second output.
# (${BOARD}: thor or rocknix)
# banana-ui talks to sway through its IPC socket (the menu raised and fullscreen over a game, the game's views and
# focus put back after)
[ -n "$SWAYSOCK" ] || export SWAYSOCK=$(ls /run/user/*/sway-ipc.*.sock /run/sway-ipc.*.sock 2>/dev/null | head -n 1)

# both screens as windows (src/kms_sdl.cpp): the top one on sway's main output (WLR_CON, the 095-sway profile's),
# the other on the second
export BANANA_DISPLAY=sdl SDL_VIDEODRIVER=wayland
export BANANA_TOP="${WLR_CON:-DSI-2}"
# Settings > Display & sound > Top screen refresh (60 or 120 Hz; sway starts the panel in its own mode), for the menu:
# a game is paced by its own emulator
[ -n "$(conf top_refresh)" ] && /usr/libexec/banana/handheld refresh "$(conf top_refresh)" >/dev/null 2>&1

# the volume and brightness keys' level card (ROCKNIX's input_sense changes them; no bananad to say so): osd-watch
# follows both and tells the menu, this process after the exec below; it ends with it
/usr/libexec/banana/osd-watch $$ </dev/null >/dev/null 2>&1 &

exec /usr/bin/banana-ui --systems "${RUN}/systems.conf" --roms /data/roms --data "${DATA}" >>"${LOG}" 2>&1
