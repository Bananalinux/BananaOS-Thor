#!/bin/sh
# BananaOS's system scripts in services mode (hw.conf's HW_SERVICES=systemd: ROCKNIX, where the menu is the frontend),
# against stand-ins for systemctl, bluetoothctl, nmcli and rocknix-update on PATH: what each asks of the system's
# services and settings for the menu's own commands. No ROCKNIX needed.
HERE=$(cd "$(dirname "$0")/.." && pwd)
L=$HERE/../system/rootfs/usr/libexec/banana
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/bin" "$T/run" "$T/data" "$T/home"
cp "$HERE/tests/fake/nmcli" "$T/bin/nmcli"
printf '#!/bin/sh\necho "systemctl $*" >> "$T/log"\ncase "$1" in is-active) [ -f "$T/bt-on" ] ;; start) case "$*" in *bluetooth*) touch "$T/bt-on" ;; esac ;; stop) case "$*" in *bluetooth*) rm -f "$T/bt-on" ;; esac ;; esac\n' > "$T/bin/systemctl"
printf '#!/bin/sh\necho "bluetoothctl $*" >> "$T/log"\ncase "$*" in *show*) echo "Powered: yes" ;; esac\n' > "$T/bin/bluetoothctl"
printf '#!/bin/sh\ncase $1 in check) echo 20261201 ;; update) echo "rocknix-update update" >> "$T/log" ;; esac\n' > "$T/bin/rocknix-update"
printf '#!/bin/sh\nexit 0\n' > "$T/bin/timeout"
sed -i "s|\\\$T|$T|g" "$T/bin/systemctl" "$T/bin/bluetoothctl" "$T/bin/rocknix-update"
chmod +x "$T/bin/"*
printf 'HW_SERVICES=systemd\nHW_SOUND=pipewire\n' > "$T/hw.conf"
printf 'network={\n\tssid="Banana Home"\n\tpsk="password1"\n}\n' > "$T/data/wifi.conf"
export PATH="$T/bin:$PATH" BANANA_HW_CONF="$T/hw.conf" BANANA_LIBEXEC="$L" BANANA_DATA="$T/data" BANANA_RUN="$T/run" \
    ROCKNIX_SETTINGS="$T/system.cfg" BANANA_BOARD=thor FAKE_NM_LOG="$T/log" FAKE_NM_UP="$T/nm-up" HOME="$T/home" \
    ROCKNIX_SERVICES="$T/services" BANANA_SMB_CONF="$T/smb.conf" BANANA_SMB_CACHE="$T/samba"
fail=0
ok() { grep -q -- "$2" "$T/$1" || { echo "FAIL rocknix services: no '$2' in $1"; fail=1; }; }

# Wi-Fi through NetworkManager, ROCKNIX's settings kept the same
sh "$L/wifi" scan > "$T/scan"; ok scan "Banana Home"; ok scan "$(printf '\t2437\t-62\t')"
sh "$L/wifi" up; ok log "device wifi connect Banana Home password password1"; ok system.cfg "wifi.ssid=Banana Home"
sh "$L/wifi" status > "$T/status"; ok status "wpa_state=COMPLETED"
# Bluetooth: ROCKNIX's units and setting
sh "$L/bluetooth" up >/dev/null 2>&1; ok log "systemctl start bluetooth bluetooth-agent"
[ "$(sh "$L/bluetooth" status)" = on ] || { echo "FAIL rocknix services: bluetooth status isn't on"; fail=1; }
sh "$L/bluetooth" down; ok log "systemctl stop bluetooth-agent bluetooth"
# SSH and sharing: its sshd and Samba, the card's keys as root's
sh "$L/ssh" up; ok log "systemctl start sshd"; [ -f "$T/home/.ssh/authorized_keys" ] || { echo "FAIL rocknix services: no authorized_keys"; fail=1; }
# NET-03: ROCKNIX's sshd units start only with /storage/.cache/services/sshd.conf: on at once, not at the next restart
[ -f "$T/services/sshd.conf" ] || { echo "FAIL rocknix services: NET-03: ssh up made no sshd.conf (sshd starts only after a restart)"; fail=1; }
sh "$L/ssh" down; ok log "systemctl stop sshd"
[ -e "$T/services/sshd.conf" ] && { echo "FAIL rocknix services: NET-03: ssh down left sshd.conf (sshd back at the next boot)"; fail=1; }
sh "$L/share" up; ok log "systemctl restart nmbd smbd"
# updates: ROCKNIX's updater behind the menu's check / download / apply
sh "$L/update" check > "$T/check"; ok check "state=newer"; ok check "latest=20261201"
sh "$L/update" download; ok log "rocknix-update update"; ok run/update-status "ready rocknix-20261201"
# the second card: none to manage
sh "$L/sd2" scan; [ ! -e "$T/run/sd2/slot" ] || { echo "FAIL rocknix services: sd2 offers a slot"; fail=1; }
# a game through run-rocknix: runemu.sh with the menu's mode as ROCKNIX's per-game settings, the bottom screen dark for
# a one-screen system and lit again, left alone for the DS
printf '#!/bin/sh\necho "runemu $*" >> "%s/log"\n' "$T" > "$T/bin/runemu.sh"; chmod +x "$T/bin/runemu.sh"
printf '#!/bin/sh\necho "backlight $*" >> "%s/log"\n' "$T" > "$T/backlight"; chmod +x "$T/backlight"
# (ROCKNIX's settings written through rocknix-options, beside run-rocknix)
cp "$L/rocknix-options" "$T/rocknix-options"; export ROCKNIX_LOCK="$T/lock"
echo "performance performance" > "$T/run/perf"
env BANANA_LIBEXEC="$T" BANANA_RUNEMU="$T/bin/runemu.sh" sh "$L/run-rocknix" psp "/roms/psp/Some Game.iso" --core=ppsspp --emulator=ppsspp-sa
ok log 'runemu /roms/psp/Some Game.iso -Ppsp --core=ppsspp --emulator=ppsspp-sa'
ok system.cfg 'psp\["Some Game.iso"\].cpugovernor=performance'
ok log "backlight off 1"; ok log "backlight on 1"
: > "$T/log"
env BANANA_LIBEXEC="$T" BANANA_RUNEMU="$T/bin/runemu.sh" sh "$L/run-rocknix" nds "/roms/nds/a.nds"
grep -q "backlight" "$T/log" && { echo "FAIL rocknix services: the DS's bottom screen was darkened"; fail=1; }
# the DS: Settings > Nintendo DS > Emulator over es_systems.cfg's default (standalone melonDS); never melonDS, which
# wedges the Thor's top panel: melonds (a card from before) or no choice is DraStic, and BananaDS where its start
# script isn't installed is DraStic too (/usr/bin/start_bananads.sh: not on this PC)
for v in melonds "" bananads superdrastic; do
    : > "$T/log"; printf 'nds_emulator = %s\n' "$v" > "$T/data/settings.conf"
    env BANANA_LIBEXEC="$T" BANANA_RUNEMU="$T/bin/runemu.sh" sh "$L/run-rocknix" nds "/roms/nds/a.nds" --core=melonds-sa --emulator=melonds --controllers=""
    ok log 'runemu /roms/nds/a.nds -Pnds --core=drastic-sa --emulator=drastic'
done
rm -f "$T/data/settings.conf"
# a Ports script that uses both screens (PokeDaisy's launcher: POCKET_SCREENS) keeps the bottom one lit; another doesn't
: > "$T/log"; mkdir -p "$T/ports"
printf '#!/bin/bash
export POCKET_SCREENS=${POCKET_SCREENS:-two}
' > "$T/ports/PokeDaisy.sh"
printf '#!/bin/bash
echo hello
' > "$T/ports/Other.sh"
env BANANA_LIBEXEC="$T" BANANA_RUNEMU="$T/bin/runemu.sh" sh "$L/run-rocknix" ports "$T/ports/PokeDaisy.sh"
grep -q "backlight" "$T/log" && { echo "FAIL rocknix services: PokeDaisy's bottom screen was darkened"; fail=1; }
env BANANA_LIBEXEC="$T" BANANA_RUNEMU="$T/bin/runemu.sh" sh "$L/run-rocknix" ports "$T/ports/Other.sh"
grep -q "backlight off 1" "$T/log" || { echo "FAIL rocknix services: a one-screen port's bottom screen wasn't darkened"; fail=1; }
# the top screen's refresh Settings keeps, put back after a game (ROCKNIX's runemu.sh puts system.display_mode or the
# panel's preferred mode back after a game with a display mode of its own); nothing when none was chosen
printf '#!/bin/sh\necho "handheld $*" >> "%s/log"\n' "$T" > "$T/handheld"; chmod +x "$T/handheld"
: > "$T/log"; printf 'top_refresh = 60\n' > "$T/data/settings.conf"
env BANANA_LIBEXEC="$T" BANANA_RUNEMU="$T/bin/runemu.sh" sh "$L/run-rocknix" gba "/roms/gba/a.gba"
grep -qx "handheld refresh 60" "$T/log" || { echo "FAIL rocknix services: the refresh wasn't put back after the game: $(tr '\n' '|' < "$T/log")"; fail=1; }
[ "$(grep -n 'handheld refresh' "$T/log" | cut -d: -f1)" -gt "$(grep -n '^runemu' "$T/log" | cut -d: -f1)" ] 2>/dev/null ||
    { echo "FAIL rocknix services: the refresh was set before the game, not after"; fail=1; }
: > "$T/log"; rm -f "$T/data/settings.conf"
env BANANA_LIBEXEC="$T" BANANA_RUNEMU="$T/bin/runemu.sh" sh "$L/run-rocknix" gba "/roms/gba/a.gba"
grep -q "handheld refresh" "$T/log" && { echo "FAIL rocknix services: a refresh set with none chosen"; fail=1; }
# AUX-01: pairing on ROCKNIX: the key ROCKNIX's bluetoothd keeps (/var/lib/bluetooth, BANANA_BT_KEYS here) counts, not
# BananaOS's own /run store (never made here: every pair said "Couldn't pair"); headphones' helper given that store and
# the adapter
B=$T/bt; mkdir -p "$B/bin" "$B/keys/00:11:22:33:44:55"; touch "$T/bt-on"
printf '#!/bin/sh\nshift; exec "$@"\n' > "$B/bin/timeout"
cat > "$B/bin/bluetoothctl" <<BT
#!/bin/sh
[ "\$1" = --timeout ] && shift 2
case \$1 in
show) echo "Controller 00:11:22:33:44:55 (public)"; echo "Powered: yes" ;;
info) echo "Name: Thing"; cat "$B/icon" ;;
pair) echo "Pairing successful"; mkdir -p "$B/keys/00:11:22:33:44:55/\$2"; printf '[LinkKey]\nKey=00\n' > "$B/keys/00:11:22:33:44:55/\$2/info" ;;
connect) echo "Connection successful" ;;
esac
BT
mkdir -p "$B/lib"; printf '#!/bin/sh\necho "bt-pair-bredr $*" >> "%s/log"\nmkdir -p "$3/$4/$1"; printf "[LinkKey]\\n" > "$3/$4/$1/info"; echo OK\n' "$B" > "$B/lib/bt-pair-bredr"
chmod +x "$B/bin/"* "$B/lib/"*
bt() { env PATH="$B/bin:$PATH" BANANA_BT_KEYS="$B/keys" BANANA_LIBEXEC="$B/lib" sh "$L/bluetooth" "$@"; }
echo "Icon: input-gaming" > "$B/icon"
o=$(bt pair AA:BB:CC:DD:EE:01 2>&1) || { echo "FAIL rocknix services: AUX-01: a controller's pairing failed: $o"; fail=1; }
echo "Icon: audio-headphones" > "$B/icon"
o=$(bt pair AA:BB:CC:DD:EE:02 2>&1) || { echo "FAIL rocknix services: AUX-01: a headphones' pairing failed: $o"; fail=1; }
grep -q "^bt-pair-bredr AA:BB:CC:DD:EE:02 25 $B/keys 00:11:22:33:44:55$" "$B/log" 2>/dev/null ||
    { echo "FAIL rocknix services: AUX-01: bt-pair-bredr wasn't given ROCKNIX's key store and the adapter: $(cat "$B/log" 2>/dev/null)"; fail=1; }
# (ROCKNIX's image and the sideload ship the helper)
for f in "$HERE/../tools/rocknix-banana.sh" "$HERE/../tools/rocknix-sideload.sh"; do
    grep -q ' bt-pair-bredr ' "$f" || { echo "FAIL rocknix services: AUX-01: ${f##*/} doesn't ship bt-pair-bredr"; fail=1; }
done
[ $fail = 0 ] && echo "rocknix services: all passed"
exit $fail
