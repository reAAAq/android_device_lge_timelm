# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := libbt-vendor
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := hardware/bluetooth/vendor.c
LOCAL_C_INCLUDES := external/bluetooth/bluedroid/hci/include
LOCAL_SHARED_LIBRARIES := liblog libcutils
include $(BUILD_SHARED_LIBRARY)
