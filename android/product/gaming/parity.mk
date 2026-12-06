#
# HypnOS: what the stock AYN Thor ROM has that LineageOS 24.0 for odin2thor lacks, as far as a product makefile
# can add it. docs/gaming-lineage/parity.md is the checklist (each row: stock, ours, how to test).
#
# Included by android/product/hypnos.mk, in this fixed order:
#   launcher.mk, cocoon.mk, navkeys.mk, strip.mk, home-boot.mk, thormenu.mk, parity.mk, perf.mk, gamemode.mk, bench.mk
# hypnos.mk is inherited after device/ayn/odin2thor/device.mk (lineage_hypnos_thor.mk), so a PRODUCT_COPY_FILES here can never replace a file the device tree installs to
# the same path: build/make core/Makefile keeps the first copy of each destination (product_copy_files_ignored).
# The device-state files therefore go to /system_ext and are copied to the /data paths the framework reads first.
#

HYPNOS_PARITY_DIR := vendor/hypnos/android/product/gaming/thor-parity

# Dock mode: a DOCKED device state (3) and its layout, and the init script that puts them where system_server
# reads them (/data/system/devicestate/, /data/system/displayconfig/). parity.md, "Dock".
PRODUCT_COPY_FILES += \
    $(HYPNOS_PARITY_DIR)/device_state_configuration.xml:$(TARGET_COPY_OUT_SYSTEM_EXT)/etc/hypnos/device_state_configuration.xml \
    $(HYPNOS_PARITY_DIR)/display_layout_configuration.xml:$(TARGET_COPY_OUT_SYSTEM_EXT)/etc/hypnos/display_layout_configuration.xml \
    $(HYPNOS_PARITY_DIR)/hypnos-parity.rc:$(TARGET_COPY_OUT_SYSTEM_EXT)/etc/init/hypnos-parity.rc

# 6 GHz Wi-Fi (Wi-Fi 7's 6 GHz band). The WCN7850 ("kiwi") firmware needs its board file amss20.bin; TheMuppets'
# proprietary-files for lineage-24.0 (vendor/ayn/qcs8550-common and vendor/ayn/odin2thor, read at HEAD) don't carry
# it, and without it the driver falls back to a board file without 6 GHz. The owner extracts it from a stock Thor ROM
# (vendor/firmware/kiwi/amss20.bin, sha256 a4ea7e02c6d5273183776323aec917665cf10205f41bb94aa15e5713341da4ff) and
# puts it at the path below; with no file there the build goes on without it. Not redistributed here: it is AYN's.
HYPNOS_KIWI_AMSS20 := vendor/hypnos-private/firmware/kiwi/amss20.bin
ifneq ($(wildcard $(HYPNOS_KIWI_AMSS20)),)
PRODUCT_COPY_FILES += \
    $(HYPNOS_KIWI_AMSS20):$(TARGET_COPY_OUT_VENDOR)/firmware/kiwi/amss20.bin
endif
# (The device tree may already install a kiwi/amss20.bin: then this copy is the ignored one, see above, and
# product_copy_files_ignored.txt in the build output says so.)

# Stick-light screen sync and the rest of the stock features are hypnos-hwd's (android/system/hwd, PROTOCOL.md):
# nothing to add here.
