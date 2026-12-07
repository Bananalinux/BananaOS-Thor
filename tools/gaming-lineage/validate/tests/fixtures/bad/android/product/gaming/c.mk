# fixture: a copy from a file that is not there, a bad property name, and a HypnOS property with no
# property_contexts entry
PRODUCT_COPY_FILES += \
    vendor/hypnos/android/etc/fixture-nowhere.conf:$(TARGET_COPY_OUT_PRODUCT)/etc/fixture-nowhere.conf

PRODUCT_PRODUCT_PROPERTIES += \
    fixture^bad=1 \
    persist.hypnos.fixture_no_context=1
