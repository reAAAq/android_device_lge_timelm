# SPDX-License-Identifier: Apache-2.0
# A missing stage must not silently produce a CyanogenMod image.
ifeq ($(wildcard vendor/timelm-miui/timelm-miui.jar),)
$(error Run device/lge/timelm/miui/prepare before building this branch)
endif

PRODUCT_PACKAGES += framework-miui-res
PRODUCT_PACKAGES += MiuiHome MiuiSystemUI MiuiSettings MiuiThemes
# PatchROM adds framework drawables with no mdpi fallback. Keep their
# actual density buckets so styles never refer to empty resource entries.
PRODUCT_AAPT_CONFIG += mdpi hdpi xhdpi
PRODUCT_PROPERTY_OVERRIDES += ro.miui.ui.version.name=V4
PRODUCT_COPY_FILES := $(filter-out %:system/media/bootanimation.zip,$(PRODUCT_COPY_FILES))
PRODUCT_COPY_FILES += \
    vendor/timelm-miui/timelm-miui.jar:system/framework/timelm-miui.jar \
    vendor/timelm-miui/framework/miui-framework.jar:system/framework/miui-framework.jar \
    vendor/timelm-miui/etc/permissions/miui-framework.xml:system/etc/permissions/miui-framework.xml \
    vendor/timelm-miui/lib/libjni_resource_drm.so:system/lib/libjni_resource_drm.so \
    vendor/timelm-miui/lib/libshell.so:system/lib/libshell.so \
    vendor/timelm-miui/lib/libshell_jni.so:system/lib/libshell_jni.so \
    vendor/timelm-miui/lib/libshellservice.so:system/lib/libshellservice.so \
    vendor/timelm-miui/xbin/shelld:system/xbin/shelld \
    vendor/timelm-miui/media/bootanimation.zip:system/media/bootanimation.zip
# The ICS find-copy-subdir-files macro also passes directories to acp.
PRODUCT_COPY_FILES += $(foreach file,$(shell cd vendor/timelm-miui && \
    find etc/license media/theme media/lockscreen media/wallpaper -type f | sort),\
    vendor/timelm-miui/$(file):system/$(file))
