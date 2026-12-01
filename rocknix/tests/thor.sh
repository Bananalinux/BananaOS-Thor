#!/bin/sh
# The AYN Thor's pieces on ROCKNIX, no ROCKNIX needed: rocknix-device (board thor and the Thor's profile lines on a Thor,
# the shared profile alone on another SM8550 handheld); the Thor's tools in their services mode (HW_SERVICES=systemd):
# pc-games' runtime in a plain folder (no ext4 image), run-pc in ROCKNIX's sway (no compositor of its own), usb-debug
# over ROCKNIX's usbgadget, tune's boot step with the Thor's ROCKNIX profile (only what ROCKNIX leaves alone);
# the installer on a made-up ROCKNIX checkout (every tool, the themes, the companions, the frontend's files).
HERE=$(cd "$(dirname "$0")/.." && pwd)
L=$HERE/../system/rootfs/usr/libexec/banana
S=$HERE/packages/ui/banana-frontend/sources
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0
bad() { echo "FAIL rocknix thor: $*"; fail=1; }

# ---- rocknix-device ----
mkdir -p "$T/share" "$T/run"
cp "$S/hw.conf" "$S/hw-thor.conf" "$T/share/"
dev() { env -u QUIRK_DEVICE BANANA_RUN="$T/run" BANANA_ROCKNIX_SHARE="$T/share" sh "$S/rocknix-device" "$@"; }
[ "$(dev "AYN Thor")" = thor ] && [ "$(cat "$T/run/board")" = thor ] || bad "the Thor's board: $(cat "$T/run/board")"
grep -qx 'HW_SERVICES=systemd' "$T/run/hw.conf" && grep -qx 'HW_HOME=yes' "$T/run/hw.conf" && grep -qx "HW_HOME_KEY=316,102,194" "$T/run/hw.conf" ||
    bad "the Thor's profile: $(tr '\n' '|' < "$T/run/hw.conf")"
# (the profile as the scripts read it: sourced, the Thor's name after the shared one)
( . "$T/run/hw.conf"; [ "$HW_NAME" = "AYN Thor" ] && [ "$HW_USB_DEBUG" = yes ] ) || bad "the Thor's lines don't win when sourced"
grep -q '^HW_ZRAM\|^HW_SYSCTL\|^HW_CPUIDLE_OFF\|^HW_OOM_PROTECT' "$T/run/hw.conf" && bad "a tuning ROCKNIX does itself is in the profile"
[ "$(dev "AYN Odin 2")" = rocknix ] || bad "another handheld's board: $(cat "$T/run/board")"
grep -q '^HW_HOME' "$T/run/hw.conf" && bad "the Thor's lines on another handheld"
grep -qx 'HW_SERVICES=systemd' "$T/run/hw.conf" || bad "no services mode on another handheld"
dev "AYN Thor" >/dev/null
cp "$T/run/hw.conf" "$T/hw.conf"

# ---- pc-games: the runtime in a folder of /data (ROCKNIX's /storage is ext4), nothing mounted ----
if command -v zstd >/dev/null && command -v xz >/dev/null; then
    mkdir -p "$T/src/wine-11.0-amd64-wow64/bin" "$T/src/dxvk-3.1.1/x64" "$T/src/dxvk-3.1.1/x32" "$T/src/vkd3d-proton-3.0.1/x64" "$T/src/vkd3d-proton-3.0.1/x86"
    printf '#!/bin/sh\n' > "$T/src/wine-11.0-amd64-wow64/bin/wine"; cp "$T/src/wine-11.0-amd64-wow64/bin/wine" "$T/src/wine-11.0-amd64-wow64/bin/wineserver"
    chmod +x "$T/src/wine-11.0-amd64-wow64/bin/"*
    for d in d3d8 d3d9 d3d10core d3d11 dxgi; do echo $d > "$T/src/dxvk-3.1.1/x64/$d.dll"; echo $d > "$T/src/dxvk-3.1.1/x32/$d.dll"; done
    for d in d3d12 d3d12core; do echo $d > "$T/src/vkd3d-proton-3.0.1/x64/$d.dll"; echo $d > "$T/src/vkd3d-proton-3.0.1/x86/$d.dll"; done
    (cd "$T/src" && tar -cf - wine-11.0-amd64-wow64 | xz > "$T/wine.tar.xz" && tar -czf "$T/dxvk.tar.gz" dxvk-3.1.1 && tar -cf - vkd3d-proton-3.0.1 | zstd -q > "$T/vkd3d.tar.zst")
    sum() { sha256sum "$1" | cut -d' ' -f1; }
    printf '#!/bin/sh\ncase $1 in *wine-*) cp "%s/wine.tar.xz" "$2" ;; *dxvk-*) cp "%s/dxvk.tar.gz" "$2" ;; *vkd3d-*) cp "%s/vkd3d.tar.zst" "$2" ;; *) exit 1 ;; esac\n' "$T" "$T" "$T" > "$T/fetch"
    cat > "$T/box64" <<BOX
#!/bin/sh
echo "box64 \$*" >> "$T/pclog"
case "\$*" in *wineboot*) mkdir -p "\$WINEPREFIX/drive_c/windows/system32" "\$WINEPREFIX/drive_c/windows/syswow64" "\$WINEPREFIX/dosdevices"; : > "\$WINEPREFIX/system.reg" ;; esac
exit 0
BOX
    chmod +x "$T/fetch" "$T/box64"
    (
        export BANANA_HW_CONF="$T/hw.conf" BANANA_PC="$T/pc" BANANA_PC_ROMS="$T/roms/windows" BANANA_PC_FETCH="$T/fetch" \
            BANANA_BOX64="$T/box64" BANANA_DATA="$T/data" BANANA_PC_NOART=1 BANANA_PC_NOBINFMT=1 \
            BANANA_PC_SUMS="$(sum "$T/wine.tar.xz") $(sum "$T/dxvk.tar.gz") $(sum "$T/vkd3d.tar.zst")"
        unset BANANA_PC_MNT BANANA_PC_NOMOUNT
        sh "$L/pc-games" setup > "$T/setup.out" 2>&1 || bad "pc-games setup in the folder mode: $(tail -n 2 "$T/setup.out")"
        [ -x "$T/pc/runtime/wine-11.0/bin/wine" ] && [ -f "$T/pc/runtime/prefix/system.reg" ] || bad "the runtime isn't in pc/runtime: $(ls "$T/pc" "$T/pc/runtime" 2>&1 | tr '\n' ' ')"
        [ -e "$T/pc/pc.ext4" ] && bad "an ext4 image was made on ROCKNIX"
        [ "$(sh "$L/pc-games" status | head -n 1)" = ready ] || bad "pc-games status: $(sh "$L/pc-games" status | head -n 1)"
        # (Windows Steam under Wine is a second Steam sign-in: off unless BANANA_PC_STEAM=1, the owner 2026-11-29; an
        # entry an earlier scan made goes, one the user wrote stays)
        echo "exe = banana:steam" > "$T/roms/windows/Steam.pc"
        sh "$L/pc-games" scan; [ -f "$T/roms/windows/Steam.pc" ] && bad "a Steam entry with Windows Steam off"
        echo "exe = banana:steam" > "$T/roms/windows/Steam.pc"; echo "# mine" >> "$T/roms/windows/Steam.pc"
        sh "$L/pc-games" scan; [ -f "$T/roms/windows/Steam.pc" ] || bad "the user's own Steam.pc removed"; rm -f "$T/roms/windows/Steam.pc"
        sh "$L/pc-games" steam > /dev/null 2>&1 && bad "pc-games steam ran with Windows Steam off"
        BANANA_PC_STEAM=1 sh "$L/pc-games" scan; [ -f "$T/roms/windows/Steam.pc" ] || bad "no Steam entry with BANANA_PC_STEAM=1"
        sh "$L/pc-games" umount || bad "umount failed in the folder mode"
        [ -x "$T/pc/runtime/wine-11.0/bin/wine" ] || bad "umount took the folder away"
    )
else
    echo "rocknix thor: pc-games' folder mode skipped (no zstd or xz)"
fi

# ---- run-pc under ROCKNIX's sway: the game run as it is, no compositor started, its output focused ----
mkdir -p "$T/lib" "$T/bin"
printf '#!/bin/sh\necho "pc-games $*" >> "%s/log"\n[ "$1" = run ] && exit 7\nexit 0\n' "$T" > "$T/lib/pc-games"
printf '#!/bin/sh\necho "run-wayland $*" >> "%s/log"\n' "$T" > "$T/lib/run-wayland"
printf '#!/bin/sh\necho "swaymsg $*" >> "%s/log"\n' "$T" > "$T/bin/swaymsg"
chmod +x "$T/lib/pc-games" "$T/lib/run-wayland" "$T/bin/swaymsg"
echo "exe = Game/game.exe" > "$T/Game.pc"
env -u BANANA_USBGADGET -u BANANA_SYSTEMCTL PATH="$T/bin:$PATH" BANANA_HW_CONF="$T/hw.conf" BANANA_LIBEXEC="$T/lib" BANANA_TOP=DSI-2 BANANA_NO_SCOPE=1 sh "$L/run-pc" "$T/Game.pc"
rc=$?
[ $rc = 7 ] || bad "run-pc: the game's exit status was $rc"
grep -q "^pc-games run $T/Game.pc$" "$T/log" || bad "run-pc didn't run the game: $(cat "$T/log")"
grep -q "run-wayland" "$T/log" && bad "run-pc started a compositor of its own under ROCKNIX"
grep -q "^swaymsg focus output DSI-2$" "$T/log" || bad "run-pc didn't put the game on the top output"
grep -q "^pc-games umount$" "$T/log" || bad "run-pc didn't let go after the game"
# (BananaOS's own image: run-wayland as before)
: > "$T/log"; printf 'HW_SERVICES=\n' > "$T/hw-own.conf"
env -u BANANA_USBGADGET -u BANANA_SYSTEMCTL PATH="$T/bin:$PATH" BANANA_HW_CONF="$T/hw-own.conf" BANANA_LIBEXEC="$T/lib" sh "$L/run-pc" "$T/Game.pc"
grep -q "^run-wayland --keep-bottom -- $T/lib/pc-games run $T/Game.pc$" "$T/log" || bad "run-pc on BananaOS's image: $(cat "$T/log")"

# ---- usb-debug over ROCKNIX's usbgadget ----
# (the stand-ins' paths quoted and named to usb-debug by its own variables, not found on PATH: a folder with a space in
# its name, or a BANANA_USBGADGET/BANANA_SYSTEMCTL left in the caller's environment, made the checks fail before)
printf '#!/bin/sh\nM="%s/usbmode"\ncase $1 in "") cat "$M" 2>/dev/null || echo disabled ;; network) echo network > "$M"; echo "usbgadget network" >> "%s/log" ;; disabled) echo disabled > "$M"; echo "usbgadget disabled" >> "%s/log" ;; address) echo 169.254.170.2 ;; esac\n' "$T" "$T" "$T" > "$T/bin/usbgadget"
printf '#!/bin/sh\necho "systemctl $*" >> "%s/log"\n' "$T" > "$T/bin/systemctl"
chmod +x "$T/bin/usbgadget" "$T/bin/systemctl"
mkdir -p "$T/data"
ud() { env BANANA_USBGADGET="$T/bin/usbgadget" BANANA_SYSTEMCTL="$T/bin/systemctl" BANANA_HW_CONF="$T/hw.conf" BANANA_DATA="$T/data" BANANA_RUN="$T/run" ROCKNIX_SERVICES="$T/services" sh "$L/usb-debug" "$@"; }
: > "$T/log"
ud up >/dev/null
grep -q "^usbgadget network$" "$T/log" && grep -q "^systemctl start sshd$" "$T/log" || bad "usb-debug up: $(cat "$T/log")"
# NET-03: ROCKNIX's sshd units start only with sshd.conf (without it the start above did nothing until SSH was on)
[ -f "$T/services/sshd.conf" ] || bad "NET-03: usb-debug up made no sshd.conf: ROCKNIX's sshd doesn't start"
[ "$(ud status)" = "up: network 169.254.170.2" ] || bad "usb-debug status: $(ud status)"
[ "$(ud up)" = "already up" ] || bad "a second up"
ud down >/dev/null; [ "$(ud status)" = down ] || bad "usb-debug down"
echo file_transfer > "$T/usbmode"; : > "$T/log"
ud up >/dev/null; grep -q "usbgadget network" "$T/log" && bad "usb-debug took the port from ROCKNIX's file transfer mode"
echo disabled > "$T/usbmode"; echo "usb_debug = off" > "$T/data/settings.conf"; : > "$T/log"
ud up >/dev/null; grep -q "usbgadget" "$T/log" && bad "usb-debug came up with usb_debug = off"
[ -d "$T/run/usb_gadget" ] && bad "usb-debug made a gadget of its own"
rm -f "$T/data/settings.conf"

# ---- usb-debug mode: Settings > Network > USB, ROCKNIX's three usbgadget modes (file transfer, network, off) ----
# A stand-in usbgadget as ROCKNIX's: no argument the live mode, a mode switches to it and keeps it in its own file
# (usbgadget.conf's USB_MODE: cdc, mtp, disabled), what its autostart's --start applies at boot. FAKE_UG_FAIL: a
# switch that fails (usbgadget's exit 3/4/5). Wi-Fi's tools as stand-ins too: a mode change never touches them
# (the Thor is reached over Wi-Fi while its USB mode changes).
cat > "$T/bin/usbgadget" <<EOF
#!/bin/sh
M="$T/usbmode"; C="$T/ugconf"
case \$1 in
"") cat "\$M" 2>/dev/null || echo disabled ;;
network|file_transfer|disabled)
    echo "usbgadget \$1" >> "$T/log"
    [ -n "\$FAKE_UG_FAIL" ] && exit 4
    echo \$1 > "\$M"
    case \$1 in network) echo USB_MODE=cdc ;; file_transfer) echo USB_MODE=mtp ;; *) echo USB_MODE=disabled ;; esac > "\$C" ;;
address) echo 169.254.170.2 ;;
esac
EOF
# (systemd-run's stand-in: the command after --, its exit status back, as --pipe does)
printf '#!/bin/sh\necho "systemd-run $*" >> "%s/log"\nwhile [ $# -gt 0 ] && [ "$1" != -- ]; do shift; done; shift; exec "$@"\n' "$T" > "$T/bin/systemd-run"; chmod +x "$T/bin/systemd-run"
for w in ip ifconfig nmcli connmanctl iw wpa_cli rfkill; do printf '#!/bin/sh\necho "%s $*" >> "%s/log"\n' "$w" "$T" > "$T/bin/$w"; chmod +x "$T/bin/$w"; done
chmod +x "$T/bin/usbgadget"
um() { env -u BANANA_USBGADGET -u BANANA_SYSTEMCTL PATH="$T/bin:$PATH" BANANA_HW_CONF="$T/hw.conf" BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_USBGADGET_CONF="$T/ugconf" sh "$L/usb-debug" mode "$@"; }
rm -f "$T/ugconf"; echo network > "$T/usbmode"
[ "$(um)" = network ] || bad "usb-debug mode: the live network mode reads '$(um)'"
echo file_transfer > "$T/usbmode"; [ "$(um)" = file_transfer ] || bad "usb-debug mode: file transfer reads '$(um)'"
echo disabled > "$T/usbmode"; [ "$(um)" = disabled ] || bad "usb-debug mode: off reads '$(um)'"
# (live off but a mode kept for the next boot, the port not bound now: the kept one, what boot brings back)
echo USB_MODE=cdc > "$T/ugconf"; [ "$(um)" = network ] || bad "usb-debug mode: usbgadget's kept cdc reads '$(um)'"
echo USB_MODE=mtp > "$T/ugconf"; [ "$(um)" = file_transfer ] || bad "usb-debug mode: usbgadget's kept mtp reads '$(um)'"
rm -f "$T/ugconf"
# each mode switched through usbgadget; sshd started for the network mode alone
: > "$T/log"; um file_transfer >/dev/null || bad "usb-debug mode file_transfer failed"
grep -qx "usbgadget file_transfer" "$T/log" || bad "usb-debug mode file_transfer: $(tr '\n' '|' < "$T/log")"
grep -q "sshd" "$T/log" && bad "usb-debug mode file_transfer started sshd"
[ "$(um)" = file_transfer ] && grep -qx USB_MODE=mtp "$T/ugconf" || bad "usb-debug mode file_transfer didn't stay"
# (usbgadget run by systemd, outside the menu's namespace and its service: umtprd's FunctionFS mount and its udhcpd in
# ROCKNIX's own view, and still running when the menu restarts)
grep -q "^systemd-run .*--pipe.*-p KillMode=process.* -- .*usbgadget file_transfer$" "$T/log" || bad "usbgadget not started through systemd-run: $(tr '\n' '|' < "$T/log")"
: > "$T/log"; um network >/dev/null || bad "usb-debug mode network failed"
grep -qx "usbgadget network" "$T/log" && grep -qx "systemctl start sshd" "$T/log" || bad "usb-debug mode network: $(tr '\n' '|' < "$T/log")"
[ "$(um)" = network ] || bad "usb-debug mode network didn't stay"
: > "$T/log"; um disabled >/dev/null || bad "usb-debug mode disabled failed"
grep -qx "usbgadget disabled" "$T/log" || bad "usb-debug mode disabled: $(tr '\n' '|' < "$T/log")"
[ "$(um)" = disabled ] && grep -qx USB_MODE=disabled "$T/ugconf" || bad "usb-debug mode disabled didn't stay"
# Wi-Fi left alone by every switch above and below
grep -q "^ip \|^ifconfig \|^nmcli \|^connmanctl \|^iw \|^wpa_cli \|^rfkill " "$T/log" && bad "a USB mode change touched the network tools: $(tr '\n' '|' < "$T/log")"
# choices made faster than usbgadget switches (Settings' row, a press each): one switch at a time, to the last choice;
# one still waiting for the lock is not switched to (here the lock held, then two choices: only the second runs)
echo disabled > "$T/usbmode"; : > "$T/log"; mkdir -p "$T/run/usb-mode.lock"; echo $$ > "$T/run/usb-mode.lock/pid"
um network >/dev/null 2>&1 & p1=$!
sleep 0.3; um file_transfer >/dev/null 2>&1 & p2=$!
sleep 0.3; rm -rf "$T/run/usb-mode.lock"; wait $p1 $p2
[ "$(grep -c '^usbgadget ' "$T/log")" = 1 ] && grep -qx "usbgadget file_transfer" "$T/log" || bad "two quick choices: $(tr '\n' '|' < "$T/log")"
[ "$(um)" = file_transfer ] || bad "two quick choices ended in $(um)"
[ -d "$T/run/usb-mode.lock" ] && bad "the switch's lock was left behind"
# (a lock whose holder is gone, killed mid-switch: taken over)
mkdir -p "$T/run/usb-mode.lock"; echo 999999 > "$T/run/usb-mode.lock/pid"; : > "$T/log"
um disabled >/dev/null 2>&1 && [ "$(um)" = disabled ] || bad "a stale lock blocked the switch: $(tr '\n' '|' < "$T/log")"
# a mode it doesn't know: nothing run, exit 2
: > "$T/log"; um serial >/dev/null 2>&1; r=$?
[ $r = 2 ] && [ ! -s "$T/log" ] || bad "usb-debug mode serial: exit $r, $(tr '\n' '|' < "$T/log")"
# usbgadget failing: an error, the mode as it was
echo disabled > "$T/usbmode"; : > "$T/log"
FAKE_UG_FAIL=1 um network >/dev/null 2>&1 && bad "usb-debug mode network said done when usbgadget failed"
grep -q "sshd" "$T/log" && bad "sshd started though the network mode failed"
[ "$(um)" = disabled ] || bad "a failed switch changed the mode"
# no usbgadget (not ROCKNIX's image): nothing to show, not ok
out=$(env -u BANANA_USBGADGET -u BANANA_SYSTEMCTL PATH="$T/bin:$PATH" BANANA_HW_CONF="$T/hw.conf" BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_USBGADGET="$T/none" sh "$L/usb-debug" mode) && bad "usb-debug mode with no usbgadget said ok"
[ -z "$out" ] || bad "usb-debug mode with no usbgadget printed '$out'"
# BananaOS's own image (no services mode): no ROCKNIX modes there
out=$(env -u BANANA_USBGADGET -u BANANA_SYSTEMCTL PATH="$T/bin:$PATH" BANANA_HW_CONF="$T/hw-own.conf" BANANA_DATA="$T/data" BANANA_RUN="$T/run" sh "$L/usb-debug" mode 2>/dev/null)
[ -z "$out" ] || bad "usb-debug mode on BananaOS's image printed '$out'"

# ---- usb-debug mode adb: adbd (Buildroot's android-tools, bundled by the sideload) on FunctionFS, in a gadget of its
# own beside usbgadget's (ROCKNIX's kernel has FunctionFS, its image no adbd). All on stand-ins: a made-up configfs and
# UDC under $T, BANANA_FFS for /dev/usb-ffs/adb, a stand-in mount and adbd; nothing of this PC's USB is touched.
# systemd-run's stand-in: the banana-adbd unit's command run in the background as systemd would (its pid kept for
# systemctl stop's stand-in); the others (usbgadget, the umount) waited for, as --pipe does
A=$T/adb; mkdir -p "$A/bin" "$A/cfs/usb_gadget" "$A/sys/class/udc/a600000.usb"
cat > "$A/bin/systemd-run" <<EOF
#!/bin/sh
echo "systemd-run \$*" >> "$T/log"
unit=; while [ \$# -gt 0 ] && [ "\$1" != -- ]; do case \$1 in --unit=*) unit=\${1#--unit=} ;; esac; shift; done; shift
case "\$1" in
*usbgadget) exec "\$@" ;;
esac
if [ "\$unit" = banana-adbd ]; then "\$@" > "$A/unit.out" 2>&1 & echo \$! > "$A/unit.pid"; exit 0; fi
exec "\$@"
EOF
cat > "$A/bin/systemctl" <<EOF
#!/bin/sh
echo "systemctl \$*" >> "$T/log"
[ "\$1 \$2" = "stop banana-adbd" ] && [ -f "$A/unit.pid" ] && { pkill -P "\$(cat "$A/unit.pid")" 2>/dev/null; kill "\$(cat "$A/unit.pid")" 2>/dev/null; rm -f "$A/unit.pid"; }
exit 0
EOF
# (mount: logged; mountpoint: nothing mounted. adbd's stand-in writes its descriptors: ep1 appears, as with FunctionFS)
printf '#!/bin/sh\necho "mount $*" >> "%s/log"\n' "$T" > "$A/bin/mount"
printf '#!/bin/sh\nexit 1\n' > "$A/bin/mountpoint"
# (umount: logged, FunctionFS's endpoints gone with it)
printf '#!/bin/sh\necho "umount $*" >> "%s/log"\nrm -f "$1"/ep*\n' "$T" > "$A/bin/umount"
printf '#!/bin/sh\n[ -n "$FAKE_ADBD_DEAD" ] && exit 1\n: > "$BANANA_FFS/ep0"; : > "$BANANA_FFS/ep1"; : > "$BANANA_FFS/ep2"\nexec sleep 30\n' > "$A/adbd"
chmod +x "$A/bin/"* "$A/adbd"
ua() { env -u BANANA_USBGADGET -u BANANA_SYSTEMCTL PATH="$A/bin:$T/bin:$PATH" BANANA_HW_CONF="$T/hw.conf" BANANA_DATA="$T/data" BANANA_RUN="$T/run" BANANA_USBGADGET_CONF="$T/ugconf" \
    BANANA_CONFIGFS="$A/cfs" BANANA_SYS="$A/sys" BANANA_FFS="$A/ffs" BANANA_ADBD="${UA_ADBD:-$A/adbd}" BANANA_USB_DRY=1 sh "$L/usb-debug" "$@"; }
G=$A/cfs/usb_gadget/banana-adb
# modes: adb offered only where adbd is
[ "$(ua modes)" = "file_transfer network adb disabled" ] || bad "usb-debug modes with adbd: '$(ua modes)'"
[ "$(UA_ADBD=$A/none ua modes)" = "file_transfer network disabled" ] || bad "usb-debug modes without adbd: '$(UA_ADBD=$A/none ua modes)'"
# network now; adb asked: usbgadget's mode off first, the gadget made (FunctionFS's adb instance, high speed: adbd's
# descriptors are full and high speed only), the unit started outside the menu's namespace, bound to the UDC
echo network > "$T/usbmode"; : > "$T/log"
ua mode adb > "$A/out" 2>&1 || bad "usb-debug mode adb failed: $(cat "$A/out")"
grep -qx "usbgadget disabled" "$T/log" || bad "mode adb: usbgadget's mode not turned off first: $(tr '\n' '|' < "$T/log")"
[ "$(cat "$G/UDC" 2>/dev/null)" = a600000.usb ] || bad "mode adb: the gadget isn't bound: '$(cat "$G/UDC" 2>/dev/null)' $(cat "$A/unit.out" 2>/dev/null)"
[ -d "$G/functions/ffs.adb" ] && [ -e "$G/configs/c.1/ffs.adb" ] || bad "mode adb: no ffs.adb function in the gadget's config"
[ "$(cat "$G/max_speed" 2>/dev/null)" = high-speed ] || bad "mode adb: max_speed isn't high-speed"
grep -q "^systemd-run .*--unit=banana-adbd.* -- /bin/sh -c " "$T/log" || bad "mode adb: adbd not started as its own unit: $(tr '\n' '|' < "$T/log")"
grep -q "^mount -t functionfs adb $A/ffs$" "$T/log" || bad "mode adb: FunctionFS not mounted at the instance: $(tr '\n' '|' < "$T/log")"
[ "$(ua mode)" = adb ] || bad "usb-debug mode reads '$(ua mode)' with adb up"
: > "$T/log"; ua mode adb >/dev/null 2>&1 || bad "mode adb a second time failed"
grep -q "banana-adbd\|usbgadget" "$T/log" && bad "mode adb again restarted it: $(tr '\n' '|' < "$T/log")"
grep -q "^ip \|^ifconfig \|^nmcli \|^connmanctl \|^iw \|^wpa_cli \|^rfkill " "$T/log" && bad "mode adb touched the network tools"
# adb to network: adbd's unit stopped, the gadget gone, then usbgadget's network
: > "$T/log"; ua mode network >/dev/null 2>&1 || bad "adb to network failed"
grep -qx "systemctl stop banana-adbd" "$T/log" || bad "adb to network: adbd not stopped: $(tr '\n' '|' < "$T/log")"
[ -d "$G" ] && bad "adb to network: the adb gadget is still there"
grep -qx "usbgadget network" "$T/log" && [ "$(ua mode)" = network ] || bad "adb to network: $(tr '\n' '|' < "$T/log")"
[ -f "$A/unit.pid" ] && bad "adb to network: the unit still runs"
grep -qx "umount $A/ffs" "$T/log" && [ ! -e "$A/ffs" ] || bad "adb to network: FunctionFS not unmounted: $(tr '\n' '|' < "$T/log")"
# adbd that dies before its endpoints: an error, nothing left bound or made
: > "$T/log"; FAKE_ADBD_DEAD=1 ua mode adb > "$A/out" 2>&1 && bad "mode adb said done with adbd dead"
[ -d "$G" ] && bad "a failed mode adb left its gadget"
# no adbd: refused, nothing switched
echo network > "$T/usbmode"; : > "$T/log"
UA_ADBD=$A/none ua mode adb >/dev/null 2>&1 && bad "mode adb without adbd said ok"
grep -q "usbgadget" "$T/log" && bad "mode adb without adbd switched usbgadget: $(tr '\n' '|' < "$T/log")"
ua mode disabled >/dev/null 2>&1

# ---- tune boot with the Thor's ROCKNIX profile: MGLRU, huge pages, the card; no sysctl, no zram ----
mkdir -p "$T/sys/kernel/mm/lru_gen" "$T/sys/kernel/mm/transparent_hugepage" "$T/sys/block/mmcblk0/queue" "$T/proc/sys/vm" "$T/sys/block/zram0"
echo 0 > "$T/sys/kernel/mm/lru_gen/min_ttl_ms"; echo "always defer [madvise] never" > "$T/sys/kernel/mm/transparent_hugepage/defrag"
echo "[none] mq-deadline kyber" > "$T/sys/block/mmcblk0/queue/scheduler"; echo 128 > "$T/sys/block/mmcblk0/queue/read_ahead_kb"
echo 0 > "$T/proc/sys/vm/overcommit_memory"; : > "$T/sys/block/zram0/disksize"
env BANANA_SYS="$T/sys" BANANA_PROC="$T/proc" BANANA_HW_CONF="$T/hw.conf" BANANA_RUN="$T/run" sh "$L/tune" boot
env BANANA_SYS="$T/sys" BANANA_PROC="$T/proc" BANANA_HW_CONF="$T/hw.conf" BANANA_RUN="$T/run" sh "$L/tune" zram
[ "$(cat "$T/sys/kernel/mm/lru_gen/min_ttl_ms")" = 1000 ] || bad "tune: MGLRU"
[ "$(cat "$T/sys/kernel/mm/transparent_hugepage/defrag")" = defer ] || bad "tune: huge pages"
[ "$(cat "$T/sys/block/mmcblk0/queue/scheduler")" = mq-deadline ] && [ "$(cat "$T/sys/block/mmcblk0/queue/read_ahead_kb")" = 1024 ] || bad "tune: the card"
[ "$(cat "$T/proc/sys/vm/overcommit_memory")" = 0 ] && [ ! -s "$T/sys/block/zram0/disksize" ] || bad "tune touched what ROCKNIX's memory manager owns"

# ---- update: ROCKNIX's releases not offered on this image (they'd take the menu away) ----
printf '#!/bin/sh\necho "rocknix-update $*" >> %s/log\n[ "$1" = check ] && echo 20270101\n' "$T" > "$T/bin/rocknix-update"; chmod +x "$T/bin/rocknix-update"
mkdir -p "$T/upd"
env -u BANANA_USBGADGET -u BANANA_SYSTEMCTL PATH="$T/bin:$PATH" BANANA_HW_CONF="$T/hw.conf" BANANA_DATA="$T/upd" BANANA_RUN="$T/run" sh "$L/update" check > "$T/check" 2>&1
grep -q '^state=current' "$T/check" || bad "update offered ROCKNIX's release: $(tr '\n' ' ' < "$T/check")"
grep -v '^HW_UPDATE' "$T/hw.conf" > "$T/hw-upd.conf"
env -u BANANA_USBGADGET -u BANANA_SYSTEMCTL PATH="$T/bin:$PATH" BANANA_HW_CONF="$T/hw-upd.conf" BANANA_DATA="$T/upd" BANANA_RUN="$T/run" sh "$L/update" check > "$T/check" 2>&1
grep -q '^state=newer' "$T/check" || bad "update without HW_UPDATE=local: $(tr '\n' ' ' < "$T/check")"

# ---- the installer on a made-up ROCKNIX checkout ----
R=$T/rocknix
B=$R/projects/ROCKNIX
mkdir -p "$B/devices/SM8550" "$B/packages/virtual/emulators" "$B/packages/ui/emulationstation/config/common" \
    "$B/packages/emulators/libretro/retroarch/patches"
printf '  ADDITIONAL_PACKAGES="gamepadcalibration openabl inputplumber"\n' > "$B/devices/SM8550/options"
# (every system Banana's emulators join, as ROCKNIX has them: rocknix-register.py fails on one it can't find, EXT-09)
printf '  add_emu_core nds melonds melonds-sa true\n  add_es_system nds\n' > "$B/packages/virtual/emulators/package.mk"
for s in gba nes famicom snes sfc gameandwatch gb gbc megadrive genesis mastersystem gamegear psx; do
    printf '  add_emu_core %s retroarch x true\n  add_es_system %s\n' $s $s >> "$B/packages/virtual/emulators/package.mk"
done
printf '<?xml version="1.0"?>\n<features>\n  <emulator name="retroarch" features="netplay">\n    <cores>\n    </cores>\n  </emulator>\n</features>\n' > "$B/packages/ui/emulationstation/config/common/es_features.cfg"
sh "$HERE/../tools/rocknix-banana.sh" "$R" SM8550 > "$T/inst.out" 2>&1 || bad "the installer failed: $(tail -n 3 "$T/inst.out")"
P=$B/packages/ui/banana-frontend
for f in sysstat pc-games run-pc usb-debug tune screenshot run-rocknix backlight handheld; do
    [ -f "$P/sources/libexec/$f" ] || bad "the installer didn't copy $f"
done
# (not the menu's own Steam sign-in, downloader and friends list: gone from the Thor, the owner 2026-11-23; its
# sign-ins got the owner's account flagged)
[ -e "$P/sources/libexec/steam" ] && bad "the installer copied the steam tool"
for f in bin/banana-perf themes/thor-oled.json themes/thor-white.json themes/thor-purple.json themes/thor-rainbow.json themes/thor-oled companions \
         rocknix-device rocknix-frontend hw.conf hw-thor.conf steam-thorbtn.py; do
    [ -e "$P/sources/$f" ] || bad "no sources/$f in the package"
done
[ -f "$P/system.d/essway.service.d/banana.conf" ] || bad "no essway drop-in"
# EXT-06: the image ships the Thor button's helper for Steam, and Steam.sh falls back to the image's copy
grep -q 'sources/steam-thorbtn.py .*/usr/share/banana/rocknix/' "$P/package.mk" || bad "EXT-06: package.mk doesn't install steam-thorbtn.py"
grep -q '/usr/share/banana/rocknix/steam-thorbtn.py' "$S/start_banana.sh" || bad "EXT-06: Steam.sh has no image copy of steam-thorbtn.py to fall back to"
# NET-03: ROCKNIX's sshd with BananaOS's settings in front: keys only, a password on ROCKNIX's USB network alone
grep -q '^ExecStart=-/usr/sbin/sshd -i -f /usr/share/banana/rocknix/sshd_config ' "$P/system.d/sshd@.service.d/banana.conf" 2>/dev/null ||
    bad "NET-03: no sshd drop-in with BananaOS's sshd_config"
grep -q 'sources/sshd_config .*/usr/share/banana/rocknix/' "$P/package.mk" || bad "NET-03: package.mk doesn't install sshd_config"
grep -q 'ExecStart=-/usr/sbin/sshd -i -f /storage/.config/banana/sshd_config ' "$HERE/sideload/sshd-banana.conf" &&
    grep -q 'put sshd_config "$C/banana/sshd_config"' "$HERE/sideload/banana-kit-apply" || bad "NET-03: the sideload kit doesn't install sshd's settings"
SC=$S/sshd_config
[ "$(grep -v '^#' "$SC" | head -n 3 | tr '\n' ' ')" = "PasswordAuthentication no KbdInteractiveAuthentication no Include /etc/ssh/sshd_config " ] ||
    bad "NET-03: sshd_config doesn't turn passwords off before ROCKNIX's own"
# (with an OpenSSH sshd on this computer, or SSHD=<path>: the settings sshd works out for each kind of connection)
SSHD=${SSHD:-$(command -v sshd || ls /usr/sbin/sshd 2>/dev/null)}
if [ -n "$SSHD" ] && command -v ssh-keygen >/dev/null; then
    mkdir -p "$T/sshd"; ssh-keygen -q -t ed25519 -N '' -f "$T/sshd/hk" >/dev/null
    # ROCKNIX's own (openssh/package.mk): root logins, passwords left at OpenSSH's default
    printf 'PermitRootLogin yes\nStrictModes no\n' > "$T/sshd/rocknix"
    sed "s|^Include .*|Include $T/sshd/rocknix|" "$SC" > "$T/sshd/config"
    pw() { "$SSHD" -T -f "$T/sshd/config" -h "$T/sshd/hk" -C "user=root,host=x,laddr=$1,addr=$2,lport=22" 2>&1 | sed -n 's/^passwordauthentication //Ip'; }	# (OpenSSH 10 prints its keys capitalised)
    [ "$(pw 169.254.170.2 169.254.170.1)" = yes ] || bad "NET-03: no password on ROCKNIX's USB network: $(pw 169.254.170.2 169.254.170.1)"
    [ "$(pw 192.168.1.20 192.168.1.66)" = no ] || bad "NET-03: a password from the Wi-Fi: $(pw 192.168.1.20 192.168.1.66)"
    [ "$(pw 192.168.1.20 169.254.170.5)" = no ] || bad "NET-03: a password for a USB-network address reaching the Wi-Fi one"
    [ "$(pw 169.254.170.2 192.168.1.66)" = no ] || bad "NET-03: a password from the Wi-Fi to the USB address"
    "$SSHD" -T -f "$T/sshd/config" -h "$T/sshd/hk" -C "user=root,host=x,laddr=1.2.3.4,addr=1.2.3.5,lport=22" | grep -qix 'permitrootlogin yes' ||
        bad "NET-03: ROCKNIX's own settings not read (Include)"
fi
grep -q '^Delegate=yes' "$P/system.d/bananasway.service" || bad "bananasway doesn't delegate its control group"
[ -f "$B/packages/emulators/libretro/retroarch/patches/1001-banana-alsa-config-reread.patch" ] || bad "no RetroArch patch"
grep -q 'banana-frontend' "$B/devices/SM8550/options" || bad "banana-frontend not in ADDITIONAL_PACKAGES"
# (a second run leaves the same)
(cd "$B" && find . -type f | sort | xargs md5sum) > "$T/first.sum"
sh "$HERE/../tools/rocknix-banana.sh" "$R" SM8550 >/dev/null 2>&1
(cd "$B" && find . -type f | sort | xargs md5sum) | diff -q - "$T/first.sum" >/dev/null || bad "a second installer run changed the checkout"
bash -n "$S/rocknix-frontend" || bad "rocknix-frontend doesn't parse"
sh -n "$S/rocknix-device" || bad "rocknix-device doesn't parse"
# the Apps tab's Steam tile (start_banana.sh writes apps/Steam.sh; the menu runs it as a game and waits for it): it
# waits for Steam's unit to end - with Steam nested in sway the menu stays up, and a launch that returned at once
# had the menu take the top screen back over Steam within 3 s
sed -n "/apps\/Steam.sh.new\" <<'EOF2'/,/^EOF2/p" "$S/start_banana.sh" > "$T/Steam.sh"
grep -q 'systemd-run --unit=steam-launch' "$T/Steam.sh" || bad "Steam.sh: no steam-launch unit ($(wc -l < "$T/Steam.sh") lines read)"
grep 'steam-launch' "$T/Steam.sh" | grep -q -- '--wait' || bad "Steam.sh doesn't wait for Steam"
grep 'steam-launch' "$T/Steam.sh" | grep -q -- '--no-block' && bad "Steam.sh returns before Steam ends (--no-block)"
[ $fail = 0 ] && echo "rocknix thor: all passed"
exit $fail
