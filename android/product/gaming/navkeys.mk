#
# BananaOS gaming LineageOS for the AYN Thor: navigation keys without Android's Overview, in both launcher modes.
#
# Included by: android/product/banana.mk, as
#     $(call inherit-product, vendor/banana/android/product/gaming/navkeys.mk)
# (wired by the integration agent / lead). Reads no variable from another fragment and has no switch: neither
# BananaLauncher (BANANA_LAUNCHER=banana) nor Cocoon (=cocoon) provides the Overview screen that Launcher3QuickStep
# did, so both modes need this. Modules: android/navkeys/Android.bp. Reasons and upstream citations:
# docs/gaming-lineage/cocoon.md, "Recents and app switching".
#
#   BananaNoRecentsSystemUIOverlay     the three-button bar loses its Recents button, which would do nothing
#                                      (an empty slot keeps Back and Home in place)
#   BananaAppSwitchLineageSDKOverlay   holding the pad's app-switch key goes back to the previous app or game
#                                      (Lineage's LAST_APP; the short press is left to the Thor menu's switcher)
#
PRODUCT_PACKAGES += \
    BananaNoRecentsSystemUIOverlay \
    BananaAppSwitchLineageSDKOverlay
