################################################################################
#
# banana-netd: Wi-Fi (wpa_supplicant + udhcpc) for usr/libexec/banana/wifi
#
################################################################################

BANANA_NETD_VERSION = local
BANANA_NETD_SITE = $(BR2_EXTERNAL_BANANA_PATH)/../system/banana-netd
BANANA_NETD_SITE_METHOD = local
BANANA_NETD_LICENSE = MIT

define BANANA_NETD_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -B -C $(@D) CC="$(TARGET_CC)" CFLAGS="$(TARGET_CFLAGS)" LDFLAGS="$(TARGET_LDFLAGS)" banana-netd
endef

define BANANA_NETD_INSTALL_TARGET_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) DESTDIR=$(TARGET_DIR) install
endef

$(eval $(generic-package))
