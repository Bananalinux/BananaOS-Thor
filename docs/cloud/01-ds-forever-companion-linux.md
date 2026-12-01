# 01: DS-Forever's bottom-screen companion on Linux, exactly as on Android

**Owner's requirement:** the Thor's bottom screen must work **exactly the same as in DS-Forever** — same screens,
layouts, controls/touch, add-on link behaviour and features. **Route decided: run DS-Forever's own Kotlin on a desktop
JVM** with a small "Android on Skia" shim. No rewrite, no subset.

Upstream: https://github.com/Jreese702/DS-Forever (GPL-3.0; companion in `companion/app/src/main/java/.../wowcompanion`,
~518 Kotlin files / ~185k lines; add-ons in `companion/app/src/main/assets/companion/addons`, 11 add-ons / ~76k Lua).
Pin an upstream commit and record it.

## Where

A **new repo** (owner creates it, or ask in the PR of this guide; working name `dsf-companion-linux`), GPL-3.0, with
upstream as a git submodule or subtree at a pinned commit. **Upstream files are never edited**: every Linux difference
lives in the shim, the launcher seams or build files, so upstream stays mergeable (it ships several builds a day).
Keep all of DS-Forever's LICENSE/NOTICE/THIRD_PARTY files and credits (WoW Forever for Android, GameNative, Pluvia,
Winlator and their contributors). Name it as an unofficial port. Until the repo exists, work on branch
`cloud/01-companion` of this repo under `companion-linux/` and say so.

## What the companion is (measured)

- 315 of 518 files import nothing from `android.*` (~58.6k lines: models, parsers, the WCB1 protocol, layout, quest
  and route logic). The rest is UI, almost all **custom `View`s drawing on `Canvas`** (Canvas/RectF/Paint/Path/Bitmap/
  shaders, `android.text` StaticLayout/TextPaint/spans, `MotionEvent`); only ~31 uses of `android.widget`. Plus
  `Context`/`SharedPreferences`/`Handler`/`Looper`/`SystemClock`.
- Android's Canvas *is* Skia, so drawing maps almost 1:1 to **Skia on the JVM (Skiko)**.
- Game → companion: the add-on writes `WCB1|<seq>|<i>/<n>|<payload>` lines into the client's
  `_forever_/Logs/General.log` (padded to force 48 KiB flushes); `LogTail.kt` + `Wcb1Assembler.kt` read it (plain JVM).
- Companion → game: one click on a grid of invisible add-on buttons (`TapPad.lua`); all injection goes through one
  seam, `InputSink.sink` (on Android: `input -d 0 tap X Y`). On Linux this becomes a `LinuxSink` (XTest into the
  game's Xwayland window, or a small in-prefix `SendInput` helper) — implement it behind the seam; the device test is
  the owner's.

## The shim (Route A)

A library implementing the subset the companion uses, on Skiko/Skia:

- `android.graphics` (Canvas, Paint, Path, RectF, Bitmap, Color, shaders/gradients, Typeface) — near 1:1;
- a minimal `View`/`ViewGroup`/`MotionEvent`/`KeyEvent` tree: measure, layout, draw, touch dispatch,
  `ViewConfiguration` (touch slop, long-press timeout) as Android's;
- `StaticLayout`/`TextPaint`/spans on Skia's paragraph module (the hardest part: line breaking must match);
- `Context`/`SharedPreferences` on files, `Handler`/`Looper` on one event loop, a 60 Hz `Choreographer`;
- the window: one undecorated window on the bottom output (1240x1080), SDL3 or GLFW via LWJGL, Skia through GL or
  Vulkan, touch from SDL; Android's density/metrics for that display as DS-Forever sees it on the Thor under Android;
- the same fonts DS-Forever uses (its own + Roboto as Android's default).

Launcher seams (`SetupBridge`, `LauncherHooks`, `ModeBridge`, `InputSink.sink`, `GamePaths`) get Linux
implementations; Android-only parts (Presentation, updater, APK installer, Android speech, the GameNative container)
are stubbed. CascLib/Recast/whisper JNI libraries rebuilt for linux-aarch64 (same JNI API).

## Acceptance: parity, checked four ways

1. **Pixels:** upstream's 96 Robolectric `*ShotsTest`s (`GraphicsMode.NATIVE`) and `tools/render_*.py` renders make
   the reference PNGs at the pinned commit; the same test bodies run through the shim (a JUnit runner swapping
   Robolectric's host for the shim) must match: ≤0.5 % of pixels differ, none by more than 8/255; failures as
   side-by-side sheets.
2. **Logic:** all upstream JVM tests pass unchanged on the shim build (397 in `dsforever`, 164 in `app/src/test`), and
   the ~150 Python add-on tests (`tools/test_*.py`) and `tools/interact_tests`.
3. **Replay:** recorded `General.log` sessions replayed into the Robolectric-hosted and the shim-hosted companion give
   the same assembled documents, frames within tolerance and an **identical tap/key command stream** for the same
   scripted touch traces. (Recordings come later from the owner's device; build the harness with upstream's test
   fixtures now.)
4. **Merge check:** a diff of upstream files against the tree is empty outside shim, seams and build files.

Device parity (bottom-panel grabs on the Thor, the owner's walk-through, tap-to-action latency vs DS-Forever's 69 ms)
is the owner's local session.

## Milestones for this guide

1. Build the companion's pure-JVM part on a desktop JDK 17/21 (aarch64 and x86-64); upstream's JVM tests green.
2. Shim v0: one screen (the Home map) renders through Skiko; its shot tests compare.
3. Shim: all 96 shot tests compared, a parity report (pass/fail per screen, sheets for failures).
4. The window + touch + `LinuxSink` behind the seam; the replay harness.
5. Memory: the JVM's footprint with the Thor's needs (≤400 MB target next to WoW on an 8 GB device): heap cap, CDS,
   GC choice; report numbers.

Out of scope here: running WoW (guide 00), the launcher (guide 05), the sign-in (guide 02).
