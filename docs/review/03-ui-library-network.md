# Review 03: game library, files and network code (AREA LIB)

Scope: `ui/src/` library.cpp, carts.cpp, cart3d.cpp, fileops.cpp, zip.cpp, zipdir.cpp, sync.cpp, sync_util.h,
bshare.cpp, nas.cpp, scrape.cpp, ra_browse.cpp, sysfolders.cpp, pokemon.cpp, pokemap.cpp and `ui/src/fetch/*`.

Overall the archive code (zip-slip refusal, card-safe names, temp folder on the same card and a move at the end), the
download resume and watchdog, the SFTP/FTPS pinning and the AES-GCM sealing are careful. The findings below are what
remains after reading the code. One (LIB-01) was reproduced on the host. The rest were checked by reading the code
paths named.

---

### LIB-01: Bshare: a negative Content-Length or chunk size from any device on the Wi-Fi aborts banana-bshare (and over-reads memory in an upload)
- Severity: high
- Location: ui/src/bshare.cpp:512 (chunk size), ui/src/bshare.cpp:521-528 (Content-Length), ui/src/bshare.cpp:545 (bodyText), ui/src/bshare.cpp:836ff (serveOne thread)
- Problem: `readBody` parses the chunk size with `strtoll` and Content-Length with `atoll` and never rejects negative values.
  - Chunked with `-1\r\n`: the `got + n > limit` check passes, then `sink(b.data(), (size_t)n)` is called with about 2^64 bytes.
  - `Content-Length: -1` with any body bytes in the first read: `n = std::min<long long>(want, buf.size())` is -1, which as a `size_t` is 2^64-1, so `sink(r.buf.data(), n)` is called.

  In `bodyText` (used by `/register` and `/prepare-upload`, neither of which needs a session) the sink calls `std::string::append` with that size. That throws `std::length_error` in a detached thread, so `std::terminate` runs and the whole `banana-bshare serve` process aborts. Any device on the LAN can do this with one request. In `/upload` (valid session and token) the sink is `fwrite(p, 1, len, out)` with the huge length, which over-reads heap memory into the received file or crashes with SIGSEGV.
- Evidence: I extracted `readBody` verbatim into a host program (socketpair, `r.buf` preset):
  ```
  Content-Length: -1, buf "{\"x\":1}"           -> terminate called after throwing 'std::length_error' (exit 134)
  chunked, buf "-1\r\nabc\r\n0\r\n\r\n"           -> terminate called after throwing 'std::length_error' (exit 134)
  ```
- Fix: validate both lengths, and do not let an exception from one connection kill the server.
  ```diff
  @@ readBody (chunked)
  -				long long n = strtoll(b.substr(0, e).c_str(), nullptr, 16);
  +				std::string hex = b.substr(0, e);
  +				size_t semi = hex.find(';');				// (chunk extensions)
  +				if (semi != std::string::npos) hex.resize(semi);
  +				char* endp = nullptr;
  +				errno = 0;
  +				long long n = strtoll(hex.c_str(), &endp, 16);
  +				if (hex.empty() || endp == hex.c_str() || errno == ERANGE || n < 0 || n > limit) return -1;
  @@ readBody (Content-Length)
  -		long long want = r.head.count("content-length") ? atoll(r.head["content-length"].c_str()) : 0;
  -		if (want > limit) return -1;
  +		long long want = 0;
  +		if (r.head.count("content-length"))
  +		{
  +			const std::string& v = r.head["content-length"];
  +			char* endp = nullptr;
  +			errno = 0;
  +			want = strtoll(v.c_str(), &endp, 10);
  +			if (v.empty() || endp == v.c_str() || errno == ERANGE || want < 0) return -1;
  +		}
  +		if (want > limit) return -1;
  ```
  In `serveOne`, wrap the body of the `if (readHead(fd, r)) { ... }` block in `try { ... } catch (...) { answer(fd, 400, "{\"message\":\"Bad request\"}"); }` so an allocation failure or a bad JSON path cannot terminate the process. Optionally cap concurrent connection threads, for example with an `std::atomic<int>` counter and a 429 answer above 16.
- Verify: add two cases to `ui/tests/bshare-test.sh`: a raw socket POST to `/api/localsend/v2/register` with `Content-Length: -1` and a body, and one with `Transfer-Encoding: chunked` and chunk `-1`. Each should get a 400 (or the connection closed), and the server must still answer `/info` afterwards. Build with `make -C ui banana-bshare` (needs the libcurl/libcrypto dev packages; they were not on this review host).
- Needs hardware: no

### LIB-02: SMB keepalive uses libsmb2's synchronous `smb2_echo`, which the file itself documents as freeing memory under a pending request (UAF), and it stalls the session for up to 30 s
- Severity: medium
- Location: ui/src/fetch/remote_smb.cpp:212-215; caller ui/src/fetch/main.cpp:187-190 (`Session::idle`, every 30 s of idleness)
- Problem: the header of remote_smb.cpp says libsmb2 6.2's synchronous wrappers "free what an unanswered request still points at when the connection fails, and the context's end then writes into freed memory". Every other request in the file therefore goes through `call()`/`wait()` with async functions. `keepalive()` is the exception: it calls the synchronous `smb2_echo(t.ctx)`. Its failure case is exactly when it gets used: an idle NAS that hung up, or Wi-Fi gone after sleep. The echo fails and leaves a queued PDU pointing at the freed sync callback data. The next `connect` (`be.reset()`) or session end runs `~SmbBackend` -> `smb2_destroy_context`, which calls that PDU's callback into freed memory: heap corruption in `banana-fetch serve`. The return value is also ignored, so the tree is not marked dead and the next `list` uses a broken context. While the echo blocks, the session cannot read requests, so the Files server page hangs for up to `TIMEOUT` (30 s).
- Evidence:
  ```cpp
  void keepalive() override
  {
      for (auto& t : trees) if (!t.dead) smb2_echo(t.ctx);
  }
  ```
  `buildroot/package/libsmb2/libsmb2.mk`: `LIBSMB2_VERSION = 6.2`.
- Fix: use the async echo through the existing `call()` helper. On failure, `call()` -> `fail()` marks the tree(s) dead, and the abandoned `Call` is freed by its own callback.
  ```cpp
  void keepalive() override
  {
      for (size_t i = 0; i < trees.size(); i++)
      {
          if (trees[i].dead) continue;
          smb2_context* c = trees[i].ctx;
          int st = 0;
          void* data = nullptr;
          call(c, "Keeping the connection", [&](Call* k) { return smb2_echo_async(c, answered, k); }, st, data);
      }
  }
  ```
  (`fail()` only flags trees and never erases them, so indexing `trees` here is safe.)
- Verify: `ui/tests/fetch-test.sh` with the Samba container (`ui/tests/servers`). Open a share in a `serve` session, then stop Samba (`docker stop`) and wait over 60 s. Send `list /share` and then `quit`. Run banana-fetch under `valgrind --error-exitcode=1` or build with `-fsanitize=address`: there should be no invalid write at exit, and `list` should report a network error quickly instead of after 30 s.
- Needs hardware: no

### LIB-03: unpacking writes nothing to the card before the archive is deleted, so a power cut can lose both the archive and the game
- Severity: medium
- Location: ui/src/fetch/archive.cpp:567-577 (extractZip: no fsync), :618 (extract7z), :820-830 (extractArchive: moveInto then return), ui/src/fetch/runner.cpp:383-390 (`unpacked`: record, then `unlink` every volume), :494 (the only `sync()`, after the whole queue)
- Problem: the archive's files are written to `<card>/.banana-unpack/x-*` and renamed into the ROM folder. Then `unpacked()` records "unpacked" in the `.done` file (which is fsynced) and, with "delete archive" on, unlinks every volume. Nothing forces the extracted data to the card before the unlinks. The only `sync()` comes when the runner's queue is empty, and with `IOPRIO_CLASS_IDLE` writeback of hundreds of MB to an exFAT SD card takes a long time. If the handheld loses power (battery, lid sleep followed by a dead battery) in that window, exFAT/vfat has no ordering guarantee between the directory updates (archive deleted, renames done) and the file data. The card can come back with the archive gone, the game files present but zero-length or with stale clusters, and the job marked "unpacked", so it is never redone. The module header promises "a stop or a failure never leaves half a game in a ROM folder".
- Evidence: `extractZip` does `open ... z.read(...) ... close(fd)` with no `fdatasync`. `extractArchive` returns right after `moveInto(...)`. In runner.cpp:
  ```cpp
  record(i, "unpacked", baseName(archive));
  ...
  if (j.deleteArchive)
      for (auto& v : volumes(archive)) unlink(v.c_str());
  ```
- Fix: make the result durable before the job says "unpacked", and therefore before any deletion. One `syncfs` of the target card after the move is enough. A crash before it leaves the archive in place and the outcome still "got", so the next run unpacks again over the partial files.
  ```cpp
  // archive.cpp, extractArchive, after a successful moveInto:
  if (!moveInto(contentRoot(tmp, o.unwrap), dst)) r = localError(errno, "Moving the files into " + dst);
  else
  {
      int dfd = open(dst.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
      if (dfd < 0 || syncfs(dfd) != 0) r = localError(errno, "Writing " + dst + " to the card");
      if (dfd >= 0) close(dfd);
      if (r && o.progress) o.progress(1);
  }
  ```
  (`#include <unistd.h>` already has `syncfs` with `_GNU_SOURCE`, which g++ defines.) Also check `close(fd)`'s return in extractZip: a deferred write error on vfat shows up there. Downloads (`transfer.cpp`) already `fdatasync` before the rename. The rename's directory entry is not synced, but a download deletes nothing afterwards, so that path is fine.
- Verify: `ui/tests/fetch-test.sh` still passes (unpack cases). On the Thor: start a job with "delete archive" on a ~1 GB zip and pull power right after the job page says done. After boot the game must be complete (`7zz t` the original, or compare CRCs), or the archive must still be there and the job must redo the unpack.
- Needs hardware: yes (only for the power-cut check; the code change is host-testable)

### LIB-04: Thor: the passwords' key uses `/proc/device-tree/serial-number`, which OpenABL is unlikely to provide, so `nas.key` on the card alone opens every NAS password
- Severity: medium
- Location: ui/src/fetch/servers.h:36 (default `serial = "/proc/device-tree/serial-number"`), ui/src/fetch/secret.cpp:58-67; docs/ARCHITECTURE.md:331 and docs/ROADMAP.md:73 (the promise, written for "the mainline U-Boot")
- Problem: the design says the card read on a computer does not reveal the passwords, because the HKDF salt is the SoC serial number. That node is filled in by U-Boot on the RG DS. The Thor boots through OpenABL (docs/THOR-OS.md:20), which as far as I know does not set `/serial-number` (Qualcomm puts the serial in `androidboot.serialno` on the command line and in `/sys/devices/soc0/serial_number`). Without the node, `id` is empty, no salt is used, and `nas.key` plus `nas.conf` from the exFAT card decrypt every password. The only sign is a log line ("sealed with banana/nas.key alone"). Unverified on hardware, but nothing in the code handles the Qualcomm case.
- Fix: try sources in order, so existing RG DS behaviour is unchanged:
  ```cpp
  // secret.cpp, SecretBox::open: replace the single read of `from`
  std::vector<std::string> sources = { from };
  if (from == "/proc/device-tree/serial-number")
      sources.push_back("/sys/devices/soc0/serial_number");	// Qualcomm socinfo (the Thor, OpenABL)
  for (auto& src : sources)
  {
      std::ifstream f(src, std::ios::binary);
      std::string v((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
      id.clear();
      for (char c : v) if (c != '\0' && c != ' ' && c != '\n' && c != '\r' && c != '\t') id += c;
      if (id.find_first_not_of('0') == std::string::npos) id.clear();
      if (!id.empty()) break;
  }
  ```
  Passwords already sealed on a Thor without a salt will no longer open. They are then simply asked for again, which `prepareServer` and `openServer` already handle. To avoid that, `unseal` could retry with an unsalted key and `put`/`keepPassword` reseal. Optional.
- Verify: on the Thor, `ls /proc/device-tree/serial-number; cat /sys/devices/soc0/serial_number`. After the fix, saving a password must not log "no serial number in /proc/device-tree". Host: `BANANA_FETCH_TEST_SERIAL` already covers the "another handheld" case in fetch-test.sh.
- Needs hardware: yes

### LIB-05: banana-sync deletes the card's synced copy of a game whenever that game is skipped in one run (RomM `missing_from_fs`, one unsafe file name, a psx set with no disc listed)
- Severity: medium
- Location: ui/src/sync.cpp:840 (Romhost `ok=false`), :1028, :1066, :1073 (RomM `m.skipped++`), :1338-1345 (want/keep), :1437-1446 (the `gone` list), :1513-1522 (unlink)
- Problem: `syncRoms` puts a file in `want` (or `keep`, for games not chosen) only if its game is in the manifest. A game skipped in this run is in neither, so every file of it in `c.files` lands in `gone` and is unlinked, provided it is unchanged on the card, which is the normal case. Triggers:
  - RomM flags a ROM `missing_from_fs` when its scan cannot see the file, for example the NAS share was unmounted for a moment during RomM's scan.
  - The server adds one file with a name `safeRel` refuses to an existing Romhost game.
  - A PSX set's detail lists no `.cue`/`.chd`.

  The `emptyList` guard only helps when the whole manifest is empty. The user sees their games disappear from the handheld until the next good sync downloads them again, which costs GBs over Wi-Fi. A missing_from_fs ROM never comes back.
- Fix: carry the skipped games' known paths through as "held" and never delete them:
  ```cpp
  // struct Manifest: add
  std::set<std::string> held;	// paths (or prefixes ending in '/') of games skipped this time: left as they are
  // Romhost, where ok == false (line ~840):
  if (ok) sys.games.push_back(game); else { m.skipped++; m.held.insert(sys.folder + "/"); }
  //   (or, finer: insert each safeRel f->str("path") of that game, collected before the break)
  // RomM, at each m.skipped++ for a rom `it` with folder/fsName:
  m.held.insert(folder + "/" + fsName);
  m.held.insert("psx/" + fsName + ".m3u");
  m.held.insert("psx/.discs/" + fsName + "/");
  m.held.insert(folder + "/media/box/" + stemOf(fsName) + ".png");
  m.held.insert(folder + "/media/box/" + stemOf(fsName) + ".jpg");
  // syncRoms, building `gone` (line ~1441):
  auto isHeld = [&](const std::string& p) {
      for (auto& h : m.held) if (p == h || (h.back() == '/' && p.compare(0, h.size(), h) == 0)) return true;
      return false;
  };
  if (isHeld(kv.first)) continue;
  ```
  Also treat a run with `m.skipped > 0` as not complete for the etag (`if (res.errors.empty() && !m.skipped) c.etag = m.etag;`), so that Romhost sends the full manifest again next time.
- Verify: extend `ui/tests/fake-romm.py` / `fake-sync.sh`: sync a ROM, then serve it with `"missing_from_fs": true`, sync again, and the ROM must still be on the card with `removed: 0` in sync.log. Same for a Romhost game that gains a file `../x`.
- Needs hardware: no

### LIB-06: huge libraries: `Library::scan()` runs on the UI thread under `uiLock` and stats every gamelist picture and video, about 6-8 `stat`s per game on exFAT
- Severity: medium (performance)
- Location: ui/src/library.cpp:735-790 (`exists(...)` in `gamelistBox`, the `&it->second.image/thumb` loop, `video`, `cart`, `boxback`), ui/src/main.cpp:4326-4340 (rescan on a card change, in the main loop with `worker.uiLock` held), library.cpp:572-590 (`watchDirs` walks all game folders again)
- Problem: for each game with a gamelist.xml entry, the scan calls `exists()` (a `stat`) on thumb and image twice each, then on video, cartridge and boxback. A scraped 5,000-game card means about 35,000 path lookups. On exFAT a lookup that misses walks the whole directory, which is the very reason `MediaIndex` was added for `media/`. Gamelist paths (`./images/x-image.png`, `./media/box/...`) bypass that cache. The rescan runs synchronously in the main loop holding `uiLock`, so the menu freezes (no frames, no input) every time a game folder changes, for example during a download or an unpack. `watchDirs()` then re-walks every system's subfolders as well.
- Fix: (1) answer existence from the directory cache the scan already builds:
  ```cpp
  // MediaIndex: add
  bool has(const std::string& path)
  {
      size_t s = path.rfind('/');
      if (s == std::string::npos) return false;
      std::string d = path.substr(0, s), name = path.substr(s + 1);
      auto it = dirs.find(d);
      if (it == dirs.end())
      {
          std::unordered_map<std::string, std::string> names;
          if (DIR* dd = opendir(d.c_str())) { while (dirent* e = readdir(dd)) if (e->d_name[0] != '.') names.emplace(lower(e->d_name), e->d_name); closedir(dd); }
          it = dirs.emplace(d, std::move(names)).first;
      }
      return it->second.count(lower(name)) > 0;
  }
  ```
  and pass `media` into `gamelistBox`, replacing every `exists(x)` in the gamelist block of `scan()` with `media.has(x)`. Paths with `..` or symlinks are rare in gamelists; fall back to `exists()` when `x` contains "/../". (2) Later: build the new `shelves` vector on a worker thread and swap it in under `uiLock` (the scan reads only files plus `defs`/state loaded at its start), so a rescan never blocks frames.
- Verify: `tests/fixture.sh` with a generated 5,000-entry gamelist (images in `images/`), and time `lib.scan()` (logf before/after) before and after the change. On the Thor, with a real scraped card, log the scan time at boot ("the games on the card changed") and watch for frame stalls while banana-fetch unpacks into a ROM folder.
- Needs hardware: yes (for the real numbers; the change is host-testable)

### LIB-07: a short or failed read of `nas.key` silently makes a new key, overwriting the old one and losing every saved password
- Severity: low
- Location: ui/src/fetch/secret.cpp:40-56
- Problem: `if (k.size() == 32) ... else` generate and `rename` over `keyPath`. An `ifstream` that fails for any reason (EIO on a flaky card, the card not fully mounted yet, a race with another process mid-rename) is treated as "no key". The real key is then replaced, and every `v2:` password in nas.conf becomes undecryptable for good. Two banana-fetch processes opening the box at first use can also write different keys.
- Fix: only create the key when the file does not exist:
  ```cpp
  struct stat st;
  if (stat(keyPath.c_str(), &st) == 0 && !have) return false;	// there but unreadable/damaged: don't destroy it
  // else (ENOENT): create with O_CREAT | O_EXCL on keyPath + ".new"... and link()/rename as now
  ```
  and use `O_EXCL` on the temp file so that two creators cannot both win.
- Verify: fetch-test.sh: write a 31-byte `nas.key` and check that `put` with a password reports it could not seal, and the file is unchanged.
- Needs hardware: no

### LIB-08: zip members are inflated without a cap at their declared size, so a lying zip can fill the card past the space check
- Severity: low
- Location: ui/src/zipdir.cpp:120-158 (`out` checked against `e.size` only after the stream ends), ui/src/fetch/archive.cpp:811-817 (space check uses declared sizes)
- Problem: `extractArchive` checks free space against the central directory's `size` fields, then `ZipDir::read` inflates until `Z_STREAM_END` and streams everything to the card. A crafted member (declared 1 KB, inflates to 10 GB) fills the card (ENOSPC). Other writers suffer meanwhile (saves, the menu's state files), and only then does the job fail and remove the temp folder. Stored members are not checked against `size` either.
- Fix:
  ```diff
  -			size_t got = buf.size() - s.avail_out;
  -			if (!got) continue;
  -			out += got;
  +			size_t got = buf.size() - s.avail_out;
  +			if (!got) continue;
  +			if (out + got > e.size) { ok = false; break; }	// more than the directory says: a lie or damage
  +			out += got;
  ```
  and at the top of the `method == 0` branch: `if (e.csize != e.size) return false;`.
- Verify: add a zip to `ui/tests/archives` whose central-directory `uncompressed size` is patched smaller than the data. The unpack must fail with "is damaged in the archive" before writing more than the declared size.
- Needs hardware: no

### LIB-09: Pokemon companion: the icon palette-index table is read past what was bounds-checked
- Severity: low
- Location: ui/src/pokemon.cpp:682, :700-705
- Problem: `ip = romPtr(rom, n, 0x13c, ns + 1)` checks `ns + 1` bytes, but the loop runs `i < std::max(ns, 413)` and reads `rom[ip + i]`. On a hack whose species count is detected as fewer than 413 and whose table sits near the end of the ROM, this reads past the buffer (`readRom` sizes the vector to the file). The result is wrong icons, or rarely a crash on the companion thread.
- Fix: `if (g >= 0 && (size_t)ip + i < n && rom[ip + i] < pals.size())`.
- Verify: `make -C ui tests/pokemon-test && ui/tests/pokemon-test /tmp/out` still passes. Under `-fsanitize=address`, a synthetic ROM with `ns = 300` and the palette-index table at `n - 301` no longer reports a heap overflow.
- Needs hardware: no

### LIB-10: banana-sync sends the RomM bearer token to whatever host an absolute cover URL names
- Severity: low
- Location: ui/src/sync.cpp:1090 (`f.url = urlFix(cover starts with "http" ? cover : server + cover)`), :1497 (`fetchTo(f->url, b.auth(), ...)`)
- Problem: every download, covers included, carries `Authorization: Bearer <token>`. A RomM whose `path_cover_large` is absolute (an external or IGDB URL, or a proxy setup) causes the long-lived device token to be sent to a third-party host, in clear text if that URL is `http://`. curl's own strip-on-redirect rule does not apply here, because this is the first request.
- Fix: only authenticate requests to the paired server:
  ```cpp
  bool own = f->url.compare(0, c.server.size(), c.server) == 0 &&
             (f->url.size() == c.server.size() || f->url[c.server.size()] == '/');
  ok = fetchTo(f->url, own ? b.auth() : std::vector<std::string>{}, dst, ...);
  ```
- Verify: `fake-romm.py` returning `"path_cover_large": "http://127.0.0.1:<other port>/x.png"`. The second fake server must see no Authorization header.
- Needs hardware: no

### LIB-11: Bshare reports a file as received even when its rename failed, and nothing is fsynced
- Severity: low
- Location: ui/src/bshare.cpp:696-720
- Problem: the `.part` is written with `fwrite`/`fclose` (no `fsync`), and `rename(tmp, final)` is unchecked. On a rename failure (a name exFAT refuses, the card gone) the sender gets 200 "done" and a hidden `.x.part` file is left behind. After a power cut a "received" ROM can be empty.
- Fix: `ok = fflush(out) == 0 && fsync(fileno(out)) == 0 && fclose(out) == 0 && ...`. Then `if (rename(tmp.c_str(), final.c_str()) != 0) { unlink(tmp.c_str()); session->failed++; answer(r.fd, 500, ...); return; }`.
- Verify: bshare-test.sh (all cases still pass). Add a case with a read-only `received/` folder: the upload must get a 500 and count as failed.
- Needs hardware: no

### LIB-12: a download whose size is unknown resumes whatever `.part` of that name is there
- Severity: low
- Location: ui/src/fetch/transfer.cpp:131-133 (stale part dropped only when `it.size >= 0`), ui/src/fetch/main.cpp:143,163,282 (links get size -1)
- Problem: FTP symlinks and some listings give `size = -1`. Then a `.part` left by an earlier, different file of the same name (or the same name with changed content on the server) is appended to with REST/seek, and the result is renamed into place with no check at all. banana-sync's `fetchTo` already does the right thing (drops the part when the size is unknown).
- Fix: in `Downloader::download`: `if (it.size < 0 || have > it.size) { unlink(part.c_str()); have = 0; }`. Do the same in `attempt()` for the first try only: keep resuming within one `download()` call, so retries after a Wi-Fi drop still resume.
- Verify: fetch-test.sh "dir" server: plant `x.bin.part` with junk, then download a link to a file of the same name. The result must equal the source.
- Needs hardware: no

### LIB-13: RetroAchievements badge names from the API are used as a file path unchecked
- Severity: low
- Location: ui/src/ra_browse.cpp:162-170, :223
- Problem: `badgeFile(a.str("BadgeName"), ...)` builds `data + "/ra/badges/" + name + ".png"` and writes the downloaded body there as root. A `BadgeName` with `../` (a compromised API, a caching proxy) writes a `.png`-suffixed file anywhere. RA's badge names are digits.
- Fix: at the top of `badgeFile`: `if (name.empty() || name.find_first_not_of("0123456789abcdefABCDEF_-") != std::string::npos) return "";`.
- Verify: ra_test.cpp: a fake reply with `"BadgeName": "../../x"` produces no file outside `ra/badges`.
- Needs hardware: no

### LIB-14: Thor hardcoding in this area: Bshare and banana-sync name the Thor "RG DS Plus", and the DS icon cover size comes from whichever DSI connector the glob lists first
- Severity: low
- Location: ui/src/bshare.cpp:216-218 (`board == "rgds" ? "RG DS" : "RG DS Plus"`; also settings_bshare.cpp:247-248), ui/src/sync.cpp:1672-1679 (`deviceName`), ui/src/library.cpp:249-259 (`glob("/sys/class/drm/card*-DSI-*/modes")`, the first DSI mode's width)
- Problem: on the Thor (`/etc/banana/board` = `thor`) LocalSend peers and Bshare's own page show "RG DS Plus", and RomM/Romhost pairings fall back to the hostname. The Thor has two DSI panels of different sizes, possibly reported in portrait (`1080x1920`). The cover-icon size (`214 * w / 640`) then follows whichever connector globs first, rather than the top screen the cover is drawn on.
- Fix: map boards to names in one place (`thor` -> "AYN Thor", `rgds-plus` -> "RG DS Plus", `rgds` -> "RG DS", else the DT model), and use it in bshare.cpp, settings_bshare.cpp and sync.cpp `deviceName()` (`model.find("Thor")`). For the icon size, take the top panel's logical width from the hardware profile (`etc/banana/hw/*.conf`, as layout.cpp does) or from the renderer's known top-screen size, instead of globbing DSI connectors. Use `max(a, b)` of the mode if the panel is mounted rotated.
- Verify: on the Thor, the LocalSend app on a phone shows "AYN Thor"; `ls /sys/class/drm/*DSI*/modes` and check that a DS game without box art shows its icon cover at the frame size on the top screen.
- Needs hardware: yes

---

## Summary

| ID | Severity | Title |
|---|---|---|
| LIB-01 | high | Bshare: negative Content-Length / chunk size aborts banana-bshare (unauthenticated), over-reads in upload |
| LIB-02 | medium | SMB keepalive uses sync `smb2_echo`: use-after-free on a dead link, 30 s stall |
| LIB-03 | medium | Unpack not synced before the archive is deleted: power cut can lose both |
| LIB-04 | medium | Thor/OpenABL: no DT serial-number, NAS passwords protected by nas.key alone |
| LIB-05 | medium | banana-sync deletes the synced files of games skipped in one run |
| LIB-06 | medium | Library scan on UI thread, ~7 stats per gamelist game on exFAT (huge libraries freeze) |
| LIB-07 | low | nas.key regenerated on any failed/short read: saved passwords lost |
| LIB-08 | low | Zip inflate not capped at declared size (lying zip fills the card) |
| LIB-09 | low | Pokemon icon palette-index table read out of bounds |
| LIB-10 | low | Bearer token sent to absolute cover URLs on other hosts |
| LIB-11 | low | Bshare: unchecked rename, no fsync of received files |
| LIB-12 | low | Unknown-size download resumes a stale `.part` |
| LIB-13 | low | RA badge name used unsanitised as a path |
| LIB-14 | low | Thor named "RG DS Plus"; icon cover size from an arbitrary DSI connector |

## Not checked

- `ui/tests/run.sh`, `fetch-test.sh` and `bshare-test.sh` were not run (the review host lacks the libcurl/libssh2/libsmb2 dev headers; `make banana-bshare` failed on `curl/curl.h`). LIB-01 was reproduced with the extracted function instead.
- libsmb2 6.2's `lib/sync.c` itself was not read. LIB-02 relies on remote_smb.cpp's own header comment about it.
- Whether 7zz (as packaged) restores symlinks or hard links from RAR5/7z on Linux. The listing and `removeJunkAndLinks` were reviewed, but 7zz's behaviour was not tested.
- cart3d.cpp rendering math, carts.cpp texture uploads from the worker thread (`be->upload` in `workOnce`; whether the backend is thread-safe was not traced), pokemon.cpp's ~1,800 lines beyond the table readers sampled, pokemap.cpp beyond lz77/kanto, charsets.cpp, remote_dir.cpp (test-only).
- TLS CA bundle presence in the image (for banana-sync/scrape/ra_browse HTTPS with verification on) and `homesync_tls = off` UX.
- FTP data-channel behaviour against hostile PASV replies (left to libcurl defaults), SMB signing being "enabled" rather than "required" (a design choice; there is no server identity pinning for SMB).
