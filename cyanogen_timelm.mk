# SPDX-License-Identifier: Apache-2.0
$(call inherit-product, device/lge/timelm/full_timelm.mk)
$(call inherit-product, vendor/cyanogen/products/common_full.mk)

PRODUCT_NAME := cyanogen_timelm
PRODUCT_DEVICE := timelm
PRODUCT_BRAND := lge
PRODUCT_MANUFACTURER := LGE
PRODUCT_MODEL := LG V60 ThinQ
PRODUCT_RELEASE_NAME := timelm
PRODUCT_VERSION_DEVICE_SPECIFIC :=
include vendor/cyanogen/products/common_versions.mk

# Use the stock CM7 status-bar controls and its original HDPI boot movie.
PRODUCT_PACKAGE_OVERLAYS += device/lge/timelm/overlay
PRODUCT_COPY_FILES += \
    vendor/cyanogen/prebuilt/hdpi/media/bootanimation.zip:system/media/bootanimation.zip
