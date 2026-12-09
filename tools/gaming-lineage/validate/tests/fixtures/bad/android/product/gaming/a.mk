# fixture: LineageOS's vendor/lineage/config/common.mk sets dalvik.vm.systemuicompilerfilter=speed on product
PRODUCT_PRODUCT_PROPERTIES += \
    dalvik.vm.systemuicompilerfilter=everything \
    persist.fixture.both=1

PRODUCT_DEXPREOPT_SPEED_APPS += SystemUI

PRODUCT_PACKAGES += \
    HypnosNotAModule

ifeq ($(FIXTURE),true)
PRODUCT_PRODUCT_PROPERTIES += persist.fixture.branch=1
else
PRODUCT_PRODUCT_PROPERTIES += persist.fixture.branch=2
endif

ifeq ($(FIXTURE_UNCLOSED),true)
PRODUCT_PRODUCT_PROPERTIES += persist.fixture.unclosed=1
