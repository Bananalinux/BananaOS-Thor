#
# BananaOS gaming LineageOS for the AYN Thor: the minimized base and the edition switch.
#
# Included by: android/product/banana.mk, as
#     $(call inherit-product, vendor/banana/android/product/gaming/strip.mk)
# (wired by the integration agent / lead). Once it is, the "PRODUCT_PACKAGES += BananaStrip" and the
# BANANA_STRIP_AGGRESSIVE block's BananaStripAggressive line in banana.mk are redundant (duplicates are harmless;
# BananaFrameworksOverlayAggressive stays in banana.mk). banana.mk's TARGET_EXCLUDES_AUDIOFX line has no effect
# for the ordering reason given below.
#
# The modules named here are defined in android/product/strip/Android.mk (removals, one reason per entry) and
# android/product/strip/provision/Android.bp. The package-by-package inventory and RAM table:
# docs/gaming-lineage/strip.md.
#
# Switches (environment variables, set before "breakfast"/"lunch"; all optional):
#   BANANA_EDITION=lite|full      lite (default): no Google, the RAM minimum; this is the edition idle/in-game RAM
#                                 is measured on. full: adds Google Play and Play Services (MindTheGapps), for
#                                 parity with the stock Thor, which ships with Google Play.
#   BANANA_STRIP_AGGRESSIVE=true  also remove the telephony stack, print spooler, cameraserver, ... (riskier).
#   BANANA_STRIP_EXTRAS=true      also remove calculator, clock, gallery, image editor (storage only, no RAM).
#   BANANA_STRIP_VENDOR=true      after boot, stop QTI vendor daemons that are idle weight on the Thor (only the
#                                 ones found safe: docs/gaming-lineage/vendor-services.md). Off by default.
#   BANANA_OTA_URI=https://...    keep LineageOS's Updater and point it at BananaOS's OTA feed
#                                 ({device}, {type}, {incr} are substituted by Updater). Unset: Updater removed.
#   For the full edition also set WITH_GMS=true in the environment: LineageOS's BoardConfigReservedSize.mk then
#   stops reserving ~1.9 GB of empty space in /product for a GApps zip that is already built in.
#

# Not cleared at the end: PRODUCT_PRODUCT_PROPERTIES below may be a recursively expanded variable that still
# refers to it.
_banana_edition := $(strip $(if $(BANANA_EDITION),$(BANANA_EDITION),lite))
ifeq ($(filter lite full,$(_banana_edition)),)
$(error BANANA_EDITION must be lite or full, not "$(_banana_edition)")
endif

PRODUCT_PRODUCT_PROPERTIES += \
    ro.banana.edition=$(_banana_edition)

# --- Always ----------------------------------------------------------------------------------------------------------

# The stock launcher, setup wizard, wallpaper pickers, screensavers, phone/SIM leftovers, printing discovery, the
# persistent SecureElement service, camera features (strip/Android.mk, BananaStrip).
PRODUCT_PACKAGES += \
    BananaStrip

# With LineageSetupWizard (and therefore Provision) gone, this marks the device set up on first boot
# (strip/provision/Android.bp). Without it HOME and the notification shade would stay in "setup" mode.
PRODUCT_PACKAGES += \
    BananaProvisionOverlay

# AudioFX is only added by LineageOS's "full" config (vendor/lineage config/common_mobile_full.mk); the product uses
# the "mini" one, so it is absent. TARGET_EXCLUDES_AUDIOFX is NOT set here: inherit-product defers including the
# inherited file (build/make/core/product.mk), so a plain variable set in this fragment is evaluated after
# common_mobile_full.mk would have read it. A switch back to "full" must set it in lineage_banana_thor.mk itself.
# AudioFX is listed in BananaStrip's overrides instead, which works whatever the order.

# OTA updater: kept only when there is a BananaOS feed to point it at.
ifneq ($(strip $(BANANA_OTA_URI)),)
ifeq ($(filter https://%,$(BANANA_OTA_URI)),)
$(error BANANA_OTA_URI must start with https:// (Updater refuses anything else))
endif
PRODUCT_SYSTEM_EXT_PROPERTIES += \
    lineage.updater.uri=$(BANANA_OTA_URI)
else
PRODUCT_PACKAGES += \
    BananaStripUpdater
endif

ifeq ($(BANANA_STRIP_EXTRAS),true)
PRODUCT_PACKAGES += \
    BananaStripExtras
endif

ifeq ($(BANANA_STRIP_AGGRESSIVE),true)
PRODUCT_PACKAGES += \
    BananaStripAggressive
endif

# Vendor daemons (strip/vendor/init.banana.strip-vendor.rc, installed to /product/etc/init).
ifeq ($(BANANA_STRIP_VENDOR),true)
PRODUCT_PACKAGES += \
    init.banana.strip-vendor.rc
endif

# --- Lite edition ----------------------------------------------------------------------------------------------------

ifeq ($(_banana_edition),lite)
ifeq ($(BANANA_STRIP_AGGRESSIVE),true)
PRODUCT_PACKAGES += \
    BananaStripAggressiveLite
endif
endif

# --- Full edition ----------------------------------------------------------------------------------------------------
# MindTheGapps (github.com/MindTheGapps/vendor_gapps, branch "cinnamonbun", the Android 17 branch next to
# "baklava" for Android 16; synced at vendor/gapps by the manifest, agent 1/10). Its README: "Include
# $GAPPS_PATH/$ARCH/$ARCH-vendor.mk". arm64-vendor.mk adds Phonesky (Play Store), the GMS system APEX
# (com.google.android.gmssystem.*), Google's SetupWizard (overrides Provision), SpeechServicesByGoogle, Velvet,
# talkback, FamilyLinkParentalControls and inherits common/common-vendor.mk (GoogleServicesFramework, sync adapters,
# GoogleRestore, Wellbeing, the Gms*Overlay RROs). BananaStripGapps drops the Google app and Android Auto.
# Google's SetupWizard stays installed but finds the device already set up (BananaProvisionOverlay) and
# ro.setupwizard.mode=DISABLED (banana.mk), so the Google account is added from Play Store or Settings.

ifeq ($(_banana_edition),full)
ifeq ($(wildcard vendor/gapps/arm64/arm64-vendor.mk),)
$(error BANANA_EDITION=full needs MindTheGapps at vendor/gapps (branch cinnamonbun); see docs/gaming-lineage/strip.md)
endif
$(call inherit-product, vendor/gapps/arm64/arm64-vendor.mk)
PRODUCT_PACKAGES += \
    BananaStripGapps
endif

