# SPDX-License-Identifier: Apache-2.0
$(call inherit-product, $(SRC_TARGET_DIR)/product/full_base.mk)
$(call inherit-product, device/lge/timelm/device.mk)

PRODUCT_NAME := full_timelm
PRODUCT_DEVICE := timelm
PRODUCT_BRAND := lge
PRODUCT_MANUFACTURER := LGE
PRODUCT_MODEL := LG V60 ThinQ
