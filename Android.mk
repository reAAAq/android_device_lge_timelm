# SPDX-License-Identifier: Apache-2.0
LOCAL_PATH := $(call my-dir)
ifeq ($(TARGET_DEVICE),timelm)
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
    backup_service.c fdevent.c transport.c transport_local.c transport_usb.c sockets.c services.c \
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
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := gralloc.timelm
LOCAL_PRELINK_MODULE := false
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/hw
LOCAL_C_INCLUDES := hardware/libhardware/modules/gralloc $(LOCAL_PATH)/hardware/display/drm
LOCAL_SRC_FILES := hardware/display/framebuffer.cpp hardware/display/drm.cpp \
    hardware/display/gralloc.cpp hardware/display/buffers.cpp hardware/display/layers.cpp hardware/display/kms.cpp hardware/display/dpu.cpp \
    ../../../hardware/libhardware/modules/gralloc/mapper.cpp
LOCAL_CFLAGS := -fno-strict-aliasing -Wno-missing-field-initializers -DLOG_TAG=\"TimelmFB\" -Wall
LOCAL_ARM_MODE := arm
LOCAL_CFLAGS += -include vendor/timelm-miui/display-profile.h
LOCAL_SHARED_LIBRARIES := libcutils liblog libstdc++
include $(BUILD_SHARED_LIBRARY)
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := timelm-sdcard
LOCAL_C_INCLUDES := system/core/sdcard
LOCAL_MODULE_CLASS := EXECUTABLES
LOCAL_MODULE_TAGS := optional
# Linux 4.19 checks the negotiated max_write plus headers on every FUSE
# read. Use all of CM9's existing 256 KiB + 128 request buffer after INIT.
LOCAL_GENERATED_SOURCES := $(call local-intermediates-dir)/sdcard.c
$(LOCAL_GENERATED_SOURCES): system/core/sdcard/sdcard.c $(LOCAL_PATH)/Android.mk
	@mkdir -p $(dir $@)
	@grep -Fq 'read(fuse->fd, req, 8192)' $<
	@sed 's/read(fuse->fd, req, 8192)/read(fuse->fd, req, sizeof(req))/' $< > $@
LOCAL_SHARED_LIBRARIES := libc
include $(BUILD_EXECUTABLE)
endif

ifeq ($(TARGET_DEVICE),timelm)
include $(CLEAR_VARS)
LOCAL_MODULE := hwcomposer.timelm
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_OUT_SHARED_LIBRARIES)/hw
LOCAL_PRELINK_MODULE := false
LOCAL_SRC_FILES := hardware/display/hwcomposer.cpp
LOCAL_CFLAGS := -Wall -Wno-missing-field-initializers
LOCAL_CFLAGS += -include vendor/timelm-miui/display-profile.h
LOCAL_SHARED_LIBRARIES := libhardware libEGL libcutils liblog
include $(BUILD_SHARED_LIBRARY)
endif
