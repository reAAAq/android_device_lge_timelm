# SPDX-License-Identifier: Apache-2.0
PRODUCT_PACKAGES += timelm_nodes

PRODUCT_COPY_FILES += \
    device/lge/timelm/root/init.rc:root/init.rc \
    device/lge/timelm/root/init.timelm.rc:root/init.timelm.rc \
    device/lge/timelm/root/ueventd.timelm.rc:root/ueventd.timelm.rc

# Match the Gingerbread runtime configuration used for the RAM trials.
PRODUCT_PROPERTY_OVERRIDES += \
    ro.sf.lcd_density=320 \
    dalvik.vm.heapsize=48m \
    dalvik.vm.dexopt-flags=m=y \
    ro.radio.noril=true \
    system_init.startsurfaceflinger=0

PRODUCT_COPY_FILES += \
    device/lge/timelm/keylayout/qpnp_pon.kl:system/usr/keylayout/qpnp_pon.kl \
    device/lge/timelm/keylayout/gpio-keys.kl:system/usr/keylayout/gpio-keys.kl

PRODUCT_PACKAGES += lights.timelm

PRODUCT_PACKAGES += timelm-adbd
