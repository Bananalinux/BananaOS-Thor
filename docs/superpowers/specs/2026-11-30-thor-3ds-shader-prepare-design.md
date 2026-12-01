# 3DS: prepare shaders before the game starts (AzaharPlus on the AYN Thor)

Short design (a small change). Owner's request 2026-11-30: "an optional pre-compile shader function that compiles all
shaders before launch to avoid shader stutter", for the 3DS. Approach 1 chosen ("sounds good").

## What exists today (code reading, AzaharPlus 2126.2-A + our patches)
- Disk shader cache on (`use_disk_shader_cache=true`), per game, in `user/shaders/vulkan/transferable/<TID>_{vs,fs,gs,pl}.vkch`
  (Pokemon X: 7.3 MB). Async shader compilation on (`async_shader_compilation=true`): a new shader/pipeline is built
  on worker threads and the draw is skipped until it's ready (missing objects for a few frames, no freeze).
- At start ("Loading shaders"), `ShaderDiskCache::InitPLCache` creates every cached pipeline but only calls
  `TryBuild(false)`: if a stage's shader isn't compiled yet the pipeline is NOT queued at all, otherwise it is queued
  to the pipeline workers (or taken at once from the driver's pipeline cache). The game starts without waiting, so the
  first scenes can still hitch or drop draws on work the cache already holds.
- "All shaders of a game" can't be known: the 3DS has no shader list; the emulator learns them as the game draws.

## Goals / non-goals
- Goal: an option (per game and per system, default OFF) "Prepare shaders before start": loading waits until every
  shader and pipeline in the game's cache is built; the game then starts with all of them ready.
- Goal: measure first whether the stutter we measure is shader/pipeline work at all: compile counts per second in the
  speed log (AZAHAR_PERF_LOG): shaders built, pipelines built, draws skipped while waiting.
- Goal: the cache must survive (kept with the game's data; not cleared by our launcher).
- Non-goal: shaders the game has never drawn (approach 2, shared pre-filled caches, is a possible later add-on).
- Anti-goal: a longer start for everyone (the option is off by default) or any change in picture.

## Approaches (considered; 1 chosen by the owner)
1. Measure, then "Prepare shaders before start" (wait for the cache's builds at load) - chosen.
2. Pre-filled caches per game (download shared caches) - later, if shaders prove to be the problem.
3. An automatic warm-up play-through - rejected (slow, covers only what the robot reaches).

## How (coordinator's calls)
- Patch 0009 in rocknix/azaharplus/patches (0008 is reserved for the cheats agent's SIGUSR2 patch):
  - counters (atomic) in video_core: shaders compiled, pipelines built, draws skipped (BindPipeline false); printed
    as three more columns of the perf log line (0007's columns unchanged; an2.py reads >= 10 columns).
  - setting `prepare_shaders_at_load` (qt-config [Renderer], default false): at the end of the disk cache load,
    InitPLCache queues every pipeline whose shaders are pending once they're done, then waits for the shader and
    pipeline workers (the loading screen's progress stays up meanwhile).
- banana: es_features-extra.cfg row "prepare shaders before start" (on/off, default off) for azaharplus,
  azaharplus-config writes the key; the 3DS page shows it (help text says the start takes longer).
- Measured on the Thor with bench5 (Pokemon X outdoor walk, 5x, 3 min, screens checked): counters per second vs the
  slow seconds; then option off vs on, A/B/A/B, plus the start time.

## Left to the builder
- Exact counter placement; whether wait-for-workers needs a timeout (it must never hang the start: cap it, log it).

## Since
- 2026-12-01: generalised to every target with a real mechanism, one row "Compile shaders before start" (same key and
  setting here): [THOR-SHADER-PRECOMPILE.md](../../THOR-SHADER-PRECOMPILE.md).
