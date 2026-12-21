# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := power.timelm
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/hw
LOCAL_SRC_FILES := hardware/power/power.c
LOCAL_CFLAGS := -std=gnu99 -Wall
LOCAL_SHARED_LIBRARIES := liblog
include $(BUILD_SHARED_LIBRARY)
