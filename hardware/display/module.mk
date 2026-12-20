# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := gralloc.timelm
LOCAL_PRELINK_MODULE := false
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/hw
LOCAL_C_INCLUDES := hardware/libhardware/modules/gralloc $(LOCAL_PATH)/hardware/display/drm
LOCAL_SRC_FILES := hardware/display/framebuffer.cpp hardware/display/drm.cpp \
    hardware/display/gralloc.cpp hardware/display/buffers.cpp hardware/display/layers.cpp hardware/display/kms.cpp hardware/display/dpu.cpp \
    ../../../hardware/libhardware/modules/gralloc/mapper.cpp
LOCAL_CFLAGS := -fno-strict-aliasing -Wno-missing-field-initializers -DLOG_TAG=\"TimelmFB\" -Wall
LOCAL_ARM_MODE := arm
LOCAL_CFLAGS += -include vendor/timelm-miui/display-profile.h
LOCAL_SHARED_LIBRARIES := libcutils liblog libstdc++
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := hwcomposer.timelm
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/hw
LOCAL_PRELINK_MODULE := false
LOCAL_SRC_FILES := hardware/display/hwcomposer.cpp
LOCAL_CFLAGS := -Wall -Wno-missing-field-initializers
LOCAL_CFLAGS += -include vendor/timelm-miui/display-profile.h
LOCAL_SHARED_LIBRARIES := libhardware libEGL libcutils liblog
include $(BUILD_SHARED_LIBRARY)
