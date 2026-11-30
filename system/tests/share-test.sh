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

[ $fail = 0 ] && echo "share: all checks passed"
exit $fail
