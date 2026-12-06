#
# BananaOS gaming product fragment: launcher.mk
# BananaOS's own launcher, BananaLauncher (org.bananaos.launcher), built from source (android/launcher/Android.bp):
# the HOME of the top screen (HomeActivity) and of the bottom one (BottomActivity, SECONDARY_HOME).
# docs/gaming-lineage/launcher.md.
#
# Active only with BANANA_LAUNCHER=banana, the default (set and checked in lineage_banana_thor.mk); with
# BANANA_LAUNCHER=cocoon this file adds nothing and cocoon.mk adds Cocoon. Included by android/product/banana.mk.
#

ifeq ($(BANANA_LAUNCHER),banana)

# BananaLauncher                     the HOME of both screens (its module overrides Launcher3/QuickStep/Trebuchet)
# privapp-permissions-...xml         its privileged permissions, allowed by name (recent tasks, resume from recents)
# default-permissions-...xml         runtime permissions granted at first boot (Wi-Fi scan's location, Bluetooth)
# BananaLauncherFrameworksOverlay    config_secondaryHomePackage = org.bananaos.launcher, for the bottom screen
PRODUCT_PACKAGES += \
    BananaLauncher \
    privapp-permissions-org.bananaos.launcher.xml \
    default-permissions-org.bananaos.launcher.xml \
    BananaLauncherFrameworksOverlay

# Compiled ahead of time with "speed", as LineageOS does for its own launcher (vendor/lineage
# config/common_mobile.mk: PRODUCT_DEXPREOPT_SPEED_APPS += Launcher3QuickStep): HOME starts at every boot and every
# Home press. (perf.mk's BANANA_PERF_SPEED_APPS follows BANANA_LAUNCHER too; the list is de-duplicated by the build.)
PRODUCT_DEXPREOPT_SPEED_APPS += \
    BananaLauncher

endif
