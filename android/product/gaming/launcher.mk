#
# HypnOS gaming product fragment: launcher.mk
# HypnOS's own launcher, HypnosLauncher (org.hypnos.launcher), built from source (android/launcher/Android.bp):
# the HOME of the top screen (HomeActivity) and of the bottom one (BottomActivity, SECONDARY_HOME).
# docs/gaming-lineage/launcher.md.
#
# Active only with HYPNOS_LAUNCHER=hypnos, the default (set and checked in lineage_hypnos_thor.mk); with
# HYPNOS_LAUNCHER=cocoon this file adds nothing and cocoon.mk adds Cocoon. Included by android/product/hypnos.mk.
#

ifeq ($(HYPNOS_LAUNCHER),hypnos)

# HypnosLauncher                     the HOME of both screens (its module overrides Launcher3/QuickStep/Trebuchet)
# privapp-permissions-...xml         its privileged permissions, allowed by name (recent tasks, resume from recents, start from the background)
# HypnosLauncherFrameworksOverlay    config_secondaryHomePackage = org.hypnos.launcher, for the bottom screen
PRODUCT_PACKAGES += \
    HypnosLauncher \
    privapp-permissions-org.hypnos.launcher.xml \
    HypnosLauncherFrameworksOverlay

# Compiled ahead of time with "speed", as LineageOS does for its own launcher (vendor/lineage
# config/common_mobile.mk: PRODUCT_DEXPREOPT_SPEED_APPS += Launcher3QuickStep): HOME starts at every boot and every
# Home press. (perf.mk's HYPNOS_PERF_SPEED_APPS follows HYPNOS_LAUNCHER too; the list is de-duplicated by the build.)
PRODUCT_DEXPREOPT_SPEED_APPS += \
    HypnosLauncher

endif
