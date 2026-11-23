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
[ $fail = 0 ] && echo "backup: all checks passed"
exit $fail
