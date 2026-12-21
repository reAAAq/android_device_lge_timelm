# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := camera.timelm
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/hw
LOCAL_SRC_FILES := hardware/camera/hal.c hardware/camera/image.c
LOCAL_C_INCLUDES := external/jpeg
LOCAL_CFLAGS := -std=gnu99 -Wall
LOCAL_SHARED_LIBRARIES := libhardware liblog libcutils libjpeg
include $(BUILD_SHARED_LIBRARY)
