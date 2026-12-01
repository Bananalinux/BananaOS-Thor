# 20: the PC game memory mode (8 GB Thor, unified memory)

Many Steam/PC games want more than 8 GB, and on the Thor that 8 GB is everything: the Adreno 740 has no memory of its
own, so every "video memory" allocation a game makes through DXVK, VKD3D-Proton and Turnip is the same RAM that holds
the game's own heap, Wine, Box64, the compositor, the menu and the kernel. This review gives an 8 GB memory budget,
goes through each lever with its expected saving and its risk, and describes what was built: `usr/libexec/banana/pc-memory`
(the mode around every PC game), changes to `pc-games`, `run-pc` and `tune`, and the memory keys in `hw/thor.conf`.

**Nothing here has run on a Thor.** Every number is labelled as one of:

- **measured**: measured on a PC, with the command;
- **computed**: arithmetic from sizes that are known;
- **read**: taken from the source code of the version the image uses (the files are named);
- **estimate**: inferred from similar systems. Use these only until the Thor test plan at the end replaces them.

A game whose working set really is bigger than the RAM will still stutter or be killed. This work only helps the many
games that would fit if they did not size themselves for a desktop graphics card, and the games whose extra memory is
cold.

## What changed

| File | Change |
|---|---|
| `system/rootfs/usr/libexec/banana/pc-memory` | new: `on`/`off` around a game, `env` (DXVK's reported video memory), `exec-ksm`, `loop-dio`, `backing`, `report`, and the PSI guard |
| `system/rootfs/usr/libexec/banana/run-pc` | `pc-memory on <game> [ksm]` before a game or Steam's client, `off <exit status>` after, and on SIGTERM (the menu's Quit game). Skipped for the setup, and skipped when `pc-memory` is not installed |
| `system/rootfs/usr/libexec/banana/pc-games` | the `mem` (auto/tight/off) and `ksm` (on/off) keys, settable through `pc-games set`. `pc-memory env` is evaluated before the game's own `env` line. For `ksm`, the game is started through `exec-ksm`. With `d3d = wined3d`, Wine's `VideoMemorySize` is written (only when it changes). The image's loop device is switched to direct I/O after mounting |
| `system/rootfs/usr/libexec/banana/tune` | memory part only: an optional zram backing device (`backing`, before `disksize`). `recompress` writes idle incompressible pages to it, with a limit per pass. `zram-off` lets go of it at power-off; a stale file or loop device is handled at boot (review 25, PM-09). The clock and idle parts are untouched |
| `system/rootfs/etc/init.d/rcK` | before its `sync`: `pc-games umount` and `tune zram-off`, so nothing on the card is held open for writing when `/data` is unmounted |
| `system/rootfs/etc/banana/hw/thor.conf` | `HW_ZRAM_WRITEBACK*`, `HW_ZRAM_BACKING_MB`, `HW_PC_VRAM`, `HW_PC_SYSCTL`, `HW_PC_COMPACT`, `HW_PC_ZRAM`, `HW_PC_ZRAM_LIMIT`, `HW_PC_STOP`, `HW_PC_GUARD`, `HW_PC_KSM` |
| `system/tests/pc-memory-test.sh` | new: 46 checks. Covers a made-up 8, 12 and 16 GB Thor and the RG DS profile; `run-pc`'s calls (including Quit game); KSM kept across exec on this host's kernel |
| `system/tests/tune-test.sh` | +6 checks: the backing device only when the owner asks and the file exists; a writeback pass and its limit |
| `system/tests/pc-games-test.sh` | +7 checks: the auto, tight and off profiles in the game's environment, a game's own `env` winning, `ksm = off`, and wined3d's registry written once |
| `.github/workflows/ci.yml` | runs `pc-memory-test.sh` |
| `docs/THOR-TUNING.md` | two rows in the memory table, pointing here |

Not touched: `run-wayland`, `system/banana-wl`, `ui/src`, the defconfigs, `buildroot/Config.in`, and the clock and idle
parts of `tune`. No C program was added: a new package would need `buildroot/Config.in`. The two things a shell cannot
do (the `prctl` and the loop `ioctl`) use `python3 -I -c` through ctypes and fcntl. `python3` is in the Thor's
defconfig and in ROCKNIX. If it is missing, both steps are skipped and the game still runs.

## The 8 GB budget while a PC game runs

| Item | MB | How it was obtained |
|---|---|---|
| Physical RAM | 8192 | Base model |
| Not in `MemTotal` (firmware carve-outs, the kernel image, `struct page` for 8 GB = 128 MB **computed**: 64 B per 4 KB page) | ~690 | **estimate**: `tune-test.sh` assumes 7.5 GB visible. Check with `grep MemTotal /proc/meminfo` and `dmesg \| grep -i reserved` |
| **MemTotal** | **~7500** | |
| Kernel at run time (slab, page tables, vmalloc, ath12k and msm buffers) | 200-300 | **estimate** from comparable arm64 handheld kernels. Check `grep -E 'Slab\|PageTables\|VmallocUsed\|KernelStack' /proc/meminfo` |
| zram's page tables (16 B a page: zram0 3.75 GB plus the game's zram1 1.9 GB) | 22 | **computed** (`struct zram_table_entry`) |
| The menu, `banana-ui`, while the game runs (it keeps both panels' scanout buffers for the Home button's lease) | 60-75 | **measured** 34 MB peak RSS headless at the Thor's sizes on a PC (`/usr/bin/time -f %M ./banana-ui --headless ... --screens 1920x1080,1240x1080`, fixture library, no screenshots); plus 27.3 MB **computed** for the scanout buffers (2 x 1080x1920x4 + 2 x 1080x1240x4); plus the real library's data. The 12 MB of decoded covers is already dropped at game start (`forgetDecoded`, `ui->trim()`) |
| Services: PipeWire and WirePlumber 20-30, bananad 2, udevd and dbus 5, syslogd 1, wpa_supplicant and udhcpc 5, the fan loop and the recompress loop (busybox sh) 2; bluetoothd 4, dropbear 1, ksmbd.mountd 2 when on | 35-50 | **estimate** (`docs/THOR-OS.md`'s table) |
| The compositor around the game (`banana-wl`: wlroots, GLES on freedreno, its output buffers, e.g. 3 x 1920x1080x4 = 25 MB **computed**) | 40-70 | **estimate** |
| Wine's own processes under Box64 (wineserver, services.exe, winedevice.exe x2, plugplay.exe, explorer.exe, svchost.exe): Box64's runtime and recompiled code for each, Wine's heaps | 150-250 | **estimate**. Check: `awk '/^Name/{n=$2}/^VmRSS/{print $2,n}' /proc/[0-9]*/status \| sort -n \| tail -20` |
| The game process's own overhead: Box64's recompiled code (100-300), DXVK's pipelines and caches (50-200), Mesa's compiler during shader builds (50-100) | 200-600 | **estimate** |
| **Left for the game's own data (its heap plus its GPU resources)** | **~5900-6600** | what remains |
| zram on top: idle anonymous pages at about 2.5:1 with LZ4 (and better after zstd recompression) | +1.5 to +3 GB of idle pages | **estimate**. The capacity is 3.75 + 1.9 GB uncompressed, capped at 25% + 12% of the RAM compressed (2.8 GB) |

So a game that really needs 6 GB or less at once fits. A game that touches 7-9 GB, most of it cold, fits with zram
taking the cold part. A game that keeps 8 GB or more hot cannot fit. Most "8 GB RAM, 4 GB VRAM" games sit between the
second and third cases. Whether they fit depends mostly on how large a texture budget they choose, which is lever 1.

### What a Steam download costs during a game

The library tool `usr/libexec/banana/steam` uses DepotDownloader, a native ARM64 .NET program (**read**: `steam`
lines 5, 42-44). It does not use Steam's client. A download continues while something else plays (`docs/THOR-OS.md`).
Its .NET heap and buffers are an **estimate** of 100-300 MB. The shelf's separate **Steam** entry (`pc-games steam`)
runs Steam's own Windows client and its Chromium (CEF) under Box64. That is an **estimate** of 1-2 GB, and it should
never run beside a game.

## The levers

### 1. What video memory the game is told about (implemented: `pc-memory env`, `HW_PC_VRAM`)

Without a cap, Turnip sizes its single heap as 75% of the RAM when there is more than 4 GB (**read**: Mesa 26.2.6
`src/util/os_misc.h` `os_gpu_heap_size_calculate`, used by `tu_get_system_heap_size`). DXVK reports that heap as
`DedicatedVideoMemory` (**read**: DXVK 3.1.1 `src/dxgi/dxgi_adapter.cpp`), which is 5.6 GB on the Base. A game that
picks its texture quality from that number allocates for a 6 GB desktop card. On a PC those textures would sit in VRAM
beside 8-16 GB of system RAM. Here they come out of the same 7.5 GB.

What is set, per game, by its `.pc` key `mem`:

| Profile | DXVK_CONFIG | Other |
|---|---|---|
| `auto` (default) | `dxgi.maxDeviceMemory` = 30% of the RAM, rounded down to 256 MB, kept between 1024 and 6144 (Base 2048, 12 GB 3328, Max 4352: **computed** and checked by the test); `dxgi.maxSharedMemory` = a quarter of the RAM (1792 on the Base); `d3d9.maxAvailableMemory` = the same as device memory, at most 4096 | - |
| `tight` | two thirds of that (1280 on the Base); `dxvk.trackPipelineLifetime=True` | `heap_memory_percent=0.5` (Turnip), `BOX64_DYNAREC_PURGE=1`, KSM merging unless `ksm = off` |
| `off` | nothing | nothing |

Each option exists in the version the image fetches (**read**: DXVK 3.1.1 `dxvk.conf` lines 200-208, 539-547 and 612-622,
`src/dxgi/dxgi_options.cpp:169-170` in MB, `src/d3d9/d3d9_options.cpp:53`). In Mesa 26.2.6, `heap_memory_percent` is a
Turnip driconf option (`src/freedreno/vulkan/tu_drirc_gen.py`: `VALID_COMMON_VK_OPTIONS`). Mesa's `xmlconfig.c` lets an
environment variable of the same name override it.

What it does and doesn't reach:

- **D3D9, D3D10 and D3D11 games that size from `DXGI_ADAPTER_DESC` or `GetAvailableTextureMem`** (many Unity titles, many
  older engines). This is the expected large win. The saving is whatever the game's texture pool would have grown by:
  **estimate** 0.5-3 GB, depending on the game.
- **D3D12 and newer D3D11 engines that read `IDXGIAdapter3::QueryVideoMemoryInfo`** (UE4/UE5 texture streaming, for
  example) are **not** reached by `maxDeviceMemory`. DXVK 3.1.1 returns the Vulkan driver's budget there, unchanged
  (**read**: `dxgi_adapter.cpp` `QueryVideoMemoryInfo`). Turnip's budget is `min(heap, 0.9 x MemAvailable + used)`
  (**read**: `tu_get_budget_memory`, `vk_physical_device_heap_budget`). So it already shrinks as the game's own memory
  grows, but it starts high. Only `tight`'s `heap_memory_percent` lowers it. `dxvk.maxMemoryBudget` does not: it only
  limits DXVK's own allocator, does not change what DXGI reports, and DXVK documents it as a debug option with "severe
  performance degradation".
- **VKD3D-Proton** has no video memory option of its own (**read**: its v3.0.1 README's `VKD3D_CONFIG` list:
  `no_upload_hvv` matters only for cards with separate VRAM). Its D3D12 games use DXVK's `dxgi.dll` (installed by
  `pc-games`), so the same DXGI caps apply.
- **wined3d** (`d3d = wined3d`) reads `HKCU\Software\Wine\Direct3D\VideoMemorySize`. `pc-games` writes the same number
  there, with one extra Wine start, and only when the value changes.

Risks: a game that refuses to start below a minimum amount of VRAM. Set `mem = off` for it. `tight`'s
`heap_memory_percent` is a **hard** limit: an allocation past it returns `VK_ERROR_OUT_OF_DEVICE_MEMORY` (**read**:
`tu_add_to_heap`), and most games then crash instead of slowing down. That is why it is only in `tight`.

How this combines with a `dxvk.conf` (the game's own, or one from the GPU-stack work, `docs/review/19-gpu-stack.md`):
DXVK reads `DXVK_CONFIG_FILE` (or `dxvk.conf` in the game's folder) first, then `DXVK_CONFIG`, and for a key set in
both, the later one wins (**read**: `src/util/config/config.cpp` `getUserConfig`). `pc-memory` writes only to
`DXVK_CONFIG`, so on its own it would silently override a memory key the owner set in the game's `dxvk.conf` (for
example `dxgi.maxDeviceMemory = 4096` for a game that refuses to start under 4 GB; review 25, PM-10). It does not:
`pc-games run` passes the file DXVK will read to `pc-memory env`, and every key that file sets (in any `[section]`) is
left out of `DXVK_CONFIG`. The keys the file does not set are still capped. The run's line in `pc-games.log` says
`its dxvk.conf's own <keys>`, and "video memory" then shows the file's `dxgi.maxDeviceMemory`.

The order, highest first (the first that sets a key wins):

1. The game's `.pc` `env` line (`env = DXVK_CONFIG=...` replaces the whole variable; it is the user's override).
2. A `DXVK_CONFIG` already set when the game starts (from `wine_env`, `HW_ENV`, or the caller): appended after the
   memory keys, so its keys win over them.
3. The game's own `dxvk.conf`: `DXVK_CONFIG_FILE` if set (the `.pc`'s `env` line, then the inherited environment),
   else `dxvk.conf` in the folder of the game's `.exe` (where `pc-games` starts it). Its keys are not overridden.
4. The memory mode's caps (`mem = auto | tight`).
5. DXVK's defaults (Turnip's heap: three quarters of the RAM).

`mem = off` drops level 4 for a game entirely.

### 2. Freeing memory before the game

| Candidate | Saving | Done? | Why |
|---|---|---|---|
| Menu: decoded covers and drawn shapes and texts | up to 12 MB of covers, plus the shape and text caches | **already done** at game start (`main.cpp:3707-3711`: `forgetDecoded()`, `ui->trim()`) | - |
| Menu: give the freed heap back to the kernel | **estimate** 5-20 MB | proposed (UI change below) | glibc keeps freed memory in its arenas. `malloc_trim(0)` right after `ui->trim()` returns it. Otherwise those pages are idle, and zram takes them at about a third of their size |
| Menu: its scanout buffers (27 MB **computed**) | 27 MB | no | the Home button's lease (`homeLease`) needs the display device and its buffers kept |
| Menu: textures, video decoders, GPU context | 0 | - | the menu draws in software into dumb buffers (`kms.cpp` `makeBuf`). It has no GL context, no GPU textures and no video decoder to release |
| File sharing (ksmbd.mountd plus the ksmbd module) and SSH (dropbear) | ~3-5 MB resident (**estimate**), so ~1-2 MB in effect, because idle daemons get swapped to zram anyway | **implemented** (`HW_PC_STOP="share ssh"`), and only when nobody uses them: no established connection on port 445 or 22, and USB debugging's own dropbear not running. They are started again after the game | the memory is small. The real gains are no card I/O from a computer during a game and no wake-ups |
| Bshare's receiver (`banana-bshare serve`, libcurl and OpenSSL) | **estimate** 5-10 MB | proposed (UI change) | the menu owns its lifetime (`settings_bshare.cpp` reads `bshare.pid`). Stopping it from a script would put the menu out of step |
| banana-sync | 0 | not needed | it already does nothing while `game.pid` exists (**read**: `ui/src/sync.cpp:729`) |
| Files' download jobs (banana-fetch) | 0 freed | already paused (`nas::pauseRunner`) | SIGSTOP frees nothing, but the paused job's pages become idle and go to zram |
| A Steam download (DepotDownloader) | **estimate** 100-300 MB | proposed | cap its .NET heap in `steam` (`DOTNET_GCHeapHardLimit=0x18000000` for 384 MB, `DOTNET_GCConserveMemory=5`), or pause it during a PC game as Files' jobs are paused |
| Drop the page cache (`echo 1 > drop_caches`) | looks like 0.5-2 GB in `free`, but only cache | **no** | clean page cache is the cheapest memory the kernel can reclaim, and it does so on demand. Dropping it first only forces Wine's DLLs and the game's first files to be read again from a 60-90 MB/s card |
| Compact memory before launch | 0 MB, but contiguous memory | **implemented** (`HW_PC_COMPACT=yes`, run in the background while Wine starts) | glibc's `hugetlb=1` heaps and THP then get huge pages without compacting inside a page fault (`defer`) |
| Double caching of `pc.ext4` | **estimate** 150-300 MB of page cache (the Wine and runtime files read in a session, cached once by ext4 and again by exFAT under the loop device) | **implemented**: `LOOP_SET_DIRECT_IO` on the image's loop device (`pc-memory loop-dio`) | busybox's mount and losetup have no direct-I/O option. Risk: exFAT's direct I/O path is little used (its `direct_IO` exists). If the ioctl fails, the device stays buffered |

### 3. zram for games (implemented: `HW_PC_ZRAM`, `HW_PC_SYSCTL`; writeback opt-in)

- **Size.** zram0 stays at 50% of the RAM. Each game gets a **second** zram device for its length (`hot_add`): 25% of
  the RAM (1.9 GB on the Base), at the same priority as zram0, with LZ4 and a RAM limit of 12% (900 MB). Together:
  5.6 GB of swap, at most 2.8 GB of RAM. zram0 cannot be resized while in use: a resize means `swapoff`, which pulls
  every swapped page back into RAM. The game's device is removed after the game, when it holds only the few pages of
  other processes that went there. Cost: 16 B a page for its table (7.5 MB), and the RAM its pages use.
- **Taking the game's zram away (review 25, PM-11).** `off` does it in the background (the menu never waits): only when
  `MemAvailable` exceeds what the device holds (`mm_stat`'s first field) plus a tenth of the RAM, because swapoff past
  that would wake the OOM killer, and with `timeout 60 swapoff`, which stops cleanly at the signal and leaves the device
  as swap. A device not taken away is written down (`/run/banana/pc-memory/zram-left.<n>`), said in the log, and tried
  again every 2 minutes, five times, while no game runs. A game started meanwhile gets no new device on top of it (the
  left one is still swap of the same size), and its own `off` tries again.
- **LZ4 versus zstd for a game's pages.** LZ4 is kept for pages going out. A game's pages come back during play, and
  LZ4 decompresses several times faster than zstd. zstd's better ratio (**estimate** about 3:1 against LZ4's 2-2.5:1) is
  used for pages that stay idle: the existing recompression pass every 10 minutes (zram0).
- **`page-cluster=0`** is already set at boot: one page per fault, because zram has no seek cost to amortise.
- **Swappiness 150** during a game (100 otherwise). Reclaim then prefers anonymous pages, which zram returns in
  microseconds, over file pages: the game's assets on the card, and Wine's files in `pc.ext4`, which cost card reads of
  milliseconds each. Unmeasured: A/B it with 100 (test plan).
- **Writeback to the card (opt-in).** `CONFIG_ZRAM_WRITEBACK=y` is in ROCKNIX's base config, and the Thor's fragments
  do not undo it (`linux-rocknix.config:2231`). The card is exFAT, which cannot hold a swap file. A loop device over a
  plain file is a block device, which is what zram's `backing_dev` takes, and ChromeOS uses the same arrangement.
  `pc-memory backing make` writes a 2 GB file (`/data/pc/zram-backing.img`, about a minute a GB, because exFAT has no
  sparse files). With `zram_writeback = on` in `banana/settings.conf`, `tune zram` attaches it at the next boot. It has
  to be attached before `disksize`, so it cannot be added later. The loop device gets direct I/O, or every written page
  would sit in the page cache again. Each recompression pass then writes `huge_idle` pages, at most 64 MB a pass
  (`writeback_limit`). Those are the incompressible pages that have been idle for 10 minutes. zram stores them whole, so
  every 4 KB written frees 4 KB of RAM. A compressed page would free about 1.5 KB for the same card write. Honest cost:
  a page touched again is a synchronous 4 KB read through the loop device and exFAT. An **estimate** of 0.3-1 ms on an A2
  card is a visible hitch if a game touches dozens of them in one frame. The limit means at most ~9 GB a day of card
  writes. Off by default.
- **Writeback at power-off and at the next boot (review 25, PM-09).** The loop device holds the backing file open for
  writing for the whole uptime, and zram0 holds the loop device, so `rcK`'s `umount /data` and its read-only remount
  both failed and the exFAT volume was left dirty at every power-off. `rcK` now runs `tune zram-off` (and
  `pc-games umount`) just before its `sync`: the recompression loop is stopped, `timeout 30 swapoff /dev/zram0` pulls
  the pages back (the games and the menu are gone by then, so there is room), zram0 is reset, which closes the loop
  device, and `losetup -d` detaches it. If swapoff cannot finish in 30 s, nothing is reset and the remount fallback is no
  worse than before. At the next boot, `tune zram` first removes a half-written `zram-backing.img.new` (a
  `backing make` cut off by a power-off), refuses a backing file under 1 MB (cut short by `fsck.exfat`; it says so and
  zram runs without it), and detaches any loop device still bound to the file (`losetup -j`) before it attaches a new
  one. What the file held is never read back: zram reads only blocks it wrote in this boot. It does stay on the card
  until overwritten, so swapped memory (which can include secrets) sits there in plain form, as with any unencrypted
  swap.

### 4. MGLRU `min_ttl_ms` and the guard

`min_ttl_ms=1000` stays for PC games. The kernel then never evicts a page used in the last second. When it cannot keep
that, it calls the OOM killer, which picks the largest process: the game, because the daemons are at -900. Other values:

- 0 (off): a game past the RAM and zram thrashes, and the whole handheld can freeze for minutes, the menu included.
- 2000-5000: kills a game that would have survived a burst, such as a streaming hitch or a level load.
- 1000 is what ChromeOS ships. It is not measured for games here (test plan).

What the user sees when it triggers: the game vanishes and the menu comes back. Until now, nothing said why. The
**guard** (`pc-memory guard`, started by `on`, stopped by `off`) samples `/proc/pressure/memory`, `/proc/meminfo` and the
game's processes every 2 s. The game's processes are those in the control group the launcher runs in, or every group
under `HW_GAME_CGROUP` on ROCKNIX. It costs one `awk`, one `find` and one `date` per tick. That is **estimated**
negligible beside a game, but it is not a PSI trigger: a C program polling for `POLLPRI` would cost nothing between
events, but would need a package. It:

- warns in `logs/pc-memory.log` and in `/run/banana/pc-memory.state` (`pressure <game> <MB available> <full avg10>`), at
  most once a minute. It warns when every task was stalled on memory at least `HW_PC_GUARD`% (10%) of the last 10 s,
  or when less than 2% of the RAM is available with the swap 90% full;
- writes one record per game, the last run's, to `banana/pc-memory.tsv`: date, RAM, peak used, peak swap, the game's
  peak (resident plus swapped), the PSI peak, and a verdict. The verdict is `fits`, `swapped` (more than an eighth of
  the RAM in swap), `pressure`, or `oom` (an `oom_kill` in `/proc/vmstat` during the run, or exit status 137). An `oom`
  also lands in `pc-memory.state` for the menu. The log line adds the biggest process, the MB read back from swap, and
  the number of direct reclaims;
- `pc-memory report` prints the table, so a user can see which games do not fit.

The guard runs in a session of its own (`setsid`; review 25, PM-12). The menu's Quit game sends SIGTERM to the game's
process group, and a guard in that group wrote its record before run-pc's trap had written the exit status (`exit ?`).
Now only `off` stops it, after writing the status, so the record says `exit 143`. It writes its own pid (`setsid`
forks when its caller leads a group), and `off` waits up to a second for that pid for a game that ended at once. It is
still in the game's control group, so it is frozen with the game and finds the game's processes as before.

### 5. Wine and Box64

| Setting | State | Memory effect |
|---|---|---|
| `WINEDEBUG=-all` | already set | logging off: CPU and card I/O, little memory |
| `WINEESYNC=0 WINEFSYNC=0` | already set | the kernel has `CONFIG_NTSYNC=y`, and Wine 11 uses `/dev/ntsync` where it exists. esync's per-object eventfds would cost file descriptors and a little kernel memory. Not a lever |
| `winemenubuilder`, `mscoree`, `mshtml` disabled | already set | skips Mono and Gecko, which are not installed (each would be 100+ MB on first use) |
| Skip `explorer.exe`, `plugplay.exe`, `winedevice.exe`, `services.exe` | **no** | explorer is the desktop window the Wayland driver uses. winedevice hosts winebus (game controllers) and mountmgr. plugplay delivers device arrival (pads). services.exe starts the rest. **Estimate** 20-40 MB each under Box64. They are mostly idle after start, so zram takes them |
| Large address aware for 32-bit games | **cannot be forced** | Wine 11.0 gives a 32-bit process 4 GB only if its executable has the LAA flag, and 2 GB otherwise (**read**: `dlls/ntdll/unix/virtual.c` `virtual_set_large_address_space`). Upstream has no `WINE_LARGE_ADDRESS_AWARE`: that variable is Proton's, and Kron4ek's builds are upstream. The fix is the "4GB patch" to the game's .exe, which `pc-games` won't do to a user's files |
| `BOX64_DYNAREC_PURGE=1` | `tight` only | drops recompiled blocks that have not run lately. **Estimate** 50-150 MB in long sessions of big games. Box64 0.4.4 lists it under "Fragile or Legacy" (**read**: `docs/USAGE.md`), and it can cost recompiles |
| `BOX64_DYNAREC_NOARCH=1` | no | less metadata per block, but that metadata is what signal handling uses, and Wine's structured exceptions are signals |
| `BOX64_DYNACACHE` (default on, to `$XDG_CACHE_HOME/box64`, at most 2 GB on the card) | unchanged | saves CPU at start. Whether it saves memory depends on whether Box64 maps the cache (clean file pages) or reads it into anonymous memory. Unverified |
| `BOX64_DYNAREC_BIGBLOCK=3` (`fast` preset) | unchanged | bigger blocks mean somewhat more recompiled code memory, for speed |

### 6. KSM for Wine (implemented, opt-in: `ksm = on`, or `mem = tight`)

Wine and Box64 never call `madvise(MADV_MERGEABLE)`, so ksmd, even when it runs (on ROCKNIX), merges nothing of theirs.
`prctl(PR_SET_MEMORY_MERGE, 1)` (Linux 6.4+) makes all of a process's anonymous memory mergeable. Since 6.7 it is kept
across `fork` and `exec` (**measured**: on this host's 6.18 kernel, `pc-memory exec-ksm sh -c 'grep ksm_merge_any
/proc/self/ksm_stat'` prints `ksm_merge_any: yes` after an exec, and the test checks it where the kernel has it). So
`exec-ksm box64 wine game.exe` covers the game, wineserver and every helper Wine starts. `pc-memory on <game> ksm` starts
ksmd only if it was off (`HW_PC_KSM=1000:200`: 1000 pages every 200 ms, 20 MB/s, about five minutes for a pass over
6 GB), and `off` stops it again with `run=0`, which keeps merged pages. `run=2` would unmerge everything at once.

- **Expected gain** (**estimate**): zero-filled pages (Wine's and DXVK's zeroed buffers, Box64's reserved areas once
  touched), identical copies of the same DLL data across Wine's processes (PE images that Wine copies into anonymous
  memory rather than mapping), and duplicated game data. Somewhere around 50-300 MB. Unknown until measured.
- **Cost:** ksmd's scan. An **estimate** of a few percent of one A510 at 20 MB/s, plus a copy-on-write fault the first
  time a merged page is written, which is small latency in the game. Merging pages that keep changing wastes the scan
  (`smart_scan`, on by default since 6.7, skips pages that never merge).
- Hence opt-in per game, on in `tight`. It is measurable per game: `/proc/<pid>/ksm_stat` (`ksm_process_profit`) and
  `/sys/kernel/mm/ksm/general_profit`.

### Considered and left out

- **Memory cgroups** (`memory.high` on the game, `memory.reclaim` to push the menu into zram before launch): the Thor
  boots with `cgroup_disable=memory` to save the accounting cost of every page (`docs/THOR-TUNING.md`). Not worth turning
  back on for this. MGLRU already ages the menu's pages out first.
- **Proactive reclaim through MGLRU's debugfs** (`/sys/kernel/debug/lru_gen`): it needs debugfs mounted, and it buys
  nothing reclaim doesn't do on demand.
- **zswap**: it stays off, because it would compress pages twice in front of zram.
- **A larger zram0 at boot** (ROCKNIX: 100%): the per-game device gives the same room to the games that need it, with no
  change for emulators.

## Kernel config (lines for `buildroot/board/thor/linux-thor.fragment`, not made here)

All of these are already on in ROCKNIX's SM8550 base config (`linux-rocknix.config`), and neither fragment turns them
off. Pinning them protects the memory mode from a base-config update:

```
# the PC game memory mode (usr/libexec/banana/pc-memory, docs/review/20-pc-memory.md)
CONFIG_PSI=y
# CONFIG_PSI_DEFAULT_DISABLED is not set
CONFIG_KSM=y
CONFIG_LRU_GEN=y
CONFIG_LRU_GEN_ENABLED=y
CONFIG_TRANSPARENT_HUGEPAGE=y
CONFIG_COMPACTION=y
# zram's overflow to the card (opt-in: zram_writeback = on)
CONFIG_ZRAM_WRITEBACK=y
# optional: per-page access times, so "echo <seconds> > idle" can mark only pages idle for that long (writeback of
# pages idle for an hour instead of ten minutes)
CONFIG_ZRAM_TRACK_ENTRY_ACTIME=y
```

`CONFIG_ZSWAP` stays off. `CONFIG_BLK_DEV_LOOP=y` and `CONFIG_ZRAM_MULTI_COMP=y` are already in the Thor fragment.

## Changes for the local agent (not made: `ui/src`, `steam`, `post-build.sh`)

1. **`malloc_trim(0)`** in `ui/src/main.cpp` right after `ui->trim()` at game start (line 3710, inside the lock),
   with `#include <malloc.h>`. This hands freed heap back to the kernel.
2. **Say why a game vanished.** At game end (after `unlink("/run/banana/game.pid")`, about line 4006), if
   `/run/banana/pc-memory.state` starts with `oom`, show a notice like this: "<game> ran out of memory (it needed about
   <MB>). Try Memory: Tight in its sheet." Then delete the file. If the file starts with `pressure`, a softer line is
   enough.
3. **PC games sheet** (`ui/src/settings_pc.cpp`): a **Memory** row (Auto / Tight / Off → `pc-games set <file.pc> mem
   auto|tight|off`; Auto clears it) and a **Merge memory** row (`ksm`). Also show the game's last record from
   `banana/pc-memory.tsv`: peak and verdict, for example "Needed 6.9 GB, swapped".
4. **Bshare's receiver**: stop `banana-bshare serve` at a PC game's start when its Receive page is closed and receiving
   is set to off or ask, and start it again after.
5. **Settings > System > Use the card for memory** (Thor only): write `zram_writeback = on`, run `pc-memory backing
   make` with progress (2 GB, about 2 minutes), and say it takes effect after a restart. Turning it off writes `off`;
   the file can stay.
6. **`steam`**: add `DOTNET_GCHeapHardLimit=0x18000000 DOTNET_GCConserveMemory=5` to its `export` line, or pause a
   download while a PC game runs, as Files' jobs are paused.
7. **`buildroot/board/rgds/post-build.sh`**: add `pc-memory` to the Thor-only launchers (`TL` in
   `system/tests/post-build-test.sh` too). It is harmless on the RG DS (no `HW_PC_*` keys there), but it has no use
   there either.

## The ROCKNIX image

- **Applies:** everything in `pc-games`: the video memory caps, `tight`, `exec-ksm`, wined3d's registry. ROCKNIX's
  runtime is a plain folder, so loop direct I/O does not apply there. Its memory manager already runs ksmd on 8 GB+, so
  `exec-ksm` makes Wine's pages mergeable there with no daemon change. `run-pc` calls `pc-memory` if it is installed in
  the frontend's libexec. The guard then records each game, finding its processes in the `games.slice` scope through
  `HW_GAME_CGROUP` (tested).
- **Does nothing:** `on`/`off`'s system part. `HW_PC_STOP` in particular is ignored on any `HW_SERVICES=systemd`
  profile (review 25, PM-15): there, `share down` and `ssh down` write `samba.enabled 0` / `ssh.enabled 0`, which last,
  so a power loss mid-game would have switched the owner's sharing or SSH off for good. ROCKNIX's `hw.conf` sets no `HW_PC_*` keys, because
  `rocknix-memory-manager` owns zram (100% of the RAM, `mem_limit` 50%), swappiness and KSM there. `tune` is not run on
  ROCKNIX.

## Tested on the host

```
sh system/tests/pc-memory-test.sh     # 67 passed after review 25 (busybox ash; also with TEST_SH=dash and TEST_SH=bash)
sh system/tests/tune-test.sh          # 47 passed after review 25 (was 32)
sh system/tests/pc-games-test.sh      # all passed (7 new checks)
sh system/tests/{steam,launchers,run-wayland,usb-debug}-test.sh, sh rocknix/tests/thor.sh   # unchanged, pass
```

Not testable here: the real `swapon` of the second zram, `losetup` and the loop `ioctl` on exFAT, ksmd's actual merging
of Wine, and every number marked estimate.

## Thor test plan

Run each game for 10 minutes of real play: load a save, move through a level, open the map. Do it three times, with
`mem = off`, `mem = auto` (the default) and `mem = tight`, then `pc-memory report`.

| Game (or one on the same engine) | Why |
|---|---|
| Half-Life 2 or Portal 2 (Source, D3D9) | light. Measures the fixed overhead: Wine, Box64, the compositor |
| Hollow Knight or Hades (Unity or D3D11, small) | should fit easily with any profile |
| A Unity game that sizes from VRAM (Ori and the Will of the Wisps, Cities: Skylines) | lever 1's main target. Cities: Skylines with assets is the classic memory hog for the guard |
| A UE4 D3D11/D3D12 game (e.g. Hellblade, Hogwarts Legacy) | budget-driven streaming: `auto` should change little, `tight` should |
| A 32-bit D3D9 game (Fallout: New Vegas, Skyrim 2011) | the 2 GB address-space limit, and `trackPipelineLifetime` in 32-bit |
| A game whose minimum is 16 GB (Cyberpunk 2077, Starfield) | expected not to fit: checks that the guard records `oom` and the menu returns |

What to record, before the game and every 5 s during it (`while sleep 5; do ...; done > /data/banana/logs/mem.txt` over SSH):

> **Open the SSH session before starting the game** (review 25, PM-14). With `HW_PC_STOP="share ssh"`, `on` stops
> dropbear when no session is open, and port 22 then stays closed for the whole game: a session opened before the game
> survives, a new one cannot connect. For measuring, either start the loop first (in `nohup` or `screen`, so it
> outlives the session), or set `HW_PC_STOP=share` in `/etc/banana/hw.conf` for the test runs. USB debugging's own
> SSH is never stopped.

- `free -m`, and `grep -E 'MemAvailable|Cached|AnonPages|Shmem|Slab|SwapFree' /proc/meminfo`.
- `cat /proc/pressure/memory`. The `full total=` difference over the run is the total time every task was stalled on
  memory, which is the best single number for stutter caused by memory.
- `cat /sys/block/zram0/mm_stat /sys/block/zram1/mm_stat` (orig_data_size, compr_data_size, mem_used_total, ...,
  huge_pages): the ratio, and how many pages did not compress.
- `grep -E 'pswpin|pswpout|allocstall_normal|pgscan_direct|pgmajfault|workingset_refault_(anon|file)|oom_kill|thp_fault_alloc|thp_fault_fallback|compact_stall' /proc/vmstat`
  at the start and the end.
- Frame time: `hud = full` (DXVK's frametimes graph and its `memory` line: what DXVK allocated against the budget) for a
  visual check. For numbers, count the hitches over 50 ms by eye against the `full total` difference.
- The video memory the game believes it has: the game's own settings screen (most show VRAM), or `DXVK_LOG_LEVEL=info`
  in the game's `env` and the "Found config env" line and adapter memory in `pc-games.log`.
- `cat /sys/block/loop*/loop/dio` (1 after `pc-games` mounted the image) and `Cached` with and without it. Compare by
  running `pc-memory loop-dio` by hand, or by mounting without it.
- KSM games: `cat /sys/kernel/mm/ksm/{general_profit,pages_sharing,full_scans}` and `/proc/<game pid>/ksm_stat`, plus
  ksmd's CPU (`top -b -n 1 | grep ksmd`).
- Swappiness: one game at `HW_PC_SYSCTL="vm.swappiness=100"` against 150, comparing `workingset_refault_file` (card
  reads) against `pswpin`.
- MGLRU: the 16 GB-minimum game with `min_ttl_ms` at 1000 and at 0. Note how long until it is killed or recovers, and
  whether the menu stays usable.
- Writeback (opt-in): after an hour, `cat /sys/block/zram0/bd_stat` (pages on the card, reads back, writes) and
  `mm_stat`'s huge_pages before and after.
- Writeback against recompression on kernel 7.2 (review 25, PM-13, not checked on the host). Each `tune recompress`
  pass runs `recompress type=idle priority=1` and then `writeback huge_idle`. Unknown: whether recompressing a page
  clears its `ZRAM_IDLE` or `ZRAM_HUGE` flag (zstd may compress a page LZ4 could not, which is then no longer huge),
  and whether the bare `huge_idle` keyword is still taken next to the newer `type=huge_idle`. The exact check, with
  `zram_writeback = on`, the backing file made, and after a reboot:
  ```sh
  z=/sys/block/zram0
  # 1. the keyword: both forms, the error shows (tune discards it)
  echo 1 > $z/writeback_limit_enable; echo 256 > $z/writeback_limit       # 1 MB at most
  echo huge_idle > $z/writeback; echo "bare: $?"
  echo type=huge_idle > $z/writeback; echo "type=: $?"
  # 2. the order: fill zram with incompressible pages, mark them idle, recompress, then write back
  stress-ng --vm 1 --vm-bytes 75% --vm-method rand-set --vm-keep -t 60s &   # (or a game; random data won't compress)
  sleep 60; echo all > $z/idle
  cat $z/mm_stat | awk '{ print "huge pages:", $8 }'; cat $z/bd_stat
  echo "type=idle priority=1" > $z/recompress; cat $z/mm_stat | awk '{ print "huge after recompress:", $8 }'
  echo 16384 > $z/writeback_limit; echo huge_idle > $z/writeback; echo "rc $?"; cat $z/bd_stat
  ```
  Pass: step 1 prints `0` for at least one form (use that form in `HW_ZRAM_WRITEBACK`), and in step 2 `bd_stat`'s
  third field (pages written) grows by about the huge pages left after the recompression. If it stays 0 while huge
  pages remain, recompression cleared the idle mark: swap the order in `tune`'s `recompress()` (writeback first, then
  recompress), run step 2 again, and record which order wrote pages. Also check `dmesg | grep -i zram` for errors.
- The guard: after each run, check the `logs/pc-memory.log` summary line and `pc-memory report`. Check that
  `pc-memory.state` says `oom` after the 16 GB game.
- Overhead to replace this review's estimates: `awk '/^Name/{n=$2}/^(VmRSS|VmSwap)/{m[n]+=$2}END{for(k in m)print m[k],k}' /proc/[0-9]*/status | sort -n | tail -25`
  in a game, and `cat /proc/$(pidof banana-ui)/smaps_rollup` during one.

## What cannot be fixed

- A game whose **hot** working set is bigger than the RAM will stutter (zram or the card in every frame) or be killed.
  Lowering its settings is the only fix.
- GPU buffers in use by the GPU cannot be swapped. msm's shrinker can evict **inactive** buffers when there is swap
  (check `ls /sys/module/msm/parameters/` for `enable_eviction`; unverified on this kernel). Render targets and
  textures in use stay in RAM.
- A 32-bit game without the LAA flag has 2 GB of address space, whatever the RAM.
- Box64's recompiled code and Wine's helpers are a fixed cost of a few hundred MB that native Windows doesn't pay.
- Unified memory also shares **bandwidth**: a game that fits can still be slower than its RAM size suggests. That is
  not a capacity problem, and nothing here touches it.
