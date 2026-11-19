<p align="center">
  <img src="docs/thor/banner.webp" width="100%" alt="BananaOS's menu on an AYN Thor: the selected game's box art and details on the top screen, the game shelf on the bottom screen">
</p>

# BananaOS for the AYN Thor

BananaOS's two-screen menu and tools for the AYN Thor, installed on top of [ROCKNIX](https://rocknix.org).

ROCKNIX runs the Thor: its kernel, drivers, sway on both screens and its emulators. BananaOS takes over the frontend.
The bottom screen gets the game shelf and Settings. The top screen shows the selected game: its box, a video of it
playing, your play time and your RetroAchievements. Games still start in ROCKNIX's own emulators. Nintendo DS games
can also run in BananaDS, BananaOS's melonDS-based emulator.

> [!WARNING]
> **Alpha.** It is tested on one Thor (ROCKNIX SM8550 nightly 20261113). There is no download yet: you build it on a
> Linux PC and copy it to the Thor over SSH (see [Install](#install)). Keep a backup of your saves.

This repository is the Thor branch of [BananaOS](https://github.com/JorreFog/BananaLinux), the Linux system for the
Anbernic RG DS and RG DS Plus. The menu, its tools and its themes are shared. This page covers only the Thor.

## What it is

- **A sideload, not a new system.** BananaOS's files live in `/storage/.banana` and are laid over ROCKNIX's read-only
  root as an overlay. ROCKNIX's own `/flash` and system image are never changed. Uninstalling brings back
  EmulationStation as ROCKNIX ships it.
- **ROCKNIX's systems and emulators.** The menu reads ROCKNIX's system list at every start, so the shelves match what
  ROCKNIX supports, with the same folders, file types and default emulators. A game starts through ROCKNIX's
  `runemu.sh`.
- **Built for two screens.** Each screen gets its own layout: the 1920x1080 top screen and the 1240x1080 bottom screen.

## Screenshots

Captured on an AYN Thor. Each picture shows the top screen above the bottom one, as on the device.

<table>
  <tr>
    <td align="center" width="50%"><img src="docs/thor/ds.webp" alt="A Nintendo DS game selected, with its achievements on the top screen"><br><sub>The DS tab: box art, play stats and RetroAchievements badges on top, the game shelf below.</sub></td>
    <td align="center" width="50%"><img src="docs/thor/gba.webp" alt="The Game Boy Advance shelf"><br><sub>Game Boy Advance: the game's box in 3D over its video.</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/thor/ps1.webp" alt="The PlayStation shelf"><br><sub>PlayStation, through ROCKNIX's emulators.</sub></td>
    <td align="center"><img src="docs/thor/game-page.webp" alt="A game's page"><br><sub>A game's page (X): its achievements and ROCKNIX's options for it.</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/thor/achievements.webp" alt="A game's achievements page"><br><sub>A game's achievements, unlocked and locked.</sub></td>
    <td align="center"><img src="docs/thor/quick.webp" alt="The quick menu"><br><sub>The quick menu (the Thor button): sliders, tiles and what the handheld is doing.</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/thor/settings.webp" alt="Settings"><br><sub>Settings.</sub></td>
    <td></td>
  </tr>
</table>

## What works

**The menu**

- A home screen of system tabs over the games, and an Apps tab (Steam, ROCKNIX's tools and ports, and other apps).
- Top screen: the selected game's box art as a 3D box, its video (or a screenshot) behind it, play count, last played
  and play time. The pictures crossfade as you move.
- RetroAchievements while browsing, with your RetroAchievements account set: the game's progress and badges on the top
  screen, and an Achievements page with every unlocked and locked achievement (X on a game > Achievements, or tap the
  trophy).
- Search (SELECT), favourites (Y), a game page for each game (X) that sets ROCKNIX's per-game options, and a launch
  animation before a game starts (Display & sound > Launch animation).
- A screensaver of falling bananas.
- Four themes made for the Thor's OLED screens: Thor OLED, Thor Clear Purple, Thor Rainbow and Thor White.
- The BananaOS boot animation on the bottom screen while ROCKNIX starts.
- The menu's translations: English, Simplified Chinese, Russian, Italian, Finnish and Spanish.

**The Thor button and the quick menu**

- A tap opens the quick menu in the menu and in games: brightness for each screen, volume, performance mode, fan and
  stick lights, Wi-Fi, Bluetooth, a screenshot of both screens, Power off and, in a game, Quit game.
- In a game, holding it for 2 seconds brings the whole menu up over the paused game.

**Nintendo DS**

- BananaDS (melonDS core, drawing straight to the panels, with a widescreen option) or DraStic, chosen per system or
  per game. ROCKNIX's standalone melonDS is not offered: it froze the top screen in testing.
- BananaDS earns RetroAchievements with the menu's account.
- The DS Pokémon companion from BananaOS works with BananaDS.

**Settings made for the Thor on ROCKNIX**

- Display & sound: top screen refresh rate (120 or 60 Hz for the menu).
- Sleep & power: Sleep (ROCKNIX's sleep, as the power key), sleep and dim when idle, a Battery page with a charge limit
  (Off, 80% or 90%), and a clean shutdown when the battery runs out.
- Network: Wi-Fi, Bluetooth and USB mode (File transfer, Network + SSH, adb, or Off).
- System > Controls: swap the face buttons (through InputPlumber) and ROCKNIX's stick calibration.
- System > Hotkeys: the Thor's own keys.
- Other systems: rows that set ROCKNIX's global emulator settings.
- An on-screen card for volume and brightness changes.
- Files: browse the card, SFTP and SMB shares.

## Requirements

- An AYN Thor with **OpenABL** as its bootloader, set up as ROCKNIX's
  [Thor page](https://rocknix.org/devices/ayn/thor-sm8550) describes. Flashing OpenABL replaces AYN's bootloader:
  read ROCKNIX's page first and back up the stock bootloader if you can.
- **ROCKNIX for SM8550** running on the Thor, from the microSD card or installed to internal storage. Tested with the
  nightly 20261113. A different ROCKNIX build may need a sideload built against it (see
  [ROCKNIX updates](#rocknix-updates)).
- The Thor on your network with SSH on, and **SSH key login** as `root` (the install script doesn't type passwords).
- To build: a Linux PC with the aarch64 Buildroot toolchain, sysroot and `adbd` that `make thor` in this repository
  builds, and FFmpeg's headers with the Thor image's FFmpeg libraries (for the video backgrounds). BananaDS is a separate
  aarch64 build; without it the install leaves BananaDS out.

## Install

On the PC, in this repository:

```sh
tools/rocknix-sideload.sh build                  # cross-build the menu and its helpers (CROSS=<Buildroot host dir>)
tools/rocknix-sideload.sh install <thor-ip>      # copy it to the Thor, set up the services, start the menu
```

`install` puts the files in `/storage/.banana`, adds its services to ROCKNIX's `/storage/.config`, and switches the
frontend from EmulationStation to the menu right away. Your games, saves and ROCKNIX settings stay where they are.
The build options (`CROSS`, `FFMPEG_DIR`, `BANANADS_BIN`, ...) are listed at the top of `tools/rocknix-sideload.sh`.
How the pieces fit on ROCKNIX is in [rocknix/sideload/README.md](rocknix/sideload/README.md).

## Update

- **From the PC:** run `install` again. The version it replaces is kept as the previous version.
- **From the card:** `tools/rocknix-sideload.sh package banana.sideload.tar` makes an update package. Put it in
  `banana/updates` on the Thor's storage (over Samba: the `config` share, `banana-data/banana/updates`), then open
  Settings > System > Updates > Update and install it. The new version is swapped in at the next boot. If it can't
  run on this ROCKNIX, the old one stays.
- **Going back:** Settings > System > Updates > Previous version.

Don't put the package in `/storage/.update`: ROCKNIX installs whatever is there as a ROCKNIX update.

## Uninstall

```sh
tools/rocknix-sideload.sh uninstall <thor-ip>            # back to EmulationStation
tools/rocknix-sideload.sh uninstall <thor-ip> --purge    # and delete the menu's own data too
```

## ROCKNIX updates

The menu does not offer ROCKNIX updates. If you update ROCKNIX yourself, BananaOS stays in `/storage`. At the next
boot it checks that every library its programs need is still there. If one is missing, the Thor starts
EmulationStation instead and the reason is in `/storage/.banana/libcheck.failed`. Then install a sideload built for
that ROCKNIX, or go back to the ROCKNIX you had.

## Known limits

- Alpha, tested on one Thor.
- No prebuilt download and no installer that runs on the Thor itself: installing needs a PC (see
  [Requirements](#requirements)).
- Sleep is ROCKNIX's sleep on SM8550: the game is paused and the screens and sound are off, but it is not a real
  suspend (ROCKNIX keeps that off on SM8550), so it uses more battery than a suspended handheld would.
- At power-on the top screen shows the ROCKNIX logo. OpenABL draws it, and the BananaOS animation only appears on the
  bottom screen.
- No web browser.
- Not every ROCKNIX emulator has been started from this menu yet.
- A ROCKNIX update can break the sideload until it is rebuilt (see [ROCKNIX updates](#rocknix-updates)).

## Credits

- [ROCKNIX](https://rocknix.org) runs the Thor: the kernel, drivers, sway, the emulators and the tools. OpenABL is
  the bootloader ROCKNIX boots with on the Thor.
- BananaDS is built on [melonDS](https://melonds.kuribo64.net/)'s core. DraStic is by Exophase.
- The BananaOS team (also in Settings > System > Credits):
  - **Development:** JorreFog (maintainer) · jesussaves-ai · marlupatrocinio
  - **Translation:** Majirefy (简体中文, Simplified Chinese) · Vladislav (LVD) and Ruslan (Nestrahoff) (Русский,
    Russian) · Olympicus (Italiano, Italian) · HANHITSI (Suomi, Finnish) · Pixelado Dev (Español, Spanish)
  - **QA:** Duncan · Majirefy · Smizzle · nigel777 · v (QA and mod)
  - **UI/UX:** Numberjerry
- The Chinese characters are drawn with [Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font) (缝合像素字体)
  by TakWolf.
- The Pokémon companion is inspired by [PokeDaisy](https://github.com/lidor30/pokedaisy) by Lidor Itzhari (lidor30).
  BananaOS's companion is its own code.
- Much of the code, tests and documentation was developed with Claude as a coding assistant. The maintainer directs,
  reviews and tests the work on real hardware.

## License

BananaOS is MIT licensed ([LICENSE](LICENSE)). Bundled components keep their own licenses, listed in
[THIRD_PARTY.md](THIRD_PARTY.md). ROCKNIX and its emulators are not part of this repository and keep their own
licenses. BananaOS contains no games, ROMs or BIOS files.
