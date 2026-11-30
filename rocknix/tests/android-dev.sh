#!/bin/sh
# banana-android puts back what Waydroid changes in /dev: the modes it chmods to 777, and the links to binderfs it
# adds; links that were there before stay.
HERE=$(cd "$(dirname "$0")/.." && pwd)
B=$HERE/android/banana-android
fail=0
T=$(mktemp -d); D=$T/dev; mkdir -p "$D/dri" "$D/net" "$T/run"
touch "$D/dri/renderD128" "$D/dri/card0" "$D/fb0" "$D/video0" "$D/uhid" "$D/net/tun"
chmod 666 "$D/dri/renderD128"; chmod 660 "$D/dri/card0" "$D/fb0" "$D/video0"; chmod 600 "$D/uhid"; chmod 666 "$D/net/tun"
ln -s /dev/binderfs/binder-control "$D/binder-control"     # was there before: stays
ln -s /proc/self/fd "$D/fd"
lib() { BA_DEV=$D BA_RUN=$T/run BA_LIB=1 sh -c ". '$B'; $1"; }
lib save_dev_state
chmod 777 "$D/dri/renderD128" "$D/dri/card0" "$D/fb0" "$D/video0"
ln -s /dev/binderfs/anbox-binder "$D/anbox-binder"
lib save_dev_state      # a second start must not record the 777s
lib restore_dev_state
m() { stat -c %a "$D/$1"; }
[ "$(m dri/renderD128)" = 666 ] && [ "$(m dri/card0)" = 660 ] && [ "$(m fb0)" = 660 ] && [ "$(m video0)" = 660 ] ||
    { echo "FAIL android-dev: modes not restored: $(m dri/renderD128) $(m dri/card0) $(m fb0) $(m video0)"; fail=1; }
[ ! -e "$D/anbox-binder" ] && [ ! -L "$D/anbox-binder" ] || { echo "FAIL android-dev: Waydroid's link left"; fail=1; }
[ -L "$D/binder-control" ] && [ -L "$D/fd" ] || { echo "FAIL android-dev: a link that was there before was removed"; fail=1; }
[ ! -e "$T/run/devmodes" ] || { echo "FAIL android-dev: devmodes not cleared"; fail=1; }
rm -rf "$T"
[ $fail = 0 ] && echo "android-dev: all passed"
exit $fail
