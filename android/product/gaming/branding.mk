#
# BananaOS gaming fragment: the HypnOS brand in the ROM. docs/gaming-lineage/NAMING.md; android/branding holds the
# module, branding/hypnos the logo's sources.
#
# Included by: android/product/banana.mk, with the other gaming fragments. Reads no variable from another fragment
# and has no switch. (The boot animation carries the logo too; it belongs to gaming/home-boot.mk.)
#
# --- Default wallpaper, and through it the default colours -----------------------------------------------------------
# The system palette (android.R.color.system_*, which the launcher and the Thor menu draw with) is derived by
# SystemUI's ThemeOverlayController from the wallpaper's colours. With LineageOS's default wallpaper that palette is
# LineageOS's; with this one it is the HypnOS violet from the first boot, until the user picks another wallpaper.
#
# WallpaperManager.openRawDefaultWallpaper (frameworks/base core/java/android/app/WallpaperManager.java) opens the
# file ro.config.wallpaper names, if it exists, before it falls back to the framework's default_wallpaper drawable.
# A property is used and not a resource overlay because vendor/lineage/overlay/common already replaces that drawable
# in eight configurations (drawable-nodpi, -xxhdpi, -sw600dp-nodpi, ...): an overlay would have to repeat the
# picture in each of them to win, where the property needs one file.
#
# Not with BANANA_STRIP_AGGRESSIVE=true: that edition turns the wallpaper service off
# (BananaFrameworksOverlayAggressive), so there are no wallpaper colours and the palette is SystemUI's built-in one.
PRODUCT_PACKAGES += \
    hypnos-wallpaper.png

PRODUCT_PRODUCT_PROPERTIES += \
    ro.config.wallpaper=/product/media/hypnos-wallpaper.png
