# fixture: the product's inherit chain into LineageOS's config, so that the props check reads vendor/lineage
$(call inherit-product, vendor/lineage/config/common_mini_tablet_wifionly.mk)
$(call inherit-product, vendor/hypnos/android/product/gaming/a.mk)
$(call inherit-product, vendor/hypnos/android/product/gaming/c.mk)
