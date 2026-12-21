# SPDX-License-Identifier: Apache-2.0
# The Android build is ARM32. The external LOS kernel is ARM64.
TARGET_BOARD_PLATFORM := kona
TARGET_BOOTLOADER_BOARD_NAME := timelm
TARGET_ARCH := arm
TARGET_CPU_VARIANT := generic
TARGET_ARCH_VARIANT := armv7-a-neon
TARGET_CPU_ABI := armeabi-v7a
TARGET_CPU_ABI2 := armeabi
TARGET_CPU_SMP := true
ARCH_ARM_HAVE_TLS_REGISTER := true

# Keep the Android image tools away from the phone's boot and recovery layout.
TARGET_NO_BOOTLOADER := true
TARGET_NO_RADIOIMAGE := true
TARGET_NO_KERNEL := true
TARGET_NO_RECOVERY := true

# The split system mount must run instead of the generic MTD fs action.
BOARD_WANTS_EMMC_BOOT := true

# Exact size of the verified system_a linear extent (2330064 sectors).
TARGET_USERIMAGES_USE_EXT4 := true
TARGET_USERIMAGES_SPARSE_EXT_DISABLED := true
BOARD_SYSTEMIMAGE_PARTITION_SIZE := 1192992768
# The host userdata image is a build fixture. Never flash it to userdata.
BOARD_USERDATAIMAGE_PARTITION_SIZE := 134217728
BOARD_FLASH_BLOCK_SIZE := 4096

# Use ARM32 HALs and the isolated hardware runtime.
USE_CAMERA_STUB := false
BOARD_USES_GENERIC_AUDIO := false
BOARD_HAVE_BLUETOOTH := true
WITH_DEXPREOPT := false

BOARD_HAS_VIBRATOR_IMPLEMENTATION := ../../device/lge/timelm/hardware/vibrator/vibrator.c

# The Wi-Fi HAL loads the matching arm64 kernel module and calls our firmware service.
BOARD_WLAN_DEVICE := qcwcn
WPA_SUPPLICANT_VERSION := VER_0_8_X
BOARD_WPA_SUPPLICANT_DRIVER := NL80211
BOARD_WPA_SUPPLICANT_PRIVATE_LIB := lib_driver_cmd_qcwcn
WIFI_DRIVER_MODULE_PATH := /lib/timelm/wlan.ko
WIFI_DRIVER_MODULE_NAME := wlan
WIFI_FIRMWARE_LOADER := timelm_wifi

# Enable HWUI once the window driver has been staged.
USE_OPENGL_RENDERER := $(if $(wildcard device/lge/timelm/gpu/.out/apps/SHA256SUMS),true,false)
# libagl dequeues its next back buffer before HWC 1.1 releases the previous front.
NUM_FRAMEBUFFER_SURFACE_BUFFERS := 3
# Our source implements native channel masks. The prebuilt compatibility
# mode would shift stereo (0x3) right by two and report zero channels.
BOARD_USES_AUDIO_LEGACY := false
TARGET_PROVIDES_LIBAUDIO := true

# Use the platform's policy build and restorecon machinery.
BOARD_SEPOLICY_DIRS += device/lge/timelm/sepolicy
BOARD_SEPOLICY_UNION += file_contexts timelm.te seapp_contexts
BOARD_HAL_STATIC_LIBRARIES += libhealthd.timelm
BOARD_SEPOLICY_REPLACE += access_vectors
BOARD_SEPOLICY_UNION += genfs_contexts
