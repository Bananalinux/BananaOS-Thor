#!/bin/sh
# usr/libexec/banana/share's configuration with stand-ins (no server started): native (ksmbd) and ROCKNIX's Samba
# (HW_SERVICES=systemd). The login: a password made for this card and kept, not one every handheld shares (NET-06).
HERE=$(cd "$(dirname "$0")/.." && pwd)
SH=$HERE/rootfs/usr/libexec/banana/share
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; fail=0
bad() { echo "FAIL share: $*"; fail=1; }
mkdir -p "$T/bin" "$T/run" "$T/data"
for t in modprobe ksmbd.mountd ksmbd.control; do printf '#!/bin/sh\nexit 0\n' > "$T/bin/$t"; done
# (ksmbd.adduser: the name and password it was given)
printf '#!/bin/sh\nfor a; do p=$q; q=$a; done\necho "$p $q" > "%s/adduser"\n' "$T" > "$T/bin/ksmbd.adduser"
printf '#!/bin/sh\nexit 1\n' > "$T/bin/pidof"; chmod +x "$T/bin/"*
share() { env PATH="$T/bin:$PATH" BANANA_RUN="$T/run" BANANA_DATA="$T/data" BANANA_HW_CONF=/nonexistent SHARE_LOCKED=1 BANANA_LIBEXEC="$T/bin" \
    sh "$SH" "$@" >/dev/null 2>&1; }
pw() { sed -n 's/^smb_password = //p' "$T/data/accounts.conf"; }

# NET-06: a fresh card: not banana/linux, but a password made once, kept in accounts.conf, the same at the next start
printf 'ra_user = x' > "$T/data/accounts.conf"	# (a last line with no newline, as a computer may leave it)
share up
p=$(pw)
[ -n "$p" ] && [ "$p" != linux ] && [ ${#p} -ge 10 ] || bad "NET-06: the share's password on a fresh card: '$p'"
[ "$(cat "$T/adduser" 2>/dev/null)" = "$p banana" ] || bad "NET-06: ksmbd was given: $(cat "$T/adduser" 2>/dev/null)"
grep -qx 'ra_user = x' "$T/data/accounts.conf" || bad "NET-06: the password was run onto the file's last line: $(cat "$T/data/accounts.conf")"
share up; [ "$(pw)" = "$p" ] && [ "$(grep -c smb_password "$T/data/accounts.conf")" = 1 ] || bad "NET-06: a second start made another password"
# one chosen in Settings is kept
printf 'smb_user = me\nsmb_password = "my pass"\n' > "$T/data/accounts.conf"
share up; [ "$(cat "$T/adduser")" = "my pass me" ] || bad "NET-06: the chosen login: $(cat "$T/adduser")"
[ "$(grep -c smb_password "$T/data/accounts.conf")" = 1 ] || bad "NET-06: a password added beside the chosen one"

# NET-02: ROCKNIX (HW_SERVICES=systemd): not ROCKNIX's smb.conf (every login a guest who is root, /storage/.config and
# /storage/.update writable) but the menu's two shares with this card's login; ROCKNIX's own kept beside it
R=$T/rocknix; mkdir -p "$R/bin" "$R/data"
printf 'HW_SERVICES=systemd\n' > "$R/hw.conf"
printf '[global]\n  map to guest = Bad User\n  guest account = root\n[config]\n  path = /storage/.config\n  public = yes\n  writeable = yes\n' > "$R/smb.conf"
cp "$R/smb.conf" "$R/smb.orig"
printf '#!/bin/sh\necho "systemctl $*" >> "%s/log"\n' "$R" > "$R/bin/systemctl"
printf '#!/bin/sh\nread a; read b; echo "smbpasswd $* $a $b" >> "%s/log"\n' "$R" > "$R/bin/smbpasswd"; chmod +x "$R/bin/"*
rshare() { env PATH="$R/bin:$PATH" BANANA_RUN="$T/run" BANANA_DATA="$R/data" BANANA_HW_CONF="$R/hw.conf" SHARE_LOCKED=1 \
    BANANA_SMB_CONF="$R/smb.conf" BANANA_SMB_CACHE="$R/cache" sh "$SH" "$@" >/dev/null 2>&1; }
rshare up
cmp -s "$R/smb.orig" "$R/smb.conf.rocknix" || bad "NET-02: ROCKNIX's smb.conf wasn't kept"
c=$(cat "$R/smb.conf")
grep -q '^\[config\]\|/storage/.config *$\|/storage/.update\|guest account = root\|Bad User\|wide links = yes' "$R/smb.conf" && bad "NET-02: ROCKNIX's guest-as-root shares are still there: $c"
[ "$(grep '^\[' "$R/smb.conf" | tr '\n' ' ')" = "[global] [banana] [roms] " ] || bad "NET-02: the shares: $(grep '^\[' "$R/smb.conf" | tr '\n' ' ')"
grep -q '^  map to guest = Never' "$R/smb.conf" && [ "$(grep -c '^  valid users = root' "$R/smb.conf")" = 2 ] || bad "NET-02: the shares don't ask for the login: $c"
grep -q "username map = $R/cache/banana.map" "$R/smb.conf" && [ "$(cat "$R/cache/banana.map")" = "root = banana" ] || bad "NET-02: the name banana isn't mapped to root"
p=$(sed -n "s/^smb_password = //p" "$R/data/accounts.conf"); [ -n "$p" ] && [ "$p" != linux ] && grep -qx "smbpasswd -s -a root $p $p" "$R/log" || bad "NET-02: Samba's password isn't this card's: $(cat "$R/log")"
[ "$(grep -c '^  veto files = .*\*accounts.conf/.*\*account.config/' "$R/smb.conf")" = 2 ] || bad "NET-02: the secrets aren't vetoed"
grep -q '^systemctl restart nmbd smbd$' "$R/log" || bad "NET-02: Samba wasn't restarted"
# a second start keeps the first ROCKNIX copy; Guest: anyone, no password
echo 'share_login = guest' > "$R/data/settings.conf"; : > "$R/log"; rshare restart
cmp -s "$R/smb.orig" "$R/smb.conf.rocknix" || bad "NET-02: a second start replaced the kept ROCKNIX smb.conf"
grep -q '^  map to guest = Bad User' "$R/smb.conf" && [ "$(grep -c '^  guest ok = yes' "$R/smb.conf")" = 2 ] || bad "NET-02: Guest mode: $(cat "$R/smb.conf")"
grep -q '^\[config\]' "$R/smb.conf" && bad "NET-02: Guest mode shares /storage/.config"
# the image's and the sideload's boot scripts write it again (ROCKNIX's UI may have left its own)
grep -q 'share" restart' "$HERE/../rocknix/packages/ui/banana-frontend/sources/099-banana-frontend" || bad "NET-02: 099-banana-frontend doesn't rewrite smb.conf at boot"
grep -q 'share restart' "$HERE/../rocknix/sideload/099-banana" || bad "NET-02: the sideload's 099-banana doesn't rewrite smb.conf at boot"

# SYS-09 / AUX-03 (Buildroot, ksmbd): the beta password, the Steam token and the Steam home and downloader vetoed with
# the other secrets, in every share (sd2's is a copy of banana's)
echo 'share_login = guest' > "$T/data/settings.conf"; share up
v=$(sed -n 's/^[[:space:]]*veto files = //p' "$T/run/ksmbd.conf")
for s in host_key_ed25519 accounts.conf ra.token wifi.conf nas.conf nas.key .beta account.config 'pc?steam?home*' 'pc?steam?DepotDownloader*'; do
    case $v in */\*$s/*) ;; *) bad "SYS-09/AUX-03: '$s' is not vetoed: $v" ;; esac
done

[ $fail = 0 ] && echo "share: all checks passed"
exit $fail
