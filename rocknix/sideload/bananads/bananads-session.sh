#!/bin/sh
# BananaDS on ROCKNIX (AYN Thor): its KMS frontend needs DRM master. sway is NOT stopped: the game gets a VT of its
# own (in graphics mode, so the console doesn't draw or modeset), seatd takes DRM master from sway on the switch, and
# sway keeps the panels lit as they are. BananaDS takes them in the same mode (no modeset) and leaves its last
# picture up when it quits (BANANADS_KMS_KEEP=1: CLOSEFB); switching back gives the panels to sway again. Stopping
# sway instead cycled both panels off and on two or three times a game, and the Thor's command-mode top panel wedged
# after ~25 such cycles (2026-11-14).
#   bananads-session.sh <rom>          (run detached by bananads.sh)
D=/storage/bananads
L=$D/logs
mkdir -p $L $D/saves $D/states
ROM="$1"
VT=${BANANADS_VT:-12}
echo "$(date) start: $ROM" > $L/session.log
# the panels' health first: a wedged DSI command path must not be driven further
E=$(dmesg | grep -c -E "frame done timeout|tx failed|failed wait_for_idle")
if [ "$E" -gt 0 ]; then
    echo "refusing: $E DSI/DPU errors in dmesg (the panel may be wedged; reboot first)" >> $L/session.log
    exit 1
fi
OLDVT=$(fgconsole 2>/dev/null || echo 1)
python3 $D/vtswitch.py to $VT $OLDVT >> $L/session.log 2>&1 || { echo "can't switch to tty$VT" >> $L/session.log; exit 1; }
echo "on tty$VT (from tty$OLDVT)" >> $L/session.log
# the Thor: the top panel DSI-2, the bottom one's touchscreen on 98c000.i2c; the panels are portrait (kms.rotate auto)
export BANANADS_TOP=DSI-2 BANANADS_TOUCH=98c000.i2c BANANADS_FRONTEND=kms BANANADS_KMS_KEEP=1
export BANANADS_DATA=$D BANANADS_LOGDIR=$L BANANADS_SAVE_DIR=$D/saves BANANADS_STATE_DIR=$D/states
export BANANADS_BIOS=/storage/roms/bios BANANADS_LOG_FILE=$L/bananads.log
export DSFLIP_SHADER_DIR=$D/shaders MESA_SHADER_CACHE_DIR=$D/.cache
# the cheats (BananaDS's Cheats page, and BananaOS' through banana-cheats, which looks in the same places): the user's
# RetroArch .cht files in roms/cheats/nds, then the DS cheats ROCKNIX ships (libretro-database, its overlay in /tmp);
# bananads.conf's own cheats.* lines win (the environment would win over them)
grep -qs '^[[:space:]]*cheats\.retroarch_dir' $D/bananads.conf || export BANANADS_CHEATS_RETROARCH_DIR=/storage/roms/cheats/nds
grep -qs '^[[:space:]]*cheats\.system_dir' $D/bananads.conf || export BANANADS_CHEATS_SYSTEM_DIR="/tmp/database/cht/Nintendo - Nintendo DS"
[ -f $L/bananads.log ] && mv -f $L/bananads.log $L/bananads.1.log
# the RetroAchievements account from the BananaOS menu's setup (banana/accounts.conf), for BananaDS's achievements, as
# run-bananads gives it on the RG DS. Read here, inside the game's unit, so the password is never on a command line
# (BANANA_ACCOUNTS: the tests' stand-in)
A=${BANANA_ACCOUNTS:-/storage/.config/banana-data/banana/accounts.conf}
if [ -f "$A" ]; then
    u=$(sed -n '/^ra_user=/{s///p;q}' "$A"); w=$(sed -n '/^ra_password=/{s///p;q}' "$A")
    [ -n "$u" ] && export BANANADS_RA_USER="$u" BANANADS_RA_PASSWORD="$w"
fi
# anything else for one run: KEY=value lines in bananads.env
if [ -f $D/bananads.env ]; then
    while IFS= read -r line; do
        case "$line" in BANANADS_*=*|MELONDS_*=*) export "$line" ;; esac
    done < $D/bananads.env
fi
# BANANADS_DRM_DEBUG=1 (a test): the kernel's KMS and atomic messages for this run, in logs/drm.log
DBG=/sys/module/drm/parameters/debug
[ "$BANANADS_DRM_DEBUG" = 1 ] && { dmesg -c > /dev/null; echo 0x14 > $DBG; }
# BANANADS_BIN: another build for a test run (e.g. bananads-wide), else the installed one
${BANANADS_TIMEOUT:+timeout $BANANADS_TIMEOUT} ${BANANADS_BIN:-$D/bananads} "$ROM" >> $L/session.log 2>&1
echo "exit $?" >> $L/session.log
[ "$BANANADS_DRM_DEBUG" = 1 ] && { echo 0 > $DBG; dmesg > $L/drm.log; }
python3 $D/vtswitch.py back $VT $OLDVT >> $L/session.log 2>&1 || chvt $OLDVT
# the BananaOS menu (bananasway) doesn't redraw its bottom window after the switch back (it stayed black, 2026-11-14):
# restarted only when BANANADS_RESTART_MENU=1: since 2026-11-14 banana-ui moves its bottom window back to DSI-1 itself (sway put it on a hidden workspace during the VT switch; joar-d4's fix)
[ "${BANANADS_RESTART_MENU:-0}" = 1 ] && systemctl -q is-active bananasway.service && systemctl restart bananasway.service >> $L/session.log 2>&1
echo "$(date) back on tty$OLDVT; DSI/DPU errors now: $(dmesg | grep -c -E 'frame done timeout|tx failed|failed wait_for_idle')" >> $L/session.log
