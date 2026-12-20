# SPDX-License-Identifier: Apache-2.0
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
$(LOCAL_GENERATED_SOURCES): hardware/libhardware/modules/gralloc/gralloc.cpp $(LOCAL_PATH)/hardware/display/module.mk
	@mkdir -p $(dir $@)
	@test "$$(grep -cF 'stride = bpr / bpp;' $<)" = 1
	@{ echo '#include "gpu/window/layout.h"'; \
	   sed '/stride = bpr \/ bpp;/a #include "hardware/display/linear.inc"' $<; } > $@
LOCAL_CFLAGS := -DTIMELM_DRM -fno-strict-aliasing -Wno-missing-field-initializers -DLOG_TAG=\"TimelmFB\" -Wall
LOCAL_ARM_MODE := arm
LOCAL_SHARED_LIBRARIES := libcutils liblog libstdc++
include $(BUILD_SHARED_LIBRARY)
