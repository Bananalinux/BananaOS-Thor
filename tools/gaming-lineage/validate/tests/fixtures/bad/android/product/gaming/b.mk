# fixture: disagrees with a.mk
PRODUCT_PRODUCT_PROPERTIES += persist.fixture.both=2
$(call inherit-product, vendor/hypnos/android/product/gaming/missing.mk)
