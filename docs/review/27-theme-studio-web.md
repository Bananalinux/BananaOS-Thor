# 27: Theme Studio, its desktop sibling, the website (AREA TS)

Scope: `tools/theme-studio/` (app.js, engine.js, schema.js, optimize.js, zip.js, render.js, serve.py, the wasm engine
build, premade themes, tests), `tools/theme-studio-desktop/`, `web/` (the site, its `preview/` page and the Save
Mover), and `docs/theme.schema.json` as the Studio uses it. Read alongside docs/design/BANANA-UX-SYSTEM.md and
docs/design/ENGINE-CHANGES.md (Peel, the redesign's reference theme).

Unlike the general brief, this pass was allowed to fix clear, contained bugs in this area with their tests passing.
**Every change is listed in "Changes made" at the end.** Nothing in `ui/src` or `system/` was touched. Nothing was
committed by this agent; note that the session's periodic "builders (work in progress): snapshot" commits picked the
edits up as they were made.

## State of the tests after this pass

| Test | Before | After |
|---|---|---|
| `schema.test.py` | FAIL (thor-oled.json) | ok, 24 themes, and every theme that `extends` another is also validated merged over it (Peel over Thor OLED) |
| `engine.test.js` | FAIL (stale wasm: 26 theme/size pairs) | ok: every example theme at 640x480, 1024x768 **and the AYN Thor's two screens**, plus new live checks (Thor screens, Peel over Thor OLED, the screensaver) |
| `serve.test.py` | ok, but cross-site POSTs accepted (EXT-07) | ok, with the EXT-07 checks (403 for cross-site, non-JSON and DNS-rebinding requests) and a Thor render of Peel |
| `expr.test.js` / `optimize.test.js` | ok 350 / ok 86 (later 90) | ok 350 / ok 94 (new Optimize cases) |
| `ui.test.sh` (headless Chrome) | not run before (no Chromium) | ok here with google-chrome: the page loads cleanly with the live wasm preview |
| `browser.test.py` (Firefox) | skipped | skipped (no Firefox here) |
| `tests/run.sh` | stopped at the first failure (`set -e`) | runs everything and lists the failures at the end |

Run: `BANANA_UI=<a banana-ui built from the current ui/src> sh tools/theme-studio/tests/run.sh`. The committed
`ui/banana-ui` on this machine was older than `ui/src` (`make -q` says rebuild); this pass built one in a scratch copy
of `ui/` with `-j2` instead of touching `ui/`, and `engine.test.js` now takes `BANANA_UI=<path>` for that.

---

### TS-01: The committed wasm engine could not be rebuilt from the current ui/src at all (build.sh's source list was stale), so it stayed stale
- Severity: high (the Studio's "what the handheld shows" preview was wrong for 26 theme/size pairs, thor-oled by up to 366k pixels)
- Location: tools/theme-studio/wasm/build.sh:79 (`SRC=`), tools/theme-studio/wasm/theme-wasm.cpp, tools/theme-studio/wasm/sources.sh
- Problem: `layout.cpp` now calls `banana::VideoPlayer` (video.cpp) and `banana::ra::lookup/changed`
  (ra_browse.cpp, curl and threads). build.sh compiled neither, so `em++` failed at link time with 6 undefined
  symbols. docs/review/12-tests.md only said "needs emscripten"; with emscripten it still would not have built.
- Evidence: `error: undefined symbol: _ZN6banana2ra7changedEv`, `..._ZNK6banana11VideoPlayer11nextFrameMsEv` (and
  `open`, `take`, `close`, `ra::lookup`).
- Fix (done): `src/video.cpp` added to build.sh's `SRC` and to sources.sh (without `BANANA_VIDEO` it is banana-ui's
  own stub: a video draws nothing, as on a build without FFmpeg); `ra::lookup`/`ra::changed` stubbed in
  theme-wasm.cpp (as banana-ui with no account: `game.raState` is ""). Rebuilt: `wasm/banana-engine.js` is current
  (sources `8a5e204372b112d7` at the time of writing).
- Verify: `node tools/theme-studio/tests/engine.test.js` prints "banana-engine.js is current" and no FAIL.
- Needs hardware: no

### TS-02: The rebuilt engine drew ★ (and any character outside Pixelify Sans and Inter) as a box: Peel's "★ Fav" differed from the handheld
- Severity: medium
- Location: tools/theme-studio/wasm/build.sh (`rm -f "$STAGE"/rnds/fonts/fusion-pixel-*.ttf`), theme-wasm.cpp `bt_init`
- Problem: banana-ui loads Fusion Pixel as the fallback font (main.cpp:2661 headless, 2755 on the device, whenever
  more than one language exists), which supplies ★, arrows, box drawing, Greek, Cyrillic. The wasm build deleted the
  font (7 MB, for its CJK) and never set a fallback. Peel's bottom screen differed by 136-824 pixels (max delta 221).
- Fix (done): build.sh keeps Fusion Pixel's non-CJK ranges with `pyftsubset` (`U+0020-07FF, U+1E00-1EFF,
  U+2000-2BFF, U+3000-303F, U+FF00-FFEF`, 270 KB; without fonttools it warns and drops it as before), and `bt_init`
  calls `rnds::setFallbackFont(f, 12, H / 480)` as banana-ui does. CJK text still draws as boxes in the Studio
  (documented in wasm/README.md).
- Verify: engine.test.js: `peel.json @640x480: 6 shots, the same as banana-ui's`.
- Needs hardware: no

### TS-03: The Studio could not preview the AYN Thor at all: one size for both screens, no board, no two-screen staging
- Severity: high (for the redesign: Peel and Thor OLED are made for 1920x1080 + 1240x1080)
- Location: theme-wasm.cpp (`bt_init` only), engine.js (`configure(w, h)`, `pixels()` assumed W x H), app.js
  (device picker had only 640x480 and 1024x768), serve.py `render()` (only `--size`)
- Problem: `SoftBackend::setScreens` and `banana-ui --screens` exist, but the binding never exposed them; the
  `"home": "tabs"` home needs `BANANA_BOARD=thor`, which the page never set. So Thor OLED showed its 4:3 fallback and
  Peel was drawn at 640x480 only.
- Fix (done):
  - theme-wasm.cpp: `bt_screens(w0,h0,w1,h1)`, `bt_screenWidth/Height(s)`, `bt_board("thor"|"")` (setenv before
    `bt_load`), `bt_touch` maps a staged screen's px into the canvas exactly as main.cpp's `openInput` does, and
    `bt_script`'s shots are written at each screen's own size.
  - engine.js: `configure(w, h, every, screens, board)`, `size(screen)`, per-screen `pixels()`/`stills()`; it still
    works with an older engine file (the calls are looked up, not assumed).
  - app.js: Device > "AYN Thor (1920 × 1080 + 1240 × 1080)": canvas 1440x1080 staged in the two screens, board
    thor; the canvases take each screen's aspect ratio and touches use each screen's size.
  - serve.py: `size: "thor"` runs `--size 1440x1080 --screens 1920x1080,1240x1080` with `BANANA_BOARD=thor`; any
    other size must be `WxH` (it was passed to argv unchecked).
  - engine.test.js: a third size, "thor", against `banana-ui --size 1440x1080 --screens 1920x1080,1240x1080` with
    `BANANA_BOARD=thor` (as ui/tests/setup-thor.sh): every example theme matches, Thor OLED's tabs home included.
- Verify: engine.test.js lines `@thor: 6 shots, the same as banana-ui's` and "the AYN Thor's screens (1920x1080,
  1240x1080), Peel over Thor OLED and the screensaver work"; serve.test.py "thor render: [(1920, 1080), (1240, 1080)]".
- Needs hardware: no

### TS-04: A theme that "extends" a shipped one (Peel, peel-light, thor-purple/white/rainbow) didn't load in the Studio or in serve.py
- Severity: high (Peel, the redesign's reference theme, failed with "error: no theme")
- Location: theme.cpp `basePath` (beside it, then `BANANA_THEMES`/the card, then `/usr/share/banana/themes`);
  build.sh (nothing embedded there); serve.py `render()` (theme written alone into a temp dir); engine.test.js
- Problem: the wasm FS and serve.py's temp dir had no `thor-oled.json` anywhere, so Peel's merged document was null.
- Fix (done): build.sh embeds the image's themes (`system/rootfs/usr/share/banana/themes/*.json` and their folders,
  1.3 MB) at `/usr/share/banana/themes`, the engine's IMAGE_DIR, and sources.sh hashes them; serve.py sets
  `BANANA_THEMES` to the repository's themes folder (unless already set); engine.test.js copies the extended
  themes beside the one under test for both builds.
- Verify: engine.test.js (Peel at three sizes); serve.test.py (Thor render of Peel, no theme errors).
- Needs hardware: no

### TS-05: Theme Studio's preview server accepted cross-site POSTs and DNS-rebinding reads (EXT-07, the corrected fix)
- Severity: medium
- Location: tools/theme-studio/serve.py `Handler.do_GET`, `do_POST`
- Problem: as EXT-07/verify-02-07: any page could write files into `--themes-dir` (the SD card) or run banana-ui
  with its own script via a `text/plain` POST; a rebinding page could read `/api/themes`.
- Fix (done): verify-02-07's corrected `_allowed_hosts`/`_trusted` (Host must be a loopback name with the port, or
  the `--host` LAN address; Origin, when sent, must be one of those; POSTs must be `application/json`): 403 otherwise,
  for `/api/*` GETs and every POST. Static files are still served to any Host.
- Verify: serve.test.py now posts with `Origin: http://evil.example` (text/plain and JSON), text/plain without
  Origin, and `Host: evil.example:<port>`: all 403 and nothing written; `/api/health` with the page's own Origin,
  `Host: localhost:<port>` and `Host: [::1]:<port>`: 200.
- Not done: `--host 0.0.0.0` only accepts loopback names (safe default). An `--allow-host NAME` option would let a
  LAN address in; not added.
- Needs hardware: no

### TS-06: docs/theme.schema.json was behind the engine (thor-oled.json failed; E8)
- Severity: medium (blocked EXT-04's CI step)
- Location: docs/theme.schema.json
- Problem: no `video` element type, no `screens.saver`, no `"tabs"` list source, no top-level `home`/`preview`, no
  `delay`. ENGINE-CHANGES E8 says "23 of the shipped themes fail": that is wrong, only thor-oled.json failed (the
  "(24 theme(s))" in the summary line is the number checked).
- Fix (done), all from ui/src (layout.cpp compile()/load(), theme.cpp): `type` enum + `video`; `delay` (video);
  `source` enum + `tabs`; `screens.saver`; top-level `home: "tabs" | null` (null: Peel takes Thor OLED's away) and
  `preview`. **The schema was fixed, not the themes**: thor-oled.json uses only what the engine reads.
  schema.test.py also validates each `extends` theme merged over its base with theme.cpp's `mergeJson` rules
  (a null removes a member), so an inherited bad member is caught.
- Verify: `python3 -I tools/theme-studio/tests/schema.test.py` -> `schema.test: ok (24 theme(s))`.
- Needs hardware: no

### TS-07: Optimize's pre-ticked "Safe" fixes broke stage-"screen" themes on the Thor: it folded W and H to 640 and 480
- Severity: medium (a user pressing Apply on Thor OLED or Peel gets a broken Thor layout, labelled "the screen looks exactly the same")
- Location: tools/theme-studio/optimize.js `Theme` constructor (`this.fixed` W=640, H=480)
- Problem: on `"stage": "screen"` the W/H hooks are each screen's own size (layout.cpp:1696 `scrW = screenStage ? aw : W`).
  Optimize offered `fold:vars.u: Write 0.444444 instead of "=min(H / 1080, W / 1240)"`, and likewise `v`, `PW`, `TW`
  in thor-oled.json, as SAFE. optimize.test.js's engine check only renders at 640x480, so it passed.
- Fix (done): W/H are not constants when `stage` is "screen", or when the theme `extends` another without saying
  `"stage": "canvas"` (it may inherit "screen"). Three new optimize.test.js cases.
- Verify: `node tools/theme-studio/tests/optimize.test.js` (94/94); Optimize on thor-oled.json offers only the real
  constant `vars.kMid`.
- Needs hardware: no

### TS-08: Optimize called the engine's newer hooks typing mistakes ("Nothing is called tabs")
- Severity: low
- Location: optimize.js `HOOKS`, `MOTION`
- Problem: `tabs`, `videoShowing`, `saverTime`, `screenX/Y/W/H`, `day`, `month`, `monthDay`, `paused`,
  `accent.ink(Sub)` were missing, so Thor OLED got "unknown-name" advice for each.
- Fix (done): added from layout.cpp's `hookNames`; `saverTime` counts as motion. Test case added.
- Verify: optimize.test.js "tabs, videoShowing, saverTime... are hooks".
- Needs hardware: no

### TS-09: The Studio couldn't show or edit the screensaver, the "settings" screens or a video element; its hook lists were behind
- Severity: low-medium
- Location: schema.js (`VIEWS`, `TYPE_PROPS`, `HOOKS`, `GAME_FIELDS`, `SYS_FIELDS`), app.js (view buttons, type
  picker, `previewView`, `followPreview`), engine.js, theme-wasm.cpp
- Fix (done): views "Screensaver" (`saver`) and "Settings" (`settings`) in the Layers tree; `video` element type
  (src, delay) and the `tabs` list source in the inspector; hooks and fields from layout.cpp for completion;
  `bt_saver(on)` in the binding and `ENGINE.saver()` (any button or tap ends it, as on the device; it stays on across
  edits). Picking the Screensaver view turns it on in the live preview. The Settings view can be edited but isn't
  previewed (the wasm has no Settings).
- Needs hardware: no

### TS-10: The desktop studio's export zipped files from outside the theme's folder ("../../" paths in a theme)
- Severity: medium (a shared theme can make the person who re-exports it leak local files into the zip they share)
- Location: tools/theme-studio-desktop/app.py `referenced_files` (used by Export and by Save As's copy)
- Problem: any string with a dot in its last 5 characters that names an existing file relative to the theme was
  zipped under that name: `"../../.config/x/settings.json"` put that file in the export, with a `../` entry name.
- Fix (done): paths with a `..` part or absolute ones are skipped.
- Verify: no PySide6 here, so only `python3 -m py_compile` was run. On a machine with PySide6: open a theme naming
  `"../secret.txt"` (with that file present), Export: the zip has only the theme and its own folder's files.
- Needs hardware: no

### TS-11: Unsafe paths from an opened .zip or theme went into the web Studio's assets (Export's zip, Send's request)
- Severity: low (engine.js and serve.py already refused them on their side; the export zip didn't)
- Location: app.js `putAsset`, `openFiles`
- Fix (done): `relPath()` (no leading / ~ or drive, no `..`); `putAsset` refuses others and returns whether it
  attached, so "attached"/"loose" status lines no longer list refused files; zip entries with such paths are
  skipped. `Engine_safe` uses it (it used to accept anything when the engine wasn't loaded).
- Needs hardware: no

### TS-12: A theme's colour went into the template gallery's CSS unchecked
- Severity: low
- Location: app.js `thumb()` in the template gallery (`pick`)
- Problem: `pick` only checked a leading `#`, so `"ink": "#fff;background:url(https://...)"` in a theme from
  `--themes` (or a template) set arbitrary CSS on the card (a request to any host when the gallery opens).
- Fix (done): `^#[0-9a-f]{3,8}$` only.
- Needs hardware: no

### TS-13: The desktop studio put theme names into Qt rich text
- Severity: low
- Location: tools/theme-studio-desktop/app.py:642 (the inspector's title label)
- Problem: the element type and component/path names come from the theme file and were interpolated into
  `<b>%s</b>`; Qt's AutoText renders them as HTML (`<img src=...>` loads a local image, markup spoofs the label).
  No script runs in Qt rich text, so it is cosmetic.
- Fix (done): `html.escape` on both.
- Needs hardware: no

### TS-14: engine.test.js compared pixel for pixel, but the wasm FreeType/libm can't be bit-identical to the PC's
- Severity: low (test meaningfulness)
- Location: tests/engine.test.js
- Problem: with the rebuilt engine 11 theme/size pairs differed by 1-1021 pixels, every one by at most 2 levels, all
  on anti-aliased edges of large glyphs (checked on swiss-poster: the edge ring of "036"). The old committed engine
  was built by emsdk with its FreeType 2.6 port; this one by Ubuntu's emscripten 3.1.6 with FreeType 2.13.2. The exact
  cause (the port's options or musl's math) was not pinned down.
- Fix (done): a pixel differs when a channel is off by more than `TOL` (default 2, `TOL=0` for exact); the rounding
  count is printed. The missing-★ bug (TS-02) was off by 221, so real drift still fails. Also: `KEEP=<dir>` created
  the dir before writing (it threw ENOENT), and the PPM header used the canvas size instead of the screen's.
- Needs hardware: no

### TS-15: Theme Studio's tests still don't run in CI (EXT-04)
- Severity: medium
- Location: .github/workflows/ci.yml (outside this area: not edited)
- Fix: now that schema.test.py passes, add after `make test`:
  ```yaml
      - name: Theme Studio (expressions, Optimize, the theme schema, the preview server)
        run: |
          sudo apt-get install -y python3-jsonschema
          node tools/theme-studio/tests/expr.test.js
          node tools/theme-studio/tests/optimize.test.js
          python3 -I tools/theme-studio/tests/schema.test.py
          python3 tools/theme-studio/tests/serve.test.py
  ```
  engine.test.js needs a current `ui/banana-ui` and ImageMagick (both in the job after `make -C ui host`); it is
  ~100 s for three sizes. It doesn't fail on a stale engine (it prints a NOTE), so a stale `banana-engine.js` only
  fails it when the pictures differ. Consider failing on staleness in CI.
- Needs hardware: no

### TS-16: Smaller things found and not changed
- `serve.py --size` is parsed and never used (help text now says so); `_send_theme` with a name containing `/`
  (`"a/b"`) fails with 500 because the parent directory isn't created.
- `zip.js read()` has no limit on the inflated size (a zip bomb exhausts the tab's memory; local tool, low).
- The Studio page has no Content-Security-Policy. A `<meta http-equiv>` CSP would need `'wasm-unsafe-eval'`, `blob:`
  images and inline style attributes, and behaves differently from `file://`: recommend testing it in both
  `ui.test.sh` and `browser.test.py` before adding.
- The Studio saves plain JSON: **all comments are lost**. Peel and Thor OLED are documented almost entirely in
  comments, so a Peel opened, edited and saved in the Studio loses its design notes. The desktop studio's
  `jsonc.dumps` has the same effect.
- `banana-engine.js` grew from 4.3 MB to 5.7 MB (the themes 1.3 MB, the fallback font 0.3 MB, base64). It is committed;
  each rebuild adds a blob of that size to git history.
- `pages.yml` and `web/index.html` link `JorreFog/BananaLinux` and `jorrefog.github.io/BananaLinux`, while this
  checkout's remote is `JorreFog/BananaOS-Thor`. Whether Pages is published from this fork could not be checked
  (github.com is blocked from here).

---

## Theme Studio and the redesign: what works, what doesn't (for ENGINE-CHANGES)

Checked with the rebuilt engine in Node (engine.js driven directly) and through serve.py:

| Works now | Detail |
|---|---|
| Open Peel | From the gallery (it is a template) or its .json: it loads, its `extends: "thor-oled"` resolves from the engine's own `/usr/share/banana/themes`, its `peel/` pictures likewise |
| Preview at the Thor's size | Device > AYN Thor: 1920x1080 top and 1240x1080 bottom, `BANANA_BOARD=thor` (Thor OLED's tabs home shows), touches mapped as on the device, same pixels as banana-ui (engine.test.js) |
| Edit | Every element of every view including `saver` and `settings`; `video` and `tabs` in the inspector; `home: null` round-trips |
| Export | Peel's json plus attached files; the base (thor-oled) is not exported, which is right: the handheld has it |
| Optimize | No longer breaks stage-screen layouts (TS-07), no false unknown-name advice (TS-08) |

What it can't do yet (add these when the engine changes land):
1. **Video**: a `video` element draws nothing in the Studio (no FFmpeg in the wasm), so Peel's planned "video snap"
   (E8) can be placed and edited but not seen. `videoShowing` stays 0.
2. **Settings, the quick menu, dialogs**: not in the wasm. Peel's `settings` member (material look, glyphs, help,
   plate/state), E4's `settings.top: "board"`, E9's dialogs/toasts and E13's ring can only be edited in the JSON tab
   and checked on the handheld or with `banana-ui --headless`.
3. **Schema-gated new members** (schema.test.py will fail until docs/theme.schema.json gets them, because these
   objects have `additionalProperties: false` or enums):
   - E4: `settings.top` enum += `"board"`.
   - E10: `behavior.idleMs`, `behavior.idleFadeMs`, `behavior.saverFps`.
   - E13: `settings.ringWidth`, `settings.ringGap` (`colors.warn/info/focus` are fine: `colors` takes any key).
   - E2/E8: new `input` actions (`search`, `settings`, `quick`, `options`, `firstTab`, `row-`, `row+`) are free
     strings in the schema; add them to `buttonAction.examples` and to schema.js `BUTTON_ACTIONS` for the picker.
4. **New hooks** to add to schema.js `HOOKS`/`GAME_FIELDS` (completion) and optimize.js `HOOKS` (or Optimize
   reports them as typing mistakes): E10 `idle`, E11 `textScale`, E5 `game.dlProgress`, E6 `item.kind`. `idle`
   must also go into optimize.js `MOTION` and the time-reading detection, since it drives frames.
5. **Rebuild the wasm** after any ui/src change the themes depend on: `sh tools/theme-studio/wasm/build.sh` (or the
   no-emsdk recipe in tools/theme-studio/wasm/README.md), then `engine.test.js`. If a new ui/src file is linked from
   layout.cpp/theme.cpp, add it to build.sh's `SRC` and sources.sh (TS-01).
6. **Desktop studio** (`tools/theme-studio-desktop`): its own engine port (engine.py) and its exact preview
   (exact.py, always `--size 640x480`) know nothing of `stage: "screen"` at Thor sizes, `video`, `tabs`, `saver` or
   `extends`; its VIEWS are home/library/launch/all. It is not a usable editor for Peel's Thor layout. Not fixed:
   PySide6 isn't installed here to test it.
7. **Idle dim (E10) and Reduced motion (E11)** can't be previewed: the page has a Motion toggle (`motion` hook)
   but no idle clock.

## web/

- Links: every relative link and asset in `web/` resolves except `index.html -> theme-studio/`, which pages.yml
  creates at deploy (fine). External links (GitHub releases v0.5.0, the flasher, Raspberry Pi Imager) could not be
  fetched from here.
- Facts: the site says "Beta 0.5.0" and links the v0.5.0 images. The tree's VERSION is 0.5.3.4, but README.md's
  "Get it" also still points at the 0.5.0 release as the image to flash, and later versions come over Wi-Fi, so the
  code doesn't prove the site wrong: left alone. "2 handhelds: RG DS & RG DS Plus" is right for released builds (the
  Thor port isn't released). The Save Mover's targets (`saves/nds/<game>.sav`, `saves/<game>.srm`,
  `banana/save-backups/`) match `system/rootfs/usr/libexec/banana/nds-saves` and `saves-flat`.
- Unsafe HTML: none. The preview page sets download links from GitHub's API with `a.href` (no HTML), the Save Mover
  builds its DOM with `textContent`.
- Third-party scripts: `preview/index.html` loads GSAP from cdnjs and three.js from jsdelivr without Subresource
  Integrity. **Fixed for GSAP** (sha384 of the exact 3.12.5 files, `crossorigin="anonymous"`). three.js comes through
  an import map with a dozen addon modules; import-map `integrity` covers them only in recent browsers: not changed.
- Preview accuracy: `preview/assets/screens/*.webp` are static captures; nothing in the build regenerates them, so
  they can't be checked against the code. They show the RG DS menu, not Peel.

## Desktop wrapper security

The desktop studio is PySide6 (Qt widgets), not Electron or Tauri: there are no nodeIntegration/contextIsolation/CSP
settings and no web view. It runs `make` and `banana-ui` with argument lists (QProcess), `fixture.sh` through
`os.system` with every argument single-quoted (`_q`). Findings: TS-10, TS-13.

## Changes made

| File | Change |
|---|---|
| docs/theme.schema.json | `video` type, `delay`, `tabs` source, `screens.saver`, top-level `home` (`"tabs"`/null) and `preview` (TS-06) |
| tools/theme-studio/tests/schema.test.py | validates `extends` themes merged over their base (theme.cpp `mergeJson`) |
| tools/theme-studio/serve.py | EXT-07 `_allowed_hosts`/`_trusted` (TS-05); `size: "thor"` with `--screens` and `BANANA_BOARD`, size validated; `BANANA_THEMES` for `extends` (TS-03, TS-04); `--size` help says unused |
| tools/theme-studio/tests/serve.test.py | EXT-07 cases; a Thor render of Peel |
| tools/theme-studio/wasm/build.sh | `src/video.cpp`; the image's themes at `/usr/share/banana/themes`; the fallback font's non-CJK subset (TS-01, TS-02, TS-04) |
| tools/theme-studio/wasm/sources.sh | hashes video.cpp and the shipped themes |
| tools/theme-studio/wasm/theme-wasm.cpp | `ra` stubs; fallback font; `bt_screens`, `bt_screenWidth/Height`, `bt_board`, `bt_saver`; staged touch; shots at each screen's size |
| tools/theme-studio/wasm/banana-engine.js | rebuilt (Ubuntu emscripten 3.1.6, FreeType 2.13.2) |
| tools/theme-studio/wasm/README.md | rebuild recipe with and without emsdk; what's in and out of the engine |
| tools/theme-studio/engine.js | per-screen sizes, board, saver (TS-03, TS-09) |
| tools/theme-studio/app.js | AYN Thor device; saver/settings views; video type; `relPath` for assets (TS-11); colour check in the gallery (TS-12) |
| tools/theme-studio/schema.js | views, video, tabs source, hooks and fields from layout.cpp (TS-09) |
| tools/theme-studio/optimize.js | no W/H folding on screen stage or `extends` (TS-07); newer hooks (TS-08) |
| tools/theme-studio/tests/optimize.test.js | 4 cases for TS-07/TS-08 |
| tools/theme-studio/tests/engine.test.js | `BANANA_UI`, `TOL`, extended bases copied, the Thor size, Thor/Peel/saver live checks, `KEEP` fixes (TS-14) |
| tools/theme-studio/tests/run.sh | runs every test, lists failures, exit 1 at the end |
| tools/theme-studio/templates.js, guide.js | regenerated by make-templates.py (Peel and the docs had changed; run.sh checks this) |
| tools/theme-studio-desktop/app.py | export confined to the theme's folder (TS-10); `html.escape` in the title label (TS-13) |
| web/preview/index.html | SRI on the two GSAP scripts |

Environment used (not part of the repository): `apt-get install emscripten` (3.1.6), a writable copy of its cache in
the scratchpad with FreeType 2.13.2's source as the port (recipe in wasm/README.md), `pip install fonttools`, and a
scratch copy of `ui/` for a current native `banana-ui` (`make -j2 banana-ui`).

## Summary

| ID | Severity | Title |
|---|---|---|
| TS-01 | high | wasm engine couldn't be rebuilt (stale build.sh source list); rebuilt |
| TS-03 | high | No AYN Thor preview (two screens, board) in the Studio or serve.py |
| TS-04 | high | Themes that `extend` a shipped one (Peel) didn't load in the Studio or serve.py |
| TS-02 | medium | Wasm drew ★ and other fallback-font characters as boxes |
| TS-05 | medium | serve.py cross-site POSTs / DNS rebinding (EXT-07) |
| TS-06 | medium | theme.schema.json behind the engine (thor-oled failed) |
| TS-07 | medium | Optimize "safe" fold of W/H broke stage-screen themes |
| TS-10 | medium | Desktop export zipped files outside the theme folder |
| TS-15 | medium | Theme Studio tests not in CI (EXT-04), step given |
| TS-09 | low-medium | No saver/settings views, no video type, stale hook lists |
| TS-08 | low | Optimize flagged newer hooks as typos |
| TS-11 | low | Unsafe asset paths from zips/themes in the web Studio |
| TS-12 | low | Theme colour into gallery CSS unchecked |
| TS-13 | low | Desktop rich-text label with theme names |
| TS-14 | low | engine.test.js exact-pixel compare vs rounding; KEEP bug |
| TS-16 | low | Smaller items left as they are |

## Not checked

- `browser.test.py` (needs Firefox) and the desktop studio's `tests/smoke.py` (needs PySide6): neither installed.
  TS-10 and TS-13 are only compile-checked.
- The live page's Thor mode was exercised through engine.js in Node and `ui.test.sh`'s load check (640x480), not
  clicked through in a browser at the Thor size.
- Why the wasm's anti-aliased edges differ by 1-2 levels from the PC (TS-14): FreeType options or libm, not isolated.
- External links in `web/` (github.com is blocked from this host) and whether Pages is published from this fork.
- The desktop studio's engine port (engine.py) beyond what TS-10/13 needed.
- `premade/phosphor-terminal.json` differs from the shipped `phosphor-terminal.json` (the other nine premade files
  are identical copies); not checked which is newer.
