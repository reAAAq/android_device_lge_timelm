# SPDX-License-Identifier: Apache-2.0
# The Gingerbread build is ARM32. The external LOS kernel is ARM64.
TARGET_BOARD_PLATFORM := kona
TARGET_BOOTLOADER_BOARD_NAME := timelm
TARGET_ARCH_VARIANT := armv7-a-neon
TARGET_CPU_ABI := armeabi-v7a
TARGET_CPU_ABI2 := armeabi
TARGET_CPU_SMP := true
ARCH_ARM_HAVE_TLS_REGISTER := true

# Keep the CM7 image tools away from the phone's boot and recovery layout.
TARGET_NO_BOOTLOADER := true
TARGET_NO_RADIOIMAGE := true
TARGET_NO_KERNEL := true
TARGET_NO_RECOVERY := true
TARGET_PROVIDES_INIT_RC := true
TARGET_PROVIDES_INIT_TARGET_RC := true

# Exact size of the verified system_a linear extent (2330064 sectors).
TARGET_USERIMAGES_USE_EXT4 := true
BOARD_SYSTEMIMAGE_PARTITION_SIZE := 1192992768
# The host userdata image is a build fixture. Never flash it to userdata.
BOARD_USERDATAIMAGE_PARTITION_SIZE := 134217728
BOARD_FLASH_BLOCK_SIZE := 4096

# Build without a device vendor tree while validating the platform.
USE_CAMERA_STUB := true
BOARD_USES_GENERIC_AUDIO := false
WITH_DEXPREOPT := false

BOARD_HAS_VIBRATOR_IMPLEMENTATION := ../../device/lge/timelm/hardware/vibrator/vibrator.c

# CM7 loads the matching arm64 kernel module and calls our firmware service.
WIFI_DRIVER_MODULE_PATH := /lib/timelm/wlan.ko
WIFI_DRIVER_MODULE_NAME := wlan
WIFI_FIRMWARE_LOADER := timelm_wifi

# Use the Gingerbread BlueZ JNI and libbluedroid service interface.
BOARD_HAVE_BLUETOOTH := true
BOARD_CUSTOM_BLUEDROID := ../../../device/lge/timelm/hardware/bluetooth/bluedroid.c

# DRM/KMS does not provide the old wait_for_fb_wake notification.
# Let CM7 redraw after blanking even without an fbdev console event.
TARGET_DO_NOT_SETS_CAN_DRAW := true
