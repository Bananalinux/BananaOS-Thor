# The AYN Thor's UX pass of 2026-12 (docs/ux/UX-REVIEW-2026-12.md): the fixes it made, each checked here. Sourced by
# run.sh ($OUT, $HERE and $fail are its), or alone by tests/thor-run.sh ux. At the Thor's screens with BANANA_BOARD=thor,
# as ROCKNIX's frontend (BANANA_ROCKNIX: the owner's Thor), on a fixture of its own ($Tux); PNGs and logs $OUT/thor-ux-*.
Tux=$OUT/thor-ux-fx
rm -rf "$Tux"; "$HERE/tests/fixture.sh" "$Tux" >/dev/null
mkdir -p "$Tux/run" "$Tux/ds" "$Tux/libexec"
[ ! -f "$Tux/data/settings.conf" ] || sed -i '/^theme *=/d' "$Tux/data/settings.conf"
touch "$Tux/data/setup-done"
printf '#!/bin/sh\n[ "$1" = caps ] && echo "fan leds"\nexit 0\n' > "$Tux/handheld"; chmod +x "$Tux/handheld"
# tux_run <name> <script> [VAR=value ...]: the log in $OUT/thor-ux-<name>.log
tux_run() {
    n=$1; scr=$2; shift 2
    env BANANA_BOARD=thor BANANA_ROCKNIX=1 BANANA_THEMES="$HERE/../system/rootfs/usr/share/banana/themes" BANANA_WIFI="$HERE/tests/fake-wifi.sh" \
        FAKE_WIFI_CONF="$Tux/data/wifi.conf" BANANA_RUN="$Tux/run" BANANA_DS_ROOT="$Tux/ds" BANANA_SCRAPE=/bin/true BANANA_RA_CHECK=0 \
        BANANA_HANDHELD="$Tux/handheld" BANANA_LIBEXEC="$Tux/libexec" BANANA_NOW=1767225600 "$@" \
        "$HERE/banana-ui" --headless "$OUT/thor-ux-" --size 1440x1080 --screens 1920x1080,1240x1080 --assets "$HERE/assets/rnds" \
        --splash "$HERE/assets/splash" --banana "$HERE/assets/banana" --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
        --roms "$Tux/roms" --data "$Tux/data" --script "$scr" 2> "$OUT/thor-ux-$n.log" || { echo "FAIL thor-ux: banana-ui ($n) exited $?"; fail=1; }
}
tux_check() { grep -q -- "$2" "$OUT/thor-ux-$1.log" || { echo "FAIL thor-ux ($1): no '$2'"; fail=1; }; }
tux_not() { if grep -q -- "$2" "$OUT/thor-ux-$1.log"; then echo "FAIL thor-ux ($1): '$2'"; fail=1; fi; }

# UX-01: a game whose launcher fails at once (no core, no emulator, a Steam game not on the card) is said on the top
# screen when the menu comes back; it came back silently, the reason only in the log. Not a game that ran a while, one
# quit from the menu (143: TERM), one that ended well, or one whose launcher posted its own notice
tux_run fail "home 0; wait 2400; gameended 1 1 Banana Kart DS; settle; shot fail"
tux_check fail "notice: Banana Kart DS didn't start"
tux_run failok "gameended 1 0 Peel Quest; gameended 600 1 Peel Quest; gameended 2 143 Peel Quest"
[ "$(grep -c 'notice: none' "$OUT/thor-ux-failok.log")" = 3 ] || { echo "FAIL thor-ux (failok): a game that ended well, ran 10 minutes or was quit was said not to start"; fail=1; }
# (the launcher's own notice: notify run from the game's processes, BANANA_ROM set, leaves the mark the menu reads; one
# from anything else doesn't)
BANANA_RUN="$Tux/run" BANANA_NOW=1767225600 sh "$HERE/../system/rootfs/usr/libexec/banana/notify" "Download done"
[ ! -e "$Tux/run/game-notified" ] || { echo "FAIL thor-ux (failown): a notice from outside the game counted as the launcher's"; fail=1; }
BANANA_ROM=/roms/x.artemis BANANA_RUN="$Tux/run" BANANA_NOW=1767225600 sh "$HERE/../system/rootfs/usr/libexec/banana/notify" "Artemis isn't installed"
tux_run failown "gameended 1 1 Artemis"
tux_check failown "notice: none"
rm -rf "$Tux/run/notices" "$Tux/run/game-notified"

# UX-02: Bshare's page calls the Thor what LocalSend's apps list it as ("AYN Thor", bshare.cpp), not "RG DS Plus";
# a DS name the owner set still wins
tux_run bsname "bsharename"
tux_check bsname "bsharename: AYN Thor"

# UX-03: Network > Wi-Fi's help says "Off" only when Wi-Fi is switched off (it said "Wi-Fi: Off" over the switch's own
# "Wi-Fi on" with no wlan0 seen)
tux_run wifihelp "press start; section Network; settle; rowstate; rowhelp"
tux_check wifihelp "rowstate: .*|Wi-Fi|wifi|"
# (switched on: anything but "Off" - "Not connected" here, "Connected: <address>" on a PC with its own wlan0 up)
tux_check wifihelp "rowhelp: Wi-Fi: "
tux_not wifihelp "rowhelp: Wi-Fi: Off\."
echo "wifi = off" >> "$Tux/data/settings.conf"
tux_run wifioff "press start; section Network; settle; rowhelp"
tux_check wifioff "rowhelp: Wi-Fi: Off\."
sed -i '/^wifi *=/d' "$Tux/data/settings.conf"

# UX-02 (the owner, 2026-12-01: option a): Settings > Nintendo DS's Emulator row only when there is a choice. As
# ROCKNIX's frontend the choices are the game page's own (rocknix-options rows nds -): the sideload's
# emulators-extra.conf leaves BananaDS alone, so no row (it offered DraStic, showed it by default, and BananaDS started
# all the same). With DraStic offered beside BananaDS (an extras list that doesn't hide it), and on the RG DS, the row
# is there; with neither of the two it names (ROCKNIX's own melonDS list alone), it isn't
RXO="BANANA_ROCKNIX_OPTIONS=$HERE/../system/rootfs/usr/libexec/banana/rocknix-options ROCKNIX_SETTINGS=$Tux/system.cfg ROCKNIX_LOCK=$Tux/rxlock ROCKNIX_ES_SYSTEMS=$HERE/../rocknix/tests/es_systems.cfg ROCKNIX_ES_FEATURES=$HERE/../rocknix/tests/es_features.cfg"
: > "$Tux/system.cfg"
# shellcheck disable=SC2086 # ($RXO: several VAR=value words)
tux_run dsone "rows Nintendo DS; press start; section Nintendo DS; settle; shot dsone" $RXO ROCKNIX_ES_EXTRA="$HERE/../rocknix/sideload/emulators-extra.conf"
tux_check dsone "rows Nintendo DS: "
tux_not dsone "rows Nintendo DS: .*Emulator="
# shellcheck disable=SC2086
printf 'nds bananads bananads-sa default\nnds drastic drastic-sa\n' > "$Tux/extras-both.conf"
tux_run dsmany "rows Nintendo DS" $RXO ROCKNIX_ES_EXTRA="$Tux/extras-both.conf"
tux_check dsmany "rows Nintendo DS: .*Emulator="
# shellcheck disable=SC2086
tux_run dsnone "rows Nintendo DS" $RXO ROCKNIX_ES_EXTRA="$Tux/no-extras.conf"
tux_not dsnone "rows Nintendo DS: .*Emulator="
tux_run dsrgds "rows Nintendo DS" BANANA_BOARD=rgds	# (the RG DS family: SuperDrastic and BananaDS, the row as ever)
tux_check dsrgds "rows Nintendo DS: .*Emulator="
# (a game set to DraStic before, in ROCKNIX's settings: it starts BananaDS, as run-rocknix asks rocknix-options)
printf 'nds["Peel Quest.nds"].emulator=drastic\nnds["Peel Quest.nds"].core=drastic-sa\n' > "$Tux/system.cfg"
r=$(env $RXO ROCKNIX_ES_EXTRA="$HERE/../rocknix/sideload/emulators-extra.conf" python3 -I "$HERE/../system/rootfs/usr/libexec/banana/rocknix-options" resolve nds "Peel Quest.nds" drastic drastic-sa 2>&1)
[ "$r" = "bananads bananads-sa" ] || { echo "FAIL thor-ux (dsstale): a game set to DraStic resolves to '$r', not BananaDS"; fail=1; }
# (and its page says so: the game's Emulator row shows what starts, not "drastic: drastic-sa (not installed)")
r=$(env $RXO ROCKNIX_ES_EXTRA="$HERE/../rocknix/sideload/emulators-extra.conf" python3 -I "$HERE/../system/rootfs/usr/libexec/banana/rocknix-options" rows nds "Peel Quest.nds" 2>&1 | head -n 1)
case $r in "emulator	Emulator	"*"		As the system's (BananaDS)	"*) ;; *) echo "FAIL thor-ux (dsstale): the game's page shows a hidden emulator: $(printf '%s' "$r" | cut -c1-160)"; fail=1 ;; esac
case $r in *"not installed"*) echo "FAIL thor-ux (dsstale): the game's page lists DraStic as not installed"; fail=1 ;; esac
# (the same with no core saved, as some of ROCKNIX's paths write it)
printf 'nds["Peel Quest.nds"].emulator=drastic\n' > "$Tux/system.cfg"
r=$(env $RXO ROCKNIX_ES_EXTRA="$HERE/../rocknix/sideload/emulators-extra.conf" python3 -I "$HERE/../system/rootfs/usr/libexec/banana/rocknix-options" rows nds "Peel Quest.nds" 2>&1 | head -n 1)
case $r in *"not installed"*) echo "FAIL thor-ux (dsstale): a game set to DraStic with no core shows it as not installed"; fail=1 ;; esac
: > "$Tux/system.cfg"
