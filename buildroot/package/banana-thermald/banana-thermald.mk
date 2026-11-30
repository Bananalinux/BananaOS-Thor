################################################################################
#
# banana-thermald
#
################################################################################

BANANA_THERMALD_VERSION = local
BANANA_THERMALD_SITE = $(BR2_EXTERNAL_BANANA_PATH)/../system/banana-thermald
BANANA_THERMALD_SITE_METHOD = local
BANANA_THERMALD_LICENSE = MIT

define BANANA_THERMALD_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -B -C $(@D) CC="$(TARGET_CC)" CFLAGS="$(TARGET_CFLAGS)" LDFLAGS="$(TARGET_LDFLAGS)" banana-thermald
endef

define BANANA_THERMALD_INSTALL_TARGET_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) DESTDIR=$(TARGET_DIR) install
endef

$(eval $(generic-package))
