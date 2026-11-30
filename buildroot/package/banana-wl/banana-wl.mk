################################################################################
#
# banana-wl: the Wayland compositor around one program (usr/libexec/banana/run-wayland)
#
################################################################################

# BananaOS's own (system/banana-wl), built against Buildroot's wlroots (0.19): Xwayland where wlroots has it
# (BR2_PACKAGE_WLROOTS_XWAYLAND, which needs X.org), the DRM and libinput backends, GLES2 (and Vulkan, where Mesa's
# Vulkan driver is in the image) as wlroots is built
BANANA_WL_VERSION = local
BANANA_WL_SITE = $(BR2_EXTERNAL_BANANA_PATH)/../system/banana-wl
BANANA_WL_SITE_METHOD = local
BANANA_WL_LICENSE = MIT
# (the repository's licence, copied into the build's copy)
BANANA_WL_LICENSE_FILES = LICENSE
define BANANA_WL_COPY_LICENSE
	cp $(BR2_EXTERNAL_BANANA_PATH)/../LICENSE $(@D)/LICENSE
endef
BANANA_WL_POST_RSYNC_HOOKS += BANANA_WL_COPY_LICENSE
BANANA_WL_DEPENDENCIES = host-pkgconf host-wayland wlroots wayland wayland-protocols libxkbcommon libinput libdrm pixman

ifeq ($(BR2_PACKAGE_WLROOTS_XWAYLAND),y)
BANANA_WL_DEPENDENCIES += libxcb
endif

$(eval $(meson-package))
