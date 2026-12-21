# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := libhealthd.timelm
LOCAL_C_INCLUDES := system/core/healthd
LOCAL_SRC_FILES := hardware/health/board.cpp
include $(BUILD_STATIC_LIBRARY)
