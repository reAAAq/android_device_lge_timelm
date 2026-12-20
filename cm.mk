# SPDX-License-Identifier: Apache-2.0
$(call inherit-product, device/lge/timelm/full_timelm.mk)
TARGET_BOOTANIMATION_NAME := vertical-720x1280

# The retired get-prebuilts endpoints supplied two optional apps and one JNI library.
# Include the common configuration directly so unavailable binaries can be omitted
# on a clean checkout without modifying vendor/cm or shipping placeholder APKs.
include vendor/cm/config/common.mk
ifeq ($(wildcard vendor/cm/proprietary/RomManager.apk),)
PRODUCT_COPY_FILES := $(filter-out vendor/cm/proprietary/RomManager.apk:%,$(PRODUCT_COPY_FILES))
endif
ifneq ($(words $(wildcard vendor/cm/proprietary/Term.apk vendor/cm/proprietary/lib/armeabi/libjackpal-androidterm4.so)),2)
PRODUCT_COPY_FILES := $(filter-out vendor/cm/proprietary/Term.apk:% vendor/cm/proprietary/lib/armeabi/libjackpal-androidterm4.so:%,$(PRODUCT_COPY_FILES))
endif

include frameworks/base/data/sounds/NewAudio.mk
include frameworks/base/data/sounds/AudioPackageNewWave.mk
include vendor/cm/config/cm_audio.mk
$(call inherit-product, frameworks/base/data/videos/VideoPackage2.mk)
PRODUCT_COPY_FILES += system/bluetooth/data/main.conf:system/etc/bluetooth/main.conf
PRODUCT_PROPERTY_OVERRIDES += \
    ro.config.ringtone=CyanTone.ogg \
    ro.config.notification_sound=CyanMessage.ogg \
    ro.config.alarm_alert=CyanAlarm.ogg

PRODUCT_NAME := cm_timelm
PRODUCT_DEVICE := timelm
PRODUCT_BRAND := lge
PRODUCT_MANUFACTURER := LGE
PRODUCT_MODEL := LG V60 ThinQ
PRODUCT_RELEASE_NAME := timelm

include device/lge/timelm/miui/product.mk
