#
# BananaOS gaming fragment: boot straight into Cocoon, the Home button, the first run, sleep without a lock screen.
# docs/gaming-lineage/home-boot.md explains every choice; android/homeboot holds the modules.
#
# Included by: the product, after banana.mk, with
#     $(call inherit-product, vendor/banana/android/product/gaming/home-boot.mk)
# (wired by the integration agent / lead; this file does not edit banana.mk or lineage_banana_thor.mk).
#
# Depends on (owned elsewhere, not set here):
#   - Cocoon as the only HOME and the bottom panel's SECONDARY_HOME, config_secondaryHomePackage pointing at it
#     (agent 3: Cocoon's module and role defaults; today android/product/overlay/BananaFrameworks).
#   - Launcher3*, LineageSetupWizard and Updater removed (android/product/strip, BananaStrip). With the wizard gone,
#     AOSP's Provision is installed again (LineageSetupWizard "overrides: Provision" in
#     packages/apps/SetupWizard/app/Android.bp); it is kept on purpose (see below).
#   - No lock screen, half-length animations (android/product/overlay/BananaSettingsProvider).
#
# Switches (set in the environment before "breakfast", like BANANA_STRIP_AGGRESSIVE):
#   BANANA_BOOTANIMATION  short (default) | lineage | none
#   BANANA_NAVBAR         hidden (default) | shown     first-boot value of persist.banana.navbar (top screen)
#

BANANA_HOMEBOOT_DIR := vendor/banana/android/homeboot

# --- First run: none. Provisioned from the first boot -----------------------------------------------------------
# def_device_provisioned / def_user_setup_complete = true (overlay/SettingsProvider): the first activity after boot is
# Cocoon. Language, Wi-Fi, time zone and (full edition) the Google account are reached from Cocoon or the Thor menu
# through Settings' own screens. Provision (AOSP, ~100 KB, HOME priority 1) still runs ONCE on the first boot,
# writes the same two settings and disables itself: kept as a safety net in case an overlay doesn't apply. It never
# runs again (its component is disabled), so it costs one activity start on the very first boot only.
PRODUCT_PACKAGES += \
    BananaHomeBootFrameworksOverlay \
    BananaHomeBootSettingsProviderOverlay \
    BananaHomeBootLineageSDKOverlay \
    BananaHomeBootLineageSettingsOverlay

# --- Boot animation -----------------------------------------------------------------------------------------------
# LineageOS's (vendor/lineage/bootanimation) ends with a "c" part of 210 frames at 60 fps: 3.5 s played to the end
# AFTER the system is ready, during which WindowManager keeps input off and sys.boot_completed waits
# (WindowManagerService.performEnableScreen -> checkBootAnimationCompleteLocked). Ours stops within 100 ms.
BANANA_BOOTANIMATION ?= short
ifeq ($(BANANA_BOOTANIMATION),short)
PRODUCT_PACKAGES += \
    banana-bootanimation.zip
# /product/media/ + this name (frameworks/base cmds/bootanimation/BootAnimation.cpp findBootAnimationFile)
PRODUCT_PRODUCT_PROPERTIES += \
    ro.product.bootanim.file=banana-bootanimation.zip
endif
ifeq ($(BANANA_BOOTANIMATION),none)
# No animation at all: bootanimation exits at once (cmds/bootanimation/BootAnimationUtil.cpp bootAnimationDisabled).
# The panels show the bootloader's splash, then black, until Cocoon draws. Saves the animation's GPU/CPU time
# during boot (small) at the cost of no sign of life for several seconds.
PRODUCT_SYSTEM_PROPERTIES += \
    debug.sf.nobootanimation=1
endif

# --- The top screen's navigation bar (init/init.banana-homeboot.rc) ---------------------------------------------
BANANA_NAVBAR ?= hidden
PRODUCT_PACKAGES += \
    init.banana-homeboot.rc
PRODUCT_PRODUCT_PROPERTIES += \
    persist.banana.navbar=$(BANANA_NAVBAR)
PRODUCT_PRIVATE_SEPOLICY_DIRS += \
    $(BANANA_HOMEBOOT_DIR)/sepolicy/private

# --- Keeping a game alive behind Cocoon -------------------------------------------------------------------------
# Home only moves Cocoon's task to the front (RootWindowContainer.startHomeOnTaskDisplayArea); the game is paused
# and stopped, not finished. These make sure nothing turns that into a kill:
#   - "Don't keep activities" off (Settings.Global.ALWAYS_FINISH_ACTIVITIES; AOSP default 0, not changed).
#   - lmkd: ro.lmk.kill_heaviest_task (banana.mk); the PREVIOUS app adj protects the game just left. Further lmkd
#     tuning belongs to the memory/performance fragments (agents 2 and 6).
# Nothing to set here.
