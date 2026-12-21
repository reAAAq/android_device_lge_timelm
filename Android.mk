# SPDX-License-Identifier: Apache-2.0
LOCAL_PATH := $(call my-dir)
ifeq ($(TARGET_DEVICE),timelm)

# Keep LOCAL_PATH at the device root for platform sources and generated files.
include $(LOCAL_PATH)/rootdir/module.mk
include $(LOCAL_PATH)/hardware/lights/module.mk
include $(LOCAL_PATH)/hardware/health/module.mk
include $(LOCAL_PATH)/hardware/power/module.mk
include $(LOCAL_PATH)/services/adb/module.mk
include $(LOCAL_PATH)/hardware/wifi/module.mk
include $(LOCAL_PATH)/hardware/bluetooth/module.mk
include $(LOCAL_PATH)/hardware/sensors/module.mk
include $(LOCAL_PATH)/hardware/camera/module.mk
include $(LOCAL_PATH)/hardware/media/module.mk
include $(LOCAL_PATH)/hardware/audio/module.mk
include $(LOCAL_PATH)/hardware/display/module.mk
include $(LOCAL_PATH)/gpu/egl/module.mk
endif
