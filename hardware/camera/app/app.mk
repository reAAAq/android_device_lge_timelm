# SPDX-License-Identifier: Apache-2.0
# Jelly Bean keeps the photo UI in Camera and the filmstrip in Gallery2.
# Build the same sources with a camera-only identity for all three launchers.
timelm_camera_path := $(LOCAL_PATH)
LOCAL_PATH := packages/apps/Gallery2
include $(CLEAR_VARS)
LOCAL_MODULE_TAGS := optional
LOCAL_PACKAGE_NAME := Camera
LOCAL_FULL_MANIFEST_FILE := $(timelm_camera_path)/hardware/camera/app/AndroidManifest.xml
LOCAL_STATIC_JAVA_LIBRARIES := android-support-v13 com.android.gallery3d.common2 xmp_toolkit mp4parser
LOCAL_SRC_FILES := $(call all-java-files-under,src src_pd ../Camera/src) \
    $(call all-renderscript-files-under,src) $(call all-renderscript-files-under,../Camera/src)
LOCAL_RESOURCE_DIR := $(LOCAL_PATH)/res packages/apps/Camera/res
# Camera XML addresses custom attributes in the Gallery2 resource namespace.
# Keep those IDs and rename only the installed package when aapt links it.
LOCAL_AAPT_FLAGS := --auto-add-overlay --extra-packages com.android.camera \
    --rename-manifest-package com.android.camera
LOCAL_REQUIRED_MODULES := libjni_mosaic libjni_eglfence libjni_filtershow_filters
LOCAL_PROGUARD_FLAG_FILES := proguard.flags
include $(BUILD_PACKAGE)
LOCAL_PATH := $(timelm_camera_path)
