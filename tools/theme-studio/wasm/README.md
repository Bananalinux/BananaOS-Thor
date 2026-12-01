# The theme engine in the browser (WebAssembly)

`banana-engine.js` is banana-ui's theme engine compiled to WebAssembly: what the web studio's live preview draws
with, so the page works on its own (from file:// or any static host) and shows exactly what the handheld shows.

| File | What it is |
| --- | --- |
| `theme-wasm.cpp` | The binding. It drives `ui/src/layout.cpp` (and `expr.cpp`, `json.cpp`, `library.cpp`, `theme.cpp`, `soft.cpp`, `zip.cpp`, `zipdir.cpp`, the rnds rasterizer) as `banana-ui --headless` does: a `SoftBackend` draws both screens in memory, a `Library` reads the made-up test library. C calls for JS (`bt_init`, `bt_load`, `bt_frame`, `bt_pixels`, `bt_press`, `bt_touch`, `bt_script`, `bt_eval`, ...). |
| `build.sh` | Builds `banana-engine.js` with Emscripten: one file with the wasm, the built-in fonts and icons, `systems.conf` and two libraries inlined (`ui/tests/fixture.sh`'s, at `/fx`, and the same with a game for every system, at `/fxall`). |
| `sources.sh` | The hash of everything it is built from; the build writes it into the output and `tests/engine.test.js` says when they differ. |
| `banana-engine.js` | The build (generated: don't edit). |

```sh
git clone https://github.com/emscripten-core/emsdk ~/emsdk && ~/emsdk/emsdk install latest && ~/emsdk/emsdk activate latest
source ~/emsdk/emsdk_env.sh
pip install fonttools                         # pyftsubset: the fallback font's non-CJK part (★, arrows, Greek...)
sh tools/theme-studio/wasm/build.sh          # ~15 s (a few minutes the first time); ImageMagick for the fixture
node tools/theme-studio/tests/engine.test.js  # the same pixels as ui/banana-ui, every example theme, three sizes
```

`engine.test.js` compares at 640x480, 1024x768 and the AYN Thor's two screens (`--size 1440x1080 --screens
1920x1080,1240x1080`, `BANANA_BOARD=thor`). A pixel counts as different when a channel is off by more than 2 levels
(`TOL=0` for exact): the wasm build's FreeType and libm aren't the PC's, and the anti-aliased edges of large text
come out a level or two apart. A missing glyph or a moved element is off by far more. `BANANA_UI=<path>` compares
with a banana-ui built elsewhere.

**Without emsdk (no github.com).** Ubuntu 24.04's `emscripten` package (3.1.6) builds it too. Its cache is frozen and
its FreeType port is fetched from github.com, so give it a writable copy of the cache with FreeType's source in place
(Ubuntu's freetype 2.13.2 source, from archive.ubuntu.com):

```sh
apt-get install -y emscripten && pip install fonttools
W=~/emwork; mkdir -p $W && cp -a /usr/share/emscripten/cache $W/cache
sed -e 's/^FROZEN_CACHE.*/FROZEN_CACHE = False/' /usr/share/emscripten/.emscripten > $W/config
printf "\nCACHE = '%s'\nNODE_JS = '%s'\n" $W/cache "$(command -v node)" >> $W/config
curl -sSL http://archive.ubuntu.com/ubuntu/pool/main/f/freetype/freetype_2.13.2%2Bdfsg.orig.tar.xz | tar xJ -C $W
P=$W/cache/ports/freetype; mkdir -p $P && cp -r $W/freetype-2.13.2 $P/FreeType-version_1
echo https://github.com/emscripten-ports/FreeType/archive/version_1.zip > $P/.emscripten_url
# (the port's file list is FreeType 2.6's: no SDF/SVG renderers, and the base files 2.13 added)
sed -i '/sdf_renderer_class\|svg_renderer_class/d' $P/FreeType-version_1/include/freetype/config/ftmodule.h
printf '#include "ftcolor.c"\n#include "fterrors.c"\n#include "fthash.c"\n#include "ftpsprop.c"\n' >> $P/FreeType-version_1/src/base/ftadvanc.c
EM_CONFIG=$W/config EMCC_CORES=2 sh tools/theme-studio/wasm/build.sh
```

The theme being edited is written by `engine.js` to `/theme/theme.json` in the engine's memory file system, with its
attached files beside it at their relative paths, and loaded as `banana-ui --theme` would load it (`applyTheme`, then
a `LayoutMenu`). Each animation frame `bt_frame` updates the menu, finishes its picture jobs and draws; the page
copies the two screens onto canvases when they changed.

Also in it: the image's themes at `/usr/share/banana/themes` (so a theme that `"extends"` one, like Peel over Thor
OLED, loads as on the handheld), the AYN Thor's two screen shapes (`bt_screens`) and board (`bt_board`: `"home":
"tabs"`), and the screensaver's screens (`bt_saver`).

Not in it: the Settings screen and the keyboard (START, SELECT), the sounds, video (a `"video"` element draws
nothing, as in a build without FFmpeg), RetroAchievements (`game.ra*` are empty), the CJK part of the fallback font,
and the Carts and Pixel themes; the splash. The clock is the browser's.
