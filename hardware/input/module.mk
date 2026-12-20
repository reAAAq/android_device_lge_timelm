# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := timelm-touch
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := hardware/input/touch.cpp
LOCAL_CFLAGS := -Wall -Werror -Wno-missing-field-initializers -fno-strict-aliasing
LOCAL_ARM_MODE := arm
LOCAL_SHARED_LIBRARIES := libstdc++
include $(BUILD_EXECUTABLE)
