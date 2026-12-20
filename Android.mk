# SPDX-License-Identifier: Apache-2.0
LOCAL_PATH := $(call my-dir)
ifeq ($(TARGET_DEVICE),timelm)
# CM7 does not track product makefiles when regenerating build.prop.
$(TARGET_OUT)/build.prop: $(LOCAL_PATH)/device.mk $(wildcard $(LOCAL_PATH)/gpu/.out/apps/SHA256SUMS)

include $(CLEAR_VARS)
LOCAL_MODULE := timelm_nodes
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := rootdir/timelm_nodes.c
LOCAL_FORCE_STATIC_EXECUTABLE := true
LOCAL_STATIC_LIBRARIES := libc
LOCAL_MODULE_PATH := $(TARGET_ROOT_OUT_SBIN)
LOCAL_UNSTRIPPED_PATH := $(TARGET_ROOT_OUT_SBIN_UNSTRIPPED)
include $(BUILD_EXECUTABLE)
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := lights.timelm
LOCAL_PRELINK_MODULE := false
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/hw
LOCAL_SRC_FILES := hardware/lights/lights.c
LOCAL_CFLAGS := -Wall
include $(BUILD_SHARED_LIBRARY)
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := timelm-adbd
LOCAL_MODULE_TAGS := optional
LOCAL_C_INCLUDES := system/core/adb
LOCAL_SRC_FILES := services/adb/stdio.c $(addprefix ../../../system/core/adb/, \
    fdevent.c transport.c transport_local.c transport_usb.c sockets.c services.c \
    file_sync_service.c jdwp_service.c framebuffer_service.c remount_service.c \
    usb_linux_client.c log_service.c utils.c)
LOCAL_CFLAGS := -O2 -DADB_HOST=0 -D_XOPEN_SOURCE -D_GNU_SOURCE -DANDROID_GADGET=1
LOCAL_FORCE_STATIC_EXECUTABLE := true
LOCAL_STATIC_LIBRARIES := libcutils libc
include $(BUILD_EXECUTABLE)
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := timelm-wifi-watch
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := hardware/wifi/watch.c
LOCAL_C_INCLUDES := external/wpa_supplicant
LOCAL_SHARED_LIBRARIES := libcutils libwpa_client
LOCAL_CFLAGS := -std=gnu99 -Wall
include $(BUILD_EXECUTABLE)
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := sensors.timelm
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/hw
LOCAL_PRELINK_MODULE := false
LOCAL_SRC_FILES := hardware/sensors/ssc.c hardware/sensors/hal.c
LOCAL_CFLAGS := -std=gnu99 -Wall
LOCAL_SHARED_LIBRARIES := libc libm
include $(BUILD_SHARED_LIBRARY)
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := libaudiopolicy
LOCAL_MODULE_TAGS := optional
LOCAL_PRELINK_MODULE := false
LOCAL_SRC_FILES := hardware/audio/Policy.cpp
LOCAL_SHARED_LIBRARIES := libcutils libutils libmedia
LOCAL_STATIC_LIBRARIES := libaudiopolicybase
ifeq ($(BOARD_HAVE_BLUETOOTH),true)
LOCAL_CFLAGS += -DWITH_A2DP
endif
include $(BUILD_SHARED_LIBRARY)
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := libaudio
LOCAL_MODULE_TAGS := optional
LOCAL_PRELINK_MODULE := false
LOCAL_SRC_FILES := hardware/audio/Hardware.cpp hardware/audio/primary.c hardware/audio/afe.c hardware/audio/capture.c
LOCAL_C_INCLUDES := external/alsa-lib/include
LOCAL_SHARED_LIBRARIES := libcutils libutils libbinder libmedia libhardware_legacy libdl
LOCAL_WHOLE_STATIC_LIBRARIES := libaudiointerface
ifeq ($(BOARD_HAVE_BLUETOOTH),true)
LOCAL_SHARED_LIBRARIES += liba2dp
LOCAL_CFLAGS += -DWITH_A2DP
endif
include $(BUILD_SHARED_LIBRARY)
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := timelm-pm
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := compat/commands/TimelmPm.java
LOCAL_JAVA_LIBRARIES := pm
include $(BUILD_JAVA_LIBRARY)
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := gralloc.timelm
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_PRELINK_MODULE := false
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/hw
LOCAL_C_INCLUDES := hardware/libhardware/modules/gralloc $(LOCAL_PATH)/hardware/display/drm $(LOCAL_PATH)
LOCAL_SRC_FILES := hardware/display/framebuffer.cpp hardware/display/drm.cpp hardware/display/kms.cpp \
    ../../../hardware/libhardware/modules/gralloc/mapper.cpp
# Retain the platform allocator and handle ABI. Only app GPU imports need
# a padded backing store. Fail the build if the Gingerbread hook changes.
LOCAL_GENERATED_SOURCES := $(call local-intermediates-dir)/timelm_gralloc.cpp
$(LOCAL_GENERATED_SOURCES): hardware/libhardware/modules/gralloc/gralloc.cpp $(LOCAL_PATH)/Android.mk
	@mkdir -p $(dir $@)
	@test "$$(grep -cF 'stride = bpr / bpp;' $<)" = 1
	@{ echo '#include "gpu/window/layout.h"'; \
	   sed '/stride = bpr \/ bpp;/a #include "hardware/display/linear.inc"' $<; } > $@
LOCAL_CFLAGS := -DTIMELM_DRM -fno-strict-aliasing -Wno-missing-field-initializers -DLOG_TAG=\"TimelmFB\" -Wall
LOCAL_ARM_MODE := arm
LOCAL_SHARED_LIBRARIES := libcutils liblog libstdc++
include $(BUILD_SHARED_LIBRARY)
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := timelm-touch
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := hardware/input/touch.cpp
LOCAL_CFLAGS := -Wall -Werror -Wno-missing-field-initializers -fno-strict-aliasing
LOCAL_ARM_MODE := arm
LOCAL_SHARED_LIBRARIES := libstdc++
include $(BUILD_EXECUTABLE)
endif
