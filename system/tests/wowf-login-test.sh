#!/bin/sh
# wowf-login (the WoW Forever sign-in, encrypted on the device: docs/WOWF-LOGIN.md) with made-up credentials only:
# the round trip, refusals (another key, a tampered, truncated or foreign store, a wrong or missing PIN) with no
# login.txt written, file modes, O_EXCL and no writing through a planted link, the shadow _forever_, deletion on each
# trigger (the client's first read + grace, the launcher's exit, the cap, the long cap, clear), and the secrets never
# in stdout/stderr, the store's bytes, or any process's argv/environment. Needs a C compiler and OpenSSL's libcrypto.
# WOWF_LOGIN_BIN: a binary built elsewhere; else a host build of system/wowf-login made here, in the test's own
# folder (a cross build in system/wowf-login, from tools/rocknix-sideload.sh, is neither run nor overwritten).
HERE=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d)
B=${WOWF_LOGIN_BIN:-$T/wowf-login}
if [ -z "$WOWF_LOGIN_BIN" ]; then
    { command -v "${CC:-cc}" >/dev/null && { pkg-config --exists libcrypto 2>/dev/null || [ -f /usr/include/openssl/evp.h ]; }; } ||
        { echo "wowf-login test skipped (no C compiler or libcrypto headers)"; rm -rf "$T"; exit 0; }
    make -s -C "$HERE/wowf-login" OUT="$B" >/dev/null || { echo "FAIL wowf-login: build"; rm -rf "$T"; exit 1; }
fi
PIDS=
cleanup() { for p in $PIDS; do kill "$p" 2>/dev/null; done; rm -rf "$T"; }
trap cleanup EXIT
fail=0
bad() { echo "FAIL wowf-login: $*"; fail=1; }
# the made-up sign-in (nothing real: example.invalid, a reserved name)
EMAIL=thor-test@example.invalid
PASS='Fake-Pass 1234 #not-real'
PIN=4711
export WOWF_LOGIN_STORE="$T/game/wow-forever/secure/login.v1" WOWF_LOGIN_KEY="$T/config/wowf-login.key"
mkdir -p "$T/config" "$T/game" && chmod 700 "$T/config"
OUT=$T/all-output    # every stdout and stderr of the tool, checked for the secrets at the end
run() { "$B" "$@" >>"$OUT.1" 2>>"$OUT.2"; }
mode() { stat -c %a "$1"; }
gone_within() {     # gone_within <seconds> <file>
    i=0; while [ -e "$2" ] || [ -L "$2" ]; do i=$((i + 1)); [ $i -gt $(($1 * 10)) ] && return 1; sleep 0.1; done; return 0
}
[ -x "$B" ] || { echo "FAIL wowf-login: no binary at $B"; exit 1; }

# ---- save, status, the store's modes and bytes ----
"$B" status >/dev/null 2>&1; [ $? = 3 ] || bad "status with nothing saved isn't 3"
printf '%s\n%s\n' "$EMAIL" "$PASS" | run save || bad "save from stdin failed"
[ "$("$B" status 2>/dev/null)" = saved ] || bad "status after save isn't 'saved'"
[ "$(mode "$WOWF_LOGIN_STORE")" = 600 ] || bad "store mode $(mode "$WOWF_LOGIN_STORE"), not 600"
[ "$(mode "$(dirname "$WOWF_LOGIN_STORE")")" = 700 ] || bad "store folder mode isn't 700"
[ "$(mode "$WOWF_LOGIN_KEY")" = 600 ] && [ "$(wc -c < "$WOWF_LOGIN_KEY")" = 32 ] || bad "device key isn't 32 bytes, 0600"
head -c 10 "$WOWF_LOGIN_STORE" | od -An -c | tr -d ' \n' | grep -q 'WOWFLOGN001\\0' || bad "store header isn't WOWFLOGN|1|0"
[ "$(wc -c < "$WOWF_LOGIN_STORE")" = $((10 + 16 + 12 + ${#EMAIL} + ${#PASS} + 2 + 16)) ] || bad "store size isn't header+salt+nonce+plaintext+tag"
grep -qaF -e thor-test -e Fake-Pass "$WOWF_LOGIN_STORE" && bad "plaintext in the store"
cp "$WOWF_LOGIN_STORE" "$T/store.1"
printf '%s\n%s\n' "$EMAIL" "$PASS" | run save
cmp -s "$WOWF_LOGIN_STORE" "$T/store.1" && bad "two saves gave the same bytes (salt/nonce not fresh)"
ls "$(dirname "$WOWF_LOGIN_STORE")" | grep -qv '^login.v1$' && bad "temporary files left in the store's folder"
# bad input: no store written
rm -f "$WOWF_LOGIN_STORE"
printf '%s\n\n' "$EMAIL" | run save && bad "an empty password was saved"
printf '%s\n' "$EMAIL" | run save && bad "a missing password was saved"
[ -e "$WOWF_LOGIN_STORE" ] && bad "a store was written from bad input"
printf '%s\n%s\n' "$EMAIL" "$PASS" | run save

# ---- the shadow _forever_ ----
R=$T/game/wow-forever/_forever_
S=$T/run/_forever_   # (run/ made by shadow)
mkdir -p "$R/WTF"
echo exe > "$R/Wow-ARM64.exe"
echo 'the owner left one here' > "$R/login.txt"
run shadow "$R" "$S" || bad "shadow failed"
[ -L "$S/Wow-ARM64.exe" ] && [ "$(cat "$S/Wow-ARM64.exe")" = exe ] && [ -L "$S/WTF" ] || bad "shadow doesn't link the game's entries"
[ -e "$S/login.txt" ] && bad "shadow linked the game folder's own login.txt"
[ "$(mode "$S")" = 700 ] || bad "shadow folder mode isn't 700"
grep -q 'login.txt of its own' "$OUT.2" || bad "shadow didn't warn about the game folder's login.txt"
rm "$R/login.txt"; echo new > "$R/Data.idx"; echo client > "$S/client-made.txt"
run shadow "$R" "$S" || bad "shadow again failed"
[ -L "$S/Data.idx" ] && [ -f "$S/client-made.txt" ] && [ ! -L "$S/client-made.txt" ] || bad "shadow again: new entry not linked or the client's own file lost"

# ---- write: the round trip, O_EXCL, modes ----
run write "$S" --no-watch || bad "write failed"
[ "$(cat "$S/login.txt")" = "$(printf '%s\n%s' "$EMAIL" "$PASS")" ] || bad "login.txt isn't email\\npassword\\n"
[ "$(tail -c 1 "$S/login.txt" | od -An -c | tr -d ' ')" = '\n' ] || bad "login.txt doesn't end with a newline"
[ "$(mode "$S/login.txt")" = 600 ] || bad "login.txt mode isn't 600"
[ -e "$R/login.txt" ] && bad "login.txt reached the real game folder"
run write "$S" --no-watch || bad "write over a stale login.txt (a crash) failed"
# a planted link: never written through
rm -f "$S/login.txt"; echo victim > "$T/victim"; ln -s "$T/victim" "$S/login.txt"
run write "$S" --no-watch || bad "write with a planted link failed"
[ "$(cat "$T/victim")" = victim ] || bad "write went through a planted link"
[ -L "$S/login.txt" ] && bad "the planted link is still there"
run clear "$S"; [ -e "$S/login.txt" ] && bad "clear left login.txt"
# a shadow folder others could write into, or a link: refused
mkdir -p "$T/open" && chmod 777 "$T/open"
run write "$T/open" --no-watch && bad "write into a world-writable folder"
ln -s "$S" "$T/link"; run write "$T/link" --no-watch && bad "write through a linked folder"
[ -e "$T/open/login.txt" ] || [ -e "$S/login.txt" ] && bad "a refused write left a file"

# ---- refusals: nothing written ----
refused() {     # refused <expected exit> <what>
    "$B" write "$S" --no-watch </dev/null >>"$OUT.1" 2>>"$OUT.2"; rc=$?
    [ $rc = "$1" ] || bad "$2: exit $rc, not $1"
    [ -e "$S/login.txt" ] && { bad "$2: login.txt written"; rm -f "$S/login.txt"; }
}
cp "$WOWF_LOGIN_STORE" "$T/good"; cp "$WOWF_LOGIN_KEY" "$T/goodkey"
head -c 32 /dev/urandom > "$WOWF_LOGIN_KEY"; refused 4 "another device's key"
cp "$T/goodkey" "$WOWF_LOGIN_KEY"
for off in 40 $(($(wc -c < "$T/good") - 1)) 9 3 20; do   # ciphertext, tag, flags (AAD), magic, salt
    cp "$T/good" "$WOWF_LOGIN_STORE"
    printf '\377' | dd of="$WOWF_LOGIN_STORE" bs=1 seek=$off conv=notrunc 2>/dev/null
    refused 4 "tampered at byte $off"
done
cp "$T/good" "$WOWF_LOGIN_STORE"; truncate -s -1 "$WOWF_LOGIN_STORE"; refused 4 "truncated by a byte"
head -c 30 "$T/good" > "$WOWF_LOGIN_STORE"; refused 4 "truncated to 30 bytes"
: > "$WOWF_LOGIN_STORE"; refused 4 "empty store"
cp "$T/good" "$WOWF_LOGIN_STORE"; printf '\002' | dd of="$WOWF_LOGIN_STORE" bs=1 seek=8 conv=notrunc 2>/dev/null; refused 4 "version 2"
cp "$T/good" "$WOWF_LOGIN_STORE"; mv "$WOWF_LOGIN_KEY" "$T/k"; refused 4 "no device key"; mv "$T/k" "$WOWF_LOGIN_KEY"
chmod 644 "$WOWF_LOGIN_KEY"; refused 1 "a key others can read"; chmod 600 "$WOWF_LOGIN_KEY"
chmod 644 "$WOWF_LOGIN_STORE"; refused 1 "a store others can read"; chmod 600 "$WOWF_LOGIN_STORE"
run write "$S" --no-watch </dev/null || bad "the good store after the refusals"; run clear "$S"

# ---- a PIN ----
printf '%s\n%s\n%s\n' "$EMAIL" "$PASS" "$PIN" | run save --pin || bad "save --pin failed"
[ "$("$B" status 2>/dev/null)" = saved-pin ] || bad "status isn't saved-pin"
refused 5 "no PIN given"
printf '1234\n' | "$B" write "$S" --no-watch >>"$OUT.1" 2>>"$OUT.2"; [ $? = 4 ] || bad "a wrong PIN isn't refused (4)"
[ -e "$S/login.txt" ] && bad "a wrong PIN wrote login.txt"
head -c 600 /dev/zero | tr '\0' 7 | "$B" write "$S" --no-watch >>"$OUT.1" 2>>"$OUT.2"; [ $? = 4 ] || bad "a too-long PIN isn't refused (4)"
grep -q 'PIN is too long' "$OUT.2" || bad "a too-long PIN isn't reported as too long"
printf '%s\n' "$PIN" | run write "$S" --no-watch || bad "the right PIN failed"
[ "$(cat "$S/login.txt" 2>/dev/null)" = "$(printf '%s\n%s' "$EMAIL" "$PASS")" ] || bad "PIN round trip"
run clear "$S"
# the PIN is in the key: the device key alone (the same store without its flag) opens nothing
cp "$WOWF_LOGIN_STORE" "$T/pinstore"; printf '\000' | dd of="$WOWF_LOGIN_STORE" bs=1 seek=9 conv=notrunc 2>/dev/null
refused 4 "a PIN store with its flag cleared"
cp "$T/pinstore" "$WOWF_LOGIN_STORE"

# ---- the watcher: each trigger ----
printf '%s\n%s\n' "$EMAIL" "$PASS" | run save
# the client's first read, then the grace
run write "$S" --grace 2 --cap 60 || bad "write (watch) failed"
sleep 0.3; [ -e "$S/login.txt" ] || bad "login.txt gone before any read"
cat "$S/login.txt" >/dev/null       # the fake client
sleep 1; [ -e "$S/login.txt" ] || bad "login.txt gone before the grace ran out"
gone_within 3 "$S/login.txt" || bad "login.txt still there after the client's read + grace"
# a write (not a read) doesn't start the grace; nor does a stat
run write "$S" --grace 1 --cap 60; stat "$S/login.txt" >/dev/null; : >> "$S/login.txt"; sleep 2
[ -e "$S/login.txt" ] || bad "a stat or a write started the grace"
run clear "$S"; gone_within 1 "$S/login.txt" || bad "clear"
# the launcher (--pid) exits
sleep 60 & L=$!; PIDS="$PIDS $L"
run write "$S" --pid $L --cap 60
sleep 0.5; [ -e "$S/login.txt" ] || bad "login.txt gone while --pid runs"
kill $L; wait $L 2>/dev/null
gone_within 2 "$S/login.txt" || bad "login.txt still there after --pid exited"
# the launcher dead but not yet reaped (a zombie) counts as gone
sh -c 'exec 0<&-; sleep 60 & exec sh -c "kill -STOP \$\$"' & PARENT=$!; PIDS="$PIDS $PARENT"
sleep 0.3
Z=$(for p in /proc/[0-9]*; do [ "$(sed -n 's/^PPid:\t//p' "$p/status" 2>/dev/null)" = "$PARENT" ] && echo "${p#/proc/}"; done | head -1)
if [ -n "$Z" ]; then
    PIDS="$PIDS $Z"
    run write "$S" --pid "$Z" --cap 60
    sleep 0.5; [ -e "$S/login.txt" ] || bad "login.txt gone while the zombie test's --pid still runs"
    kill "$Z"; sleep 0.3
    grep -q '^State:.*Z' "/proc/$Z/status" 2>/dev/null || bad "the zombie test's process isn't a zombie"
    gone_within 2 "$S/login.txt" || bad "login.txt still there after --pid died (a zombie, not yet reaped)"
    run clear "$S"
else
    bad "the zombie test found no child"
fi
kill -CONT "$PARENT" 2>/dev/null; kill "$PARENT" 2>/dev/null
# bad numbers: a usage error, nothing written
for a in "--pid ''" "--pid 0" "--pid x1" "--cap nan" "--cap inf" "--cap ''" "--cap -1" "--grace 1e9" "--long-cap 999999"; do
    eval "\"\$B\" write \"\$S\" $a" >/dev/null 2>&1; rc=$?
    [ $rc = 1 ] || bad "write $a: exit $rc, not a usage error"
    [ -e "$S/login.txt" ] && { bad "write $a wrote login.txt"; run clear "$S"; }
done
# the cap, nothing read
run write "$S" --cap 1
gone_within 3 "$S/login.txt" || bad "login.txt still there after the cap"
# the long cap (downloading before the login screen)
run write "$S" --cap 1 --long-cap 4; run long "$S"
sleep 2.5; [ -e "$S/login.txt" ] || bad "login.txt gone at the short cap after 'long'"
gone_within 4 "$S/login.txt" || bad "login.txt still there after the long cap"
[ -e "$S/.wowf-login.long" ] && bad "the long mark left behind"
# clear (in the world, the game's exit, a launcher start): the watcher goes too
run write "$S" --cap 60
W=
for p in /proc/[0-9]*; do
    tr '\0' ' ' < "$p/cmdline" 2>/dev/null | grep -q "^$B write $S " && W=${p#/proc/}
done
[ -n "$W" ] || bad "no watcher process found"
if [ -n "$W" ]; then
    PIDS="$PIDS $W"
    # the watcher's argv and environment: no secret
    for f in cmdline environ; do
        if [ -r "/proc/$W/$f" ]; then tr '\0' '\n' < "/proc/$W/$f" > "$T/proc.$f" 2>/dev/null; fi
    done
    grep -qF -e "$EMAIL" -e "$PASS" -e "$PIN" "$T/proc.cmdline" "$T/proc.environ" 2>/dev/null && bad "a secret in the watcher's argv/env"
    grep -qF -e "$EMAIL" -e "$PASS" "/proc/$W/maps" 2>/dev/null && bad "the watcher maps a secret"
    [ "$(readlink "/proc/$W/cwd")" = / ] || bad "the watcher holds the caller's folder ($(readlink "/proc/$W/cwd"))"
fi
run clear "$S"; gone_within 1 "$S/login.txt" || bad "clear with a watcher"
[ -n "$W" ] && { i=0; while kill -0 "$W" 2>/dev/null && [ $i -lt 20 ]; do sleep 0.1; i=$((i + 1)); done; kill -0 "$W" 2>/dev/null && bad "the watcher outlived clear"; }

# ---- save waiting on its input: argv and environment hold no secret ----
mkfifo "$T/in"
"$B" save < "$T/in" >>"$OUT.1" 2>>"$OUT.2" & SP=$!
exec 7>"$T/in"; printf '%s\n' "$EMAIL" >&7; sleep 0.3
for f in cmdline environ; do tr '\0' '\n' < "/proc/$SP/$f" 2>/dev/null; done | grep -qF -e "$EMAIL" -e "$PASS" && bad "a secret in save's argv/env"
printf '%s\n' "$PASS" >&7; exec 7>&-; wait $SP || bad "save through a pipe failed"

# ---- the tty: the password isn't echoed ----
if command -v python3 >/dev/null; then
    rm -f "$WOWF_LOGIN_STORE"
    python3 -I - "$B" "$EMAIL" "$PASS" > "$T/tty" 2>&1 <<'PY'
import os, pty, sys, time
b, email, pw = sys.argv[1:4]
pid, fd = pty.fork()
if pid == 0:
    os.execv(b, [b, "save"])
out = b""
def drain(t=0.3):
    global out
    end = time.time() + t
    while time.time() < end:
        try:
            import select
            r, _, _ = select.select([fd], [], [], 0.05)
            if r: out += os.read(fd, 4096)
        except OSError:
            return
for line in (email, pw, pw):
    drain(); os.write(fd, (line + "\n").encode())
drain(1.0)
_, st = os.waitpid(pid, 0)
sys.stdout.write(out.decode(errors="replace"))
sys.exit(os.waitstatus_to_exitcode(st))
PY
    rc=$?
    [ $rc = 0 ] || bad "save on a tty failed ($rc)"
    grep -qF "$PASS" "$T/tty" && bad "the password was echoed on the tty"
    grep -qF "$EMAIL" "$T/tty" || bad "the e-mail wasn't echoed on the tty (it's typed visibly)"
    [ "$("$B" status 2>/dev/null)" = saved ] || bad "status after a tty save"
    cat "$T/tty" >> "$OUT.tty"
    # Ctrl-C at the password prompt: the tty's echo comes back, the store isn't touched
    cp "$WOWF_LOGIN_STORE" "$T/before-int"
    python3 -I - "$B" "$EMAIL" <<'PY' > "$T/tty-int" 2>&1
import os, pty, select, signal, sys, termios, time
b, email = sys.argv[1:3]
pid, fd = pty.fork()
if pid == 0:
    os.execv(b, [b, "save"])
def wait_for(text, t=3.0):
    out, end = b"", time.time() + t
    while time.time() < end and text not in out:
        r, _, _ = select.select([fd], [], [], 0.05)
        if r: out += os.read(fd, 4096)
    return text in out
wait_for(b"E-mail"); os.write(fd, (email + "\n").encode())
wait_for(b"Password")
time.sleep(0.2)
quiet = not (termios.tcgetattr(fd)[3] & termios.ECHO)
os.kill(pid, signal.SIGINT)
_, st = os.waitpid(pid, 0)
echo = bool(termios.tcgetattr(fd)[3] & termios.ECHO)
print("quiet-at-prompt=%d echo-after=%d signaled=%d" % (quiet, echo, os.WIFSIGNALED(st)))
PY
    grep -q 'quiet-at-prompt=1 echo-after=1 signaled=1' "$T/tty-int" || bad "Ctrl-C at the password prompt: $(tail -1 "$T/tty-int")"
    cmp -s "$WOWF_LOGIN_STORE" "$T/before-int" || bad "Ctrl-C at the password prompt changed the store"
fi

# ---- forget ----
run forget || bad "forget failed"
[ -e "$WOWF_LOGIN_STORE" ] || [ -e "$WOWF_LOGIN_KEY" ] && bad "forget left the store or the key"
"$B" status >/dev/null 2>&1; [ $? = 3 ] || bad "status after forget isn't 3"
"$B" write "$S" --no-watch >/dev/null 2>&1; [ $? = 3 ] || bad "write after forget isn't 3 (nothing saved)"
[ -e "$S/login.txt" ] && bad "write after forget wrote login.txt"
"$B" bogus >/dev/null 2>&1; [ $? = 1 ] || bad "an unknown command isn't a usage error"

# ---- the secrets never on stdout/stderr ----
cat "$OUT.1" "$OUT.2" 2>/dev/null | grep -qF -e "$EMAIL" -e "$PASS" -e "$PIN" -e thor-test -e Fake-Pass && bad "a secret on stdout/stderr"

[ $fail = 0 ] && echo "wowf-login: ok"
exit $fail
