# Settings > System > Updates on ROCKNIX's sideload (rocknix/sideload/README.md, "Updates from the card"), with the
# update script itself (its sideload branch: hw.conf HW_SERVICES=systemd, a stand-in /storage/.banana): a package in
# banana/updates is offered as "Install Banana <version> from the card" on the Update page and A twice stages it in
# .banana/new; Previous version is there only when .banana/prev holds a version, and A twice asks for it at the
# restart. (Sourced by run.sh after setup-thor.sh: ts_run, ts_check, ts_not and $TS are its.)
SL=$TS/sideload; rm -rf "$SL" "$TS/data/updates"; mkdir -p "$SL/root/etc/banana" "$SL/bin" "$TS/data/updates"
echo 0.5.3 > "$SL/root/etc/banana/version"
printf 'HW_SERVICES=systemd\nHW_UPDATE=local\n' > "$TS/hw-rx.conf"
tu_run() {
    n=$1; scr=$2; shift 2
    ts_run "$n" "$scr" BANANA_ROCKNIX=1 BANANA_SIDELOAD="$SL" BANANA_HW_CONF="$TS/hw-rx.conf" BANANA_ARCH=aarch64 BANANA_VERSION=0.5.3 \
        BANANA_DATA="$TS/data" BANANA_UPDATE_FREE_KB=9999999 BANANA_UPDATE="$HERE/../system/rootfs/usr/libexec/banana/update" "$@"
}
# a package (tools/rocknix-sideload.sh package of a small staged root/ + kit/)
tu_pkg() {
    d=$TS/pkgsrc; rm -rf "$d"; mkdir -p "$d/root/usr/bin" "$d/root/etc/banana" "$d/kit"
    printf '#!/bin/sh\n' > "$d/root/usr/bin/banana-ui"; chmod 755 "$d/root/usr/bin/banana-ui"; echo "$1" > "$d/root/etc/banana/version"
    cp "$HERE/../rocknix/sideload/banana-swap" "$d/kit/"
    bash "$HERE/../tools/rocknix-sideload.sh" package "$TS/data/updates/banana-rocknix-$1.sideload.tar" --from "$d" >/dev/null 2>&1 ||
        { echo "FAIL thor updates: package $1"; fail=1; }
    rm -rf "$d"
}
# no previous version: no Previous version row; one there: the row, after Update check
tu_run upd-noprev "home 0; rows Updates"
ts_check upd-noprev "rows Updates: Update|Test versions=Included,Left out|Update check=When asked,Daily$"
mkdir -p "$SL/prev/root/etc/banana"; echo 0.5.2 > "$SL/prev/root/etc/banana/version"
tu_run upd-prev "home 0; rows Updates"
ts_check upd-prev "rows Updates: Update|Test versions=Included,Left out|Update check=When asked,Daily|Previous version$"
# the Update page with an older and a newer package: the newer one selected as it opens, offered as an install from the
# card; A twice stages it (the update script's apply), the page then offers the restart
tu_pkg 0.5.2; tu_pkg 0.5.4
tu_run upd-page "home 0; section Updates; press a; upstate; shot upd-page; press a; upstate; press a; sleep 2500; upstate; shot upd-done"
ts_check upd-page 'upstate: .* packages 2 .* pick "Install Banana 0.5.4 from the card" picktag "Newer"'
ts_check upd-page 'upstate: .* pick "Install Banana 0.5.4 from the card" picktag "Press A again"'
ts_check upd-page 'upstate: .* status "done 0.5.4"'
[ "$(cat "$SL/new/root/etc/banana/version" 2>/dev/null)" = 0.5.4 ] || { echo "FAIL thor updates: 0.5.4 wasn't staged in .banana/new"; fail=1; }
[ "$(cat "$SL/root/etc/banana/version")" = 0.5.3 ] || { echo "FAIL thor updates: the running root was changed"; fail=1; }
# the older one, the row above it: "Older"
tu_run upd-older "home 0; section Updates; press a; press up; upstate"
ts_check upd-older 'upstate: .* pick "Install Banana 0.5.2 from the card" picktag "Older"'
# Y deletes a package from the card (a .sideload.tar too)
tu_run upd-del "home 0; section Updates; press a; press up; press y; press y; upstate"
[ -e "$TS/data/updates/banana-rocknix-0.5.2.sideload.tar" ] && { echo "FAIL thor updates: Y didn't delete the .sideload.tar"; fail=1; }
ts_check upd-del 'upstate: .* packages 1 '
# Previous version: A twice asks the update script (switch: .banana/rollback, the staged update dropped), then restarts
# (settings result 5: REBOOT)
tu_run upd-switch "home 0; section Updates; press down; press down; press down; rowstate; press a; press right; press a"
ts_check upd-switch "rowstate: row sel=[0-9]* Updates|Previous version|switch"
ts_check upd-switch "press a: settings result 5$"
[ -e "$SL/rollback" ] || { echo "FAIL thor updates: Previous version didn't ask for the rollback"; fail=1; }
[ -e "$SL/new" ] && { echo "FAIL thor updates: Previous version left the staged update"; fail=1; }
rm -rf "$SL" "$TS/data/updates" "$TS/hw-rx.conf"
