# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := libstagefrighthw
LOCAL_SRC_FILES := hardware/media/plugin.cpp hardware/media/decoder.c
LOCAL_C_INCLUDES := frameworks/av/media/libstagefright/include frameworks/native/include/media/openmax
LOCAL_CONLYFLAGS := -std=gnu99
LOCAL_SHARED_LIBRARIES := libstagefright libstagefright_omx libstagefright_foundation libutils liblog
include $(BUILD_SHARED_LIBRARY)
