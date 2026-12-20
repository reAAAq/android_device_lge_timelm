# SPDX-License-Identifier: Apache-2.0
LOCAL_PATH := $(call my-dir)
ifeq ($(TARGET_DEVICE),timelm)
# CM7 does not track product makefiles when regenerating build.prop.
$(TARGET_OUT)/build.prop: $(LOCAL_PATH)/device.mk $(wildcard $(LOCAL_PATH)/gpu/.out/apps/SHA256SUMS)

# Keep LOCAL_PATH at the device root for platform sources and generated files.
include $(LOCAL_PATH)/rootdir/module.mk
include $(LOCAL_PATH)/hardware/lights/module.mk
include $(LOCAL_PATH)/services/adb/module.mk
include $(LOCAL_PATH)/hardware/wifi/module.mk
include $(LOCAL_PATH)/hardware/sensors/module.mk
include $(LOCAL_PATH)/hardware/audio/module.mk
include $(LOCAL_PATH)/compat/commands/module.mk
include $(LOCAL_PATH)/hardware/display/module.mk
include $(LOCAL_PATH)/hardware/input/module.mk
endif
