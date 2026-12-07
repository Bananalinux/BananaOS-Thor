#
# The Thor button menu (ThorMenu, android/thormenu; docs/gaming-lineage/thormenu.md).
#
# Included by: the product's gaming fragments (this file changes nothing else). It needs android/thormenu in a Soong
# namespace or the tree (the local manifest's android/ checkout) and hypnos-hwd (android/system/hwd) in the product
# for the hardware controls.
#

# ThorMenu: the app; its "required" brings privapp-permissions-org.hypnos.thormenu.xml, ThorMenuLineageOverlay
# (the key handler in system_server) and ThorMenuFrameworkOverlay (DND access for per-game profiles)
PRODUCT_PACKAGES += \
    ThorMenu

# One owner for the Thor key was the plan: ThorMenu. HypnosLauncher (android/launcher) also listens to hypnos-hwd's
# "EVENT home" lines, and hypnos.mk now installs it as the default HOME (HYPNOS_LAUNCHER=hypnos) next to ThorMenu:
# which of the two acts on a press is not settled here (unverified on device). Nothing is removed by this file.
