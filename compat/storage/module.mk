# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := timelm-sdcard
LOCAL_C_INCLUDES := system/core/sdcard
LOCAL_MODULE_CLASS := EXECUTABLES
LOCAL_MODULE_TAGS := optional
# Linux 4.19 checks the negotiated max_write plus headers on every FUSE
# read. Use all of CM9's existing 256 KiB + 128 request buffer after INIT.
LOCAL_GENERATED_SOURCES := $(call local-intermediates-dir)/sdcard.c
$(LOCAL_GENERATED_SOURCES): system/core/sdcard/sdcard.c $(LOCAL_PATH)/compat/storage/module.mk
	@mkdir -p $(dir $@)
	@grep -Fq 'read(fuse->fd, req, 8192)' $<
	@sed 's/read(fuse->fd, req, 8192)/read(fuse->fd, req, sizeof(req))/' $< > $@
LOCAL_SHARED_LIBRARIES := libc
include $(BUILD_EXECUTABLE)
