# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := audio.primary.timelm
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/hw
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := hardware/audio/Hardware.cpp hardware/audio/primary.c hardware/audio/afe.c hardware/audio/capture.c
LOCAL_SHARED_LIBRARIES := libcutils libutils libbinder libmedia libhardware_legacy libdl liblog
LOCAL_WHOLE_STATIC_LIBRARIES := libaudiohw_legacy
LOCAL_STATIC_LIBRARIES := libmedia_helper
ifeq ($(BOARD_HAVE_BLUETOOTH),true)
LOCAL_CFLAGS += -DWITH_A2DP
endif
include $(BUILD_SHARED_LIBRARY)
