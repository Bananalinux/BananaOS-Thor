#
# Cocoon as the ROM's only launcher (android/cocoon, docs/gaming-lineage/cocoon.md).
# Included by the product (lineage_banana_thor.mk / banana.mk, wired by the integration lead). Self-contained: it
# reads no variable set by another fragment, so the order the fragments are read in does not matter.
#
# The APK is not redistributable and not in git: vendor/banana/android/cocoon/fetch.sh puts it at
# vendor/banana/android/cocoon/prebuilt/Cocoon.apk. Without it the build stops here, because an image with no
# launcher at all boots to Settings' "FallbackHome" and stays there. To build the rest anyway (tree checks, CI),
# set BANANA_COCOON_ALLOW_MISSING=true: the image then gets no Cocoon, and whatever HOME the rest of the product
# still installs.
#

BANANA_COCOON_DIR := vendor/banana/android/cocoon

ifneq ($(wildcard $(BANANA_COCOON_DIR)/prebuilt/Cocoon.apk),)

# Enables the Cocoon module (android/cocoon/Android.bp: enabled only with this, so the tree parses without the APK).
$(call soong_config_set_bool,banana_cocoon,have_apk,true)

# Cocoon (overrides every stock launcher), its permission xmls and CocoonSetup come in through Cocoon's
# "required"; listed here too so the product's package list says what it ships.
#   CocoonFrameworksOverlay   Cocoon is the HOME of the bottom screen as well (config_secondaryHomePackage)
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

$(warning BananaOS: no $(BANANA_COCOON_DIR)/prebuilt/Cocoon.apk; building WITHOUT Cocoon (BANANA_COCOON_ALLOW_MISSING=true). The image has no Cocoon launcher.)

else

$(error BananaOS: Cocoon is the ROM's launcher and $(BANANA_COCOON_DIR)/prebuilt/Cocoon.apk is missing. Run "sh $(BANANA_COCOON_DIR)/fetch.sh" (the pinned release) or "sh $(BANANA_COCOON_DIR)/fetch.sh --apk FILE" (your own copy) first; see $(BANANA_COCOON_DIR)/README.md)

endif
