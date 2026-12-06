#
# The Thor button menu (ThorMenu, android/thormenu; docs/gaming-lineage/thormenu.md).
#
# Included by: the product's gaming fragments, wired in by the integration agent / lead (this file is agent 4's and
# changes nothing else). It needs android/thormenu in a Soong namespace or the tree (the local manifest's
# android/ checkout) and hypnos-hwd (android/system/hwd) in the product for the hardware controls.
#

# ThorMenu: the app; its "required" brings privapp-permissions-org.hypnos.thormenu.xml, ThorMenuLineageOverlay
# (the key handler in system_server) and ThorMenuFrameworkOverlay (DND access for per-game profiles)
PRODUCT_PACKAGES += \
    ThorMenu

# One owner for the Thor key: ThorMenu. HypnosLauncher (android/launcher) also listened to hypnos-hwd's
# "EVENT home" lines; Cocoon replaces it as the launcher (agent 3), so it must not be in the same image.
# (no PRODUCT_PACKAGES removal here: hypnos.mk is not ours to edit; the lead drops HypnosLauncher there)
