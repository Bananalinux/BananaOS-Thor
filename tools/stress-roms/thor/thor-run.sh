#!/bin/sh
# thor-run.sh <system> <rom> <seconds> <outdir> [mango]   (runs ON the AYN Thor, ROCKNIX + the BananaOS sideload)
# One stress-ROM run through the menu's real launcher: the ROM is copied into /storage/roms/<system> (the menu only
# starts games in its library), started by the launch file (/run/banana/launch, as A on it in the library), sampled
# with the stress-test-roms skill's collect.sh, screenshots of both panels halfway, quit with SIGTERM, and everything
# put back: the ROM, its saves/states, the per-game keys the launcher wrote into ROCKNIX's system.cfg (diffed), the
# optional MangoHud per-app config. EMU=<emulator>/<core> picks the emulator for this ROM only (a per-game key, as the
# game page sets it); KEEP=1 leaves the ROM in the library for the next run (cleanup.sh removes it). Refuses if a game runs or the top panel has DSI errors. Call it under
# `flock /run/thor-panels.lock`.
SYS=$1; SRC=$2; SEC=$3; O=$4; MANGO=${5:-}
B=$(basename "$SRC"); DST=/storage/roms/$SYS/$B; ST=/storage/stress
CFG=/storage/.config/system/configs/system.cfg
EMUS="retroarch retroarch32 drastic bananads melonDS ppsspp PPSSPPSDL duckstation-sa flycast mupen64plus dolphin-emu yabasanshiro azahar SkyEmu hatarisa scummvm gzdoom cemu pico8 pico8_64 fake08 xemu rpcs3 vita3k gopher64 ares daedalus nanoboyadvance mednafen"
DSIRE='frame done timeout|tx failed|failed wait_for_idle'
dsi() { dmesg | grep -cE "$DSIRE"; }
busy() { for p in $EMUS; do pidof "$p" >/dev/null 2>&1 && { echo "$p"; return 0; }; done
  ls -d /sys/fs/cgroup/games.slice/*.scope >/dev/null 2>&1 && { echo "games.slice scope"; return 0; }; return 1; }
saves() { { ls /storage/roms/$SYS/*.srm /storage/roms/$SYS/*.sav /storage/roms/$SYS/*.state* /storage/roms/$SYS/*.mcd /storage/roms/savestates/$SYS/* /storage/bananads/saves/* /storage/bananads/states/* /storage/.config/drastic/savestates/* 2>/dev/null | grep -vF "${B%.*}" | while read -r f; do md5sum "$f"; done; } | sort; }
mkdir -p "$O"
if b=$(busy); then echo "BUSY: $b"; exit 75; fi
d0=$(dsi); echo "dsi_before=$d0" > "$O/check.txt"
[ "$d0" = 0 ] || { echo "top panel has DSI errors ($d0): not running"; exit 76; }
saves > "$O/saves.before"; cp "$CFG" "$O/system.cfg.before"
if ! cmp -s "$SRC" "$DST"; then cp "$SRC" "$DST.new" && mv "$DST.new" "$DST" || exit 1; fi
if [ -n "${EMU:-}" ]; then /storage/.banana/bin/banana-ns /usr/libexec/banana/rocknix-options set "$SYS" "$B" emulator "$EMU" || echo "WARNING: emulator $EMU not set"; fi
grep -F "$SYS[\"$B\"]" "$CFG" > "$O/game-keys.txt"
# FPSOSD=1: RetroArch's own fps counter on the screen for this ROM (ROCKNIX's per-game showFPS key; the screenshots
# show it) - for the 32-bit RetroArch, which MangoHud can't hook
[ -n "${FPSOSD:-}" ] && echo "$SYS[\"$B\"].showFPS=1" >> "$CFG"
if [ -n "$MANGO" ]; then
  mkdir -p /storage/.config/MangoHud "$ST/mango"
  for e in $MANGO; do printf 'fps\nframetime\nfont_size=22\nposition=top-right\nautostart_log=2\nlog_interval=0\noutput_folder=%s/mango\n' "$ST" > /storage/.config/MangoHud/$e.conf; done
  sed -i "/^$SYS\[\"$B\"\]\.rocknix\.mangohud\.enabled=/d" "$CFG"; echo "$SYS[\"$B\"].rocknix.mangohud.enabled=1" >> "$CFG"
fi
# OVR="<core dir>|key = \"v\";key = \"v\"": a RetroArch content override for this ROM only
# (config/<core dir>/<rom name>.cfg), removed after the run - for A/B tests that change no setting of the owner's
OVRF=
if [ -n "${OVR:-}" ]; then
  OVRF="/storage/.config/retroarch/config/${OVR%%|*}/${B%.*}.cfg"
  [ -e "$OVRF" ] && { echo "override $OVRF exists: not touching it"; OVRF=; } || { mkdir -p "$(dirname "$OVRF")"; echo "${OVR#*|}" | tr ';' '\n' > "$OVRF"; cp "$OVRF" "$O/override.cfg"; echo "override: $OVRF" >> "$O/check.txt"; }
fi
: > /var/log/exec.log 2>/dev/null
T0=$(cut -d' ' -f1 /proc/uptime)
P=
if [ "${LAUNCH:-}" = auto ]; then
  # the menu's launch file once (10 s); when the ROM isn't in its library, run-rocknix directly (below)
  echo "$DST" > /run/banana/launch
  for i in $(seq 20); do for e in $EMUS; do P=$(pidof "$e" | cut -d' ' -f1); [ -n "$P" ] && break 2; done; sleep 0.5; done
  if [ -z "$P" ]; then rm -f /run/banana/launch; sleep 21; LAUNCH=direct; WAITS=60; T0=$(cut -d' ' -f1 /proc/uptime)
  else echo "launch: the menu's launch file" >> "$O/check.txt"; TRIES=0; fi
fi
if [ "${LAUNCH:-}" = direct ] && [ -z "$P" ]; then
  # (the menu's own launch needs the ROM in its library, and the Thor's tabs home never reads the card again until the
  # menu restarts: then the menu's launcher, run-rocknix with the system's run line, is started here as the menu would)
  ARGS=$(awk -v s="[$SYS]" '$0==s{f=1;next} /^\[/{f=0} f&&/^run =/{sub(/^run = [^ ]+ [^ ]+ %ROM% /,""); print; exit}' /run/banana/systems.conf)
  echo "direct: run-rocknix $SYS $DST $ARGS" >> "$O/check.txt"
  ( eval "set -- $ARGS"; exec /storage/.banana/bin/banana-ns /usr/libexec/banana/run-rocknix "$SYS" "$DST" "$@" ) > "$O/direct.log" 2>&1 9>&- &
  TRIES=1
fi
for t in $(seq ${TRIES:-6}); do
  [ "${LAUNCH:-}" = direct ] || echo "$DST" > /run/banana/launch
  for i in $(seq ${WAITS:-20}); do
    for e in $EMUS; do P=$(pidof "$e" | cut -d' ' -f1); [ -n "$P" ] && break 3; done; sleep 0.5; done
done
[ -n "$P" ] || { echo "game did not start"; rm -f /run/banana/launch; sleep 21; }
if [ -n "$P" ]; then
  T1=$(cut -d' ' -f1 /proc/uptime); echo "start_s=$(awk "BEGIN{print $T1-$T0}") pid=$P comm=$(cat /proc/$P/comm)" | tee -a "$O/check.txt"
  sleep 3
  H=$((SEC / 2))
  ( sleep $H; for o in DSI-2 DSI-1; do XDG_RUNTIME_DIR=/var/run/0-runtime-dir WAYLAND_DISPLAY=wayland-1 grim -o $o "$O/shot-$o.png" 2>/dev/null; done ) &
  sh $ST/collect.sh "$O" "$P" "$SEC" 100000
  wait
  # PEEK="<hex addr> <bytes>": the ROM's results block read through RetroArch's network commands before the quit
  if [ -n "${PEEK:-}" ]; then
    echo "$PEEK" | tr ',_' '\n ' | while read -r pk; do printf 'READ_CORE_MEMORY %s\n' "$pk" | nc -u -w 2 127.0.0.1 55355 >> "$O/peek.txt" 2>&1; echo >> "$O/peek.txt"; done
  fi
  kill -TERM "$P" 2>/dev/null
  for i in $(seq 40); do busy >/dev/null || break; sleep 0.5; done
  if b=$(busy); then echo "WARNING: still running after SIGTERM: $b"; for e in $EMUS; do q=$(pidof "$e"); [ -n "$q" ] && kill -9 $q; done; sleep 2; fi
fi
sleep 2
cp /var/log/exec.log "$O/exec.log" 2>/dev/null
[ "$SYS" = nds ] && for f in /storage/bananads/logs/bananads.log /storage/bananads/logs/session.log; do [ -f "$f" ] && cp "$f" "$O/"; done
for f in /storage/roms/$SYS/"${B%.*}".* ; do [ -f "$f" ] && [ "$f" != "$DST" ] && { cp "$f" "$O/"; rm -f "$f"; }; done
rm -f /storage/roms/savestates/$SYS/"${B%.*}".*; [ -n "${KEEP:-}" ] || rm -f "$DST"
[ -d "$ST/mango" ] && { mkdir -p "$O/mango"; mv "$ST"/mango/* "$O/mango/" 2>/dev/null; }
for e in $MANGO; do rm -f /storage/.config/MangoHud/$e.conf; done
[ -n "$OVRF" ] && rm -f "$OVRF"
# the per-game keys the run wrote (the launcher's cpugovernor/gpuperf, our mangohud) out again
sed -i "/^$SYS\[\"$(printf '%s' "$B" | sed 's/[][\.*^$/]/\\&/g')\"\]\./d" "$CFG"
diff "$O/system.cfg.before" "$CFG" > "$O/system.cfg.diff"; sort "$O/system.cfg.before" > "$O/a.s"; sort "$CFG" > "$O/b.s"; cmp -s "$O/a.s" "$O/b.s" && rm -f "$O/a.s" "$O/b.s" && echo "system.cfg: restored (same lines)" | tee -a "$O/check.txt" || echo "system.cfg: DIFFERS (see system.cfg.diff)" | tee -a "$O/check.txt"
saves > "$O/saves.after"
cmp -s "$O/saves.before" "$O/saves.after" && echo "owner saves: unchanged" | tee -a "$O/check.txt" || echo "owner saves: CHANGED" | tee -a "$O/check.txt"
echo "dsi_after=$(dsi)" | tee -a "$O/check.txt"
tail -3 /storage/.config/banana-data/banana/logs/banana-ui.log > "$O/menu-tail.txt" 2>/dev/null
grep -E "launch" /storage/.config/banana-data/banana/logs/banana-ui.log | tail -5 >> "$O/menu-tail.txt" 2>/dev/null
