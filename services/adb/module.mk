# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := timelm-adbd
LOCAL_MODULE_TAGS := optional
LOCAL_C_INCLUDES := system/core/adb external/openssl/include
LOCAL_SRC_FILES := services/adb/stdio.c $(addprefix ../../../system/core/adb/, \
    backup_service.c fdevent.c transport.c transport_local.c transport_usb.c adb_auth_client.c sockets.c services.c \
    file_sync_service.c jdwp_service.c framebuffer_service.c remount_service.c \
    usb_linux_client.c log_service.c)
LOCAL_CFLAGS := -O2 -DADB_HOST=0 -D_XOPEN_SOURCE -D_GNU_SOURCE -DANDROID_GADGET=1
LOCAL_FORCE_STATIC_EXECUTABLE := true
LOCAL_STATIC_LIBRARIES := liblog libcutils libc libmincrypt libselinux
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := timelm-ffs-watch
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := services/adb/ffs-watch.c
LOCAL_CFLAGS := -std=gnu99 -Wall
LOCAL_SHARED_LIBRARIES := libcutils
include $(BUILD_EXECUTABLE)
