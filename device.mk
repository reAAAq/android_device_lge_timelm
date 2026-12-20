# SPDX-License-Identifier: Apache-2.0
PRODUCT_PACKAGES += timelm_nodes

PRODUCT_COPY_FILES += \
    device/lge/timelm/root/init.timelm.rc:root/init.timelm.rc \
    device/lge/timelm/root/ueventd.timelm.rc:root/ueventd.timelm.rc

PRODUCT_PACKAGE_OVERLAYS += device/lge/timelm/overlay
PRODUCT_PROPERTY_OVERRIDES += \
    ro.sf.lcd_density=320 \
    dalvik.vm.heapsize=48m \
    ro.radio.noril=true

PRODUCT_COPY_FILES += \
    device/lge/timelm/keylayout/qpnp_pon.kl:system/usr/keylayout/qpnp_pon.kl \
    device/lge/timelm/keylayout/gpio-keys.kl:system/usr/keylayout/gpio-keys.kl

PRODUCT_PACKAGES += lights.timelm

PRODUCT_PACKAGES += timelm-adbd

PRODUCT_PROPERTY_OVERRIDES += wifi.interface=wlan0
PRODUCT_PACKAGES += dhcpcd
PRODUCT_COPY_FILES += \
    device/lge/timelm/wifi/load:system/bin/timelm-wifi \
    device/lge/timelm/wifi/wpa_supplicant.conf:system/etc/wifi/wpa_supplicant.conf \
    frameworks/base/data/etc/android.hardware.wifi.xml:system/etc/permissions/android.hardware.wifi.xml

PRODUCT_PACKAGES += timelm-wifi-watch

PRODUCT_PACKAGES += sensors.timelm

PRODUCT_PACKAGES += dbus-daemon bluetoothd hciattach hciconfig

PRODUCT_PACKAGES += audio.primary.timelm audio_policy.default audio.a2dp.default

# Advertise only capabilities exercised through the Android API.
TIMELM_FEATURES := touchscreen sensor.accelerometer sensor.compass \
    sensor.gyroscope sensor.light sensor.proximity
PRODUCT_COPY_FILES += $(foreach feature,$(TIMELM_FEATURES),\
    frameworks/base/data/etc/android.hardware.$(feature).xml:system/etc/permissions/android.hardware.$(feature).xml)

PRODUCT_COPY_FILES += \
    device/lge/timelm/permissions/android.hardware.microphone.xml:system/etc/permissions/android.hardware.microphone.xml

PRODUCT_PACKAGES += gralloc.timelm
PRODUCT_COPY_FILES += device/lge/timelm/idc/touch_dev.idc:system/usr/idc/touch_dev.idc
PRODUCT_COPY_FILES += \
    device/lge/timelm/bringup/vold.fstab:system/etc/vold.fstab \
    device/lge/timelm/bringup/public-volume:system/bin/timelm-public
