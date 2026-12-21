# SPDX-License-Identifier: Apache-2.0
# KitKat prefers an exact monolithic driver over wildcard matches.
include $(CLEAR_VARS)
LOCAL_MODULE := libGLES_timelm_dispatch
LOCAL_MODULE_STEM := libGLES
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/egl
LOCAL_SRC_FILES := gpu/egl/dispatch.c
LOCAL_CFLAGS := -std=gnu99 -Wall -Werror
LOCAL_SHARED_LIBRARIES := libdl libcutils liblog
LOCAL_REQUIRED_MODULES := libGLES_android
include $(BUILD_SHARED_LIBRARY)
