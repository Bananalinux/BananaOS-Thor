#
# HypnOS gaming LineageOS for the AYN Thor, on LineageOS 24.0 (Android 17).
#
# This is LineageOS's own product for the Thor (device/ayn/odin2thor/lineage_odin2thor.mk at ebbd45d) with two
# changes:
#   1. LineageOS's "mini" wifi-only tablet configuration instead of the "full" one: the full one
#      (vendor/lineage/config/common_mobile_full.mk) adds Camelot (PDF), Etar (calendar), Profiles, Recorder,
#      Seedvault (backup), Twelve (music), AudioFX and the Google Sans Flex font, none of which this handheld
#      needs. The mini one (common_mobile_mini.mk -> common_mobile.mk) keeps everything LineageOS's framework,
#      Settings and SystemUI need; tablet.mk and wifionly.mk are inherited by both.
#   2. HypnOS's gaming layer on top (hypnos.mk): one launcher (HypnOS's own, or Cocoon as an option), the hardware daemon, the emulators,
#      the strip, and the gaming fragments in android/product/gaming/.
#
# Keep the device lines identical to lineage_odin2thor.mk (check it after every sync; tools/gaming-lineage/
# check-product.sh compares them): the device tree, the proprietary files and LineageOS's updater all key on
# PRODUCT_DEVICE odin2thor.
#
# Switches that steer LineageOS's, AOSP's or the device's makefiles (TARGET_EXCLUDES_*, WITH_*, ...) go in THIS
# file: the build reads this file in full before any file it inherits (build/make/core/node_fns.mk, _import-node),
# and reads the inherited ones alphabetically by path, so this is the only place every one of them sees.
#

# --- Switches (before the inherits) --------------------------------------------------------------------------------
# Everything that steers an inherited makefile is set here, each with its reason.

# HypnOS's switches, all optional, from the environment before "breakfast" (each is read only by the fragment
# named; defaults live there; listed here so one file names them all):
#   HYPNOS_EDITION=lite|full        gaming/strip.mk: lite (default, no Google, the edition RAM is measured on) or
#                                   full (MindTheGapps: also sync android/manifest/hypnos-gapps.xml). strip.mk
#                                   checks the value, inherits vendor/gapps and sets ro.hypnos.edition.
#   HYPNOS_STRIP_AGGRESSIVE=true    gaming/strip.mk (+ hypnos.mk's aggressive overlay): telephony, print, ... too
#   HYPNOS_STRIP_EXTRAS=true        gaming/strip.mk: calculator, clock, gallery, image editor too
#   HYPNOS_OTA_URI=https://...      gaming/strip.mk: keep LineageOS's Updater, pointed at HypnOS's feed
#   HYPNOS_BOOTANIMATION=short|lineage|none, HYPNOS_NAVBAR=hidden|shown   gaming/home-boot.mk
#   HYPNOS_PERF_*                   gaming/perf.mk (zram compressor, MGLRU, USAP, blur, lmkd, speed-compiled apps,
#                                   traced on demand)
#   HYPNOS_LAUNCHER=hypnos|cocoon   set and checked below; gaming/launcher.mk and gaming/cocoon.mk gate on it
#   HYPNOS_COCOON_ALLOW_MISSING     gaming/cocoon.mk: build without Cocoon's APK (a tree that hasn't fetched it)

# The HOME app: exactly one. hypnos (default): HypnOS's own launcher (gaming/launcher.mk). cocoon: Cocoon
# (gaming/cocoon.mk), an option for builds that obtain it themselves: it is not shipped by default (no licence to
# redistribute it). Checked here because both fragments, read later and independently, gate themselves on it.
HYPNOS_LAUNCHER ?= hypnos
ifeq ($(filter hypnos cocoon,$(HYPNOS_LAUNCHER)),)
$(error HYPNOS_LAUNCHER must be hypnos or cocoon, not "$(HYPNOS_LAUNCHER)")
endif

# LineageOS's GMS switch, for the full edition. It must be set here, not in strip.mk: it is also read by
# vendor/lineage/config/BoardConfigReservedSize.mk (without it, /product keeps 1188036608 bytes, ~1.1 GB, empty for a GApps zip,
# the Virtual A/B value; with the apps built in that space is waste) and telephony.mk; partner_gms.mk only acts on a vendor/partner_gms tree, absent here.
ifeq ($(HYPNOS_EDITION),full)
WITH_GMS := true
endif

# Inherit from those products. Most specific first. (As lineage_odin2thor.mk.)
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit_only.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/full_base.mk)

# The Thor: device/ayn/odin2thor/device.mk pulls in qcs8550-common, hardware/ayn and vendor/ayn/*.
$(call inherit-product, device/ayn/odin2thor/device.mk)

# LineageOS's common configuration: mini, tablet, wifi-only (lineage_odin2thor.mk uses
# common_full_tablet_wifionly.mk).
$(call inherit-product, vendor/lineage/config/common_mini_tablet_wifionly.mk)

# HypnOS.
$(call inherit-product, vendor/hypnos/android/product/hypnos.mk)

PRODUCT_NAME := lineage_hypnos_thor
PRODUCT_DEVICE := odin2thor
PRODUCT_MANUFACTURER := AYN
PRODUCT_BRAND := AYN
PRODUCT_MODEL := Thor
PRODUCT_SYSTEM_DEVICE := thor
PRODUCT_SYSTEM_NAME := Thor

PRODUCT_BUILD_PROP_OVERRIDES += \
    SystemDevice=Thor \
    SystemName=thor \
    DeviceProduct=odin2thor
