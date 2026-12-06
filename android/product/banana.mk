#
# BananaOS's gaming layer on LineageOS for the AYN Thor: what it adds, what it takes out, and how it is tuned.
# Inherited by lineage_banana_thor.mk after the device and LineageOS's common configuration.
#
# This file holds what the whole product depends on (the launcher choice, the hardware daemon, the edition switch)
# and then inherits the gaming fragments in android/product/gaming/, one per area, in a FIXED order (see below and
# android/product/gaming/README.md). Each area owns its fragment; this file only wires them in.
#
# How things are taken out. PRODUCT_PACKAGES only ever grows as products inherit each other, so a package added by
# AOSP's handheld_*.mk or LineageOS's common*.mk can't be filtered out here. Instead the build's own mechanism is
# used: a module that "overrides" another stops the other from being installed (build/make/core/main.mk,
# product-installed-modules / module-overrides). strip/Android.mk defines such modules (BananaStrip,
# BananaStripAggressive) that install nothing and only override; gaming/strip.mk owns the removal policy.
#
# How the build reads product makefiles (build/make/core/node_fns.mk, _import-node): a file is read in FULL first,
# then the files it inherits, depth-first, each only once, in ALPHABETICAL order of their paths (get-inherited-nodes
# sorts them), not in the order of the inherit-product lines. The PRODUCT_* lists, on the other hand, are assembled
# in the order of the inherit-product lines. So a plain switch variable (TARGET_EXCLUDES_*, BANANA_*) is seen by
# every inherited file only when it is set in lineage_banana_thor.mk itself; set here, it reaches vendor/lineage/*
# (read after vendor/banana/...) but not build/make/* or device/ayn/* (read before).
# Switches meant for LineageOS's, AOSP's or the device's makefiles therefore belong in lineage_banana_thor.mk.
# The fragments below are read after this whole file (so they all see BANANA_EDITION), alphabetically among
# themselves: a plain variable set in one fragment is not reliably visible in another.
#

BANANA_PRODUCT_DIR := vendor/banana/android/product

# --- Edition -------------------------------------------------------------------------------------------------------
# lite: no Google apps; the RAM-minimum build and the one every measurement against stock is taken on.
# full: adds a Google apps package set (Play Store, Play Services), because the stock Thor ships Google Play and the
#       release promises feature parity. gaming/strip.mk and the build tooling decide what "full" adds.
# Set BANANA_EDITION=full in the environment before "breakfast" for the full edition.
BANANA_EDITION ?= lite
ifeq ($(filter lite full,$(BANANA_EDITION)),)
$(error BANANA_EDITION must be lite or full, not "$(BANANA_EDITION)")
endif
PRODUCT_PRODUCT_PROPERTIES += \
    ro.banana.edition=$(BANANA_EDITION)

# --- The launcher --------------------------------------------------------------------------------------------------
# Cocoon is the ONLY launcher: once Launcher3/Trebuchet/QuickStep are overridden away (strip), it is the only HOME
# activity, so Android makes it the default HOME without asking. The module is defined in this repository by the
# Cocoon area (gaming/cocoon.mk adds what goes with it). BananaLauncher, the earlier menu-as-an-app, is no longer
# installed: two HOME apps would bring back the "choose a launcher" dialog on first boot.
PRODUCT_PACKAGES += \
    Cocoon

# --- BananaOS ------------------------------------------------------------------------------------------------------
# Defined in android/system:
#   banana-hwd        the hardware daemon (fan, stick lights, the AYN button, sleep), with its init .rc
#   banana_emulators  phony: the emulator APKs
PRODUCT_PACKAGES += \
    banana-hwd \
    banana_emulators

# What is removed (strip/Android.mk). BananaStrip is the baseline; gaming/strip.mk owns the policy from here on and
# may add to or replace this. Set BANANA_STRIP_AGGRESSIVE=true in the environment before "breakfast" for the second
# list too (telephony stack, print spooler, ...): lighter, less tested. See docs/THOR-LINEAGE.md.
PRODUCT_PACKAGES += \
    BananaStrip

ifeq ($(BANANA_STRIP_AGGRESSIVE),true)
PRODUCT_PACKAGES += \
    BananaStripAggressive \
    BananaFrameworksOverlayAggressive
endif

# Resource overlays (overlay/): secondary-display HOME, no screensavers, no lock screen by default, shorter
# animations, a short quick settings panel.
PRODUCT_PACKAGES += \
    BananaFrameworksOverlay \
    BananaSettingsProviderOverlay \
    BananaSystemUIOverlay

# --- System properties ---------------------------------------------------------------------------------------------

PRODUCT_PRODUCT_PROPERTIES += \
    ro.banana.product=thor

# Never a "low RAM" device: ro.config.low_ram=true makes ActivityManager, the GPU driver and games assume a
# 1-2 GB phone (smaller caches, no 120 Hz in some engines, apps refusing to run). The Thor has 8 to 16 GB.
PRODUCT_PRODUCT_PROPERTIES += \
    ro.config.low_ram=false

# Low-memory killer. lmkd stays on PSI (Android's default); the one change: when it has to kill, it kills the
# largest killable process of the lowest priority rather than the least recently used one, so one kill frees enough
# and a running game (foreground, never killable before cached apps) is less likely to stall behind several small
# kills. Further memory tuning belongs to gaming/perf.mk, measured on a Thor (docs/THOR-LINEAGE.md, "Memory").
PRODUCT_PRODUCT_PROPERTIES += \
    ro.lmk.kill_heaviest_task=true

# No first-run wizard of any kind (LineageSetupWizard is removed; AOSP's Provision marks setup done and disables
# itself; this property is read by GMS-style wizards only and is inert otherwise).
PRODUCT_PRODUCT_PROPERTIES += \
    ro.setupwizard.mode=DISABLED

# adb: on by default over USB (MTP plus adb), with authorization kept (ro.adb.secure=1, LineageOS's default for
# userdebug): the first connection shows the computer's key on the Thor to accept. For bring-up without a working
# screen, build with WITH_ADB_INSECURE=true (LineageOS's switch; never for a build given to others).
PRODUCT_SYSTEM_PROPERTIES += \
    persist.sys.usb.config=mtp,adb

# The device's dalvik heap (phone-xhdpi-6144-dalvik-heap.mk from qcs8550-common) is kept: it is a per-app ceiling,
# not a reservation, and the emulators' Java front ends and Cocoon may need it.
#
# (TARGET_EXCLUDES_AUDIOFX was set here before: it was dead, because LineageOS reads it only in
# vendor/lineage/config/common_mobile_full.mk, which the mini configuration this product uses does not inherit.)

# --- Gaming fragments ----------------------------------------------------------------------------------------------
# Fixed order; each one is owned by one area (header of each file). inherit-product, not include: a fragment may
# itself inherit products, and the build stops with "does not exist" on a missing fragment instead of skipping it.
# The lines are literal (no $(foreach)) so that grep, LineageOS's tools and tools/gaming-lineage/check-product.sh
# can follow them. PRODUCT_* values are assembled in this order (the files are READ alphabetically, see the top).
#
# Properties: two fragments (or a fragment and LineageOS/the device) assigning the same property in the same
# partition with "=" and different values is a BUILD ERROR ("found duplicate sysprop assignments",
# build/make/tools/post_process_props.py; LineageOS does not set BUILD_BROKEN_DUP_SYSPROP). Use "prop?=value" for a
# default another layer may override; check-product.sh reports such clashes.
$(call inherit-product, $(BANANA_PRODUCT_DIR)/gaming/cocoon.mk)
$(call inherit-product, $(BANANA_PRODUCT_DIR)/gaming/strip.mk)
$(call inherit-product, $(BANANA_PRODUCT_DIR)/gaming/home-boot.mk)
$(call inherit-product, $(BANANA_PRODUCT_DIR)/gaming/thormenu.mk)
$(call inherit-product, $(BANANA_PRODUCT_DIR)/gaming/parity.mk)
$(call inherit-product, $(BANANA_PRODUCT_DIR)/gaming/perf.mk)
$(call inherit-product, $(BANANA_PRODUCT_DIR)/gaming/gamemode.mk)
$(call inherit-product, $(BANANA_PRODUCT_DIR)/gaming/bench.mk)
