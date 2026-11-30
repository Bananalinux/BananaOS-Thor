#!/bin/sh
# usr/libexec/banana/backup on a made-up card: saves, states and banana/'s settings in one tar (logs, caches, reports
# and earlier backups out), the three newest kept, a notice posted; restore puts a changed save and setting back and
# refuses an archive that holds anything else.
HERE=$(cd "$(dirname "$0")/.." && pwd)
X=$HERE/rootfs/usr/libexec/banana/backup
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0; bad() { echo "FAIL backup: $*"; fail=1; }
C=$T/card; mkdir -p "$C/saves/gba" "$C/states" "$C/banana/logs" "$C/banana/cache" "$C/banana/companions" "$C/roms/gba" "$T/lib" "$T/run"
echo save1 > "$C/saves/gba/a.sav"; echo state1 > "$C/states/a.st"; echo "theme = dark" > "$C/banana/settings.conf"
echo c > "$C/banana/companions/x.json"; echo log > "$C/banana/logs/a.log"; echo junk > "$C/banana/cache/b"; echo rom > "$C/roms/gba/a.gba"
cp "$HERE/rootfs/usr/libexec/banana/notify" "$T/lib/notify"; chmod +x "$T/lib/notify"
bk() { env BANANA_CARD="$C" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/lib" BANANA_NOW=${NOW:-1767225600} sh "$X" "$@"; }
f=$(bk make) || bad "make failed"
[ -f "$f" ] || bad "no backup file: $f"
l=$(tar -tf "$f" | tr '\n' ' ')
for want in saves/gba/a.sav states/a.st banana/settings.conf banana/companions/x.json; do
	case " $l" in *" $want "*) ;; *) bad "$want isn't in the backup: $l" ;; esac
done
case "$l" in *logs*|*cache*|*roms*) bad "logs, caches or games went in: $l" ;; esac
grep -qx "title=Backup saved" "$T/run/notices/"*.n 2>/dev/null || bad "no notice posted"
# three kept
for n in 1 2 3; do NOW=$((1767225600 + n * 60)) bk make >/dev/null; done
[ "$(bk list | wc -l)" = 3 ] || bad "not three kept: $(bk list | tr '\n' ' ')"
bk list | head -n 1 | grep -q '^backup-.*\.tar	[0-9]' || bad "list: $(bk list | head -n 1)"
[ -f "$f" ] && bad "the oldest backup wasn't dropped"
# restore: the newest's files back
echo save2 > "$C/saves/gba/a.sav"; echo "theme = light" > "$C/banana/settings.conf"
newest=$(bk list | head -n 1 | cut -f1)
bk restore "$newest" >/dev/null || bad "restore failed"
[ "$(cat "$C/saves/gba/a.sav")" = save1 ] && [ "$(cat "$C/banana/settings.conf")" = "theme = dark" ] || bad "restore didn't put them back"
# the saves where ROCKNIX keeps them (the AYN Thor's sideload, read on the owner's 2026-11-23: no /data/saves or
# /data/states there; each save is beside its game, roms/<system>/<game>.sav, and the save states in roms/savestates):
# both in the backup, the games themselves not, and back after a restore
R=$T/rx; mkdir -p "$R/banana" "$R/roms/nds" "$R/roms/gba" "$R/roms/savestates/gba"
echo "theme = dark" > "$R/banana/settings.conf"
echo s1 > "$R/roms/nds/Banana Kart [b] (USA).sav"; echo s2 > "$R/roms/gba/a.srm"; echo st > "$R/roms/savestates/gba/a.state1"
echo rom > "$R/roms/nds/Banana Kart [b] (USA).nds"; echo rom > "$R/roms/gba/a.gba"
rb() { env BANANA_CARD="$R" BANANA_RUN="$T/run" BANANA_LIBEXEC="$T/lib" BANANA_NOW=1767229200 sh "$X" "$@"; }
rf=$(rb make) || bad "ROCKNIX's layout: make failed"
rl=$(tar -tf "$rf" 2>/dev/null)
for want in "roms/nds/Banana Kart [b] (USA).sav" roms/gba/a.srm roms/savestates/gba/a.state1 banana/settings.conf; do
	echo "$rl" | grep -qxF "$want" || bad "ROCKNIX's layout: $want isn't in the backup: $(echo "$rl" | tr '\n' '|')"
done
echo "$rl" | grep -q '\.nds$\|\.gba$' && bad "ROCKNIX's layout: a game went into the backup"
echo changed > "$R/roms/nds/Banana Kart [b] (USA).sav"; rm -f "$R/roms/savestates/gba/a.state1"
rb restore "${rf##*/}" >/dev/null 2>&1 || bad "ROCKNIX's layout: restore failed"
[ "$(cat "$R/roms/nds/Banana Kart [b] (USA).sav")" = s1 ] && [ -f "$R/roms/savestates/gba/a.state1" ] || bad "ROCKNIX's layout: the save or the state isn't back"
# (an archive with a game in it - anything under roms/ that isn't a save - is still refused)
mkdir -p "$T/evil3/roms/gba"; echo x > "$T/evil3/roms/gba/z.gba"; tar -C "$T/evil3" -cf "$R/banana/backups/backup-rom.tar" roms
rb restore backup-rom.tar 2>/dev/null; [ $? = 2 ] || bad "an archive with a game under roms/ was restored"
# another archive refused
mkdir -p "$T/evil/etc"; echo x > "$T/evil/etc/passwd"; tar -C "$T/evil" -cf "$C/banana/backups/backup-evil.tar" etc
bk restore backup-evil.tar 2>/dev/null; [ $? = 2 ] || bad "an archive with other files was restored"
[ -e "$C/etc/passwd" ] && bad "the other archive was unpacked"
# an archive with a link out of the card, then a file through it: refused, nothing written outside
mkdir -p "$T/out" "$T/evil2/banana"; ln -s "$T/out" "$T/evil2/banana/x"
tar -C "$T/evil2" -cf "$C/banana/backups/backup-link.tar" banana/x
rm "$T/evil2/banana/x"; mkdir -p "$T/evil2/banana/x"; echo pwned > "$T/evil2/banana/x/f"
tar -C "$T/evil2" -rf "$C/banana/backups/backup-link.tar" banana/x/f
bk restore backup-link.tar 2>/dev/null; [ $? = 2 ] || bad "an archive with a link was restored"
[ -e "$T/out/f" ] && bad "a file was written through a link out of the card"
# Android's apps (the Thor): android-apps backup asked for its own archive in the backups folder; Android running (3):
# a notice says they wait for the next backup; no android-apps (every other handheld): nothing asked
printf '#!/bin/sh\necho "$*" >> "%s/aa.log"\nexit ${AA_RC:-0}\n' "$T" > "$T/lib/android-apps"
rm -f "$T/run/notices/"*.n
NOW=1767225900 bk make >/dev/null || bad "make with android-apps failed"
grep -qx "backup $C/banana/backups" "$T/aa.log" 2>/dev/null || bad "android-apps backup wasn't asked: $(cat "$T/aa.log" 2>/dev/null)"
grep -q "title=Android apps not backed up" "$T/run/notices/"*.n 2>/dev/null && bad "a notice about Android with its backup made"
AA_RC=3 NOW=1767225960 bk make >/dev/null || bad "make with Android running failed (the main backup must still be made)"
grep -qx "title=Android apps not backed up" "$T/run/notices/"*.n 2>/dev/null || bad "no notice that Android's apps wait for the next backup"
rm -f "$T/lib/android-apps" "$T/aa.log"
NOW=1767226020 bk make >/dev/null; [ -e "$T/aa.log" ] && bad "android-apps asked though it isn't there"
[ $fail = 0 ] && echo "backup: all checks passed"
exit $fail
