#
# HypnOS: what comes back for gaming after the strip (android/product/strip), and what is added for it.
# docs/gaming-lineage/gaming.md explains each choice; every claim about upstream there names the file it was read in.
#
# Included by: the product (lineage_hypnos_thor.mk / hypnos.mk; wired by the integration owner):
#     $(call inherit-product, vendor/hypnos/android/product/gaming/gamemode.mk)
# Reads no variable set by another fragment. Its switches come from the environment (or the make command line),
# set before "breakfast", like HYPNOS_STRIP_AGGRESSIVE:
#     HYPNOS_EMULATORS     core (default) | all | none   which shipped APKs go in the image (below)
#     HYPNOS_AURORA_STORE  true | (unset)                Aurora Store in the image (for the lite edition, which has
#                                                        no Play Store; pointless with the full edition's Play)
#     HYPNOS_VULKAN_1_3    true | (unset)                declare Vulkan 1.3 (below: only after checking the driver)
# Sets no system property that LineageOS, the device or another fragment sets (a duplicate is a build error).
#
# What is already there and stays (read in the LineageOS lineage-24.0 trees; the strip must not remove it):
#   GameManagerService, game mode and its power hint (Mode.GAME while a CATEGORY_GAME app is on top) and the
#     120 Hz default for games (ro.surface_flinger.game_default_frame_rate_override=120: device/ayn/odin2thor
#     properties/vendor.prop; frameworks/base services/core/java/com/android/server/app/GameManagerService.java)
#   USB host and accessory, Bluetooth, low-latency and pro audio, AAudio MMAP (device/ayn/qcs8550-common common.mk,
#     properties/vendor.prop: aaudio.mmap_policy=2, aaudio.mmap_exclusive_policy=2)
#   controllers: the kernel has xpad, hid-microsoft, hid-playstation, hid-sony, hid-nintendo, hid-steam, uhid, BT HIDP
#     (kernel/ayn/qcs8550 gki_defconfig and vendor/kalama_GKI.config); key layouts for Xbox, DualShock/DualSense,
#     Switch Pro, Steam, 8BitDo pads come with frameworks/base data/keyboards
#   exFAT in the kernel (CONFIG_EXFAT_FS=y) - but not the tools vold needs (below)
#   screen recording (SystemUI's Screen record tile) and Do Not Disturb (the dnd tile is in our default tiles)
#

# --- exFAT memory cards -----------------------------------------------------------------------------------------
# vold mounts exFAT only when /system/bin/mkfs.exfat and fsck.exfat exist (system/vold fs/Exfat.cpp IsSupported);
# neither AOSP's base_system.mk nor vendor/lineage config/common.mk adds them (only the NTFS tools), so a 256 GB+
# card (exFAT from the factory) would be offered for formatting. The modules are LineageOS's
# external/exfatprogs (manifest snippets/lineage.xml). fsck on a large card and vold's fsck timeout:
# android/patches/system_vold (docs/gaming-lineage/gaming.md, "exFAT").
PRODUCT_PACKAGES += \
    fsck.exfat \
    mkfs.exfat

PRODUCT_ARTIFACT_PATH_REQUIREMENT_ALLOWED_LIST += \
    system/bin/fsck.exfat \
    system/bin/mkfs.exfat

# --- Per-game hardware profiles ---------------------------------------------------------------------------------
# The shipped list (/system_ext/etc/hypnos/game-profiles.conf); the code is linked into hypnos-hwd
# (libhypnos-gameprof, android/gaming/Android.bp).
PRODUCT_PACKAGES += \
    hypnos-game-profiles.conf

# --- RetroArch's starting settings ------------------------------------------------------------------------------
# hotkeys on the pad's MODE button, L3+R3 for the menu, resume where you left off (android/gaming/retroarch)
PRODUCT_PACKAGES += \
    hypnos-retroarch.cfg \
    hypnos-seed-retroarch.sh

# --- The other emulators' Thor settings -------------------------------------------------------------------------
# pad mapping, MODE hotkeys, Vulkan and resolution for PPSSPP, Dolphin, Flycast and Azahar (Azahar's bottom screen
# on the bottom panel), put in place from a PC with seed-emulators.sh (android/gaming/emulators). A few KB, so
# installed whatever HYPNOS_EMULATORS says: they serve emulators the owner installs too.
PRODUCT_PACKAGES += \
    hypnos-emulator-settings

# --- Shipped emulators: installed at first boot, not system apps ------------------------------------------------
# Most emulator APKs keep their native libraries compressed, which a system app can't load, and rewriting them
# breaks their signatures (android/system/emulators/Android.bp). So the image carries the APK files in
# /product/etc/hypnos/apks/ and HypnosGameSetup installs them as ordinary apps a minute after the first boot
# (updatable from their own channels, uninstallable). That costs the space twice: about 0.18 GB each on /product
# and /data for RetroArch alone (core), about 1.3 GB each for all. The stock Thor ships no emulator at all, so
# "none" is parity; "core" adds RetroArch, set up for the pad.
#
# Each APK goes in only if android/system/emulators/fetch.sh fetched it: one soong config bool per file
# (namespace hypnos_apks), which enables the matching prebuilt_etc; the tree parses and builds without any.
HYPNOS_GAMING_APK_DIR := vendor/hypnos/android/system/emulators/apks
# name (as in fetch.sh and Android.bp) : file
HYPNOS_GAMING_APKS := \
    retroarch:RetroArch_aarch64.apk \
    dolphin:dolphin-2609b.apk \
    ppsspp:ppsspp-1.20.4.apk \
    scummvm:scummvm-2026.4.1-android-arm64-v8a.apk \
    flycast:flycast-2.7.apk \
    azahar:azahar-android-vanilla-2127.1.apk \
    melonds:melonDS-android-1.10.0.apk \
    vita3k:vita3k-4539-android.apk \
    armsx2:ARMSX2-3.0.2-a15-armv8.2-sdk35.apk \
    gamenative:gamenative-v1.4.1.apk \
    winlator:Winlator_11.2.apk \
    aurorastore:com.aurora.store_76.apk

$(foreach e,$(HYPNOS_GAMING_APKS),\
    $(if $(wildcard $(HYPNOS_GAMING_APK_DIR)/$(lastword $(subst :, ,$(e)))),\
        $(call soong_config_set_bool,hypnos_apks,$(firstword $(subst :, ,$(e))),true)))

# which of them the owner asked for; a wanted APK that wasn't fetched is a warning, not a failure
HYPNOS_GAMING_EMULATORS := $(or $(HYPNOS_EMULATORS),core)
ifeq ($(HYPNOS_GAMING_EMULATORS),core)
HYPNOS_GAMING_WANT := retroarch
PRODUCT_PACKAGES += hypnos_emulators_core
else ifeq ($(HYPNOS_GAMING_EMULATORS),all)
HYPNOS_GAMING_WANT := retroarch dolphin ppsspp scummvm flycast azahar melonds vita3k armsx2 gamenative winlator
PRODUCT_PACKAGES += hypnos_emulators hypnos_emulators_extra
else ifeq ($(HYPNOS_GAMING_EMULATORS),none)
HYPNOS_GAMING_WANT :=
else
$(error HYPNOS_EMULATORS=$(HYPNOS_EMULATORS): want core, all or none)
endif
ifeq ($(HYPNOS_AURORA_STORE),true)
HYPNOS_GAMING_WANT += aurorastore
PRODUCT_PACKAGES += hypnos_aurora_store
endif

$(foreach e,$(HYPNOS_GAMING_APKS),\
    $(if $(filter $(firstword $(subst :, ,$(e))),$(HYPNOS_GAMING_WANT)),\
        $(if $(wildcard $(HYPNOS_GAMING_APK_DIR)/$(lastword $(subst :, ,$(e)))),,\
            $(warning HypnOS: $(lastword $(subst :, ,$(e))) not fetched, left out of the image: run android/system/emulators/fetch.sh $(firstword $(subst :, ,$(e)))))))

# The installer (which brings the storage allowlist it uses), whenever there is anything to install
ifneq ($(HYPNOS_GAMING_WANT),)
PRODUCT_PACKAGES += HypnosGameSetup
endif

# --- Vulkan 1.3 -------------------------------------------------------------------------------------------------
# qcs8550-common declares android.hardware.vulkan.version-1_1 (common.mk). The Adreno 740 is a Vulkan 1.3 GPU,
# and a feature file on /product raises the declared version (frameworks/base SystemConfig.java addFeature keeps
# the highest; product's etc/permissions may declare features). Declared only on request, after checking that the
# vendor driver this build carries reports 1.3 (adb shell cmd gpu vkjson | grep apiVersion: 4206592 or more is 1.3):
# a game that trusts the declaration and finds a 1.1 driver fails. Not checked here: no Thor.
ifeq ($(HYPNOS_VULKAN_1_3),true)
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.vulkan.version-1_3.xml:$(TARGET_COPY_OUT_PRODUCT)/etc/permissions/android.hardware.vulkan.version-1_3.xml
endif
