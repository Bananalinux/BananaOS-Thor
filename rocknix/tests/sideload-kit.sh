#!/bin/sh
# The sideload's kit parts beside the menu: bananads-install.sh (BananaDS into /storage/bananads) on a made-up
# destination: the first install brings the kit's bananads.conf; a second keeps the owner's conf, saves and states,
# keeps the replaced binary as bananads.prev; a kit without the binary is refused. And tools/rocknix-sideload.sh's
# stage puts BananaDS (when its aarch64 build is there), the boot animation's unit and banana-libcheck in kit/.
HERE=$(cd "$(dirname "$0")/.." && pwd)
I=$HERE/sideload/bananads/bananads-install.sh
fail=0
f() { echo "FAIL sideload-kit: $*"; fail=1; }
command -v dash >/dev/null && { dash -n "$I" || f "bananads-install.sh isn't POSIX sh"; }
T=$(mktemp -d)
K=$T/kit; D=$T/storage/bananads
mkdir -p "$K/shaders" "$K/rnds/fonts" "$K/rnds/sounds"
printf '#!/bin/sh\necho v1\n' > "$K/bananads"; chmod 755 "$K/bananads"
for x in bananads.sh bananads-session.sh vtswitch.py bananads.conf; do cp "$HERE/sideload/bananads/$x" "$K/"; done
echo 'void main(){}' > "$K/shaders/ds-crisp.frag"; echo font > "$K/rnds/fonts/a.ttf"; echo wav > "$K/rnds/sounds/select.wav"
sh "$I" "$K" "$D" >/dev/null || f "first install failed"
cmp -s "$K/bananads.conf" "$D/bananads.conf" || f "the first install has no bananads.conf"
[ -x "$D/bananads" ] && [ -x "$D/bananads.sh" ] && [ -f "$D/shaders/ds-crisp.frag" ] && [ -f "$D/rnds/sounds/select.wav" ] || f "files missing after the first install"
[ -e "$D/bananads.prev" ] && f "a bananads.prev with nothing replaced"
# the owner's settings and play
echo 'render.scale = 2' > "$D/bananads.conf"; echo save > "$D/saves/game.sav"; echo st > "$D/states/game.st1"
printf '#!/bin/sh\necho v2\n' > "$K/bananads"
sh "$I" "$K" "$D" >/dev/null || f "second install failed"
[ "$(cat "$D/bananads.conf")" = 'render.scale = 2' ] || f "the owner's bananads.conf was replaced"
[ -f "$D/saves/game.sav" ] && [ -f "$D/states/game.st1" ] || f "saves or states lost"
[ "$("$D/bananads")" = v2 ] && [ "$("$D/bananads.prev")" = v1 ] || f "the new binary isn't in place, or the old one isn't kept as bananads.prev"
rm "$K/bananads"
sh "$I" "$K" "$D" >/dev/null 2>&1 && f "a kit without bananads was installed"
# stage: BananaDS and the boot animation's unit in kit/ (a stand-in aarch64 file: any ELF the file tool calls aarch64)
S=$T/stage
if command -v file >/dev/null && [ -f "${BANANADS_BIN:-$HOME/Projects/thor-rocknix/bananads/build-quick/bananads}" ] && \
   ls "$HERE/../ui/banana-ui" >/dev/null 2>&1 && file "$HERE/../ui/banana-ui" | grep -q 'ARM aarch64'; then
    bash "$HERE/../tools/rocknix-sideload.sh" stage "$S" >/dev/null 2>&1 || f "stage failed"
    [ -x "$S/kit/bananads/bananads" ] && [ -f "$S/kit/bananads/bananads-install.sh" ] && [ -n "$(ls "$S/kit/bananads/shaders")" ] || f "stage: no BananaDS in kit/"
    [ -f "$S/kit/banana-bootsplash.service" ] || f "stage: no banana-bootsplash.service in kit/"
    [ -x "$S/kit/banana-libcheck" ] || f "stage: no banana-libcheck in kit/"
    # Files' SMB (A4): banana-fetch built with libsmb2 (SMB=1), and libsmb2.so.1 bundled beside libssh2.so.1 (it is no
    # ROCKNIX package)
    RE=$(command -v aarch64-linux-gnu-readelf || command -v readelf)
    # no pointer between windows: the invisible cursor theme start_banana.sh hands sway
    [ -f "$S/root/usr/share/banana/cursors/banana-none/cursors/default" ] && [ -L "$S/root/usr/share/banana/cursors/banana-none/cursors/left_ptr" ] || f "stage: no banana-none cursor theme"
    grep -q 'xcursor_theme banana-none' "$S/root/usr/bin/start_banana.sh" || f "stage: start_banana.sh doesn't hand sway the banana-none cursor theme"
    # the video backgrounds: the menu linked to FFmpeg (an install without it once left every background still)
    "$RE" -d "$S/root/usr/bin/banana-ui" 2>/dev/null | grep -q 'NEEDED.*libavcodec' || f "stage: banana-ui built without video (no libavcodec needed)"
    "$RE" -d "$S/root/usr/bin/banana-fetch" 2>/dev/null | grep -q 'NEEDED.*\[libsmb2\.so\.1\]' || f "stage: banana-fetch built without SMB (no libsmb2.so.1 needed)"
    [ -f "$S/root/usr/lib/libsmb2.so.1" ] && [ ! -L "$S/root/usr/lib/libsmb2.so.1" ] || f "stage: no libsmb2.so.1 (a file, not a link) in the overlay's usr/lib"
    # adb (A6): Buildroot's android-tools adbd in the overlay's usr/bin (usb-debug mode adb runs it from
    # /storage/.banana/root/usr/bin, in ROCKNIX's own view), an aarch64 program
    file "$S/root/usr/bin/adbd" 2>/dev/null | grep -q 'ARM aarch64' && [ -x "$S/root/usr/bin/adbd" ] || f "stage: no aarch64 adbd in the overlay's usr/bin"
    [ -x "$S/kit/banana-libcheck" ] && [ -f "$S/kit/banana-swap" ] && [ -f "$S/kit/banana-kit-apply" ] || f "stage: no banana-libcheck, banana-swap or banana-kit-apply in kit/"
fi
# uninstall takes adb down first (its gadget and adbd would outlive the overlay)
grep -q 'usb-debug mode disabled' "$HERE/../tools/rocknix-sideload.sh" || f "uninstall doesn't take the adb mode down"
# ...and takes away every unit the kit put in (a unit left behind runs from a /storage/.banana that is gone): the panel
# guard, Steam nested (its bind mount over ROCKNIX's script too), the sway-touch mask
U=$(sed -n '/^cmd_uninstall()/,/^}/p' "$HERE/../tools/rocknix-sideload.sh")
for u in panel-guard.service multi-user.target.wants/panel-guard.service banana-steam-nested.service \
         rocknix.target.wants/banana-steam-nested.service sway-touch.service; do
    echo "$U" | grep -q "system.d/$u" || f "uninstall leaves system.d/$u"
done
echo "$U" | grep -q 'umount -l /usr/bin/start_steam_arm64.sh' || f "uninstall leaves the Steam script's bind mount"
# install (banana-kit-apply) puts the boot guard and the swap where banana-root.service runs them, the units and the
# autostart script where ROCKNIX reads them
A=$T/apply; mkdir -p "$A/kit"
for x in banana-ns banana-libcheck banana-swap banana-kit-apply banana-root.service bananasway.service essway-banana.conf 099-banana steam-thorbtn.py \
         panel-guard.py panel-guard.service start_steam_nested.sh banana-steam-nested.service; do
    cp "$HERE/sideload/$x" "$A/kit/"
done
# (an older version's menu Steam sign-in tool, in the version now and the one kept as Previous version)
mkdir -p "$A/banana/root/usr/libexec/banana" "$A/banana/prev/root/usr/libexec/banana"
: > "$A/banana/root/usr/libexec/banana/steam"; : > "$A/banana/prev/root/usr/libexec/banana/steam"; : > "$A/banana/prev/root/usr/libexec/banana/pc-games"
BANANA_DIR=$A/banana BANANA_CONFIG=$A/config sh "$HERE/sideload/banana-kit-apply" "$A/kit" || f "banana-kit-apply failed"
# the menu's own Steam sign-in is gone from the Thor (the owner, 2026-11-23: its sign-ins got the account flagged):
# taken out of a version that still has it, and out of Previous version, so a rollback can't bring it back
[ -e "$A/banana/root/usr/libexec/banana/steam" ] || [ -e "$A/banana/prev/root/usr/libexec/banana/steam" ] &&
    f "banana-kit-apply left the steam sign-in tool in a version"
[ -e "$A/banana/prev/root/usr/libexec/banana/pc-games" ] || f "banana-kit-apply took more than the steam tool from prev"
for x in banana-libcheck banana-swap banana-ns banana-kit-apply; do [ -x "$A/banana/bin/$x" ] || f "banana-kit-apply: no bin/$x"; done
# banana-ns: what it starts can reach ROCKNIX's systemd (systemctl ignores every command in a chroot without this, and
# exits 0: the fan's profile, Bluetooth, sshd and Samba were never restarted from the menu)
sh -n "$A/banana/bin/banana-ns" 2>/dev/null || f "banana-ns doesn't parse"
grep -q '^export SYSTEMD_IGNORE_CHROOT=1' "$A/banana/bin/banana-ns" || f "banana-ns doesn't set SYSTEMD_IGNORE_CHROOT: systemctl does nothing from the menu"
[ -x "$A/config/autostart/099-banana" ] && [ -f "$A/config/system.d/bananasway.service" ] && [ -L "$A/config/system.d/rocknix.target.wants/banana-root.service" ] ||
    f "banana-kit-apply: the units or autostart missing"
[ -e "$A/config/system.d/banana-bootsplash.service" ] && f "banana-kit-apply: the boot animation's unit without its program"
ls "$A/banana/bin" | grep -q '\.new$' && f "banana-kit-apply left .new files"
# the OLED panel guard (it was copied by hand before 2026-11-29): its program, its unit, started at boot
[ -f "$A/banana/panel-guard.py" ] && [ -f "$A/config/system.d/panel-guard.service" ] &&
    [ -L "$A/config/system.d/multi-user.target.wants/panel-guard.service" ] || f "banana-kit-apply: no panel guard"
grep -q "$A/banana/panel-guard.py\|/storage/.banana/panel-guard.py" "$A/config/system.d/panel-guard.service" || f "panel-guard.service runs another file"
# ROCKNIX's sway-touch.service fails at every boot on the Thor (its script hands both touchscreens to one swaymsg
# call); the Thor's own sway config maps both: masked then, and only then
mkdir -p "$A/sway"; printf 'exec_always swaymsg input "0:0:top_touchscreen" map_to_output DSI-2\nexec_always swaymsg input "0:0:bottom_touchscreen" map_to_output DSI-1\n' > "$A/sway/config"
rm -rf "$A/config2"; BANANA_DIR=$A/banana BANANA_CONFIG=$A/config2 BANANA_SWAY_CONFIG=$A/sway/config sh "$HERE/sideload/banana-kit-apply" "$A/kit" >/dev/null 2>&1
[ "$(readlink "$A/config2/system.d/sway-touch.service" 2>/dev/null)" = /dev/null ] || f "sway-touch not masked with both touchscreens mapped by sway's config"
printf 'exec_always swaymsg input "0:0:top_touchscreen" map_to_output DSI-2\n' > "$A/sway/config"
rm -rf "$A/config2"; BANANA_DIR=$A/banana BANANA_CONFIG=$A/config2 BANANA_SWAY_CONFIG=$A/sway/config sh "$HERE/sideload/banana-kit-apply" "$A/kit" >/dev/null 2>&1
[ -e "$A/config2/system.d/sway-touch.service" ] || [ -L "$A/config2/system.d/sway-touch.service" ] && f "sway-touch masked with one touchscreen unmapped"
# Steam nested in sway: the script over ROCKNIX's start_steam_arm64.sh at boot, and it never stops sway (stopping it
# cycles the Thor's panels off and on: the top-panel wedge) nor starts essway after
[ -x "$A/banana/start_steam_nested.sh" ] && [ -f "$A/config/system.d/banana-steam-nested.service" ] &&
    [ -L "$A/config/system.d/rocknix.target.wants/banana-steam-nested.service" ] || f "banana-kit-apply: no nested Steam start"
SN=$HERE/sideload/start_steam_nested.sh
bash -n "$SN" || f "start_steam_nested.sh doesn't parse"
grep -v '^[[:space:]]*#' "$SN" | grep -q 'systemctl stop sway\|systemctl start essway' && f "start_steam_nested.sh stops sway or starts essway"
grep -q 'gamescope --backend wayland' "$SN" || f "start_steam_nested.sh: gamescope not nested"
grep -q '^\. /usr/bin/start_steam.sh' "$SN" || f "start_steam_nested.sh doesn't take ROCKNIX's functions"
grep -q 'mount --bind /storage/.banana/start_steam_nested.sh /usr/bin/start_steam_arm64.sh' "$HERE/sideload/banana-steam-nested.service" ||
    f "banana-steam-nested.service doesn't put the script over ROCKNIX's"
# ...and it is the script the MENU starts: the menu's games start inside banana-ns (its own mount namespace), where the
# service's bind mount isn't seen, so stage puts it into the overlay as /usr/bin/start_steam_arm64.sh (Thor 2026-11-30:
# Steam from the Steam tab ran ROCKNIX's script, stopped sway and handed both panels over twice)
sed -n '/^stage() {/,/^}/p' "$HERE/../tools/rocknix-sideload.sh" | grep -q 'install -m 0755 "$KIT/start_steam_nested.sh" "$R/usr/bin/start_steam_arm64.sh"' ||
    f "stage doesn't put start_steam_nested.sh into the menu's overlay as /usr/bin/start_steam_arm64.sh"
# no "focus output" (moving the focus to the top panel while the menu hands it over logged DSI timeouts there,
# 2026-11-30): gamescope's window is moved to the top output once it is up, found by gamescope's pid (its app_id can be
# null). A stand-in swaymsg shows a tree with gamescope's window (pid 4242, no app_id) on DSI-1 and records the commands
grep -v '^[[:space:]]*#' "$SN" | grep -q 'focus' && f "start_steam_nested.sh moves sway's focus"
if command -v jq >/dev/null; then
    mkdir -p "$T/sw"
    cat > "$T/sw/swaymsg" <<'SW'
#!/bin/sh
case "$*" in
*get_tree*) echo '{"type":"root","nodes":[{"type":"output","name":"DSI-2","nodes":[{"type":"con","app_id":"banana-ui","pid":1}]},{"type":"output","name":"DSI-1","nodes":[{"type":"workspace","nodes":[{"type":"con","app_id":null,"name":"Half-Life","pid":4242}]}]}]}' ;;
*) echo "$*" >> "$SWLOG" ;;
esac
SW
    printf '#!/bin/sh\n[ "$1" = gamescope ] && echo 4242\n' > "$T/sw/pidof"
    chmod +x "$T/sw/swaymsg" "$T/sw/pidof"
    fn=$(sed -n '/^steam_window_to_output() {/,/^}/p' "$SN")
    [ -n "$fn" ] || f "start_steam_nested.sh has no steam_window_to_output"
    SWLOG=$T/sw/log PATH="$T/sw:$PATH" OUT=DSI-2 bash -c "$fn"'
steam_window_to_output; wait' 2>/dev/null
    grep -qx '\[pid=4242\] move window to output DSI-2' "$T/sw/log" 2>/dev/null ||
        f "gamescope's window on DSI-1 wasn't moved to DSI-2: $(cat "$T/sw/log" 2>/dev/null)"
    grep -q focus "$T/sw/log" 2>/dev/null && f "the window move used focus"
fi
# the Steam API links steam.sh makes (ROCKNIX starts the client binary itself, so none were there and a native Linux
# game's SteamAPI_Init failed: Half-Life quit at once, 2026-11-30): sdk32/sdk64 made, a real folder there left alone
fn=$(sed -n '/^steam_sdk_links() {/,/^}/p' "$SN")
[ -n "$fn" ] || f "start_steam_nested.sh has no steam_sdk_links"
mkdir -p "$T/st/home" "$T/st/Steam/linux32" "$T/st/Steam/linux64"
HOME=$T/st/home STEAM_ROOT_DIR=$T/st/Steam bash -c "$fn"'
steam_sdk_links' 2>/dev/null
[ "$(readlink "$T/st/home/.steam/sdk32" 2>/dev/null)" = "$T/st/Steam/linux32" ] && [ "$(readlink "$T/st/home/.steam/sdk64" 2>/dev/null)" = "$T/st/Steam/linux64" ] ||
    f "steam_sdk_links didn't link .steam/sdk32 and sdk64 to Steam's linux32 and linux64"
rm -f "$T/st/home/.steam/sdk64"; mkdir -p "$T/st/home/.steam/sdk64"
HOME=$T/st/home STEAM_ROOT_DIR=$T/st/Steam bash -c "$fn"'
steam_sdk_links' 2>/dev/null
[ -d "$T/st/home/.steam/sdk64" ] && [ ! -L "$T/st/home/.steam/sdk64" ] || f "steam_sdk_links replaced a real sdk64 folder"
# the Thor button's Steam helper started by the Steam start itself (every way into Steam: it was the Apps tile's alone,
# and from the Steam tab only a restart left Steam), once: stand-in systemctl/systemd-run record the calls
fn=$(sed -n '/^steam_thorbtn_start() {/,/^}/p' "$SN")
[ -n "$fn" ] || f "start_steam_nested.sh has no steam_thorbtn_start"
grep -v '^[[:space:]]*#' "$SN" | grep -qx 'steam_thorbtn_start' || f "start_steam_nested.sh doesn't call steam_thorbtn_start"
mkdir -p "$T/tb"; : > "$T/tb/helper.py"
printf '#!/bin/sh
echo "systemd-run $*" >> "$TBLOG"
' > "$T/tb/systemd-run"
printf '#!/bin/sh
[ -n "$TBACTIVE" ]
' > "$T/tb/systemctl"; chmod +x "$T/tb/systemd-run" "$T/tb/systemctl"
TBLOG=$T/tb/log PATH="$T/tb:$PATH" BANANA_THORBTN=$T/tb/helper.py bash -c "$fn"'
steam_thorbtn_start' 2>/dev/null
grep -q "systemd-run --unit=steam-thorbtn .*$T/tb/helper.py" "$T/tb/log" 2>/dev/null || f "steam_thorbtn_start didn't start the helper"
: > "$T/tb/log"
TBACTIVE=1 TBLOG=$T/tb/log PATH="$T/tb:$PATH" BANANA_THORBTN=$T/tb/helper.py bash -c "$fn"'
steam_thorbtn_start' 2>/dev/null
[ -s "$T/tb/log" ] && f "steam_thorbtn_start started a second helper"
# bananads.sh hands the menu's DS Pokémon companion (its overlay, the game's memory link) to the game's systemd-run
# unit, which starts with systemd's environment, not the menu's (a stand-in systemd-run prints what it was given)
mkdir -p "$T/bin"; printf '#!/bin/sh\necho "$@"\n' > "$T/bin/systemd-run"; chmod +x "$T/bin/systemd-run"; : > "$T/game.nds"
got=$(PATH="$T/bin:$PATH" BANANA_COMPANION_OVERLAY=/run/banana/companion-overlay.shm BANANA_COMPANION=/run/banana/companion.shm \
    sh "$HERE/sideload/bananads/bananads.sh" "$T/game.nds" 2>&1)
case "$got" in *"-E BANANA_COMPANION_OVERLAY=/run/banana/companion-overlay.shm"*"-E BANANA_COMPANION=/run/banana/companion.shm"*) ;;
    *) f "bananads.sh doesn't pass the companion to the game's unit: $got" ;; esac
got=$(PATH="$T/bin:$PATH" env -u BANANA_COMPANION_OVERLAY -u BANANA_COMPANION sh "$HERE/sideload/bananads/bananads.sh" "$T/game.nds" 2>&1)
case "$got" in *BANANA_COMPANION*) f "bananads.sh passes a companion it wasn't given: $got" ;; esac
# no function in the installer is named after a program it runs (an install() hid /usr/bin/install: endless staging)
for fn in $(sed -n 's/^\([a-z_][a-z_0-9]*\)() {.*/\1/p' "$HERE/../tools/rocknix-sideload.sh"); do
    command -v "$fn" >/dev/null 2>&1 && f "tools/rocknix-sideload.sh defines $fn(), which hides the $fn program"
done
rm -rf "$T"
[ $fail = 0 ] && echo "sideload-kit: all passed"
exit $fail
