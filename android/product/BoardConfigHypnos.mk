#
# HypnOS on LineageOS: board-level additions (things a product makefile can't set).
#
# Reached through LineageOS's hook: build/make/core/board_config.mk does "-include vendor/extra/BoardConfigExtra.mk"
# right after the device's BoardConfig.mk, and android/manifest/hypnos.xml links that path to this file. It is read
# for every product built in the tree, so it does nothing unless the product is HypnOS's.
#

ifeq ($(TARGET_PRODUCT),lineage_hypnos_thor)

HYPNOS_SEPOLICY := vendor/hypnos/android/system/sepolicy

# hypnos-hwd's SELinux policy (written in android/system/sepolicy). Whichever layout that directory uses is picked
# up: vendor/ for a daemon on /vendor, private/ and public/ for one on /system_ext, or the directory itself as
# vendor policy when it holds .te files directly. When the directory doesn't exist yet nothing is added, and the
# daemon would run in the wrong domain or be denied: check "adb shell dmesg | grep avc" on the first boot.
ifneq ($(wildcard $(HYPNOS_SEPOLICY)/vendor/*.te $(HYPNOS_SEPOLICY)/vendor/file_contexts),)
BOARD_VENDOR_SEPOLICY_DIRS += $(HYPNOS_SEPOLICY)/vendor
endif
ifneq ($(wildcard $(HYPNOS_SEPOLICY)/private/*.te $(HYPNOS_SEPOLICY)/private/file_contexts),)
SYSTEM_EXT_PRIVATE_SEPOLICY_DIRS += $(HYPNOS_SEPOLICY)/private
endif
ifneq ($(wildcard $(HYPNOS_SEPOLICY)/public/*.te),)
SYSTEM_EXT_PUBLIC_SEPOLICY_DIRS += $(HYPNOS_SEPOLICY)/public
endif
ifneq ($(wildcard $(HYPNOS_SEPOLICY)/*.te $(HYPNOS_SEPOLICY)/file_contexts),)
BOARD_VENDOR_SEPOLICY_DIRS += $(HYPNOS_SEPOLICY)
endif

# Home/boot (android/homeboot, set by gaming/home-boot.mk until 2026-12-06): the property context of
# persist.hypnos.navbar, read by init.hypnos-homeboot.rc on /product. PRODUCT_PRIVATE_SEPOLICY_DIRS is a BOARD
# variable on lineage-24.0, despite its name: build/make/core/product.mk doesn't declare it, core/soong_config.mk
# exports it (ProductPrivateSepolicyDirs) and core/product_validation_checks.mk lists it among the board variables.
# Set from a product fragment it only worked by leaking out of product config; here it is where the build reads it.
HYPNOS_HOMEBOOT_SEPOLICY := vendor/hypnos/android/homeboot/sepolicy
ifneq ($(wildcard $(HYPNOS_HOMEBOOT_SEPOLICY)/private/*.te $(HYPNOS_HOMEBOOT_SEPOLICY)/private/property_contexts),)
PRODUCT_PRIVATE_SEPOLICY_DIRS += $(HYPNOS_HOMEBOOT_SEPOLICY)/private
endif

endif
