#
# BananaOS gaming LineageOS for the AYN Thor, on LineageOS 24.0 (Android 17).
#
# This is LineageOS's own product for the Thor (device/ayn/odin2thor/lineage_odin2thor.mk at ebbd45d) with two
# changes:
#   1. LineageOS's "mini" wifi-only tablet configuration instead of the "full" one: the full one
#      (vendor/lineage/config/common_mobile_full.mk) adds Camelot (PDF), Etar (calendar), Profiles, Recorder,
#      Seedvault (backup), Twelve (music), AudioFX and the Google Sans Flex font, none of which this handheld
#      needs. The mini one (common_mobile_mini.mk -> common_mobile.mk) keeps everything LineageOS's framework,
#      Settings and SystemUI need; tablet.mk and wifionly.mk are inherited by both.
#   2. BananaOS's gaming layer on top (banana.mk): Cocoon as the only launcher, the hardware daemon, the emulators,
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

# Inherit from those products. Most specific first. (As lineage_odin2thor.mk.)
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit_only.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/full_base.mk)

# The Thor: device/ayn/odin2thor/device.mk pulls in qcs8550-common, hardware/ayn and vendor/ayn/*.
$(call inherit-product, device/ayn/odin2thor/device.mk)

# LineageOS's common configuration: mini, tablet, wifi-only (lineage_odin2thor.mk uses
# common_full_tablet_wifionly.mk).
$(call inherit-product, vendor/lineage/config/common_mini_tablet_wifionly.mk)

# BananaOS.
$(call inherit-product, vendor/banana/android/product/banana.mk)

PRODUCT_NAME := lineage_banana_thor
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
