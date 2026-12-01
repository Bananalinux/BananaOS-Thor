#!/bin/sh
# WoW Forever's launcher (usr/libexec/banana/run-wow) and pc-games' arm64 mode, against stand-ins: a fake aarch64 Wine
# tree laid out as GE-Proton's files/ (bin/wine, lib/wine/dxvk/aarch64-windows), a fake client folder with an empty
# _forever_/Wow-ARM64.exe, a made-up Config.wtf. No Blizzard file, no real Wine, no Box64.
#   - scan makes the WoW entry (arch = arm64, launcher = wow, mem = tight); run-pc hands it to run-wow;
#   - the arm64 mode runs the aarch64 tree's wine directly (Box64 never called), in prefix-arm64, with aarch64 DXVK in
#     system32, d3d11,dxgi=n,b, and its environment; the Wine path is a setting (the entry, BANANA_PC_ARM64_WINE,
#     /data/pc/arm64-wine, the patched tree in the runtime, GE-Proton's under Steam);
#   - Steam's gamescope running: refused;
#   - Config.wtf: the Thor's keys forced, every other line as it was (CRLF kept), none copied from elsewhere;
#   - the space guard: not started under the threshold, stopped cleanly (taskkill, then wineserver -k) when it falls
#     under it while playing;
#   - the saved sign-in through guide 02's wowf-login (a stand-in here: its CLI as docs/WOWF-LOGIN.md gives it): the
#     stale shadow cleared at every start, then with a saved sign-in a shadow _forever_ made, login.txt written (the
#     launcher's pid, stdin not a tty: no PIN wait) before the client starts through the shadow's link, "clear" at the
#     end; a PIN store without its PIN (exit 5) or nothing saved: the client started all the same; "long" on the
#     downloading hook; the companion hook (guide 01) told the shadow.
HERE=$(cd "$(dirname "$0")/.." && pwd)
B=$HERE/rootfs/usr/libexec/banana
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL run-wow: $*"; fail=1; }
[ -f "$B/run-wow" ] || { echo "FAIL run-wow: no usr/libexec/banana/run-wow"; exit 1; }

# ---- the stand-ins ----
GE=$T/steam/compatibilitytools.d/GE-Proton11-12-aarch64/files
mkdir -p "$GE/bin" "$GE/lib/wine/dxvk/aarch64-windows" "$T/lib" "$T/bin" "$T/proc" "$T/pc" "$T/mnt" "$T/data"
for d in d3d11 dxgi; do echo "arm64 $d" > "$GE/lib/wine/dxvk/aarch64-windows/$d.dll"; done
# (an older GE-Proton beside it, later by plain name order: 11-9 after 11-12; the newest by version must win)
OLDGE=$T/steam/compatibilitytools.d/GE-Proton11-9-aarch64/files; mkdir -p "$OLDGE/bin"
printf '#!/bin/sh\necho "OLD GE $*" >> "%s/log"\n' "$T" > "$OLDGE/bin/wine"; chmod +x "$OLDGE/bin/wine"
# wine: its words and environment written down; wineboot makes the prefix; the client waits until "taskkill" (or
# exits 3 at once with BANANA_T_QUICK); taskkill marks it stopped (not with BANANA_T_IGNORE_CLOSE: a client that doesn't
# close); a TERM straight to the client written down (the menu's Quit must not reach it: it wouldn't save)
cat > "$GE/bin/wine" <<EOF
#!/bin/sh
echo "wine \$0 \$* [WINEPREFIX=\$WINEPREFIX] [OV=\$WINEDLLOVERRIDES] [\$WINEESYNC \$WINEFSYNC \$TU_DEBUG \$MESA_VK_WSI_PRESENT_MODE] [ICD=\${VK_ICD_FILENAMES-}] [DISPLAY=\${DISPLAY-}]" >> "$T/log"
case "\$*" in
*wineboot*) mkdir -p "\$WINEPREFIX/drive_c/windows/system32" "\$WINEPREFIX/dosdevices"; : > "\$WINEPREFIX/system.reg" ;;
*taskkill*) [ -z "\$BANANA_T_IGNORE_CLOSE" ] && : > "$T/stopped" ;;
*Wow-ARM64.exe*) [ -n "\$BANANA_T_QUICK" ] && exit 3; trap 'echo "wine: client got TERM" >> "$T/log"; exit 143' TERM; i=0; while [ ! -e "$T/stopped" ] && [ \$i -lt 100 ]; do sleep 0.1; i=\$((i+1)); done; exit 0 ;;
esac
exit 0
EOF
# wineserver: -k ends everything (the client stand-in too)
printf '#!/bin/sh\necho "wineserver $0 $*" >> "%s/log"\n[ "$1" = -k ] && : > "%s/stopped"\nexit 0\n' "$T" "$T" > "$GE/bin/wineserver"
printf '#!/bin/sh\necho "BOX64 $*" >> "%s/log"\n' "$T" > "$T/box64"
printf '#!/bin/sh\necho "notify $*" >> "%s/log"\n' "$T" > "$T/lib/notify"
# pc-memory: only its "env" asked here (what the mode is)
printf '#!/bin/sh\necho "pc-memory $1 $2" >> "%s/log"\n[ "$1" = exec-ksm ] && { shift; exec "$@"; }\nexit 0\n' "$T" > "$T/lib/pc-memory"
# guide 02's wowf-login (its CLI and exit codes: 0 ok, 1 error, 3 nothing saved, 4 refused, 5 PIN needed): what it
# was asked written down; BANANA_T_WL the store's state, BANANA_T_WL_WRITE write's exit status
cat > "$T/lib/wowf-login" <<EOF
#!/bin/sh
echo "wl \$*" >> "$T/log"
case \$1 in
status) s=\${BANANA_T_WL:-none}; echo "\$s"; [ "\$s" = none ] && exit 3; exit 0 ;;
shadow) mkdir -p "\$3" && ln -sfn "\$2/Wow-ARM64.exe" "\$3/Wow-ARM64.exe" ;;
write)  [ -t 0 ] && echo "wl write: stdin a tty" >> "$T/log"
        IFS= read -r l && echo "wl write: got a stdin line" >> "$T/log"
        exit \${BANANA_T_WL_WRITE:-0} ;;
esac
exit 0
EOF
# guide 01's companion: its words and the shadow it is told of
printf '#!/bin/sh\necho "companion $* [$BANANA_WOW_SHADOW]" >> "%s/log"\ntrap "echo companion-stopped >> %s/log; exit 0" TERM\nwhile :; do sleep 0.1; done\n' "$T" "$T" > "$T/lib/wow-companion"
printf '#!/bin/sh\necho "swaymsg $*" >> "%s/log"\n' "$T" > "$T/bin/swaymsg"
chmod +x "$GE/bin/"* "$T/box64" "$T/lib/"* "$T/bin/swaymsg"
cp "$B/pc-games" "$T/lib/pc-games"; [ -f "$B/run-wow" ] && cp "$B/run-wow" "$T/lib/run-wow"; chmod +x "$T/lib/"*
printf 'MemTotal:       7680000 kB\n' > "$T/proc/meminfo"
# the free space run-wow is told (MB), one file a value
for v in 50000 5000 oops; do echo $v > "$T/free-$v"; done

ROMS=$T/roms
mkdir -p "$ROMS/World of Warcraft/_forever_/WTF" "$ROMS/World of Warcraft/_forever_/x64"
: > "$ROMS/World of Warcraft/_forever_/Wow-ARM64.exe"; head -c 9000 /dev/zero > "$ROMS/World of Warcraft/_forever_/x64/Wow.exe"
export BANANA_PC="$T/pc" BANANA_PC_MNT="$T/mnt" BANANA_PC_ROMS="$ROMS" BANANA_PC_NOMOUNT=1 BANANA_BOX64="$T/box64" \
    BANANA_DATA="$T/data" BANANA_PC_NOART=1 BANANA_PC_X11= BANANA_PROC="$T/proc" BANANA_PC_MEMORY="$T/lib/pc-memory" \
    BANANA_LIBEXEC="$T/lib" BANANA_RUN="$T/run" BANANA_HW_CONF=/nonexistent BANANA_STEAM_HOME="$T/steam" \
    BANANA_WOW_POLL=1 BANANA_WOW_STOP_WAIT=3 BANANA_WOW_SHADOW="$T/wsh/_forever_"
SH=$T/wsh/_forever_
P="$T/lib/pc-games"
W="$ROMS/World of Warcraft.pc"

# ---- scan: the WoW entry ----
sh "$P" scan
grep -qx 'exe = World of Warcraft/_forever_/Wow-ARM64.exe' "$W" 2>/dev/null && grep -qx 'arch = arm64' "$W" &&
    grep -qx 'launcher = wow' "$W" && grep -qx 'mem = tight' "$W" || bad "scan's WoW entry: $(tr '\n' '|' < "$W" 2>/dev/null)"
sh "$P" set "$W" arch arm64 || bad "arch isn't a setting"

# ---- the arm64 mode: GE-Proton's aarch64 tree found under Steam (the default), no Box64 ----
: > "$T/log"
BANANA_T_QUICK=1 sh "$P" run "$W" > "$T/out" 2>&1; rc=$?
[ $rc = 3 ] || bad "arm64 run: the client's exit status was $rc ($(cat "$T/out"))"
grep -q BOX64 "$T/log" && bad "arm64 run: Box64 was called: $(grep BOX64 "$T/log")"
grep -q "^wine $GE/bin/wine .*wineboot" "$T/log" || bad "arm64 run: the prefix not made with the aarch64 tree's wine: $(cat "$T/log")"
L=$(grep 'Wow-ARM64.exe' "$T/log" | head -n 1)
case $L in "wine $GE/bin/wine $ROMS/World of Warcraft/_forever_/Wow-ARM64.exe "*) ;; *) bad "arm64 run: not the GE tree's wine: $L" ;; esac
case $L in *"[WINEPREFIX=$T/mnt/prefix-arm64]"*) ;; *) bad "arm64 run: not prefix-arm64: $L" ;; esac
case $L in *"d3d11,dxgi=n,b"*) ;; *) bad "arm64 run: no d3d11,dxgi=n,b override: $L" ;; esac
case $L in *"[0 0 noconform mailbox]"*) ;; *) bad "arm64 run: the environment: $L" ;; esac
case $L in *"[ICD=]"*) ;; *) bad "arm64 run: VK_ICD_FILENAMES set without a setting: $L" ;; esac
[ "$(cat "$T/mnt/prefix-arm64/drive_c/windows/system32/d3d11.dll" 2>/dev/null)" = "arm64 d3d11" ] &&
    [ "$(cat "$T/mnt/prefix-arm64/drive_c/windows/system32/dxgi.dll" 2>/dev/null)" = "arm64 dxgi" ] || bad "aarch64 DXVK not in prefix-arm64's system32"
[ -e "$T/mnt/prefix" ] && bad "the arm64 run touched the x86-64 prefix"
grep -q 'winebus /v Enable SDL' "$T/log" || bad "arm64 prefix: the pads not turned to SDL"
grep -q "pc-memory env tight" "$T/log" || bad "arm64 run: the memory mode isn't tight: $(grep pc-memory "$T/log")"
# a newer Turnip for WoW alone (the entry's "icd")
printf '{}\n' > "$T/icd.json"; sh "$P" set "$W" icd "$T/icd.json"; : > "$T/log"
BANANA_T_QUICK=1 sh "$P" run "$W" >/dev/null 2>&1
grep 'Wow-ARM64.exe' "$T/log" | grep -q "\[ICD=$T/icd.json\]" || bad "the entry's icd not used: $(grep Wow "$T/log")"
sh "$P" set "$W" icd
# X11 through Xwayland, as the other PC games
python3 -c 'import socket,sys; socket.socket(socket.AF_UNIX).bind(sys.argv[1])' "$T/X0"
: > "$T/log"; BANANA_T_QUICK=1 BANANA_PC_X11="$T/X0" WAYLAND_DISPLAY=wayland-1 sh "$P" run "$W" >/dev/null 2>&1
grep 'Wow-ARM64.exe' "$T/log" | grep -q '\[DISPLAY=:0\]' || bad "arm64 run: not on X11: $(grep Wow "$T/log")"

# ---- the Wine path is a setting: the patched tree (guide 00) in the runtime wins over GE's; the file; the entry ----
# (#8's tree as its checklist installs it: tar -C <runtime> gives <runtime>/wine-wow/files; DXVK still GE's)
# bin/wine a link into lib/wine/aarch64-unix, as in #8's tree
PT=$T/mnt/wine-wow/files; mkdir -p "$PT/bin" "$PT/lib/wine/aarch64-unix"; cp "$GE/bin/wine" "$PT/lib/wine/aarch64-unix/wine"
ln -s ../lib/wine/aarch64-unix/wine "$PT/bin/wine"; cp "$GE/bin/wineserver" "$PT/bin/"
: > "$T/log"; BANANA_T_QUICK=1 sh "$P" run "$W" >/dev/null 2>&1
grep 'Wow-ARM64.exe' "$T/log" | grep -q "^wine $PT/bin/wine " || bad "the patched tree in the runtime not taken: $(grep Wow "$T/log")"
# (prefix-arm64 was made by GE's Wine: said, so the owner knows it is the one to reset if the client fails)
grep -q "prefix-arm64 was made by $GE.*$PT" "$T/data/logs/pc-games.log" || bad "a prefix made by another Wine not said: $(grep -i prefix "$T/data/logs/pc-games.log")"
# (its DXVK still GE's: the patched tree has none of its own)
[ "$(cat "$T/mnt/prefix-arm64/drive_c/windows/system32/d3d11.dll")" = "arm64 d3d11" ] || bad "no DXVK with the patched tree"
OT=$T/other; mkdir -p "$OT/bin" "$OT/lib/wine/dxvk/aarch64-windows"; cp "$GE/bin/wine" "$GE/bin/wineserver" "$OT/bin/"
echo "newer d3d11" > "$OT/lib/wine/dxvk/aarch64-windows/d3d11.dll"; echo "$OT" > "$T/pc/arm64-wine"
: > "$T/log"; BANANA_T_QUICK=1 sh "$P" run "$W" >/dev/null 2>&1
grep 'Wow-ARM64.exe' "$T/log" | grep -q "^wine $OT/bin/wine " || bad "/data/pc/arm64-wine not taken: $(grep Wow "$T/log")"
[ "$(cat "$T/mnt/prefix-arm64/drive_c/windows/system32/d3d11.dll")" = "newer d3d11" ] || bad "the tree's own DXVK not put in system32"
: > "$T/log"; BANANA_T_QUICK=1 BANANA_PC_ARM64_WINE="$GE" sh "$P" run "$W" >/dev/null 2>&1
grep 'Wow-ARM64.exe' "$T/log" | grep -q "^wine $GE/bin/wine " || bad "BANANA_PC_ARM64_WINE not taken"
sh "$P" set "$W" wine "$PT"; : > "$T/log"; BANANA_T_QUICK=1 BANANA_PC_ARM64_WINE="$GE" sh "$P" run "$W" >/dev/null 2>&1
grep 'Wow-ARM64.exe' "$T/log" | grep -q "^wine $PT/bin/wine " || bad "the entry's own wine not taken"
sh "$P" set "$W" wine; rm -f "$T/pc/arm64-wine"
# pc-games status names it (the owner's check: "with #8 installed, the wine-wow tree")
sh "$P" status | grep -qx "arm64 wine: $PT" || bad "status doesn't name the patched tree: $(sh "$P" status | grep arm64)"
# (without GE-Proton installed: the patched tree alone, DXVK named apart, and status saying which DXVK)
BANANA_STEAM_HOME="$T/none" BANANA_PC_ARM64_DXVK="$GE/lib/wine/dxvk/aarch64-windows" sh "$P" check "$W" || bad "check refused with the patched tree in place"
sh "$P" status | grep -q "^arm64 dxvk: $GE/lib/wine/dxvk/aarch64-windows$" || bad "status doesn't name the arm64 DXVK: $(sh "$P" status | grep arm64)"
BANANA_STEAM_HOME="$T/none" sh "$P" check "$W" | grep -q BANANA_PC_ARM64_DXVK || bad "no DXVK: the refusal doesn't say how to name one"
# a tree copied without its links (no usable bin/wine): said, not passed over in silence
rm "$PT/bin/wine"; sh "$P" status 2>&1 | grep -q "wine-wow/files has no bin/wine" || bad "a wine-wow tree without bin/wine not said"
rm -rf "$T/mnt/wine-wow"
# no aarch64 Wine at all: said, not Box64's Wine tried
: > "$T/log"; BANANA_T_QUICK=1 BANANA_STEAM_HOME="$T/none" sh "$P" run "$W" > "$T/out" 2>&1 && bad "ran with no aarch64 Wine"
grep -q 'aarch64 Wine' "$T/out" && grep -q 'wine-wow' "$T/out" || bad "no aarch64 Wine: the message (naming wine-wow): $(cat "$T/out")"
grep -q 'BOX64' "$T/log" && bad "no aarch64 Wine: Box64 tried"

# ---- Steam's gamescope running: refused ----
mkdir -p "$T/proc/4242"; echo gamescope-wl > "$T/proc/4242/comm"; : > "$T/log"
BANANA_T_QUICK=1 sh "$P" run "$W" > "$T/out" 2>&1 && bad "ran beside Steam's gamescope"
grep -q 'Wow-ARM64' "$T/log" && bad "the client started beside gamescope"
grep -qi 'steam' "$T/out" || bad "gamescope: no word of it: $(cat "$T/out")"
rm -rf "$T/proc/4242"

# ---- Config.wtf: the Thor's keys forced, the rest as it was ----
C="$ROMS/World of Warcraft/_forever_/WTF/Config.wtf"
CR=$(printf '\r')
printf 'SET locale "enUS"\r\nSET gxApi "D3D12"\r\nSET hdrEnabled "1"\r\nSET gxMaximize "0"\r\nSET gxWindowedResolution "3840x2160"\r\nSET portal "eu"\r\nset GXAPI "D3D12"\r\nSET worldBaseMip "0"\r\n' > "$C"
cp "$C" "$T/orig.wtf"
printf '#!/bin/sh\necho "pc-games $*" >> "%s/log"\nexit 0\n' "$T" > "$T/fakepc"; chmod +x "$T/fakepc"
: > "$T/log"; BANANA_PC_GAMES="$T/fakepc" BANANA_WOW_FREE_FILE="$T/free-50000" sh "$T/lib/run-wow" "$W" > "$T/out" 2>&1 || bad "run-wow failed: $(cat "$T/out")"
for kv in 'gxApi "D3D11"' 'gxMaximize "1"' 'gxWindowedResolution "1920x1080"' 'gxFullscreenResolution "1920x1080"' \
          'GamePadEnable "1"' 'InputDeviceInterfaceStyle "1"' 'worldBaseMip "2"' 'graphicsTextureResolution "0"' 'componentTextureLevel "1"'; do
    [ "$(grep -ci "^SET ${kv%% *} " "$C")" = 1 ] && grep -q "^SET $kv$CR\$" "$C" || bad "Config.wtf: $kv not forced once: $(tr '\r\n' '~|' < "$C")"
done
for l in 'SET locale "enUS"' 'SET hdrEnabled "1"' 'SET portal "eu"'; do grep -qx "$l$CR" "$C" || bad "Config.wtf: \"$l\" changed or lost"; done
# (nothing but the forced keys differs, in the original order)
[ "$(grep -viE '^set (gxApi|gxMaximize|gxWindowedResolution|gxFullscreenResolution|GamePadEnable|InputDeviceInterfaceStyle|worldBaseMip|graphicsTextureResolution|componentTextureLevel) ' "$C")" = \
  "$(grep -viE '^set (gxApi|gxMaximize|gxWindowedResolution|gxFullscreenResolution|GamePadEnable|InputDeviceInterfaceStyle|worldBaseMip|graphicsTextureResolution|componentTextureLevel) ' "$T/orig.wtf")" ] ||
    bad "Config.wtf: other lines changed"
grep -q "^pc-games run $W $ROMS/World of Warcraft/_forever_/Wow-ARM64.exe -d3d11$" "$T/log" || bad "run-wow: the client not started with -d3d11: $(cat "$T/log")"
# no Config.wtf yet: one with the forced keys alone
rm -rf "$ROMS/World of Warcraft/_forever_/WTF"
BANANA_PC_GAMES="$T/fakepc" BANANA_WOW_FREE_FILE="$T/free-50000" sh "$T/lib/run-wow" "$W" >/dev/null 2>&1
[ "$(grep -c . "$C" 2>/dev/null)" = 9 ] && grep -qx 'SET gxApi "D3D11"' "$C" || bad "a new Config.wtf: $(tr '\n' '|' < "$C" 2>/dev/null)"
# extra keys the owner adds (/data/pc/wow-cvars: a client knob for its background download, once one is known)
printf 'someKnob 0\n# a note\ntextLocale "enUS"\nspacedKey two words\n' > "$T/pc/wow-cvars"
BANANA_PC_GAMES="$T/fakepc" BANANA_WOW_FREE_FILE="$T/free-50000" sh "$T/lib/run-wow" "$W" >/dev/null 2>&1
grep -qx 'SET someKnob "0"' "$C" && grep -qx 'SET textLocale "enUS"' "$C" && grep -qx 'SET spacedKey "two words"' "$C" ||
    bad "wow-cvars' keys not forced as written: $(tr '\n' '|' < "$C")"
rm -f "$T/pc/wow-cvars"
# the window on the top output, full screen (sway's rule for its X11 class)
: > "$T/log"; PATH="$T/bin:$PATH" BANANA_TOP=DSI-2 BANANA_PC_GAMES="$T/fakepc" BANANA_WOW_FREE_FILE="$T/free-50000" sh "$T/lib/run-wow" "$W" >/dev/null 2>&1
grep -q '^swaymsg for_window \[class=.*[Ww]ow.*\] move window to output DSI-2, fullscreen enable' "$T/log" || bad "no sway rule for the client's window: $(grep swaymsg "$T/log")"
# (once per sway: again only for a sway that is a new one, another pid)
for s in 11 11 12; do PATH="$T/bin:$PATH" BANANA_SWAY_PID=$s BANANA_TOP=DSI-2 BANANA_PC_GAMES="$T/fakepc" BANANA_WOW_FREE_FILE="$T/free-50000" sh "$T/lib/run-wow" "$W" >/dev/null 2>&1; done
[ "$(grep -c '^swaymsg for_window' "$T/log")" = 3 ] || bad "the sway rule not once per sway: $(grep -c '^swaymsg for_window' "$T/log") times"
# a C: program isn't run-wow's: said so, not "isn't there"
printf 'exe = C:/Games/WoW/_forever_/Wow-ARM64.exe\narch = arm64\nlauncher = wow\n' > "$T/c.pc"; : > "$T/log"
BANANA_PC_GAMES="$T/fakepc" BANANA_WOW_FREE_FILE="$T/free-50000" sh "$T/lib/run-wow" "$T/c.pc" > "$T/out" 2>&1 && bad "a C: entry ran"
grep -q 'C:' "$T/log" && ! grep -q "isn't there" "$T/log" || bad "a C: entry: $(grep notify "$T/log")"

# ---- the space guard ----
# the free space unknown (df failing): not taken for "none left" - the game starts, no shell error
: > "$T/log"; BANANA_PC_GAMES="$T/fakepc" BANANA_WOW_FREE_FILE="$T/free-oops" sh "$T/lib/run-wow" "$W" > "$T/out" 2>&1 || bad "an unknown free space refused the start: $(cat "$T/out")"
grep -q '^pc-games run' "$T/log" || bad "an unknown free space: the client not started: $(cat "$T/out")"
: > "$T/log"; BANANA_PC_GAMES="$T/fakepc" BANANA_WOW_FREE_FILE="$T/free-5000" sh "$T/lib/run-wow" "$W" > "$T/out" 2>&1 && bad "started with 5 GB free"
grep -q '^pc-games run' "$T/log" && bad "the client started under the threshold"
grep -q '^notify ' "$T/log" || bad "under the threshold: no notice"
: > "$T/log"; BANANA_WOW_MIN_FREE_GB=4 BANANA_PC_GAMES="$T/fakepc" BANANA_WOW_FREE_FILE="$T/free-5000" sh "$T/lib/run-wow" "$W" >/dev/null 2>&1 || bad "the threshold isn't a setting"
# falling under it while playing: stopped through Wine (taskkill); the downloading hook (run/wow-long) on the way
echo 50000 > "$T/free"; rm -f "$T/stopped"; : > "$T/log"
( sleep 1; mkdir -p "$T/run"; : > "$T/run/wow-long"; sleep 2; echo 3000 > "$T/free" ) &
BANANA_T_WL=saved BANANA_WOW_FREE_FILE="$T/free" sh "$T/lib/run-wow" "$W" > "$T/out" 2>&1; rc=$?
wait
grep -q 'taskkill.*Wow-ARM64.exe' "$T/log" || bad "space guard: the client not asked to close: $(cat "$T/log")"
grep -q "^notify .*" "$T/log" || bad "space guard: no notice"
[ $rc != 0 ] || bad "space guard: run-wow said all was well"
[ "$(grep -c "^wl long $SH$" "$T/log")" = 1 ] || bad "the downloading hook: wowf-login long not called once: $(grep '^wl' "$T/log")"
[ -e "$T/run/wow-long" ] && bad "the downloading hook's marker left for the next run"
grep -q "^companion $ROMS/World of Warcraft/_forever_ \[$SH\]$" "$T/log" && grep -q '^companion-stopped' "$T/log" || bad "the companion hook: $(grep companion "$T/log")"

# ---- the menu's Quit: TERM to run-wow's group. The client (in a session of its own) not TERMed, asked to close
# (taskkill); one that doesn't close ended (stop --kill) after the grace ----
quit_run() {
    rm -f "$T/stopped"; : > "$T/log"; : > "$T/data/logs/pc-games.log"
    BANANA_T_WL=none BANANA_WOW_FREE_FILE="$T/free-50000" setsid sh "$T/lib/run-wow" "$W" > "$T/out" 2>&1 & q=$!
    sleep 2; kill -TERM -$q 2>/dev/null
    i=0; while kill -0 $q 2>/dev/null && [ $i -lt 150 ]; do sleep 0.1; i=$((i + 1)); done
    kill -0 $q 2>/dev/null && { bad "Quit: run-wow still running after 15 s"; kill -KILL -$q 2>/dev/null; }
    wait $q 2>/dev/null
}
quit_run
grep -q 'wine: client got TERM' "$T/log" && bad "Quit: the group's TERM reached the client (it wouldn't save)"
grep -q 'taskkill.*Wow-ARM64.exe' "$T/log" || bad "Quit: the client not asked to close: $(cat "$T/log")"
grep -q 'stop: ending Wine' "$T/data/logs/pc-games.log" && bad "Quit: Wine ended though the client closed"
BANANA_T_IGNORE_CLOSE=1 quit_run
grep -q 'stop: ending Wine' "$T/data/logs/pc-games.log" || bad "Quit: a client that doesn't close not ended: $(cat "$T/log")"
grep -q 'wine: client got TERM' "$T/log" && bad "Quit (not closing): the group's TERM reached the client"

# ---- a refused start (Steam running): a notice, and nothing done before it ----
mkdir -p "$T/proc/4242"; echo gamescope-wl > "$T/proc/4242/comm"; : > "$T/log"; cp "$C" "$T/before.wtf"
BANANA_T_WL=saved BANANA_WOW_FREE_FILE="$T/free-50000" sh "$T/lib/run-wow" "$W" > "$T/out" 2>&1 && bad "run-wow started beside gamescope"
grep -q '^notify .*[Ss]team' "$T/log" || bad "beside gamescope: no notice naming Steam: $(grep notify "$T/log")"
grep -q '^wl shadow\|^wl write\|^companion\|Wow-ARM64.exe -d3d11' "$T/log" && bad "beside gamescope: the sign-in, companion or client started: $(cat "$T/log")"
cmp -s "$C" "$T/before.wtf" || bad "beside gamescope: Config.wtf changed"
rm -rf "$T/proc/4242"

# ---- the saved sign-in (guide 02's wowf-login) ----
R="$ROMS/World of Warcraft/_forever_"
wl_run() { : > "$T/log"; BANANA_T_QUICK=1 BANANA_WOW_FREE_FILE="$T/free-50000" sh "$T/lib/run-wow" "$W" > "$T/out" 2>&1; }
line() { grep -n "$1" "$T/log" | head -n 1 | cut -d: -f1; }
# saved: the stale shadow cleared, the shadow made, login.txt written (the launcher's pid, no tty) before the client
# starts through the shadow's link (not the real folder), cleared at the end
BANANA_T_WL=saved wl_run; rc=$?
[ $rc = 3 ] || bad "sign-in: the client's exit status was $rc ($(cat "$T/out"))"
grep -q "^wl clear $SH$" "$T/log" && grep -q "^wl shadow $R $SH$" "$T/log" || bad "sign-in: no clear or shadow: $(grep '^wl' "$T/log")"
grep -q "^wl write $SH --pid [0-9][0-9]*$" "$T/log" || bad "sign-in: login.txt not written with the launcher's pid: $(grep '^wl' "$T/log")"
grep -q 'stdin a tty\|got a stdin line' "$T/log" && bad "sign-in: write's stdin wasn't empty (a PIN prompt would wait)"
grep 'Wow-ARM64.exe' "$T/log" | grep -q "^wine [^ ]* $SH/Wow-ARM64.exe -d3d11 " || bad "sign-in: not started through the shadow's link: $(grep Wow "$T/log")"
c1=$(line "^wl clear"); s1=$(line "^wl shadow"); w1=$(line "^wl write"); g1=$(line "Wow-ARM64.exe -d3d11")
[ -n "$g1" ] && [ "${c1:-99}" -lt "${s1:-0}" ] && [ "${s1:-99}" -lt "${w1:-0}" ] && [ "${w1:-99}" -lt "$g1" ] || bad "sign-in: not clear, shadow, write, then the client: $(cat "$T/log")"
[ "$(tail -n 4 "$T/log" | grep -c "^wl clear $SH$")" = 1 ] || bad "sign-in: not cleared at the game's end: $(tail -n 4 "$T/log")"
# nothing saved: no shadow, no write, the real folder; the stale shadow cleared all the same
BANANA_T_WL=none wl_run
grep -q "^wl clear $SH$" "$T/log" || bad "nothing saved: the stale shadow not cleared"
grep -q '^wl shadow\|^wl write' "$T/log" && bad "nothing saved: a shadow or write: $(grep '^wl' "$T/log")"
grep 'Wow-ARM64.exe' "$T/log" | grep -q "^wine [^ ]* $R/Wow-ARM64.exe -d3d11 " || bad "nothing saved: not the real folder: $(grep Wow "$T/log")"
# a PIN store with no PIN to give (exit 5): started without the sign-in, said in the log, no wait
BANANA_T_WL=saved-pin BANANA_T_WL_WRITE=5 wl_run; rc=$?
[ $rc = 3 ] && grep -q 'Wow-ARM64.exe -d3d11' "$T/log" || bad "PIN needed: the client not started ($rc)"
grep -qi 'pin' "$T/data/logs/run-wow.log" || bad "PIN needed: not in run-wow's log"
# refused (4) or an error: started all the same
BANANA_T_WL=saved BANANA_T_WL_WRITE=4 wl_run; rc=$?
[ $rc = 3 ] || bad "write refused: the client not started ($rc)"
# a shadow that can't be made: the real folder
printf '#!/bin/sh\necho "wl $*" >> "%s/log"\ncase $1 in status) echo saved ;; shadow) exit 1 ;; esac\nexit 0\n' "$T" > "$T/wl-bad"; chmod +x "$T/wl-bad"
BANANA_WOWF_LOGIN="$T/wl-bad" BANANA_T_WL=saved wl_run
grep -q '^wl write' "$T/log" && bad "no shadow, but login.txt written"
grep 'Wow-ARM64.exe' "$T/log" | grep -q "^wine [^ ]* $R/Wow-ARM64.exe -d3d11 " || bad "no shadow: not the real folder: $(grep Wow "$T/log")"
# no wowf-login installed: as before
BANANA_WOWF_LOGIN="$T/none" BANANA_T_WL=saved wl_run; rc=$?
[ $rc = 3 ] || bad "no wowf-login: the client not started ($rc)"

# ---- run-pc: the WoW entry goes through run-wow ----
mkdir -p "$T/lx"; printf '#!/bin/sh\necho "lx $(basename "$0") $*" >> "%s/log"\nexit 0\n' "$T" > "$T/lx/run-wow"
printf '#!/bin/sh\n[ "$1" = mem ] && exec sh "%s" "$@"\necho "lx $(basename "$0") $*" >> "%s/log"\nexit 0\n' "$B/pc-games" "$T" > "$T/lx/pc-games"; chmod +x "$T/lx/"*; printf 'HW_SERVICES=systemd\n' > "$T/hw.conf"
: > "$T/log"; PATH="$T/bin:$PATH" BANANA_LIBEXEC="$T/lx" BANANA_HW_CONF="$T/hw.conf" BANANA_NO_SCOPE=1 sh "$B/run-pc" "$W"
grep -q "^lx run-wow $W$" "$T/log" || bad "run-pc didn't hand WoW to run-wow: $(cat "$T/log")"
grep -q "^lx pc-games run" "$T/log" && bad "run-pc ran WoW as a plain PC game"
grep -q "^lx pc-games umount$" "$T/log" || bad "run-pc didn't let go after WoW"
# an arm64 entry with no "mem": run as tight (pc-games' default for it), so run-pc's memory mode merges (KSM) too
printf '#!/bin/sh\necho "lx pc-memory $*" >> "%s/log"\nexit 0\n' "$T" > "$T/lx/pc-memory"; chmod +x "$T/lx/pc-memory"
printf 'exe = A/a.exe\narch = arm64\n' > "$T/a64.pc"; : > "$T/log"
PATH="$T/bin:$PATH" BANANA_LIBEXEC="$T/lx" BANANA_HW_CONF="$T/hw.conf" BANANA_NO_SCOPE=1 sh "$B/run-pc" "$T/a64.pc"
grep -q "^lx pc-memory on a64 ksm$" "$T/log" || bad "run-pc: an arm64 entry's memory mode not tight: $(grep pc-memory "$T/log")"

sh -n "$B/run-wow" || bad "run-wow doesn't parse"
[ $fail = 0 ] && echo "run-wow: all passed"
exit $fail
