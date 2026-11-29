<p align="center">
  <img src="docs/thor/hero.webp" width="100%" alt="BananaOS for the AYN Thor, sideloaded on ROCKNIX: an AYN Thor showing a Nintendo DS game's box, stats and achievements on the top screen and the DS tab's game shelf on the bottom screen">
</p>

# BananaOS for the AYN Thor

BananaOS's two-screen menu for the AYN Thor, installed on top of [ROCKNIX](https://rocknix.org).

<p align="center">
  <a href="#highlights"><img src="docs/thor/nav-highlights.webp" height="36" alt="Highlights"></a>
  <a href="#screenshots"><img src="docs/thor/nav-screenshots.webp" height="36" alt="Screenshots"></a>
  <a href="#install"><img src="docs/thor/nav-install.webp" height="36" alt="Install"></a>
  <a href="#what-works"><img src="docs/thor/nav-what-works.webp" height="36" alt="What works"></a>
  <a href="#faq"><img src="docs/thor/nav-faq.webp" height="36" alt="FAQ"></a>
  <a href="#credits"><img src="docs/thor/nav-credits.webp" height="36" alt="Credits"></a>
</p>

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
- **ROCKNIX's systems and emulators.** The menu reads ROCKNIX's system list at every start, so the tabs match what
  ROCKNIX supports, with the same folders, file types and default emulators. A game starts through ROCKNIX's
  `runemu.sh`.
- **Built for two screens.** Each screen gets its own layout: the 1920x1080 top screen and the 1240x1080 bottom screen.

## Highlights

<table>
  <tr>
    <td width="50%"><img src="docs/thor/card-box3d.webp" width="100%" alt="Box art in 3D: realistic cases with printed spines, swaying slowly over the game's video"></td>
    <td width="50%"><img src="docs/thor/card-achievements.webp" width="100%" alt="RetroAchievements: progress and badges while you browse, every achievement a tap away"></td>
  </tr>
  <tr>
    <td><img src="docs/thor/card-tabs.webp" width="100%" alt="Made for two screens: system tabs and the game shelf below, the game itself on top"></td>
    <td><img src="docs/thor/card-quick.webp" width="100%" alt="Thor button quick menu: both screens' brightness, volume, fan, Wi-Fi and Power off, in a game too"></td>
  </tr>
  <tr>
    <td><img src="docs/thor/card-friends.webp" width="100%" alt="Friends on the top screen: Steam friends online and what they play; Discord opens as an app"></td>
    <td><img src="docs/thor/card-ds.webp" width="100%" alt="Nintendo DS your way: BananaDS or DraStic for the whole tab or one game, set on its page"></td>
  </tr>
  <tr>
    <td><img src="docs/thor/card-settings.webp" width="100%" alt="Settings for ROCKNIX: emulators, sleep, battery, USB mode and hotkeys on ROCKNIX's own keys"></td>
    <td><img src="docs/thor/card-themes.webp" width="100%" alt="Four OLED themes: Thor OLED, Thor Clear Purple, Thor Rainbow and Thor White, true black so the pixels around each card stay off"></td>
  </tr>
</table>

## Screenshots

Captured on an AYN Thor and drawn in the Thor, the top screen above the bottom one at their real sizes.

<table>
  <tr>
    <td align="center" width="50%"><img src="docs/thor/shot-home.webp" width="100%" alt="The DS tab: a game's box art, play stats and RetroAchievements badges on the top screen, the game shelf on the bottom screen"><br><sub>The DS tab: the game's box and its achievements on top, the shelf below.</sub></td>
    <td align="center" width="50%"><img src="docs/thor/shot-gba.webp" width="100%" alt="The Game Boy Advance tab, the selected game's box in 3D over its video"><br><sub>Game Boy Advance: the box in 3D over the game's video.</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/thor/shot-ps1.webp" width="100%" alt="The PlayStation tab"><br><sub>PlayStation, through ROCKNIX's emulators.</sub></td>
    <td align="center"><img src="docs/thor/shot-friends.webp" width="100%" alt="The Friends window over the top screen: Discord's row and the Steam sign-in row"><br><sub>The Friends window (R3 or a tap): Steam friends and Discord.</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/thor/shot-game-page.webp" width="100%" alt="A game's page with its achievements row and ROCKNIX's options for the game"><br><sub>A game's page (X): achievements and ROCKNIX's options for it.</sub></td>
    <td align="center"><img src="docs/thor/shot-achievements.webp" width="100%" alt="A game's achievements page: the selected achievement on the top screen, seven of the list on the bottom screen"><br><sub>Every unlocked and locked achievement.</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/thor/shot-quick.webp" width="100%" alt="The quick menu on the bottom screen: brightness and volume sliders, tiles, CPU and GPU"><br><sub>The quick menu (Thor button).</sub></td>
    <td align="center"><img src="docs/thor/shot-settings.webp" width="100%" alt="Settings: the groups as tiles on the bottom screen, the selected group's description on the top screen"><br><sub>Settings.</sub></td>
  </tr>
</table>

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

### Update

- **From the PC:** run `install` again. The version it replaces is kept as the previous version.
- **From the card:** `tools/rocknix-sideload.sh package banana.sideload.tar` makes an update package. Put it in
  `banana/updates` on the Thor's storage (over Samba: the `config` share, `banana-data/banana/updates`), then open
  Settings > System > Updates > Update and install it. The new version is swapped in at the next boot. If it can't
  run on this ROCKNIX, the old one stays.
- **Going back:** Settings > System > Updates > Previous version.

Don't put the package in `/storage/.update`: ROCKNIX installs whatever is there as a ROCKNIX update.

### Uninstall

```sh
tools/rocknix-sideload.sh uninstall <thor-ip>            # back to EmulationStation
tools/rocknix-sideload.sh uninstall <thor-ip> --purge    # and delete the menu's own data too
```

### ROCKNIX updates

The menu does not offer ROCKNIX updates. If you update ROCKNIX yourself, BananaOS stays in `/storage`. At the next
boot it checks that every library its programs need is still there. If one is missing, the Thor starts
EmulationStation instead and the reason is in `/storage/.banana/libcheck.failed`. Then install a sideload built for
that ROCKNIX, or go back to the ROCKNIX you had.

## What works

Which of these have been seen working on a Thor, and which only in tests on a PC, is in
[docs/THOR-STATUS.md](docs/THOR-STATUS.md).

**The menu**

- A home screen of system tabs over the games, and an Apps tab (Steam, ROCKNIX's tools and ports, and other apps).
- Top screen: the selected game's box as a realistic 3D case, its video (or a screenshot) behind it, play count, last
  played and play time. The case's spine is printed with the system's name and the game's title, DS games come in a DS
  case, and the case sways slowly while you rest on a game. The pictures crossfade as you move.
- RetroAchievements while browsing, with your RetroAchievements account set: the game's progress and badges on the top
  screen, and an Achievements page with every unlocked and locked achievement (X on a game > Achievements, or tap the
  trophy). The list fills the bottom screen, seven to a page.
- Search (SELECT), favourites (Y), a game page for each game (X) that sets ROCKNIX's per-game options, and a launch
  animation before a game starts (Display & sound > Launch animation).
- A screensaver of falling bananas.
- Four themes made for the Thor's OLED screens: Thor OLED, Thor Clear Purple, Thor Rainbow and Thor White.
- The BananaOS boot animation on the bottom screen while ROCKNIX starts, with the top screen dark until the menu is up.
- The menu's translations: English, Simplified Chinese, Russian, Italian, Finnish and Spanish.

**Friends**

- A Friends button in the top screen's bottom-left corner (tap it, or press R3) opens the Friends window over the menu.
- Steam: your friends online and offline, what they are playing (when they let friends see it) and when they were
  last online, read with the Steam app's sign-in on the Thor. Signed out, the window offers "Sign in to Steam" and shows the Steam
  app's QR code.
- Discord: an app in the Apps tab, through [Legcord](https://github.com/Legcord/Legcord), downloaded the first time you
  open it (its checksum is pinned). You sign in to Discord itself. Discord lets no other app list your Discord friends,
  so the window's Discord row opens Discord.

**The Thor button and the quick menu**

- A tap opens the quick menu in the menu and in games: brightness for each screen, volume, performance mode, fan and
  stick lights, Wi-Fi, Bluetooth, a screenshot of both screens, Power off and, in a game, Quit game.
- In the menu it bounces up as it opens. A tap anywhere on a tile works, and the brightness and volume sliders follow your finger.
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

**Testing**

- Stress-test ROMs for several emulators and the Thor's sweep kit are in [tools/stress-roms](tools/stress-roms). In
  the first sweep the GBA, NES, SNES, Game Boy, Mega Drive, PICO-8 and DS stress ROMs ran at full speed.

### Known limits

- Alpha, tested on one Thor.
- No prebuilt download and no installer that runs on the Thor itself: installing needs a PC (see
  [Requirements](#requirements)).
- Sleep is ROCKNIX's sleep on SM8550: the game is paused and the screens and sound are off, but it is not a real
  suspend (ROCKNIX keeps that off on SM8550), so it uses more battery than a suspended handheld would.
- At power-on the top screen shows the ROCKNIX logo. OpenABL draws it before Linux starts, and the BananaOS animation
  only appears on the bottom screen.
- The Steam friends list is tested on the PC so far. On the Thor only the signed-out window has been checked.
- No web browser.
- Not every ROCKNIX emulator has been started from this menu yet.
- A ROCKNIX update can break the sideload until it is rebuilt (see [ROCKNIX updates](#rocknix-updates)).

## FAQ

**Does it replace ROCKNIX?**
No. ROCKNIX stays installed and keeps running the Thor. BananaOS replaces only the frontend, EmulationStation, and
its files sit in `/storage/.banana`. [Uninstall](#uninstall) and EmulationStation is back.

**Where are my games and saves?**
Where ROCKNIX keeps them. The menu reads the same game folders, and the games run in the same emulators with the same
saves. Installing and uninstalling don't touch them.

**Can I still update ROCKNIX?**
Yes, from ROCKNIX's own tools, not from the menu. If the update removes a library the menu needs, the Thor starts
EmulationStation and says why (see [ROCKNIX updates](#rocknix-updates)).

**Why is there no download?**
It is an alpha, built against one ROCKNIX build. For now you build it on a PC and install it over SSH (see
[Install](#install)).

**Do I need a Steam or Discord account?**
No. Without one the Friends window just offers to sign in. The menu never asks for a Discord password or token:
Discord runs as its own app.

**Which emulator runs my DS games?**
BananaDS or DraStic, set for the whole DS tab or for one game on its page (X). ROCKNIX's standalone melonDS isn't
offered.

**Why does the top screen show the ROCKNIX logo at power-on?**
The bootloader, OpenABL, draws it before Linux starts, and the sideload doesn't change the bootloader. From Linux's
start the BananaOS animation plays on the bottom screen, and the top screen stays dark until the menu is up.

**Does it run on other SM8550 handhelds?**
It is made and tested only for the AYN Thor's two screens.

## Credits

- [ROCKNIX](https://rocknix.org) runs the Thor: the kernel, drivers, sway, the emulators and the tools. OpenABL is
  the bootloader ROCKNIX boots with on the Thor.
- BananaDS is built on [melonDS](https://melonds.kuribo64.net/)'s core. DraStic is by Exophase.
- The Chinese characters are drawn with [Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font) (缝合像素字体)
  by TakWolf.
- The Pokémon companion is inspired by [PokeDaisy](https://github.com/lidor30/pokedaisy) by Lidor Itzhari (lidor30).
  BananaOS's companion is its own code.

The BananaOS team, as in Settings > System > Credits:

- **Development:** JorreFog (Maintainer/Dev) · Jesussaves-ai (Dev) · marlupatrocinio (Dev)
- **Translations:** Majirefy (简体中文 translation, Simplified Chinese) · Vladislav (LVD) (Русский translation, Russian) ·
  Ruslan (Nestrahoff) (Русский translation, Russian) · Olympicus (Italiano translation, Italian) · HANHITSI (Suomi
  translation, Finnish) · Pixelado Dev (Español translation, Spanish)
- **Testing:** Duncan (QA) · Majirefy (QA) · Smizzle (QA) · nigel777 (QA) · v (QA and mod)
- **UI/UX:** Numberjerry (UX/UI Lead)
- **Thanks:**
  - jesussaves-ai: BananaLinux Flasher; the PS1 game panel, game panel idle dimming, microphone routing, Reset rows
  - casualducko: Zero-copy panel patch for LÖVE apps on both panels (eReaderDS)
  - swouapiy: The shutdown animation
  - PokeDaisy / Lidor Itzhari: Pokémon companion (inspired by PokeDaisy, lidor30)
  - TakWolf: Fusion Pixel Font (缝合像素字体): the Chinese characters
  - ROCKNIX: Kernel support, device trees and drivers for the RG DS
  - Exophase: DraStic (through SuperDrastic)
  - melonDS: The DS emulator core behind BananaDS
  - Retro Game Corps: For showing BananaOS to a lot of people
  - forthenext: For showing BananaOS to a lot of people
  - GammaOS: for all the inspiration

Much of the code, tests and documentation was developed with Claude as a coding assistant. The maintainer directs,
reviews and tests the work on real hardware.

The pictures on this page are made by [tools/make-thor-readme-art.py](tools/make-thor-readme-art.py) from screenshots
and the Thor OLED theme's own colours and fonts ([docs/thor/DESIGN.md](docs/thor/DESIGN.md)).

## License

BananaOS is MIT licensed ([LICENSE](LICENSE)). Bundled components keep their own licenses, listed in
[THIRD_PARTY.md](THIRD_PARTY.md). ROCKNIX and its emulators are not part of this repository and keep their own
licenses. BananaOS contains no games, ROMs or BIOS files.
