#
# Cocoon as the ROM's launcher: an OWNER-SUPPLIED OPTION (android/cocoon, docs/gaming-lineage/cocoon.md).
# Included by android/product/hypnos.mk (after launcher.mk). Does anything only with HYPNOS_LAUNCHER=cocoon
# (lineage_hypnos_thor.mk: HYPNOS_LAUNCHER ?= hypnos; set it in the environment or on the command line).
# The default (HYPNOS_LAUNCHER unset or "hypnos") is HypnOS's own launcher: then this file adds nothing, and a
# missing Cocoon APK is not an error. It reads no variable set by another fragment except that switch.
#
# Why an option and not the default: Cocoon has no licence, so it cannot be in a public release. The APK is not in
# git: vendor/hypnos/android/cocoon/fetch.sh puts it at vendor/hypnos/android/cocoon/prebuilt/Cocoon.apk on the
# owner's machine, for the owner's own image.
#
# With HYPNOS_LAUNCHER=cocoon and no APK the build stops here: Cocoon's module removes every other launcher
# (including HypnosLauncher), so an image without it would boot to Settings' blank "FallbackHome". To build that
# mode anyway (tree checks), also set HYPNOS_COCOON_ALLOW_MISSING=true.
#

ifeq ($(HYPNOS_LAUNCHER),cocoon)

HYPNOS_COCOON_DIR := vendor/hypnos/android/cocoon

ifneq ($(wildcard $(HYPNOS_COCOON_DIR)/prebuilt/Cocoon.apk),)

# Enables the Cocoon module (android/cocoon/Android.bp: enabled only with this, so the tree parses without the APK).
$(call soong_config_set_bool,hypnos_cocoon,have_apk,true)

# The other launchers are removed by HypnosStrip (strip.mk) and launcher.mk is off in this mode. Cocoon's permission
# xmls and CocoonSetup come in through its "required"; listed here too so the package list says what ships.
#   CocoonFrameworksOverlay   Cocoon is the HOME of the bottom screen as well (config_secondaryHomePackage; priority
#                             950 wins over HypnosFrameworksOverlay's org.hypnos.launcher)
# The Recents button and the app-switch key are handled for both launchers by navkeys.mk.
PRODUCT_PACKAGES += \
    Cocoon \
    CocoonSetup \
    CocoonFrameworksOverlay

# Compiled ahead of time with the "speed" filter, like LineageOS does for its own launcher
# (vendor/lineage config/common_mobile.mk: PRODUCT_DEXPREOPT_SPEED_APPS += Launcher3QuickStep): the HOME is started
# at every boot and every Home press, and must not wait for the JIT. Applies to the copy in the image; a newer
# Cocoon installed by its own updater is compiled on the device instead.
PRODUCT_DEXPREOPT_SPEED_APPS += \
    Cocoon

else ifeq ($(HYPNOS_COCOON_ALLOW_MISSING),true)

$(warning HypnOS: HYPNOS_LAUNCHER=cocoon but no $(HYPNOS_COCOON_DIR)/prebuilt/Cocoon.apk; building WITHOUT Cocoon (HYPNOS_COCOON_ALLOW_MISSING=true).)

else

$(error HypnOS: HYPNOS_LAUNCHER=cocoon and $(HYPNOS_COCOON_DIR)/prebuilt/Cocoon.apk is missing. Run "sh $(HYPNOS_COCOON_DIR)/fetch.sh" (the pinned release) or "sh $(HYPNOS_COCOON_DIR)/fetch.sh --apk FILE" (your own copy) first, or build without HYPNOS_LAUNCHER=cocoon; see $(HYPNOS_COCOON_DIR)/README.md)

endif

endif
