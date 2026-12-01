# 05: `run-wow` and an arm64 mode in `pc-games`: WoW Forever from the menu

WoW Forever's client is **native ARM64** (`_forever_/Wow-ARM64.exe`); it must run on an **aarch64 Wine** (not
BananaOS's x86-64 Wine on Box64). Today it only starts from a hand-written test script; it needs to start from the
menu like other games, on the top screen in front of the menu, and quit/Home like them.

Read first: `system/rootfs/usr/libexec/banana/pc-games`, `run-pc`, `run-wayland`, `refresh-for`, the menu's launch
path (`ui/src/main.cpp`, how a game's window replaces the menu's on the top output), `system/tests/pc-games-test.sh`.

## What to build

- **`pc-games`: `arch = arm64`** for a `.pc` entry (or a WoW-specific entry type, say which and why):
  - Wine = an aarch64 tree (a path setting; default the GE-Proton aarch64 tree Steam installs on ROCKNIX, later the
    patched one from guide 00), no Box64, no binfmt;
  - DXVK from that tree's `aarch64-windows` into `system32`, overrides `d3d11,dxgi=n,b`;
  - its own prefix (`/data/pc/runtime/prefix-arm64`), the same X11-through-Xwayland and SDL-pad choices as today;
  - env: `WINEESYNC=0 WINEFSYNC=0 TU_DEBUG=noconform MESA_VK_WSI_PRESENT_MODE=mailbox`, shader caches in the
    runtime; optional `VK_ICD_FILENAMES` (a WoW-only newer Turnip later);
  - the memory mode `tight` (`pc-memory`), and Steam/gamescope must not run alongside (refuse, or say so).
- **`run-wow`** (a `run-*` launcher like the others):
  - forces the Thor's `Config.wtf` keys (`gxApi "D3D11"`, `gxMaximize 1`, 1920x1080, `GamePadEnable 1`,
    `InputDeviceInterfaceStyle 1`, the low-memory set `worldBaseMip 2`, `graphicsTextureResolution 0`,
    `componentTextureLevel 1`), never copying a PC's `WTF` (D3D12/HDR/4K there);
  - starts the client with `-d3d11`; the window must end up fullscreen on the top output **in front of the menu**
    (use the menu's launch path as other games do; a raw start puts it behind the menu);
  - **download cap:** the client streams game data in the background (~400 MB/min, up to ~50 GB). Find the client's
    own knobs (Config.wtf / `.build.info` / launch args) to limit background download, or a launcher-side guard that
    stops the game cleanly when free space falls under a threshold (default 10 GB) with a message;
  - hooks for later (stubs): the sign-in file (guide 02) and the companion on the bottom output (guide 01).
- A shelf entry for WoW (how PC games / ports appear) and its options page entry points.

## Tests (PC)

Extend `system/tests/pc-games-test.sh` (stand-in Wine/box64 scripts, as it does now) or a new
`system/tests/run-wow-test.sh`: the arm64 mode picks the aarch64 tree and no Box64; the prefix/overrides/env; the
Config.wtf keys forced (and nothing else of the file changed); the space guard; red before/green after. The owner's
local session tests it on the Thor.
