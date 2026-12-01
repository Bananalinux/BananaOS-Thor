# Third-party parts

Banana's own code (ui/src, system/, buildroot/package, tools/) is under the MIT license in LICENSE. It also carries:

| What | Where | From | License |
|---|---|---|---|
| ROCKNIXDS Pixel's engine (RndsRaster, RndsUI) and its theme assets (icons, sounds, Pixelify Sans) | ui/rnds, ui/assets/rnds | [ROCKNIXDS](https://github.com/JorreFog/ROCKNIXDS), imported by tools/import-rnds.sh | MIT; Pixelify Sans: SIL OFL 1.1 (fonts/OFL.txt), modified for Banana: Cyrillic О and П mapped to its O and Π glyphs (it had no others for them); console icons: BenJelter's Console Icon Pack (see systems.cfg) |
| Creato Display (the menu's typeface since 2026-12-01; Black Italic: the BANANAOS wordmark) | ui/assets/rnds/fonts/CreatoDisplay-*.otf | Creato Display v1.000 by Anugrah Pasau (Light, Regular, Medium, Bold, ExtraBold, Black, BlackItalic), unmodified | SIL OFL 1.1 with Reserved Font Name "Creato Display" (fonts/CreatoDisplay-OFL.txt) |
| Inter (the fallback for what Creato Display lacks: Cyrillic, arrows, stars) | ui/assets/banana/fonts | [rsms/inter](https://github.com/rsms/inter) v4.1 | SIL OFL 1.1 (fonts/Inter-LICENSE.txt) |
| The systems' cards | ui/assets/rnds/icons/sys | libretro's "Systematic" icons ([retroarch-assets](https://github.com/libretro/retroarch-assets)), each framed by tools/system-icons/make-icons.py as a 384 x 384 card with the system's name, maker and year in Creato Display (map.tsv says which system has which picture); the card's frame is our own drawing | CC BY 4.0 (libretro). Changed: each picture is resized and set in the card; nds.png, the set's "DS Decrypted", has the padlock on its top screen painted over with the screen's grey. The lettering: Creato Display, SIL OFL 1.1 (above) |
| Fusion Pixel Font 12px, proportional, zh_hans (the CJK characters of the menu's languages), unmodified | ui/assets/rnds/fonts/fusion-pixel-12px-proportional-zh_hans.ttf | [TakWolf/fusion-pixel-font](https://github.com/TakWolf/fusion-pixel-font) 2026.10.16 | SIL OFL 1.1 (fonts/fusion-pixel-licenses/: its own, and those of Ark Pixel Font, Cubic 11 and Galmuri, which it merges) |
| The Simplified Chinese translation | ui/assets/lang/zh-cn.tsv | by Majirefy | given to BananaOS by its translator |
| The Russian translation | ui/assets/lang/ru.tsv | by Vladislav (LVD) and Ruslan (Nestrahoff) | given to BananaOS by its translator |
| The Italian translation | ui/assets/lang/it.tsv | by Olympicus | given to BananaOS by its translator |
| The Finnish translation | ui/assets/lang/fi.tsv | by HANHITSI | given to BananaOS by its translator |
| The Spanish translation | ui/assets/lang/es.tsv | by Pixelado Dev | given to BananaOS by its translator |
| The BananaUI banana mark (redrawn as pixel art by tools/make-pixel-banana.py) | ui/assets/banana, the logo and boot animation | [JorreFog/helios](https://github.com/JorreFog/helios) app/src/main/res/drawable-nodpi/banana_mark.png | the same author's |
| DraStic settings and button map for the RG DS | buildroot/board/rgds/drastic.cfg | ROCKNIX drastic-sa (config/RK3566/drastic.cfg.rgds) | GPL-2.0 (ROCKNIX) |
| stb_image, stb_image_write | ui/third_party | [nothings/stb](https://github.com/nothings/stb) | public domain / MIT |
| Kernel patches, RG DS and RG DS Plus device trees, kernel config, U-Boot patches | buildroot/board/rgds | [ROCKNIX](https://github.com/ROCKNIX/distribution), pinned in board/rgds/ROCKNIX | GPL-2.0 |
| Generic DSI panel driver | buildroot/board/rgds/kernel/panel-generic-dsi.c | ROCKNIX (stolen/overlay_server) | GPL-2.0 |
| Kernel patches, AYN Thor device tree, kernel config | buildroot/board/thor | [ROCKNIX](https://github.com/ROCKNIX/distribution), pinned in board/thor/ROCKNIX | GPL-2.0 |
| AYN Thor's ALSA UCM profile | buildroot/patches/alsa-ucm-conf | ROCKNIX (alsa-ucm-conf/patches/SM8550/0005_Add-AYN-Thor.patch, by Luke Johnson) | BSD-3-Clause (alsa-ucm-conf) |
| The AYN Thor's kernel patches beyond ROCKNIX's, Mesa's Turnip for Buildroot, the alsa-ucm-conf package, the AudioReach module order (usr/libexec/banana/qcom-audio) | buildroot/board/thor/linux-patches-banana, buildroot/buildroot-patches, buildroot/package/alsa-ucm-conf | [Banana Pocket](https://github.com/jesussaves-dev/Banana-Pocket) at 2f4da8bf | kernel patches GPL-2.0; the rest MIT |
| ROCKNIX joypad driver | buildroot/board/rgds/kernel/rocknix-* | [hackbar/rocknix-joypad](https://github.com/hackbar/rocknix-joypad) | GPL-2.0-or-later |
| RK3568 TF-A (BL31) | buildroot/board/rgds/rkbin | [rockchip-linux/rkbin](https://github.com/rockchip-linux/rkbin) | Rockchip's binary license (rkbin/LICENSE) |
| OpenABL (the AYN Thor's bootloader, on the boot partition to flash: abl_signed-SM8550.elf) | buildroot/package/openabl (the v1.2 release archive) | [OpenHandheldCollective/OpenABL](https://github.com/OpenHandheldCollective/OpenABL) v1.2 | GPL-3.0-or-later with a linking exception (LICENSE, LICENSES.md in the archive; the exception "still requires its source"). Its source is the project's v1.2 tag; its build also fetches Qualcomm's LinuxLoader, edk2 and BoringSSL (OpenABL's Scripts/fetch.sh), which the tag archive doesn't hold |
| Nintendo DS cheat files (Action Replay codes, for BananaDS) | buildroot/package/libretro-cheats-nds (tarball) | [libretro/libretro-database](https://github.com/libretro/libretro-database) cht/Nintendo - Nintendo DS at 12c21cf | CC BY-SA 4.0 |

Bshare (`ui/src/bshare.cpp`, `ui/src/settings_bshare.cpp`) is Banana's own code: it speaks the open protocol of
[LocalSend](https://localsend.org), the free and open-source app by Tien Do Nam and its contributors, as documented in
[localsend/protocol](https://github.com/localsend/protocol), so that LocalSend's apps and the handheld can send each
other files. No LocalSend code, name or logo is included; Bshare's icon is Banana's own pixel drawing of the common
share symbol.

RetroArch's joypad map for the RG DS (`buildroot/package/retroarch/retrogame_joypad.cfg`) is ROCKNIX's (GPL-2.0).

BananaNES (the NES core: a fork of libretro-fceumm by CaH4e3 and the FCEUmm / libretro developers, GPL-2.0, with BananaOS' optimisations; its repo keeps the upstream history, licence and Authors file) is built from its own repo (buildroot/package/libretro-banananes).

Downloaded at build time, not kept here: RetroArch (GPL-3.0) and its cores (gpSP, Gambatte, FCEUmm, PCSX ReARMed and
Mupen64Plus-Next: GPL-2.0; mGBA: MPL-2.0; libretro's GLSL shaders: per shader, mostly GPL/public domain; RGUI's bitmap fonts from libretro/retroarch-assets rgui/font (CC BY 4.0; the Chinese/Japanese ones from PixelMPlus, free licence; the Korean one Galmuri, SIL OFL 1.1); Snes9x and PicoDrive: non-commercial licences), MAME 0.289 built with only its Game & Watch driver (mame-gnw: GPL-2.0+; Banana's patches to it in buildroot/patches/mame-gnw under the same licence), libudev-zero (ISC), for Files' servers libsmb2 (LGPL-2.1+), libssh2 (BSD-3-Clause), libcurl (curl) and 7-Zip's 7zz (LGPL-2.1+ with the unRAR restriction for its RAR codecs; BSD for its LZFSE, Zstandard and xxHash parts, see its DOC/License.txt), Linux, U-Boot, Buildroot and its packages, SuperDrastic (MIT) and DraStic
(proprietary freeware by Exophase, the build ROCKNIX packages; not redistributed by this repository).

The AYN Thor's ROCKNIX sideload (`tools/rocknix-sideload.sh`, rocknix/sideload/README.md) carries, besides the
menu's own binaries, shared libraries copied unchanged from the BananaOS Thor Buildroot's sysroot, because ROCKNIX has
no shared build of them: libssh2.so.1 (libssh2, BSD-3-Clause) and libsmb2.so.1 (libsmb2 6.2 by Ronnie Sahlberg,
[sahlberg/libsmb2](https://github.com/sahlberg/libsmb2), LGPL-2.1+: dynamically linked, so it can be replaced; its
source is that tag, built by buildroot/package/libsmb2). It also carries `adbd` from Buildroot's android-tools package
(4.2.2+git20130218 with Debian's patches, Android Open Source Project, Apache-2.0; built by banana_thor_defconfig's
BR2_PACKAGE_ANDROID_TOOLS_ADBD), unchanged, for Settings > Network > USB > adb.
