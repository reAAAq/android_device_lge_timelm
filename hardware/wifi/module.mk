# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := timelm-wifi-watch
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := hardware/wifi/watch.c
LOCAL_C_INCLUDES := external/wpa_supplicant_8/src/common
LOCAL_SHARED_LIBRARIES := libcutils libwpa_client
LOCAL_CFLAGS := -std=gnu99 -Wall
include $(BUILD_EXECUTABLE)
