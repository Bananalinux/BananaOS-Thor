#
# HypnOS gaming LineageOS for the AYN Thor: the minimized base and the edition switch.
#
# Included by: android/product/hypnos.mk, as
#     $(call inherit-product, vendor/hypnos/android/product/gaming/strip.mk)
# (wired by the integration agent / lead). Once it is, the "PRODUCT_PACKAGES += HypnosStrip" and the
# HYPNOS_STRIP_AGGRESSIVE block's HypnosStripAggressive line in hypnos.mk are redundant (duplicates are harmless;
# HypnosFrameworksOverlayAggressive stays in hypnos.mk). hypnos.mk's TARGET_EXCLUDES_AUDIOFX line has no effect
# for the ordering reason given below.
#
# The modules named here are defined in android/product/strip/Android.mk (removals, one reason per entry) and
# android/product/strip/provision/Android.bp. The package-by-package inventory and RAM table:
# docs/gaming-lineage/strip.md.
#
# Switches (environment variables, set before "breakfast"/"lunch"; all optional):
#   HYPNOS_EDITION=lite|full      lite (default): no Google, the RAM minimum; this is the edition idle/in-game RAM
#                                 is measured on. full: adds Google Play and Play Services (MindTheGapps), for
#                                 parity with the stock Thor, which ships with Google Play.
#   HYPNOS_STRIP_AGGRESSIVE=true  also remove the telephony stack, print spooler, cameraserver, ... (riskier).
#   HYPNOS_STRIP_EXTRAS=true      also remove calculator, clock, gallery, image editor (storage only, no RAM).
#   HYPNOS_STRIP_VENDOR=true      after boot, stop QTI vendor daemons that are idle weight on the Thor (only the
#                                 ones found safe: docs/gaming-lineage/vendor-services.md). Off by default.
#   HYPNOS_OTA_URI=https://...    keep LineageOS's Updater and point it at HypnOS's OTA feed
#                                 ({device}, {type}, {incr} are substituted by Updater). Unset: Updater removed.
#   For the full edition also set WITH_GMS=true in the environment: LineageOS's BoardConfigReservedSize.mk then
#   stops reserving ~1.9 GB of empty space in /product for a GApps zip that is already built in.
#

# Not cleared at the end: PRODUCT_PRODUCT_PROPERTIES below may be a recursively expanded variable that still
# refers to it.
_hypnos_edition := $(strip $(if $(HYPNOS_EDITION),$(HYPNOS_EDITION),lite))
ifeq ($(filter lite full,$(_hypnos_edition)),)
$(error HYPNOS_EDITION must be lite or full, not "$(_hypnos_edition)")
endif

PRODUCT_PRODUCT_PROPERTIES += \
    ro.hypnos.edition=$(_hypnos_edition)

# --- Always ----------------------------------------------------------------------------------------------------------

# The stock launcher, setup wizard, wallpaper pickers, screensavers, phone/SIM leftovers, printing discovery, the
# persistent SecureElement service, camera features (strip/Android.mk, HypnosStrip).
PRODUCT_PACKAGES += \
    HypnosStrip

# With LineageSetupWizard (and therefore Provision) gone, this marks the device set up on first boot
# (strip/provision/Android.bp). Without it HOME and the notification shade would stay in "setup" mode.
PRODUCT_PACKAGES += \
    HypnosProvisionOverlay

# AudioFX is only added by LineageOS's "full" config (vendor/lineage config/common_mobile_full.mk); the product uses
# the "mini" one, so it is absent. TARGET_EXCLUDES_AUDIOFX is NOT set here: inherit-product defers including the
# inherited file (build/make/core/product.mk), so a plain variable set in this fragment is evaluated after
# common_mobile_full.mk would have read it. A switch back to "full" must set it in lineage_hypnos_thor.mk itself.
# AudioFX is listed in HypnosStrip's overrides instead, which works whatever the order.

# OTA updater: kept only when there is a HypnOS feed to point it at.
ifneq ($(strip $(HYPNOS_OTA_URI)),)
ifeq ($(filter https://%,$(HYPNOS_OTA_URI)),)
$(error HYPNOS_OTA_URI must start with https:// (Updater refuses anything else))
endif
PRODUCT_SYSTEM_EXT_PROPERTIES += \
    lineage.updater.uri=$(HYPNOS_OTA_URI)
else
PRODUCT_PACKAGES += \
    HypnosStripUpdater
endif

ifeq ($(HYPNOS_STRIP_EXTRAS),true)
PRODUCT_PACKAGES += \
    HypnosStripExtras
endif

ifeq ($(HYPNOS_STRIP_AGGRESSIVE),true)
PRODUCT_PACKAGES += \
    HypnosStripAggressive
endif

# Vendor daemons (strip/vendor/init.hypnos.strip-vendor.rc, installed to /product/etc/init).
ifeq ($(HYPNOS_STRIP_VENDOR),true)
PRODUCT_PACKAGES += \
    init.hypnos.strip-vendor.rc
endif

# --- Lite edition ----------------------------------------------------------------------------------------------------

ifeq ($(_hypnos_edition),lite)
ifeq ($(HYPNOS_STRIP_AGGRESSIVE),true)
PRODUCT_PACKAGES += \
    HypnosStripAggressiveLite
endif
endif

# --- Full edition ----------------------------------------------------------------------------------------------------
# MindTheGapps (github.com/MindTheGapps/vendor_gapps, branch "cinnamonbun", the Android 17 branch next to
# "baklava" for Android 16; synced at vendor/gapps by the manifest, agent 1/10). Its README: "Include
# $GAPPS_PATH/$ARCH/$ARCH-vendor.mk". arm64-vendor.mk adds Phonesky (Play Store), the GMS system APEX
# (com.google.android.gmssystem.*), Google's SetupWizard (overrides Provision), SpeechServicesByGoogle, Velvet,
# talkback, FamilyLinkParentalControls and inherits common/common-vendor.mk (GoogleServicesFramework, sync adapters,
# GoogleRestore, Wellbeing, the Gms*Overlay RROs). HypnosStripGapps drops the Google app and Android Auto.
# Google's SetupWizard stays installed but finds the device already set up (HypnosProvisionOverlay) and
# ro.setupwizard.mode=DISABLED (hypnos.mk), so the Google account is added from Play Store or Settings.

ifeq ($(_hypnos_edition),full)
ifeq ($(wildcard vendor/gapps/arm64/arm64-vendor.mk),)
$(error HYPNOS_EDITION=full needs MindTheGapps at vendor/gapps (branch cinnamonbun); see docs/gaming-lineage/strip.md)
endif
$(call inherit-product, vendor/gapps/arm64/arm64-vendor.mk)
PRODUCT_PACKAGES += \
    HypnosStripGapps
endif

