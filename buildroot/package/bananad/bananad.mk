################################################################################
#
# bananad
#
################################################################################

BANANAD_VERSION = local
BANANAD_SITE = $(BR2_EXTERNAL_BANANA_PATH)/../system/bananad
BANANAD_SITE_METHOD = local
BANANAD_LICENSE = MIT
# (the repository's licence, copied into the build's copy)
BANANAD_LICENSE_FILES = LICENSE
define BANANAD_COPY_LICENSE
	cp $(BR2_EXTERNAL_BANANA_PATH)/../LICENSE $(@D)/LICENSE
endef
BANANAD_POST_RSYNC_HOOKS += BANANAD_COPY_LICENSE

define BANANAD_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -B -C $(@D) CC="$(TARGET_CC)" CFLAGS="$(TARGET_CFLAGS)" LDFLAGS="$(TARGET_LDFLAGS)"
endef

define BANANAD_INSTALL_TARGET_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) DESTDIR=$(TARGET_DIR) install
endef

$(eval $(generic-package))
