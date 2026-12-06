#
# Cocoon as the ROM's launcher: an OWNER-SUPPLIED OPTION (android/cocoon, docs/gaming-lineage/cocoon.md).
# Included by the product (wired by the integration lead). Does anything only with BANANA_LAUNCHER=cocoon, a plain
# make variable (or environment variable) set in lineage_banana_thor.mk before its inherits, or on the command line.
# The default (BANANA_LAUNCHER unset or "banana") is BananaOS's own launcher: then this file adds nothing, and a
# missing Cocoon APK is not an error. It reads no variable set by another fragment except that switch.
#
# Why an option and not the default: Cocoon has no licence, so it cannot be in a public release. The APK is not in
# git: vendor/banana/android/cocoon/fetch.sh puts it at vendor/banana/android/cocoon/prebuilt/Cocoon.apk on the
# owner's machine, for the owner's own image.
#
# With BANANA_LAUNCHER=cocoon and no APK the build stops here: Cocoon's module removes every other launcher
# (including BananaLauncher), so an image without it would boot to Settings' blank "FallbackHome". To build that
# mode anyway (tree checks), also set BANANA_COCOON_ALLOW_MISSING=true.
#

ifeq ($(BANANA_LAUNCHER),cocoon)

BANANA_COCOON_DIR := vendor/banana/android/cocoon

ifneq ($(wildcard $(BANANA_COCOON_DIR)/prebuilt/Cocoon.apk),)

# Enables the Cocoon module (android/cocoon/Android.bp: enabled only with this, so the tree parses without the APK).
$(call soong_config_set_bool,banana_cocoon,have_apk,true)

# Cocoon overrides Launcher3, Launcher3QuickStep (and Go variants), their overlays and BananaLauncher. Its permission
# xmls and CocoonSetup come in through its "required"; listed here too so the package list says what ships.
#   CocoonFrameworksOverlay   Cocoon is the HOME of the bottom screen as well (config_secondaryHomePackage; priority
#                             950 wins over BananaFrameworksOverlay's org.bananaos.launcher)
#   CocoonSystemUIOverlay     no Recents button in the three-button bar (nothing provides Overview)
#   CocoonLineageSDKOverlay   holding the pad's app-switch key returns to the previous game
PRODUCT_PACKAGES += \
    Cocoon \
    CocoonSetup \
    CocoonFrameworksOverlay \
    CocoonSystemUIOverlay \
    CocoonLineageSDKOverlay

# Compiled ahead of time with the "speed" filter, like LineageOS does for its own launcher
# (vendor/lineage config/common_mobile.mk: PRODUCT_DEXPREOPT_SPEED_APPS += Launcher3QuickStep): the HOME is started
# at every boot and every Home press, and must not wait for the JIT. Applies to the copy in the image; a newer
# Cocoon installed by its own updater is compiled on the device instead.
PRODUCT_DEXPREOPT_SPEED_APPS += \
    Cocoon

else ifeq ($(BANANA_COCOON_ALLOW_MISSING),true)

$(warning BananaOS: BANANA_LAUNCHER=cocoon but no $(BANANA_COCOON_DIR)/prebuilt/Cocoon.apk; building WITHOUT Cocoon (BANANA_COCOON_ALLOW_MISSING=true).)

else

$(error BananaOS: BANANA_LAUNCHER=cocoon and $(BANANA_COCOON_DIR)/prebuilt/Cocoon.apk is missing. Run "sh $(BANANA_COCOON_DIR)/fetch.sh" (the pinned release) or "sh $(BANANA_COCOON_DIR)/fetch.sh --apk FILE" (your own copy) first, or build without BANANA_LAUNCHER=cocoon; see $(BANANA_COCOON_DIR)/README.md)

endif

endif
