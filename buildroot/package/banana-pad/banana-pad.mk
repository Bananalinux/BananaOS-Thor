################################################################################
#
# banana-pad
#
################################################################################

BANANA_PAD_VERSION = local
BANANA_PAD_SITE = $(BR2_EXTERNAL_BANANA_PATH)/../system/pad
BANANA_PAD_SITE_METHOD = local
BANANA_PAD_LICENSE = MIT
# (the repository's licence, beside the sources: a local site is copied as its folder alone)
BANANA_PAD_LICENSE_FILES = LICENSE

define BANANA_PAD_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -B -C $(@D) CC="$(TARGET_CC)" CFLAGS="$(TARGET_CFLAGS)" LDFLAGS="$(TARGET_LDFLAGS)"
endef

define BANANA_PAD_INSTALL_TARGET_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) DESTDIR=$(TARGET_DIR) install
endef

$(eval $(generic-package))
