#!/bin/sh
# rocknix/android/banana-android's commands that don't need a device: install (one APK, splits as one pm session, an
# .apks bundle), uninstall, list parsing, close, and input checks. Android's side is a stub that logs each command.
HERE=$(cd "$(dirname "$0")/.." && pwd)
B=$HERE/android/banana-android
fail=0
T=$(mktemp -d)
cat > "$T/ashell" <<STUB
#!/bin/sh
echo "\$*" >> "$T/calls"
case "\$1 \$2" in
  "pm install") [ -f "$T/stage/\${3##*/banana-install.*/}" ] || true; echo Success ;;
  "pm install-create") echo "Success: created install session [1234]" ;;
  "pm install-write") echo "Success: streamed" ;;
  "pm install-commit") echo Success ;;
  "pm uninstall") [ "\$3" = no.such.app ] && echo "Failure [DELETE_FAILED_INTERNAL_ERROR]" || echo Success ;;
  *) echo ok ;;
esac
STUB
chmod +x "$T/ashell"
printf 'A' > "$T/base.apk"; printf 'BB' > "$T/split_config.arm64_v8a.apk"; printf 'CCC' > "$T/split_config.xxhdpi.apk"
run() { BA_ASHELL=$T/ashell BA_STAGE=$T/stage BA_HOME=$T/home BA_RUN=$T/run sh "$B" "$@" > "$T/out" 2> "$T/err"; echo $? > "$T/rc"; }
expect() { # name rc stdout-substring
    [ "$(cat "$T/rc")" = "$2" ] || { echo "FAIL android-cli ($1): exit $(cat "$T/rc"), want $2: $(cat "$T/err")"; fail=1; }
    [ -z "$3" ] || grep -qF -- "$3" "$T/out" || { echo "FAIL android-cli ($1): no '$3' in output: $(cat "$T/out")"; fail=1; }
}

: > "$T/calls"; run install "$T/base.apk"; expect "single apk" 0 installed
grep -qE '^pm install -r /data/local/tmp/banana-install\.[0-9]+/base\.apk$' "$T/calls" || { echo "FAIL android-cli: single install call: $(cat "$T/calls")"; fail=1; }
[ -z "$(ls -A "$T/stage" 2>/dev/null)" ] || { echo "FAIL android-cli: staging not cleaned"; fail=1; }

: > "$T/calls"; run install "$T/base.apk" "$T/split_config.arm64_v8a.apk" "$T/split_config.xxhdpi.apk"; expect "splits" 0 installed
grep -qx 'pm install-create -r -S 6' "$T/calls" || { echo "FAIL android-cli: install-create size: $(cat "$T/calls")"; fail=1; }
[ "$(grep -c '^pm install-write ' "$T/calls")" = 3 ] || { echo "FAIL android-cli: not 3 install-write"; fail=1; }
grep -qE '^pm install-write -S 2 1234 [0-9]-split_config\.arm64_v8a\.apk /data/local/tmp/banana-install\.[0-9]+/split_config\.arm64_v8a\.apk$' "$T/calls" ||
    { echo "FAIL android-cli: install-write line: $(cat "$T/calls")"; fail=1; }
grep -qx 'pm install-commit 1234' "$T/calls" || { echo "FAIL android-cli: no commit"; fail=1; }

: > "$T/calls"; python3 -I -c 'import sys, zipfile; z = zipfile.ZipFile(sys.argv[1], "w"); z.write(sys.argv[2], "base.apk"); z.write(sys.argv[3], "splits/split_config.xxhdpi.apk"); z.writestr("toc.pb", "x"); z.close()' "$T/app.apks" "$T/base.apk" "$T/split_config.xxhdpi.apk"
run install "$T/app.apks"; expect "apks bundle" 0 installed
[ "$(grep -c '^pm install-write ' "$T/calls")" = 2 ] || { echo "FAIL android-cli: bundle not 2 splits: $(cat "$T/calls")"; fail=1; }

run install "$T/notes.txt"; expect "not an apk" 1
run install; expect "no file" 1
run uninstall com.example.app; expect "uninstall" 0 uninstalled
run uninstall no.such.app; expect "uninstall failure" 1
: > "$T/calls"; run close org.moonlight_stream.Moonlight; expect "close" 0 closed
grep -qx 'am force-stop org.moonlight_stream.Moonlight' "$T/calls" || { echo "FAIL android-cli: close call"; fail=1; }
run close 'evil;reboot'; expect "close bad name" 1
run launch 'x y'; expect "launch bad name" 1
run launch com.example.app sideways; expect "launch bad panel" 1

cat > "$T/applist" <<'L'
#!/bin/sh
printf 'Name: Aurora Store\r\npackageName: com.aurora.store\r\ncategories:\r\n\tandroid.intent.category.LAUNCHER\r\nName: Moonlight\npackageName: com.limelight\n'
L
chmod +x "$T/applist"
BA_APPLIST=$T/applist sh "$B" list > "$T/out"
printf 'com.aurora.store\tAurora Store\ncom.limelight\tMoonlight\n' | cmp -s - "$T/out" || { echo "FAIL android-cli: list: $(cat -A "$T/out")"; fail=1; }

BA_RUN=$T/run2 BA_HOME=$T/home sh "$B" status > "$T/out" 2>&1
grep -qx 'state=stopped' "$T/out" || { echo "FAIL android-cli: status when nothing ran: $(cat "$T/out")"; fail=1; }
sh "$B" > /dev/null 2>&1; [ $? = 2 ] || { echo "FAIL android-cli: no command should print usage and exit 2"; fail=1; }
sh -n "$B" || { echo "FAIL android-cli: sh -n"; fail=1; }
rm -rf "$T"
[ $fail = 0 ] && echo "android-cli: all passed"
exit $fail
