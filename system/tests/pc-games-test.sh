#!/bin/sh
# usr/libexec/banana/pc-games against stand-ins (no Wine, no Box64, no ext4 image): setup fetches the three archives,
# checks their checksums and unpacks them, makes the prefix and puts DXVK's DLLs in it; a wrong checksum is refused;
# scan writes a .pc for a game's folder with its main .exe (not its installer); run starts that .exe through box64 and
# wine with the game's arguments and environment, and passes its exit status on.
HERE=$(cd "$(dirname "$0")/.." && pwd)
P=$HERE/rootfs/usr/libexec/banana/pc-games
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL pc-games: $*"; fail=1; }
command -v zstd >/dev/null || { echo "pc-games test skipped (no zstd)"; exit 0; }
# the stand-in archives, in the releases' own layouts
mkdir -p "$T/src/wine-11.0-amd64-wow64/bin" "$T/src/dxvk-3.1.1/x64" "$T/src/dxvk-3.1.1/x32" "$T/src/vkd3d-proton-3.0.1/x64" "$T/src/vkd3d-proton-3.0.1/x86"
printf '#!/bin/sh\n' > "$T/src/wine-11.0-amd64-wow64/bin/wine"; cp "$T/src/wine-11.0-amd64-wow64/bin/wine" "$T/src/wine-11.0-amd64-wow64/bin/wineserver"
chmod +x "$T/src/wine-11.0-amd64-wow64/bin/"*
for d in d3d8 d3d9 d3d10core d3d11 dxgi; do echo $d > "$T/src/dxvk-3.1.1/x64/$d.dll"; echo $d > "$T/src/dxvk-3.1.1/x32/$d.dll"; done
for d in d3d12 d3d12core; do echo $d > "$T/src/vkd3d-proton-3.0.1/x64/$d.dll"; echo $d > "$T/src/vkd3d-proton-3.0.1/x86/$d.dll"; done
(cd "$T/src" && tar -cf - wine-11.0-amd64-wow64 | xz > "$T/wine.tar.xz" && tar -czf "$T/dxvk.tar.gz" dxvk-3.1.1 && tar -cf - vkd3d-proton-3.0.1 | zstd -q > "$T/vkd3d.tar.zst")
sum() { sha256sum "$1" | cut -d' ' -f1; }
# the downloader: the archive its URL names
printf '#!/bin/sh\ncase $1 in *wine-*) cp "%s/wine.tar.xz" "$2" ;; *dxvk-*) cp "%s/dxvk.tar.gz" "$2" ;; *vkd3d-*) cp "%s/vkd3d.tar.zst" "$2" ;; *) exit 1 ;; esac\n' "$T" "$T" "$T" > "$T/fetch"
# box64: what it was asked to run, written down; "wine wineboot" makes the prefix; a game's exit status is 5
cat > "$T/box64" <<BOX
#!/bin/sh
echo "box64 \$* [\$DXVK_HUD] [\$WINEDLLOVERRIDES]" >> "$T/log"
case "\$*" in *wineboot*) mkdir -p "\$WINEPREFIX/drive_c/windows/system32" "\$WINEPREFIX/drive_c/windows/syswow64" "\$WINEPREFIX/dosdevices"; : > "\$WINEPREFIX/system.reg" ;; *game.exe*) exit 5 ;; esac
exit 0
BOX
chmod +x "$T/fetch" "$T/box64"
export BANANA_PC="$T/pc" BANANA_PC_MNT="$T/mnt" BANANA_PC_ROMS="$T/roms" BANANA_PC_NOMOUNT=1 BANANA_PC_FETCH="$T/fetch" \
    BANANA_BOX64="$T/box64" BANANA_DATA="$T/data" BANANA_PC_NOART=1 BANANA_PC_X11=
[ "$(sh "$P" status | head -n 1)" = "not set up" ] || bad "status before setup"
# a wrong checksum: nothing unpacked
BANANA_PC_SUMS="0000 $(sum "$T/dxvk.tar.gz") $(sum "$T/vkd3d.tar.zst")" sh "$P" setup >/dev/null 2>&1 && bad "a wrong checksum was taken"
[ -e "$T/mnt/wine-11.0" ] && bad "Wine unpacked from a wrong download"
export BANANA_PC_SUMS="$(sum "$T/wine.tar.xz") $(sum "$T/dxvk.tar.gz") $(sum "$T/vkd3d.tar.zst")"
sh "$P" setup > "$T/setup.out" 2>&1 || bad "setup failed: $(tail -n 2 "$T/setup.out")"
[ -x "$T/mnt/wine-11.0/bin/wine" ] || bad "no Wine after setup"
# the pads through SDL, not raw HID (InputPlumber's DualSense reached games in Sony's raw layout; DUSK, 2026-12-01)
grep -q 'winebus /v DisableHidraw /t REG_DWORD /d 1' "$T/log" && grep -q 'winebus /v Enable SDL /t REG_DWORD /d 1' "$T/log" ||
    bad "setup didn't turn Wine's pads to SDL: $(grep -c winebus "$T/log") winebus lines"
[ -f "$T/mnt/prefix/drive_c/windows/system32/d3d11.dll" ] && [ -f "$T/mnt/prefix/drive_c/windows/syswow64/d3d12.dll" ] || bad "DXVK's or VKD3D's DLLs not in the prefix"
grep -q "reg add HKCU.Software.Wine.Drivers /v Graphics /d wayland,x11" "$T/log" || bad "the Wayland driver not chosen"
[ "$(sh "$P" status | head -n 1)" = ready ] || bad "status after setup: $(sh "$P" status | head -n 1)"
# a game's folder: its main program found, not the installer or the redistributable
mkdir -p "$T/roms/My Game/bin" "$T/roms/My Game/_CommonRedist"
head -c 5000 /dev/zero > "$T/roms/My Game/bin/game.exe"; head -c 90000 /dev/zero > "$T/roms/My Game/setup.exe"
head -c 80000 /dev/zero > "$T/roms/My Game/_CommonRedist/vcredist_x64.exe"; head -c 100 /dev/zero > "$T/roms/My Game/bin/tool.exe"
sh "$P" scan
[ "$(cat "$T/roms/My Game.pc" 2>/dev/null)" = "exe = My Game/bin/game.exe" ] || bad "scan: $(cat "$T/roms/My Game.pc" 2>/dev/null)"
# Windows Steam (a Steam sign-in of its own) only with BANANA_PC_STEAM=1 (the owner, 2026-11-29): no shelf entry and
# no "steam" without it; with it, the entry the rest of this test lists and keeps
[ -e "$T/roms/Steam.pc" ] && bad "scan: a Steam entry with Windows Steam off"
sh "$P" steam >/dev/null 2>&1 && bad "pc-games steam ran with Windows Steam off"
BANANA_PC_STEAM=1 sh "$P" scan
[ "$(cat "$T/roms/Steam.pc" 2>/dev/null)" = "exe = banana:steam" ] || bad "scan with BANANA_PC_STEAM=1: no Steam entry"
printf 'args = -windowed\nenv = DXVK_HUD=fps\n' >> "$T/roms/My Game.pc"
# a game with bonus games inside (the owner's DUSK, 2026-11-23: its Goodies hold "Down We Go.exe", bigger than the
# Unity game's own small Dusk.exe, and the biggest won): the program named as the game's folder first, then the
# shallowest, then the biggest
mkdir -p "$T/g/DUSK/Goodies/Games/Down We Go" "$T/g/DUSK/Dusk_Data"
head -c 600 /dev/zero > "$T/g/DUSK/Dusk.exe"; head -c 600 /dev/zero > "$T/g/DUSK/Duskworld.exe"
head -c 9000 /dev/zero > "$T/g/DUSK/Goodies/Games/Down We Go/Down We Go.exe"; head -c 9000 /dev/zero > "$T/g/DUSK/UnityCrashHandler64.exe"
[ "$(BANANA_PC_ROMS="$T/g" sh "$P" guess "$T/g/DUSK")" = "DUSK/Dusk.exe" ] || bad "DUSK's guess: $(BANANA_PC_ROMS="$T/g" sh "$P" guess "$T/g/DUSK")"
# no program named as the folder: the shallowest (a bonus game deeper down loses), then the biggest
mkdir -p "$T/g/Some Game/Extras/Demo"; head -c 600 /dev/zero > "$T/g/Some Game/sg.exe"; head -c 9000 /dev/zero > "$T/g/Some Game/Extras/Demo/demo.exe"
[ "$(BANANA_PC_ROMS="$T/g" sh "$P" guess "$T/g/Some Game")" = "Some Game/sg.exe" ] || bad "the shallowest: $(BANANA_PC_ROMS="$T/g" sh "$P" guess "$T/g/Some Game")"
: > "$T/log"
sh "$P" run "$T/roms/My Game.pc" >/dev/null 2>&1; rc=$?
[ $rc = 5 ] || bad "run: the game's exit status was $rc"
grep -q "wine-11.0/bin/wine $T/roms/My Game/bin/game.exe -windowed \[fps\]" "$T/log" || bad "run: $(cat "$T/log")"
# SYS-13: env words from the card: no glob expansion, bad names and PATH/LD_PRELOAD skipped, the run still starts
: > "$T/roms/My Game/bin/DXVK_HUD=zz-a-file"; printf 'exe = My Game/bin/game.exe\nenv = DXVK_HUD=* BAD-NAME=1 NOEQUALS PATH=/evil LD_PRELOAD=/x.so FOO=bar\n' > "$T/roms/Env.pc"
printf '#!/bin/sh\necho "box64 $* [$DXVK_HUD] [$FOO] [$PATH] [$LD_PRELOAD]" >> "%s/log"\n' "$T" > "$T/box64-env"; chmod +x "$T/box64-env"
: > "$T/log"; (cd "$T/roms/My Game/bin" && BANANA_BOX64="$T/box64-env" sh "$P" run "$T/roms/Env.pc" >/dev/null 2>&1)
grep -q 'game.exe \[\*\] \[bar\]' "$T/log" || bad "SYS-13: the env line wasn't taken as written (DXVK_HUD the literal '*', FOO=bar): $(cat "$T/log")"
grep -q 'evil\|x\.so' "$T/log" && bad "SYS-13: PATH or LD_PRELOAD came from the card"
rm -f "$T/roms/Env.pc" "$T/roms/My Game/bin/DXVK_HUD=zz-a-file"
# a prefix from before the SDL pads: turned at its next run, once
rm -f "$T/mnt/.pads-sdl"; : > "$T/log"; sh "$P" run "$T/roms/My Game.pc" >/dev/null 2>&1
grep -q 'winebus /v Enable SDL' "$T/log" || bad "an older prefix's pads not turned to SDL at its run"
: > "$T/log"; sh "$P" run "$T/roms/My Game.pc" >/dev/null 2>&1
grep -q winebus "$T/log" && bad "the SDL pads written again at every run"
# Xwayland there: the X11 driver (DISPLAY, no WAYLAND_DISPLAY: a turned panel was portrait to Wine's Wayland driver)
printf '#!/bin/sh\ncase "$*" in *game.exe*) echo "disp [${DISPLAY-}] [${WAYLAND_DISPLAY-}]" >> "%s/log" ;; esac\n' "$T" > "$T/box64-disp"; chmod +x "$T/box64-disp"
python3 -c 'import socket,sys; socket.socket(socket.AF_UNIX).bind(sys.argv[1])' "$T/X7"
: > "$T/log"; WAYLAND_DISPLAY=wayland-1 BANANA_BOX64="$T/box64-disp" BANANA_PC_X11="$T/X7" sh "$P" run "$T/roms/My Game.pc" >/dev/null 2>&1
grep -q 'disp \[:7\] \[\]' "$T/log" || bad "Xwayland there, not the X11 driver: $(cat "$T/log")"
: > "$T/log"; WAYLAND_DISPLAY=wayland-1 BANANA_BOX64="$T/box64-disp" BANANA_PC_X11="$T/none" sh "$P" run "$T/roms/My Game.pc" >/dev/null 2>&1
grep -q 'disp \[\] \[wayland-1\]' "$T/log" || bad "no X server, the Wayland driver not kept: $(cat "$T/log")"
# Box64's own x86-64 libraries (ROCKNIX: /usr/share/box64/lib) in its library path: without them Wine's ntdll.so
# didn't load and no PC game started (the owner's Thor, 2026-12-01)
mkdir -p "$T/box64lib"; printf '#!/bin/sh\necho "b64path [$BOX64_LD_LIBRARY_PATH]" >> "%s/log"\n' "$T" > "$T/box64-path"; chmod +x "$T/box64-path"
: > "$T/log"; BANANA_BOX64="$T/box64-path" BANANA_BOX64_LIBS="$T/box64lib" sh "$P" run "$T/roms/My Game.pc" >/dev/null 2>&1
grep -q "b64path \[.*:$T/box64lib\]" "$T/log" || bad "Box64's x86-64 library folder not in BOX64_LD_LIBRARY_PATH: $(cat "$T/log")"
printf 'd3d = wined3d\n' >> "$T/roms/My Game.pc"; : > "$T/log"
sh "$P" run "$T/roms/My Game.pc" >/dev/null 2>&1
grep -q "d3d11,dxgi=b" "$T/log" || bad "wined3d not asked for: $(cat "$T/log")"
# the PC games page's side: a game's settings set and read, the preset's and the overlay's variables at a run
sh "$P" set "$T/roms/My Game.pc" preset fast; sh "$P" set "$T/roms/My Game.pc" hud full; sh "$P" set "$T/roms/My Game.pc" d3d; sh "$P" set "$T/roms/My Game.pc" env
[ "$(sh "$P" get "$T/roms/My Game.pc" preset)" = fast ] && [ -z "$(sh "$P" get "$T/roms/My Game.pc" d3d)" ] || bad "set/get: $(tr '\n' '|' < "$T/roms/My Game.pc")"
grep -q '^exe = My Game/bin/game.exe$' "$T/roms/My Game.pc" && grep -q '^args = -windowed$' "$T/roms/My Game.pc" || bad "set took other lines: $(tr '\n' '|' < "$T/roms/My Game.pc")"
sh "$P" set "$T/roms/My Game.pc" nonsense x >/dev/null 2>&1 && bad "an unknown setting was taken"
printf '#!/bin/sh\necho "box64 [$DXVK_HUD] [$BOX64_DYNAREC_BIGBLOCK] [$BOX64_DYNAREC_STRONGMEM]" >> "%s/log"\n' "$T" > "$T/box64"; : > "$T/log"
sh "$P" run "$T/roms/My Game.pc" >/dev/null 2>&1
grep -q "\[fps,frametimes,gpuload,memory,version\] \[3\] \[0\]" "$T/log" || bad "the fast preset and the full overlay: $(cat "$T/log")"
sh "$P" set "$T/roms/My Game.pc" preset compatible; : > "$T/log"; sh "$P" run "$T/roms/My Game.pc" >/dev/null 2>&1
grep -q "\] \[0\] \[2\]" "$T/log" || bad "the compatible preset: $(cat "$T/log")"
# the list: a game on the card with its size, a Steam game not downloaded, the shelf's own entry, a cover
echo "steam = 620" > "$T/roms/Portal 2.pc"; mkdir -p "$T/roms/media/box"; : > "$T/roms/media/box/My Game.jpg"
L=$(sh "$P" list)
TAB=$(printf '\t')
echo "$L" | grep -q "^$T/roms/My Game.pc${TAB}My Game${TAB}installed${TAB}${TAB}[0-9]*${TAB}$T/roms/media/box/My Game.jpg$" || bad "list, a game on the card: $(echo "$L" | tr '\t' '~')"
echo "$L" | grep -q "^$T/roms/Portal 2.pc${TAB}Portal 2${TAB}cloud${TAB}620${TAB}0${TAB}$" || bad "list, a Steam game to download: $(echo "$L" | tr '\t' '~')"
echo "$L" | grep -q "${TAB}Steam${TAB}tool${TAB}" || bad "list, the shelf's own entry: $(echo "$L" | tr '\t' '~')"
# the programs to pick from: the guess first, the installer and the rest after
[ "$(sh "$P" exes "$T/roms/My Game.pc" | head -n 1)" = "My Game/bin/game.exe" ] && sh "$P" exes "$T/roms/My Game.pc" | grep -qx "My Game/setup.exe" || bad "exes: $(sh "$P" exes "$T/roms/My Game.pc" | tr '\n' '|')"
# uninstall: a copied game's folder, entry and cover go; a Steam game's entry stays as one to download, its settings with it
mkdir -p "$T/roms/Portal 2/bin"; : > "$T/roms/Portal 2/bin/portal2.exe"; printf 'steam = 620\nexe = Portal 2/bin/portal2.exe\npreset = fast\n' > "$T/roms/Portal 2.pc"
sh "$P" uninstall "$T/roms/Portal 2.pc" >/dev/null
[ ! -e "$T/roms/Portal 2" ] && [ "$(tr '\n' '|' < "$T/roms/Portal 2.pc")" = "steam = 620|preset = fast|" ] || bad "uninstall, a Steam game: $(ls "$T/roms") $(tr '\n' '|' < "$T/roms/Portal 2.pc")"
sh "$P" uninstall "$T/roms/My Game.pc" >/dev/null
[ ! -e "$T/roms/My Game" ] && [ ! -e "$T/roms/My Game.pc" ] && [ ! -e "$T/roms/media/box/My Game.jpg" ] || bad "uninstall, a copied game: $(ls "$T/roms" "$T/roms/media/box")"
sh "$P" uninstall "$T/roms/Steam.pc" >/dev/null 2>&1 && bad "the shelf's own entry was uninstalled"
[ -d "$T/roms/media" ] || bad "uninstall took more than the game"
# the memory mode (pc-memory): the video memory DXVK reports scaled to the RAM (a made-up 8 GB Thor), less of it and
# merging for "mem = tight", none for "mem = off", the game's own env winning; Wine's registry for wined3d
mkdir -p "$T/proc"; printf 'MemTotal:       7680000 kB\n' > "$T/proc/meminfo"
mkdir -p "$T/roms/Big Game"; : > "$T/roms/Big Game/big.exe"; printf 'exe = Big Game/big.exe\n' > "$T/roms/Big Game.pc"
cat > "$T/box64" <<BOX
#!/bin/sh
echo "box64 \$* [\$DXVK_CONFIG] [\${heap_memory_percent:-}] [\${BOX64_DYNAREC_PURGE:-}]" >> "$T/log"
exit 0
BOX
chmod +x "$T/box64"
export BANANA_PROC="$T/proc"
: > "$T/log"; sh "$P" run "$T/roms/Big Game.pc" >/dev/null 2>&1
grep -q "big.exe \[dxgi.maxDeviceMemory=2048;dxgi.maxSharedMemory=1792;d3d9.maxAvailableMemory=2048\] \[\] \[\]" "$T/log" || bad "mem auto: $(cat "$T/log")"
sh "$P" set "$T/roms/Big Game.pc" mem tight || bad "mem isn't a setting"
: > "$T/log"; sh "$P" run "$T/roms/Big Game.pc" >/dev/null 2>&1
grep -q "^box64 .*big.exe \[dxgi.maxDeviceMemory=1280;.*;dxvk.trackPipelineLifetime=True\] \[0.5\] \[1\]" "$T/log" || bad "mem tight: $(cat "$T/log")"
grep -q "mem tight, ksm, video memory 1280 MB" "$T/data/logs/pc-games.log" || bad "mem tight: the log: $(tail -n 2 "$T/data/logs/pc-games.log")"
sh "$P" set "$T/roms/Big Game.pc" ksm off; : > "$T/data/logs/pc-games.log"; sh "$P" run "$T/roms/Big Game.pc" >/dev/null 2>&1
grep -q "ksm" "$T/data/logs/pc-games.log" && bad "ksm = off still merged: $(cat "$T/data/logs/pc-games.log")"
sh "$P" set "$T/roms/Big Game.pc" mem off; : > "$T/log"; sh "$P" run "$T/roms/Big Game.pc" >/dev/null 2>&1
grep -q "big.exe \[\]" "$T/log" || bad "mem off: $(cat "$T/log")"
# the game's own dxvk.conf (PM-10): a memory key it sets is its own, not overridden by mem = auto's; the others still capped
sh "$P" set "$T/roms/Big Game.pc" mem; printf '# the owner'"'"'s\n[big.exe]\ndxgi.maxDeviceMemory = 4096\ndxvk.hud = fps\n' > "$T/roms/Big Game/dxvk.conf"
: > "$T/log"; : > "$T/data/logs/pc-games.log"; sh "$P" run "$T/roms/Big Game.pc" >/dev/null 2>&1
grep -q "big.exe \[dxgi.maxSharedMemory=1792;d3d9.maxAvailableMemory=2048\]" "$T/log" || bad "the game's dxvk.conf overridden: $(cat "$T/log")"
grep -q "video memory 4096 MB, its dxvk.conf's own dxgi.maxDeviceMemory" "$T/data/logs/pc-games.log" || bad "the game's dxvk.conf: the log: $(cat "$T/data/logs/pc-games.log")"
# ... or the one DXVK_CONFIG_FILE names (the game's env), with all three keys: nothing of ours left
mv "$T/roms/Big Game/dxvk.conf" "$T/own.conf"; printf 'dxgi.maxSharedMemory=512\nd3d9.maxAvailableMemory = 1024\ndxgi.maxDeviceMemory=3072\n' >> "$T/own.conf"
printf 'env = DXVK_CONFIG_FILE=%s\n' "$T/own.conf" >> "$T/roms/Big Game.pc"; : > "$T/log"
sh "$P" run "$T/roms/Big Game.pc" >/dev/null 2>&1
grep -q "big.exe \[\]" "$T/log" || bad "DXVK_CONFIG_FILE's keys overridden: $(cat "$T/log")"
grep -v '^env' "$T/roms/Big Game.pc" > "$T/x" && mv "$T/x" "$T/roms/Big Game.pc"; rm -f "$T/own.conf"
sh "$P" set "$T/roms/Big Game.pc" mem; printf 'env = DXVK_CONFIG=dxgi.maxDeviceMemory=512\n' >> "$T/roms/Big Game.pc"; : > "$T/log"
sh "$P" run "$T/roms/Big Game.pc" >/dev/null 2>&1
grep -q "big.exe \[dxgi.maxDeviceMemory=512\]" "$T/log" || bad "the game's own env: $(cat "$T/log")"
grep -v '^env' "$T/roms/Big Game.pc" > "$T/x" && mv "$T/x" "$T/roms/Big Game.pc"; printf 'd3d = wined3d\n' >> "$T/roms/Big Game.pc"; : > "$T/log"
sh "$P" run "$T/roms/Big Game.pc" >/dev/null 2>&1; sh "$P" run "$T/roms/Big Game.pc" >/dev/null 2>&1
[ "$(grep -c 'reg add HKCU.Software.Wine.Direct3D /v VideoMemorySize /d 2048 /f' "$T/log")" = 1 ] || bad "wined3d's video memory (once): $(cat "$T/log")"
# Wine failing to write the registry: tried again at the next start, not marked done
rm -f "$T/mnt/prefix/.banana-vram"; cp "$T/box64" "$T/box64.ok"
printf '#!/bin/sh\necho "box64 $*" >> "%s/log"\ncase "$*" in *" reg "*) exit 1 ;; esac\nexit 0\n' "$T" > "$T/box64"
: > "$T/log"; sh "$P" run "$T/roms/Big Game.pc" >/dev/null 2>&1
[ -e "$T/mnt/prefix/.banana-vram" ] && bad "wined3d: a failed registry write was marked done"
mv "$T/box64.ok" "$T/box64"
# SYS-03: the menu's Quit (TERM to the launcher's group) still reaches "pc-games umount"
mkdir -p "$T/lx"
printf '#!/bin/sh\ntrap "exit 3" TERM\nsleep 30 & wait\n' > "$T/lx/run-wayland"
printf '#!/bin/sh\necho "pc-games $1" >> "%s/lx.log"\n' "$T" > "$T/lx/pc-games"
chmod +x "$T/lx/run-wayland" "$T/lx/pc-games"; echo "exe = x.exe" > "$T/q.pc"
BANANA_LIBEXEC="$T/lx" BANANA_HW_CONF=/nonexistent setsid sh "$HERE/rootfs/usr/libexec/banana/run-pc" "$T/q.pc" & LP=$!
sleep 1; kill -TERM -$LP; sleep 1
grep -qx 'pc-games umount' "$T/lx.log" 2>/dev/null || bad "SYS-03: a Quit left pc.ext4 mounted: $(cat "$T/lx.log" 2>/dev/null)"
[ $fail = 0 ] && echo "pc-games: all passed"
exit $fail
