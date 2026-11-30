# Review 07 (AREA EXT): rocknix/, store/, tools/, web/, .github/workflows/ci.yml

Scope: the ROCKNIX packaging (`rocknix/packages`, `rocknix/sideload`, `rocknix/tests`), the Store (`store/`, and the
package manager it runs: `rocknixds-store` from JorreFog/ROCKNIXDS at `ed9e3b5` with
`buildroot/patches/rocknixds-store/0001-0003`), `tools/` (rocknix-banana.sh, rocknix-sideload.sh,
rocknix-register.py, theme-studio), `web/`, and CI.

How it was checked: the Store's package manager was downloaded at the pinned commit
(`raw.githubusercontent.com/JorreFog/ROCKNIXDS/ed9e3b5.../store/device/rocknixds-store`), BananaOS's three patches were
applied with `git apply`, and `store/test-banana.py` was run against it (all checks pass). A small proof-of-concept
script (in EXT-02 below) was run against the same patched file. `sh rocknix/tests/run.sh`,
`node tools/theme-studio/tests/{expr,optimize}.test.js` were run (they pass). CI's shell-parse loop was run locally.
`gh run list` was used to read CI's recent history.

---

### EXT-01: CI is red on every push: it hasn't run for a week, and its shell-parse step fails on tools/rocknix-sideload.sh
- Severity: high
- Location: .github/workflows/ci.yml:60-61 ("Shell scripts parse"); tools/rocknix-sideload.sh:1,18
- Problem: two separate problems.
  1. Nothing has run in CI since 2026-11-23. `gh run list` shows all recent runs (40 of the last 40) failing within
     3-6 s. The annotation is "The job was not started because recent account payments have failed or your spending
     limit needs to be increased". That is an account/billing problem, not a code bug, but it means no check in this
     report's list (or any other) runs on pushes now.
  2. Once jobs start again, `checks` will fail at "Shell scripts parse". The loop runs `sh -n` (dash on
     ubuntu-24.04) on every `tools/*.sh` that has no python shebang. `tools/rocknix-sideload.sh` is a bash script
     (`#!/usr/bin/env bash`) that uses arrays (`SSH=(ssh -o ...)`, `common=(...)`, `"${SSH[@]}"`), which dash can't
     parse. The step exits 1.
- Evidence (the CI loop run locally):
  ```
  $ for f in ... tools/*.sh ...; do case "$(head -n 1 "$f")" in '#!'*python*) continue;; esac; sh -n "$f" || echo FAIL $f; done
  tools/rocknix-sideload.sh: 18: Syntax error: "(" unexpected
  FAIL tools/rocknix-sideload.sh
  ```
  ```
  $ gh run view 46515359886
  X The job was not started because recent account payments have failed or your spending limit needs to be increased.
  ```
- Fix:
  1. Billing: the repository owner fixes the Actions spending limit or payment under GitHub's Billing & plans. This
     can't be fixed in code.
  2. Parse each script with the shell its shebang names:
  ```diff
  -        run: for f in system/rootfs/etc/init.d/* ... tools/*.sh system/rootfs/usr/libexec/banana/hw-env; do case "$(head -n 1 "$f")" in '#!'*python*) continue;; esac; sh -n "$f" || exit 1; done
  +        run: |
  +          for f in system/rootfs/etc/init.d/* system/rootfs/usr/bin/* system/rootfs/usr/libexec/banana/* system/rootfs/etc/banana/sleep.d/* buildroot/board/rgds/*.sh buildroot/board/thor/*.sh tools/*.sh system/rootfs/usr/libexec/banana/hw-env rocknix/sideload/banana-ns rocknix/sideload/099-banana rocknix/packages/ui/banana-frontend/sources/rocknix-device rocknix/packages/ui/banana-frontend/sources/rocknix-frontend rocknix/packages/ui/banana-frontend/sources/start_banana.sh; do
  +            case "$(head -n 1 "$f")" in
  +              '#!'*python*) continue ;;
  +              '#!'*bash*) bash -n "$f" || exit 1 ;;
  +              *) sh -n "$f" || exit 1 ;;
  +            esac
  +          done
  ```
  (This also adds the ROCKNIX-side scripts, which ship on the Thor and weren't parsed by this step.)
- Verify: run the new loop locally under dash (`sh -c '<loop>'`). It should print nothing and exit 0. Then push and
  check that the `checks` job gets past "Shell scripts parse" (after billing is fixed).
- Needs hardware: no

### EXT-02: Store: a package's app.json (or the catalog) can install, replace or delete any directory, and write a 0755 file anywhere, as root
- Severity: high
- Location: rocknixds-store `layout()` (upstream store/device/rocknixds-store ~line 310-345 after the patches),
  `banana_path()` (buildroot/patches/rocknixds-store/0001-store-BananaOS-mode.patch, hunk at `@@ -62,8 +81,25 @@`),
  `list_in_menu()` (`tmp = os.path.join(folder, entry + ".new")`)
- Problem: `layout()` merges the catalog's `package`/`menu` and then the downloaded package's own `app.json` over
  them. For `dest` and `folder` the only check is `str(lay[k]).startswith("/storage/")`. Nothing rejects `..`.
  BananaOS's `banana_path()` turns `/storage/../victim` into `/data/../victim`, which is `/victim`.
  - `install()` then runs `os.replace(dest, old)` and `shutil.rmtree(old)` on that path, then moves the package
    there. The existing directory is deleted and replaced.
  - `remove()` deletes everything in `dest` except `keep`.
  - `entry` is never passed through `safe_rel` when the menu entry is written from a template (`launch` or
    `banana_run` set): `tmp = os.path.join(folder, entry + ".new")` followed by
    `os.replace(tmp, os.path.join(folder, entry))`. An `entry` such as `../../../x.sh` writes a 0755 shell script
    outside the Apps shelf.
  - Also not rejected: a `dest` that maps onto the Store's own folders. `/storage/.config/rocknixds/store` maps to
    `/data/store`, and anything under `/storage/.config/rocknixds/apps/...` maps to `/data/store/tiles`. Either one
    replaces (deletes) the Store's data or the whole Apps shelf. An app whose id is `store` gets
    `/storage/.config/rocknixds/store` as its default `dest`.

  The package author can already run code as root through `post_install`. The danger is that a mistaken or hostile
  `app.json` in a third-party release (eReaderDS, GBA DS) silently wipes user data or system folders, which the
  extractor's own `..` checks were written to prevent.
- Evidence: proof of concept against the pinned upstream file with the three patches applied. A pinned `file://`
  release whose zip has `evil/app.json` set to
  `{"dest": "/storage/../victim", "entry": "../../../escaped.sh", "launch": "VERSION"}`. Before the install,
  `<ROOT>/victim/` held a file `precious`. After `install evil`:
  ```
  STEP Installing 1.0 ... DONE 1.0
  <ROOT> ['escaped.sh']                              <- written outside /data/store/tiles
  <ROOT>/victim ['app.json', 'escaped.sh', 'VERSION'] <- "precious" is gone: the folder was replaced
  ```
  PoC script (save as `poc.py`, run `python3 -I poc.py <patched rocknixds-store>`):
  ```python
  import hashlib, json, os, subprocess, sys, tempfile, zipfile, shutil
  cli = sys.argv[1]; t = tempfile.mkdtemp(); root = t + "/root"
  os.makedirs(root + "/etc/banana"); open(root + "/etc/banana/version", "w").write("0.5.0\n")
  os.makedirs(root + "/data/store/tiles"); os.makedirs(root + "/victim"); open(root + "/victim/precious", "w").write("x")
  z = t + "/evil.zip"
  with zipfile.ZipFile(z, "w") as zf:
      zf.writestr("evil/app.json", json.dumps({"dest": "/storage/../victim", "entry": "../../../escaped.sh", "launch": "VERSION"}))
      zf.writestr("evil/VERSION", "1.0\n")
  d = hashlib.sha256(open(z, "rb").read()).hexdigest()
  share = t + "/share"; os.makedirs(share); shutil.copy(cli, share + "/rocknixds-store")
  json.dump({"schema": 1, "apps": [{"id": "evil", "name": "Evil", "release": {"url": "file://" + z, "version": "1.0", "sha256": d}}]},
            open(share + "/catalog.json", "w"))
  env = dict(os.environ, RNDS_STORE_PLATFORM="banana", RNDS_STORE_ROOT=root, RNDS_STORE_DEVICE="rgds",
             RNDS_STORE_MAIN_CATALOG="file://" + t + "/none.json")
  run = lambda *a: print(subprocess.run([sys.executable, share + "/rocknixds-store"] + list(a), env=env, capture_output=True, text=True).stdout)
  run("refresh"); run("install", "evil")
  for dp, dn, fn in os.walk(root): print(dp, fn)
  ```
- Fix: add a 4th patch, `buildroot/patches/rocknixds-store/0004-store-layout-paths-confined.patch`, against
  `store/device/rocknixds-store`. `tools/rocknix-banana.sh` already copies every `*.patch` in that folder into the
  ROCKNIX banana-apps package, so both builds pick it up. In `layout()`, replace the `for k in ("dest", "folder")`
  check with:
  ```python
      for k in ("dest", "folder"):
          p = str(lay[k])
          if not p.startswith("/storage/") or posixpath.normpath(p) != p or "/../" in p + "/" or "/./" in p + "/":
              raise Fail("%s: %s must be a plain path under /storage" % (i, k))
      # never onto the Store's own folders (its data, the Apps shelf as a whole)
      if lay["dest"] in ("/storage/.config/rocknixds", "/storage/.config/rocknixds/store",
                         "/storage/.config/rocknixds/apps") or \
              lay["dest"].startswith(("/storage/.config/rocknixds/store/", "/storage/.config/rocknixds/apps/")):
          raise Fail("%s: dest is the Store's own folder" % i)
      e = str(lay["entry"])
      if e and (e != os.path.basename(e) or e in (".", "..") or e.startswith(".")):
          raise Fail("%s: bad entry name" % i)
  ```
  (add `import posixpath` at the top). As a second guard, in `banana_path()` raise `Fail` when `".." in
  path.split("/")`. In `list_in_menu()`, use `safe_rel(entry)` when computing `tmp` and the final name. The catalog's
  current entries (ereaderds, gbads, bank, portmaster) all pass these rules.
- Verify: re-run the PoC. It must print `FAIL ...: dest must be a plain path under /storage` and leave
  `<ROOT>/victim/precious` in place. Then `python3 store/test-banana.py <patched rocknixds-store>` must still print
  `banana store: OK`. To build the patched file: download the pinned file, `git apply` the 4 patches (see EXT-04's
  CI step).
- Needs hardware: no

### EXT-03: Store trust model: the GitHub repositories named in a mutable catalog can run code as root on every handheld; the checksum only proves the download matches GitHub's API
- Severity: high (design; flagged so it's a deliberate decision)
- Location: store/catalog.json (`release.github` for ereaderds, gbads, bank); rocknixds-store `resolve()` /
  `release_of()` / `install()`; the catalog URL in 0001 patch
  (`https://raw.githubusercontent.com/JorreFog/BananaLinux/main/store/catalog.json`)
- Problem: for a `github` release, the version, the download URL and the expected sha256 (the API's
  `assets[].digest`, or a `.sha256` file next to the asset) all come from the same GitHub release. The catalog
  itself is fetched unsigned from `main` of the BananaLinux repo, and it replaces the packaged copy. So any of these
  can push code that runs as root (the package's `launch`/`post_install` scripts run as the menu's user, root) on
  every device that presses Update:
  - a push to that `main`;
  - a compromised or rogue release in `casualducko/eReaderDS`, `kyannon/gba-ds` or `JorreFog/ROCKNIXDS`;
  - a release made with a stolen token.

  The sha256 only protects against corruption in transit. Only PortMaster's entry is pinned (`url` + `sha256` in
  the catalog).
- Evidence: `release_of()`: `digest = str(a.get("digest") or "")` ... `res["sha256"] = digest[7:]`, read from
  `API.format(repo=repo)`. `install()`: `want = rel.get("sha256")` or, failing that,
  `fetch(rel["sha256_url"])`, then compares with the download. Nothing is signed.
- Fix (choose one, from least to most effort):
  1. Pin every third-party app in `store/catalog.json` the way PortMaster is: `"release": {"url": ..., "version":
     ..., "sha256": ..., "size": ...}`. A new upstream release then needs a reviewed catalog commit, which makes the
     catalog's git history the trust anchor.
  2. Sign the catalog: ship a minisign/ed25519 public key in the image
     (`/usr/share/banana/apps/store/catalog.pub`). Publish `catalog.json.minisig`. In `fetch_catalog()`, reject a
     network catalog whose signature doesn't verify (fall back to the packaged one). With the catalog signed, its
     pinned sha256 values are trusted too.
  3. At least: never let a network catalog add a `github` repo that the packaged catalog doesn't already list
     (an allow-list check in `fetch_catalog()`).
- Verify: (1) `python3 -c` over catalog.json asserting every `release` has `sha256`; `test-banana.py` already
  exercises pinned releases (PortMaster-style) if a case is added. (2) Unit test: a catalog with a bad signature
  falls back to the packaged one.
- Needs hardware: no

### EXT-04: The Store's test and Theme Studio's tests never run in CI
- Severity: medium
- Location: Makefile:68 (`ROCKNIXDS_STORE` is empty in CI, so "store test skipped"); Makefile:75-76 (`make
  theme-studio` isn't called by ci.yml); .github/workflows/ci.yml:41-42
- Problem: `make test` prints `store test skipped (set ROCKNIXDS_STORE ...)` in CI, so the patched package manager
  that ships on every image (and in the ROCKNIX image's banana-apps) is never tested. A patch that stops applying
  to the pinned commit, or a regression in BananaOS mode, is only found on a device. Theme Studio's JS tests
  (`expr.test.js` checks that the browser's expression port matches `ui/src/expr.cpp`) also never run, so the two
  can drift.
- Evidence: running the store test by hand passes:
  ```
  $ python3 store/test-banana.py <ed9e3b5 rocknixds-store + 0001..0003>
  ... banana store: OK
  $ node tools/theme-studio/tests/expr.test.js     -> ok 350/350 checks
  $ node tools/theme-studio/tests/optimize.test.js -> ok 86/86 checks
  ```
- Fix: add two steps to the `checks` job after "banana-ui and its helpers":
  ```yaml
      - name: The Store's package manager in BananaOS mode (the pinned ROCKNIXDS file with BananaOS's patches)
        run: |
          c=$(sed -n 's/^ROCKNIXDS_STORE_VERSION = //p' buildroot/package/rocknixds-store/rocknixds-store.mk)
          d="$RUNNER_TEMP/rnds" && mkdir -p "$d/store/device" && cd "$d" && git init -q
          curl -fsSL -o store/device/rocknixds-store "https://raw.githubusercontent.com/JorreFog/ROCKNIXDS/$c/store/device/rocknixds-store"
          for p in "$GITHUB_WORKSPACE"/buildroot/patches/rocknixds-store/*.patch; do git apply --include='store/device/*' "$p"; done
          python3 "$GITHUB_WORKSPACE/store/test-banana.py" "$d/store/device/rocknixds-store"
      - name: Theme Studio (the expression port vs the engine, Optimize, the schema)
        run: node tools/theme-studio/tests/expr.test.js && node tools/theme-studio/tests/optimize.test.js && (pip install jsonschema && python3 tools/theme-studio/tests/schema.test.py)
  ```
  (`actions/setup-node` isn't needed: ubuntu-24.04 has Node.) Add the EXT-02 PoC as a case in `test-banana.py`
  (expect FAIL, and the victim folder untouched) once 0004 exists.
- Verify: run the same commands locally. Both must pass. Then push and see both steps green.
- Needs hardware: no

### EXT-05: CI's Thor image job clones ROCKNIX into ./rocknix, which is this repository's own rocknix/ folder, so it can never work
- Severity: medium
- Location: .github/workflows/ci.yml:119-131 (`rocknix-thor` job)
- Problem: after `actions/checkout`, `$GITHUB_WORKSPACE/rocknix/` already exists (this repo's `rocknix/packages`,
  `rocknix/sideload`, `rocknix/ROCKNIX`...). `git clone ... https://github.com/ROCKNIX/distribution rocknix` fails
  with "destination path 'rocknix' already exists and is not an empty directory", so the step fails. If the clone
  were skipped, `tools/rocknix-banana.sh rocknix SM8550` would use BananaOS's folder as the ROCKNIX checkout, and
  the cache paths `rocknix/sources` / `cd rocknix && make docker-SM8550` would point there too. A
  `workflow_dispatch` with `thor_image: true` cannot produce an image.
- Evidence:
  ```yaml
      - name: ROCKNIX at the pin
        run: |
          c=$(sed -n 's/^commit=//p' rocknix/ROCKNIX)
          git clone --filter=blob:none https://github.com/ROCKNIX/distribution rocknix
  ```
  `ls rocknix/` in the repo: `README.md ROCKNIX packages patches sideload tests`.
- Fix: use a different directory, e.g. `rocknix-dist`, everywhere in that job:
  ```diff
  -          git clone --filter=blob:none https://github.com/ROCKNIX/distribution rocknix
  -          git -C rocknix checkout "$c"
  +          git clone --filter=blob:none https://github.com/ROCKNIX/distribution rocknix-dist
  +          git -C rocknix-dist checkout "$c"
         - name: BananaOS into it
  -        run: sh tools/rocknix-banana.sh rocknix SM8550
  +        run: sh tools/rocknix-banana.sh rocknix-dist SM8550
  ...
  -          path: rocknix/sources
  +          path: rocknix-dist/sources
  ...
  -        run: cd rocknix && make docker-SM8550
  +        run: cd rocknix-dist && make docker-SM8550
  ...
  -            rocknix/release/*.img.gz
  -            rocknix/release/*.tar
  +            rocknix-dist/release/*.img.gz
  +            rocknix-dist/release/*.tar
  ```
  (both cache steps' `path:`; keep the `hashFiles('rocknix/ROCKNIX', 'rocknix/packages/**')` keys as they are: those
  are the repo's files). Also check docs/THOR-ROCKNIX.md / docs/BUILD-THOR-IMAGE.md: if they tell users to clone
  ROCKNIX into `rocknix` inside this repo, change them the same way.
- Verify: `gh workflow run CI -f thor_image=true` gets past "ROCKNIX at the pin" and "BananaOS into it". Locally:
  `git clone --filter=blob:none https://github.com/ROCKNIX/distribution /tmp/rx && sh tools/rocknix-banana.sh
  /tmp/rx SM8550` succeeds.
- Needs hardware: no

### EXT-06: The ROCKNIX image route doesn't ship steam-thorbtn.py, so the Thor button does nothing in Steam on the built image
- Severity: medium
- Location: rocknix/packages/ui/banana-frontend/sources/start_banana.sh:67-68; rocknix/packages/ui/banana-frontend/package.mk
  (makeinstall_target); tools/rocknix-banana.sh; tools/rocknix-sideload.sh:68,88
- Problem: the menu's `Steam.sh` (written by start_banana.sh) starts the Thor-button helper only if
  `/storage/.banana/steam-thorbtn.py` exists. That file is installed only by `tools/rocknix-sideload.sh install`.
  The image route (`tools/rocknix-banana.sh` + the banana-frontend package) never copies it, and nothing else
  references it. On a built image, a tap or hold of the Thor button in Steam's Big Picture does nothing, and the
  3 s hold doesn't close Steam, which was the reason for adding the helper ("the owner had to restart the Thor to
  leave Steam").
- Evidence: `grep -rn steam-thorbtn` finds only rocknix/sideload/steam-thorbtn.py, start_banana.sh:67-68 and
  tools/rocknix-sideload.sh:68,88.
- Fix:
  - tools/rocknix-banana.sh (after the `cp -r .../themes ...` line):
    `cp "$HERE/rocknix/sideload/steam-thorbtn.py" "$P/sources/"`
  - package.mk makeinstall_target, in the `usr/share/banana/rocknix` block:
    `cp ${PKG_DIR}/sources/steam-thorbtn.py ${INSTALL}/usr/share/banana/rocknix/`
  - start_banana.sh, in the Steam.sh heredoc. The sideload's copy has to win, because `systemd-run` starts the
    helper outside banana-ns's namespace, where the sideload's /usr overlay isn't visible:
    ```sh
      T=/storage/.banana/steam-thorbtn.py; [ -f "$T" ] || T=/usr/share/banana/rocknix/steam-thorbtn.py
      [ -f "$T" ] &&
        systemd-run --unit=steam-thorbtn --collect --no-block /usr/bin/python3 "$T" >/dev/null 2>&1
    ```
  - Optionally add a check in rocknix/tests/real-image.sh or register.sh that the package installs it.
- Verify: after `tools/rocknix-banana.sh <rocknix> SM8550`, `ls <rocknix>/projects/ROCKNIX/packages/ui/banana-frontend/sources/steam-thorbtn.py`.
  On the Thor (image build): open Steam from Apps, then `systemctl status steam-thorbtn` is active. A tap opens Quick
  Access, and a 3 s hold returns to the menu.
- Needs hardware: yes (final check)

### EXT-07: Theme Studio's preview server accepts cross-site POSTs: any web page can write files into --themes / --themes-dir (the mounted SD card) and run the engine
- Severity: medium
- Location: tools/theme-studio/serve.py:229-250 (`do_POST`), 210-226 (`do_GET`)
- Problem: the server binds to 127.0.0.1, but it checks neither `Host` nor `Origin`, and it parses the body as JSON
  whatever its Content-Type. A page in the user's browser can send
  `fetch("http://127.0.0.1:8777/api/send", {method: "POST", mode: "no-cors", body: JSON.stringify({...})})`. That is
  a "simple" request with `text/plain`, so there is no preflight. It:
  - writes `<name>.json` plus any `assets` (arbitrary bytes, any relative path and extension, via
    `write_assets`) into `--themes-dir` (the handheld's mounted `banana/themes`) or `--themes`;
  - can run `ui/banana-ui` with an attacker-chosen `--script`, via `/api/render`.

  With DNS rebinding (no Host check), a page can also read `/api/themes` (the user's themes and their absolute
  paths) and `/api/health`.
- Evidence:
  ```python
  def do_POST(self):
      path = self.path.split("?", 1)[0]
      if path not in ("/api/render", "/api/send", "/api/themes/save"): ...
      n = int(self.headers.get("content-length", "0"))
      req = json.loads(self.rfile.read(n) or b"{}")        # no Origin/Host/Content-Type check
  ```
- Fix: at the start of `do_GET` (for `/api/*`) and `do_POST`:
  ```python
  def _trusted(self):
      host = (self.headers.get("host") or "").split(":")[0]
      if host not in ("127.0.0.1", "localhost", "[::1]"):
          return False
      origin = self.headers.get("origin")
      if origin and origin.rstrip("/") not in ("http://127.0.0.1:%d" % self.server.server_port,
                                               "http://localhost:%d" % self.server.server_port):
          return False
      return True
  ```
  In `do_POST`, also require `self.headers.get("content-type", "").startswith("application/json")`, which forces a
  CORS preflight that the server never answers. Return 403 when either check fails. app.js's own `fetch` calls must
  send `Content-Type: application/json` (check `grep -n "fetch(" tools/theme-studio/app.js`). When `--host` isn't
  loopback, add that host to the allowed list.
- Verify: `python3 tools/theme-studio/tests/serve.test.py` still passes. `curl -s -o /dev/null -w '%{http_code}' -H
  'Origin: http://evil.example' -H 'Content-Type: text/plain' -d '{"theme":{}}' http://127.0.0.1:8777/api/render`
  prints 403.
- Needs hardware: no

### EXT-08: ROCKNIX package.mk files have no PKG_SHA256: the Thor image's sources aren't verified (the Buildroot side is)
- Severity: low
- Location: rocknix/packages/apps/banana-apps/package.mk:10-13; rocknix/packages/emulators/*/*/package.mk (all six);
  mame-gnw uses a tag (`mame0289`), which upstream can move
- Problem: ROCKNIX's build checks a download against `PKG_SHA256` when the package sets one. None of Banana's
  packages set it, so a changed tarball (a moved tag, or GitHub regenerating archives) is built without notice. The
  Buildroot packages for the same sources do have hashes, e.g. buildroot/package/rocknixds-store/rocknixds-store.hash
  and buildroot/package/mame-gnw/mame-gnw.hash.
- Evidence: `grep -n PKG_SHA256 rocknix/packages -r` has no matches. Known values:
  - `rocknixds-store-ed9e3b5...tar.gz` (the same GitHub archive banana-apps downloads):
    `199771104a4853fd26bd51ad0b1282a5c4be8d29e45e844573180e37d5f2ada0`
  - `mame-gnw-mame0289.tar.gz`: `0929cc749afabcef892900e10dd90bd8b05f94a7dde8f367ac6a5d2082589f84`
- Fix: add `PKG_SHA256="..."` to each package.mk, using the two values above for banana-apps and mame-gnw. For the
  others, run `curl -fsSL <PKG_URL> | sha256sum` once, or take the value from ROCKNIX's `sources/<pkg>/*.sha256`
  after a build.
- Verify: `make docker-SM8550` (or `scripts/get <pkg>` inside ROCKNIX's build container) succeeds. Changing one
  digit makes the get step fail.
- Needs hardware: no

### EXT-09: rocknix-register.py silently skips an emulator whose system line it can't find
- Severity: low
- Location: tools/rocknix-register.py:79-81 (`add_cores`), 99-101 (`add_features`)
- Problem: if a ROCKNIX bump renames or moves `add_es_system <system>` (or the retroarch `<cores>` block in
  es_features.cfg), the `continue` / `if m:` paths add nothing and print nothing. The image then builds without
  BananaDS / BananaGBA / Game & Watch entries, and nobody notices until the Thor shows no BananaDS emulator row.
  `tools/rocknix-banana.sh` checks only ADDITIONAL_PACKAGES.
- Evidence: `m = re.search(r'^([ \t]*)add_es_system %s\s*$' ...); if not m: continue`
- Fix: collect the misses and exit non-zero (or at least print to stderr) when a package that is present (`pkg in
  have`) couldn't be registered:
  ```python
  missed = []
  ...
              if not m:
                  missed.append("%s/%s (no add_es_system %s)" % (emu, core, system)); continue
  ...
  if missed:
      sys.exit("rocknix-register: not registered: " + ", ".join(missed))
  ```
  Systems that ROCKNIX doesn't have on purpose (e.g. `famicom` or `sfc` if absent) need a small allow-list.
- Verify: `sh rocknix/tests/register.sh` still passes. Delete an `add_es_system nds` line in a scratch copy and the
  script exits 1.
- Needs hardware: no

---

## Summary

| ID | Severity | Title |
|---|---|---|
| EXT-01 | high | CI is red on every push: not run for a week (billing), and `sh -n` fails on bash tools/rocknix-sideload.sh |
| EXT-02 | high | Store: app.json/catalog `dest`/`folder`/`entry` allow `..`: arbitrary directory replace/delete and file write as root |
| EXT-03 | high | Store trust model: a mutable catalog and same-origin GitHub checksums; any listed repo can run root code |
| EXT-04 | medium | Store test and Theme Studio tests never run in CI |
| EXT-05 | medium | CI's Thor image job clones ROCKNIX into the repo's own rocknix/ and can never work |
| EXT-06 | medium | ROCKNIX image route doesn't ship steam-thorbtn.py (Thor button dead in Steam) |
| EXT-07 | medium | Theme Studio serve.py: cross-site POSTs write files into the themes folders / SD card |
| EXT-08 | low | ROCKNIX package.mk files have no PKG_SHA256 |
| EXT-09 | low | rocknix-register.py silently skips unregistrable emulators |

## Not checked
- The Store's C UI (`store/src/*.c` upstream, `0010-sdl-two-windows.patch`) and Döda Kvarter's sources: only the
  Python package manager was reviewed.
- `store/apps/activity/banana-activity.cpp` (3231 lines): only skimmed (input, DRM open). Also a prebuilt aarch64
  `store/apps/activity/banana-activity` binary is committed next to its source, which can go stale; nothing checks
  that it matches the source.
- Whether `PKG_TOOLCHAIN="make"` in bananasnes-lr runs makeinstall_target in `${PKG_BUILD}` (its relative
  `cp -a libretro/snes9x_libretro.so`), and whether bananads-sa's `${SOURCES}/melonds-sa/melonds-sa-<ver>.tar.gz` is
  the file name ROCKNIX's melonds-sa downloads to. Both need a ROCKNIX checkout or build.
- The sideload's overlay (lowerdir=/ with its upperdir on /storage) on the Thor's kernel, and banana-ns: needs the
  handheld.
- theme-studio-desktop (PySide6), tools/promo, tools/stress-roms, tools/showcase, the lang-* tools: only listed.
- web/: index.html, preview/ and save-mover/ were grepped for innerHTML/HTML injection. save-mover builds its DOM
  with textContent, and none was found. Theme Studio's Markdown renderer allows `javascript:` hrefs, but it only
  renders the repo's own guides (guide.js), so this was not reported.
- Thor-vs-RG DS hardcoding in `system/rootfs/usr/libexec/banana/run-store` (`DK_TOP=${BANANA_TOP:-DSI-2}`,
  `fe5e0000.i2c`): out of this area (system/). Its defaults are overridden under SDL, but the KMS path on a
  Buildroot Thor would use RG DS names.
