# SPDX-License-Identifier: Apache-2.0
PRODUCT_PACKAGES += timelm_nodes

PRODUCT_COPY_FILES += \
    device/lge/timelm/rootdir/init.timelm.rc:root/init.timelm.rc \
    device/lge/timelm/rootdir/ueventd.timelm.rc:root/ueventd.timelm.rc

# Use the CM9 phone profile. At 480 dpi, widget previews exceed the old
# 48 MiB cap even before the launcher has finished loading every page.
$(call inherit-product, frameworks/base/build/phone-xhdpi-1024-dalvik-heap.mk)
PRODUCT_PACKAGE_OVERLAYS += device/lge/timelm/overlay
PRODUCT_PACKAGE_OVERLAYS += vendor/timelm-miui/overlay
include vendor/timelm-miui/display-profile.mk
PRODUCT_PROPERTY_OVERRIDES += \
    ro.radio.noril=true

PRODUCT_COPY_FILES += \
    device/lge/timelm/configs/keylayout/qpnp_pon.kl:system/usr/keylayout/qpnp_pon.kl \
    device/lge/timelm/configs/keylayout/gpio-keys.kl:system/usr/keylayout/gpio-keys.kl

PRODUCT_PACKAGES += lights.timelm

PRODUCT_PACKAGES += timelm-adbd

PRODUCT_PROPERTY_OVERRIDES += wifi.interface=wlan0
PRODUCT_PACKAGES += dhcpcd
PRODUCT_COPY_FILES += \
    device/lge/timelm/hardware/wifi/load:system/bin/timelm-wifi \
    device/lge/timelm/configs/wifi/wpa_supplicant.conf:system/etc/wifi/wpa_supplicant.conf \
    frameworks/base/data/etc/android.hardware.wifi.xml:system/etc/permissions/android.hardware.wifi.xml

PRODUCT_PACKAGES += timelm-wifi-watch

PRODUCT_PACKAGES += sensors.timelm

PRODUCT_PACKAGES += dbus-daemon bluetoothd hciattach hciconfig
PRODUCT_COPY_FILES += device/lge/timelm/configs/permissions/android.hardware.bluetooth.xml:system/etc/permissions/android.hardware.bluetooth.xml

PRODUCT_PACKAGES += audio.primary.timelm audio_policy.default audio.a2dp.default

# Advertise only capabilities exercised through the Android API.
TIMELM_FEATURES := touchscreen sensor.accelerometer sensor.compass \
    sensor.gyroscope sensor.light sensor.proximity
PRODUCT_COPY_FILES += $(foreach feature,$(TIMELM_FEATURES),\
    frameworks/base/data/etc/android.hardware.$(feature).xml:system/etc/permissions/android.hardware.$(feature).xml)

PRODUCT_COPY_FILES += \
    device/lge/timelm/configs/permissions/android.hardware.microphone.xml:system/etc/permissions/android.hardware.microphone.xml

PRODUCT_PACKAGES += gralloc.timelm hwcomposer.timelm
PRODUCT_COPY_FILES += device/lge/timelm/configs/idc/touch_dev.idc:system/usr/idc/touch_dev.idc
PRODUCT_PACKAGES += timelm-sdcard
PRODUCT_COPY_FILES += device/lge/timelm/configs/storage/vold.fstab:system/etc/vold.fstab

PRODUCT_COPY_FILES += \
    device/lge/timelm/rootdir/bin/prepare:root/bin/timelm-prepare \
    device/lge/timelm/rootdir/bin/mount:root/bin/timelm-fs \
    device/lge/timelm/rootdir/bin/check:root/bin/timelm-check \
    device/lge/timelm/rootdir/bin/gpu-ready:root/bin/timelm-gpu-ready \
    device/lge/timelm/rootdir/bin/usb:root/bin/timelm-usb \
    device/lge/timelm/services/mount-system:root/bin/timelm-mount-system \
    device/lge/timelm/services/mount-data:root/bin/timelm-data \
    device/lge/timelm/services/adb-session:system/bin/timelm-adb-session

TIMELM_SERVICES := clock bluetooth audio-dsp audio-modules sensors
PRODUCT_COPY_FILES += $(foreach svc,$(TIMELM_SERVICES),\
    device/lge/timelm/services/$(svc):system/bin/timelm-$(svc))
PRODUCT_COPY_FILES += \
    device/lge/timelm/services/pd-mapper:system/bin/timelm-pd \
    device/lge/timelm/services/mount-firmware:system/bin/timelm-firmware \
    device/lge/timelm/configs/audio/audio.load:system/etc/timelm-audio.load

# Host-generated clients and the private AArch64 runtime stay outside git.
TIMELM_GPU := device/lge/timelm/gpu/.out/apps
ifneq ($(wildcard $(TIMELM_GPU)/SHA256SUMS),)
PRODUCT_PROPERTY_OVERRIDES += debug.timelm.hwui=apps debug.timelm.sf=gpu
PRODUCT_PROPERTY_OVERRIDES += ro.opengles.version=131072
PRODUCT_COPY_FILES += \
    device/lge/timelm/gpu/window/egl.cfg:system/lib/egl/egl.cfg \
    device/lge/timelm/gpu/bridge/start-apps:system/bin/timelm-gpu \
    $(TIMELM_GPU)/libGLES_timelm.so:system/lib/egl/libGLES_timelm.so \
    $(TIMELM_GPU)/timelm-ld64:system/bin/timelm-ld64 \
    $(foreach f,$(wildcard $(TIMELM_GPU)/runtime/*),$(f):system/lib64/timelm/$(notdir $(f)))
endif
