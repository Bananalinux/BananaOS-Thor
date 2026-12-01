# The WoW Forever sign-in, encrypted on the device (`wowf-login`)

The WoW Forever client reads `_forever_/login.txt` (`email\n` then `password\n`) beside its exe when its login screen
appears and signs in by itself; the authenticator code is always typed on the game's screen. `wowf-login` keeps that
sign-in encrypted on the Thor and writes `login.txt` for one start only, into a per-run shadow `_forever_`, never the
real game folder. The owner types the secret on the device; it never passes through an agent, a log or the PC.
(Guide: `docs/cloud/02-wow-encrypted-signin.md`.)

Source `system/wowf-login/wowf-login.c` (C, OpenSSL's libcrypto). On the Thor it is `/usr/bin/wowf-login` in the
sideload's overlay, where `banana-libcheck` checks its libraries at every boot, and `/usr/libexec/banana/wowf-login`
(the path launchers call) is a link to it. `tools/rocknix-sideload.sh build` cross-builds it and `stage` installs it.

## Why C against libcrypto (not Python)

ROCKNIX's root has OpenSSL's `libcrypto.so.3` (`rocknix/tests/real-image.sh` checks for it; the frontend package
depends on `openssl`) and `python3`, but not Python's `cryptography` package (no `_cffi_backend` or its Rust module in
`rocknix/artemis/device-libs.txt`). `openssl enc` can't do AES-GCM. So: a small C program against libcrypto, the
library already on the device, checked at every boot by `banana-libcheck` like the sideload's other ELF files in
`usr/bin`. C also
gives what Python can't promise: the secrets in one locked page (`mlock`, `MADV_DONTDUMP`) wiped with
`OPENSSL_cleanse`, the process not dumpable (`PR_SET_DUMPABLE 0`, no core file). Ctrl-C, a hang-up or a kill at a
prompt puts the tty's echo back and wipes the secrets before the process ends.

## Command line (stable; guide 05's `run-wow` calls it)

| Command | Does | Exit |
|---|---|---|
| `wowf-login save [--pin]` | Asks for the e-mail, the password (echo off, typed twice) and with `--pin` a PIN (echo off, twice) on the tty; when stdin isn't a tty (the menu's prompt later) reads them as lines from stdin: `email`, `password`[, `PIN`]. Replaces a saved one | 0, 1, 4 (a damaged device key: `forget` first) |
| `wowf-login forget` | Deletes the store **and** the device key (a copy of the store kept anywhere opens nothing afterwards) | 0, 1 |
| `wowf-login status` | Prints `none`, `saved` or `saved-pin` (the menu asks for the PIN at Play when `saved-pin`) | 0 saved, 3 none; a damaged store prints nothing, 4; an unreadable one or loose modes, 1 |
| `wowf-login shadow REAL SHADOW` | Makes `SHADOW` (0700) a folder of symlinks to each entry of the real `_forever_` (not its `login.txt`: a warning, delete it). Run again: the old links are replaced, files the client made in `SHADOW` itself stay | 0, 1 |
| `wowf-login write SHADOW [--pid P] [--grace S] [--cap S] [--long-cap S] [--no-watch]` | Decrypts into memory, writes `SHADOW/login.txt` (0600, `O_CREAT\|O_EXCL\|O_NOFOLLOW`; a stale one from a crash goes first), and leaves a watcher (below). With a PIN store the PIN is read from the tty or one stdin line | 0, 1, 3, 4, 5 |
| `wowf-login long SHADOW` | The client is downloading before its login screen: the watcher's cap becomes `--long-cap` | 0, 1 |
| `wowf-login clear SHADOW` | Deletes `SHADOW/login.txt` now (the watcher then ends) | 0 (also when `SHADOW` doesn't exist); 1 when it is a link or not a folder |

Exit status: 0 done; 1 usage or I/O error; 3 nothing saved (start the game without it); 4 refused: wrong PIN, another
device's key, a tampered, truncated or foreign store, a PIN over 512 bytes (nothing written); 5 a PIN is needed and
none was given. `--pid` takes a process number (1 and up); `--grace`, `--cap` and `--long-cap` take seconds, 0 to
86400 (digits and a fraction only): anything else is a usage error (1), so an unset variable can't switch a trigger
off.
Messages go to stderr and never hold a secret. Nothing secret is ever an argument or an environment variable.

### The watcher (deletion)

`write` sets an inotify watch on `login.txt` before it returns (a client started right after can't read unseen), then a
detached process (holding no secret: the plaintext is wiped before the fork) deletes the file, its bytes overwritten
first, on the first of:

- `--grace` seconds (default **20**) after the client's first read (`IN_CLOSE_NOWRITE`; a stat or a write doesn't count);
- `--pid P` gone, or a zombie its parent hasn't reaped yet (pass the launcher's own `$$`: a launcher killed or crashed
  takes the file with it);
- `--cap` seconds (default **300**) after writing, or `--long-cap` (default **1800**) once `long` was called;
- `clear` (or anything else) removed it.

Times are on `CLOCK_BOOTTIME`: the time the Thor sleeps counts, so a sleep can't stretch the 5 minutes. The watcher
runs in `/` (it holds no mount busy) and checks four times a second.

### Guide 05's hook (`run-wow`)

```sh
WL=/usr/libexec/banana/wowf-login
SH=/storage/wow-forever/run/_forever_          # the per-run shadow (ext4), not inside the real _forever_
$WL clear "$SH" 2>/dev/null                     # every launcher start: crash recovery
$WL shadow "$GAME/_forever_" "$SH" || exit 1
$WL write "$SH" --pid $$ </dev/null; rc=$?      # (a PIN store: the menu's PIN on stdin instead of /dev/null)
case $rc in 0|3) ;; 5) echo "PIN needed" ;; *) echo "saved sign-in not used ($rc)" ;; esac   # start anyway
# start the client from "$SH/Wow-ARM64.exe" so it reads $SH/login.txt
# client downloading before its login screen:   $WL long "$SH"
# the companion's first "full" document (in the world), and the game's exit:   $WL clear "$SH"
```

The client is started through the shadow's link so Wine's view of the exe's folder is the shadow, where `login.txt`
is. Files the client creates at the top of `_forever_` land in the shadow (folders such as `WTF`, `Cache`, `Logs` are
links into the real one); `run-wow` decides what to do with those.

## The files

| File | What | Mode |
|---|---|---|
| `/storage/wow-forever/secure/login.v1` | The store (`WOWF_LOGIN_STORE` overrides, for tests) | 0600 root, folder 0700 |
| `/storage/.config/wowf-login.key` | The device key: 32 random bytes (`RAND_priv_bytes`), made by the first `save` (`WOWF_LOGIN_KEY` overrides) | 0600 root |
| `<shadow>/login.txt` | Plaintext for seconds, only while the client starts | 0600 root |

Store layout: `"WOWFLOGN"` (8) | version `1` (1) | flags (1; bit 0: PIN) | salt (16) | nonce (12) |
AES-256-GCM ciphertext of `email\npassword\n` | tag (16). AAD = magic + version + flags (the guide's "magic +
version"; the flags byte is added so the PIN choice is authenticated too). Key = HKDF-SHA256(IKM, salt,
`"wowf-login-v1"`), IKM = the device key, or the device key followed by scrypt(PIN, salt, N=2^15, r=8, p=1, 32 bytes)
with a PIN. A fresh salt and nonce at every save. Each field: one line, 1 to 512 bytes, no control characters.

## What it protects against, honestly

- **A copy of the game folder** (`/storage/wow-forever`, the store included) opens nothing: the key is elsewhere.
- **`forget`** deletes the key too, so an old copy of the store is dead afterwards.
- **Without a PIN, root on the Thor can decrypt it** (the key and the store are both on the device; the menu, the
  launcher and anything else running as root can read them). The PIN closes that while the device is off or locked
  away, at the cost of typing it at Play; it is not a defence against a compromised running device (it could read
  the PIN or `login.txt` as it is written).
- **Backups:** BananaOS' backup (`backup make`) covers `/data` (`/storage/.config/banana-data`) only, so neither file
  is in it. ROCKNIX's own backup of `/storage/.config` (if the owner uses one) would hold the key but not the store.
- `login.txt` is plaintext on ext4 for up to 20 s after the client reads it; its bytes are overwritten before the
  delete, which on a journaling, wear-levelled flash is best effort.

## Tests

`system/tests/wowf-login-test.sh` (PC, made-up credentials only: `thor-test@example.invalid`): round trip; another
key, a tampered (ciphertext, tag, flags, magic, salt), truncated, empty or version-2 store, no key, a key or store
others can read → refused with nothing written; a PIN (missing → 5, wrong → 4, right → ok; its flag cleared → 4);
modes (store 0600, folder 0700, key 0600 32 bytes, `login.txt` 0600); a planted symlink as `login.txt` not written
through; a world-writable or linked shadow refused; the shadow's links, its warning about a stray `login.txt`, a
second run; deletion on each trigger (read + grace, not before; a stat doesn't count; `--pid` exit; cap; long cap;
`clear` with the watcher ending; a zombie `--pid`; bad numbers refused; a too-long PIN); Ctrl-C at the password prompt
(echo back, store untouched); no secret in stdout/stderr, the store's bytes, the watcher's `/proc/<pid>/cmdline`,
`environ`, `maps`, or `save`'s while it waits on a pipe; the password not echoed on a pty.
`make -C system/wowf-login check` runs it too; the test builds
its own host copy in its temporary folder, so a cross build in `system/wowf-login` is left alone.

Only the Thor can confirm: the aarch64 build against ROCKNIX's `libcrypto.so.3` (`banana-libcheck`), the paths under
`/storage`, inotify on its ext4, the cap across a sleep (`CLOCK_BOOTTIME`), scrypt's 32 MB at Play, and the WoW client really reading the shadow's `login.txt`.
