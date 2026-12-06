#
# BananaOS on LineageOS: the products this directory defines.
#
# The build finds this file anywhere in the tree (soong_ui's finder lists every AndroidProducts.mk into
# out/.module_paths/AndroidProducts.mk.list, read by build/make/core/product_config.mk); it is checked out at
# vendor/banana/android/product by android/manifest/banana.xml. The product's name has to start with "lineage_": LineageOS's envsetup only sets
# LINEAGE_BUILD (and with it BoardConfigLineage.mk, LineageOS's sepolicy and its packaging) for such names.
#
#   source build/envsetup.sh
#   breakfast banana_thor          # = lunch lineage_banana_thor-cp2a-userdebug on lineage-24.0
#                                  #   (the release name is vendor/lineage/vars/aosp_target_release)
#   BANANA_EDITION=full breakfast banana_thor    # the edition with Google apps (default: lite)
#   m bacon                        # or: mka bacon
#
# Naming: LINEAGE_BUILD becomes "banana_thor", so the zip is lineage-24.0-<date>-UNOFFICIAL-banana_thor.zip.
# "breakfast" also runs vendor/lineage/build/tools/roomservice.py in dependencies-only mode for "banana_thor": it
# looks for a local-manifest project named android_device_*_banana_thor, finds none and only prints a notice;
# the Thor's dependencies come from banana.xml instead. Never run "breakfast odin2thor" in the same tree expecting
# BananaOS: that builds LineageOS's stock product.
#

PRODUCT_MAKEFILES := \
    $(LOCAL_DIR)/lineage_banana_thor.mk
