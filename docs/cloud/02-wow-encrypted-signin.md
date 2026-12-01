# 02: The saved WoW sign-in, encrypted on the Thor

**Owner's choice:** the WoW Forever sign-in is saved **encrypted on the device** and handed to the client at start, as
DS-Forever does with the client's own `login.txt` route. The owner types the secret on the device; it never passes
through an agent, a log or the PC.

The WoW client reads `_forever_/login.txt` (`email\n` then `password\n`) beside its exe when its login screen appears
and signs in natively. No Battle.net app is involved. The authenticator code is always typed on the game's screen.

## Build (in this repo; POSIX sh + a small C or Python helper, whatever fits BananaOS's stack — say why)

- **Entry:** a native prompt on the bottom panel ("Save WoW sign-in") from the WoW entry's options, typed with the
  on-screen keyboard or a BT keyboard. Never echoed, logged, in argv or the environment. No "show password": only
  "replace" and "forget". (The UI can come later; first a command-line tool reading from a tty with echo off.)
- **Store:** `/storage/wow-forever/secure/login.v1`, mode 0600 root in a 0700 folder. Layout:
  `magic | version | salt (16) | nonce (12) | AES-256-GCM(ciphertext + tag of "email\npassword\n")`, AAD = magic +
  version. Key = `HKDF-SHA256(device key, salt, "wowf-login-v1")`.
- **Device key:** 32 random bytes in `/storage/.config/wowf-login.key` (0600), kept outside the game folder so a copy
  of the game folder opens nothing. Optional PIN (owner option): typed at Play, mixed in with scrypt (N=2^15).
  Document the honest limit: without a PIN, root on the device can decrypt it.
- **Writing `login.txt`:** the launcher (guide 05) decrypts into memory and writes the file (0600, `O_EXCL`) into a
  **per-run shadow `_forever_`** (a symlink farm on ext4) so the real game folder never holds it. Delete it 20 s after
  the client's first read (inotify `IN_CLOSE_NOWRITE`), and also on: the companion's first `full` document (in the
  world), the game's exit, every launcher start (crash recovery), and a hard cap of 5 minutes (30 while the client is
  downloading before its login screen).
- **Never:** credentials in `Config.wtf`, logs, the WCB1 stream, shell history or reports. Backups (BananaOS's backup
  tool, `/storage/.banana` backups) exclude both files.
- Crypto from a vetted library available on the device (OpenSSL's `openssl enc` can't do GCM: use a small C program
  against libcrypto, or Python's `cryptography` only if the device has it — check `rocknix/` for what ships).

## Tests (PC, no device)

- Round trip with test strings; wrong key/tampered file/truncated file → refused, no partial output.
- File modes, `O_EXCL`, the shadow folder, deletion on each trigger (fake client: a process opening the file).
- Secrets never appear in: stdout/stderr, the log, argv/env of any child (`/proc/<pid>/cmdline|environ` checks in the
  test), the store's plaintext.
- Use made-up credentials only.
