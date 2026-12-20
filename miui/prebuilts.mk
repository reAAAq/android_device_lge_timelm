# SPDX-License-Identifier: Apache-2.0
LOCAL_PATH := $(call my-dir)

ifeq ($(TARGET_PRODUCT),cm_timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := framework-miui-res
LOCAL_MODULE_CLASS := APPS
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_OUT_JAVA_LIBRARIES)
LOCAL_MODULE_SUFFIX := $(COMMON_ANDROID_PACKAGE_SUFFIX)
LOCAL_SRC_FILES := framework/framework-miui-res.apk
LOCAL_CERTIFICATE := platform
include $(BUILD_PREBUILT)
endif
