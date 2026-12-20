# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := sensors.timelm
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/hw
LOCAL_PRELINK_MODULE := false
LOCAL_SRC_FILES := hardware/sensors/ssc.c hardware/sensors/hal.c
LOCAL_CFLAGS := -std=gnu99 -Wall
LOCAL_SHARED_LIBRARIES := libc libm
include $(BUILD_SHARED_LIBRARY)
