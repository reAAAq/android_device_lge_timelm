# SPDX-License-Identifier: Apache-2.0
PRODUCT_PACKAGES += timelm_nodes

# CM7 draws a green FreezeSurface when software SurfaceFlinger cannot
# capture the rotation screenshot. Keep sensor rotation and use display freeze.
PRODUCT_PROPERTY_OVERRIDES += persist.sys.rotationanimation=false

PRODUCT_COPY_FILES += \
    device/lge/timelm/rootdir/init.rc:root/init.rc \
    device/lge/timelm/rootdir/init.timelm.rc:root/init.timelm.rc \
    device/lge/timelm/rootdir/ueventd.timelm.rc:root/ueventd.timelm.rc

# Match the Gingerbread runtime configuration used for the RAM trials.
PRODUCT_PROPERTY_OVERRIDES += \
    ro.sf.lcd_density=320 \
    dalvik.vm.heapsize=48m \
    dalvik.vm.dexopt-flags=m=y \
    ro.radio.noril=true \
    system_init.startsurfaceflinger=0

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

PRODUCT_PACKAGES += libaudio libaudiopolicy

PRODUCT_PACKAGES += timelm-pm

# Advertise only capabilities exercised through the Gingerbread API.
TIMELM_FEATURES := touchscreen sensor.accelerometer sensor.compass \
    sensor.gyroscope sensor.light sensor.proximity
PRODUCT_COPY_FILES += $(foreach feature,$(TIMELM_FEATURES),\
    frameworks/base/data/etc/android.hardware.$(feature).xml:system/etc/permissions/android.hardware.$(feature).xml)

PRODUCT_COPY_FILES += \
    device/lge/timelm/configs/permissions/android.hardware.microphone.xml:system/etc/permissions/android.hardware.microphone.xml

PRODUCT_PACKAGES += gralloc.timelm
PRODUCT_PACKAGES += timelm-touch
PRODUCT_COPY_FILES += \
    device/lge/timelm/configs/keylayout/Timelm_CM7_touchscreen.kl:system/usr/keylayout/Timelm_CM7_touchscreen.kl

# Host-generated clients and the private AArch64 runtime stay outside git.
TIMELM_GPU := device/lge/timelm/gpu/.out/apps
ifneq ($(wildcard $(TIMELM_GPU)/SHA256SUMS),)
PRODUCT_PROPERTY_OVERRIDES += ro.opengles.version=131072
PRODUCT_COPY_FILES += \
    device/lge/timelm/gpu/window/egl.cfg:system/lib/egl/egl.cfg \
    device/lge/timelm/gpu/bridge/start-apps:system/bin/timelm-gpu \
    $(TIMELM_GPU)/libGLES_timelm.so:system/lib/egl/libGLES_timelm.so \
    $(TIMELM_GPU)/timelm-ld64:system/bin/timelm-ld64 \
    $(foreach f,$(wildcard $(TIMELM_GPU)/runtime/*),$(f):system/lib64/timelm/$(notdir $(f)))
endif
