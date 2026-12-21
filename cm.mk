# SPDX-License-Identifier: Apache-2.0
# Select the board USB policy before embedded.mk supplies the legacy default.
PRODUCT_COPY_FILES += device/lge/timelm/rootdir/init.timelm.usb.rc:root/init.usb.rc
PRODUCT_DEFAULT_PROPERTY_OVERRIDES += persist.sys.usb.config=mtp
ifeq ($(TARGET_BUILD_VARIANT),eng)
PRODUCT_DEFAULT_PROPERTY_OVERRIDES += ro.adb.secure=1
endif
$(call inherit-product, device/lge/timelm/full_timelm.mk)
TARGET_SCREEN_WIDTH := 1080
TARGET_SCREEN_HEIGHT := 2460

# The legacy Term download is optional. Include its JNI pair only with the APK.
include vendor/cm/config/common.mk
timelm_term := vendor/cm/proprietary/Term.apk vendor/cm/proprietary/lib/armeabi/libjackpal-androidterm5.so vendor/cm/proprietary/lib/armeabi/libjackpal-termexec2.so
ifneq ($(words $(wildcard $(timelm_term))),3)
PRODUCT_COPY_FILES := $(filter-out $(addsuffix :%,$(timelm_term)),$(PRODUCT_COPY_FILES))
endif

include vendor/cm/config/cm_audio.mk
$(call inherit-product, frameworks/base/data/videos/VideoPackage2.mk)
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
