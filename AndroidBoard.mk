# SPDX-License-Identifier: Apache-2.0
# Explicit dependencies also cover a direct "make ramdisk" invocation.
$(INSTALLED_RAMDISK_TARGET): \
    $(TARGET_ROOT_OUT)/init.rc \
    $(TARGET_ROOT_OUT)/init.timelm.rc \
    $(TARGET_ROOT_OUT)/ueventd.timelm.rc \
    $(TARGET_ROOT_OUT_SBIN)/timelm_nodes

TIMELM_RAMDISK_TOOLS := prepare fs check usb mount-system data
$(INSTALLED_RAMDISK_TARGET): $(addprefix $(TARGET_ROOT_OUT)/bin/timelm-,$(TIMELM_RAMDISK_TOOLS))

# Product property overrides do not trigger regeneration on this build system.
$(TARGET_OUT)/build.prop: $(addprefix $(TARGET_DEVICE_DIR)/,device.mk cm.mk)

# The CM9 input dispatcher compares event timestamps with systemTime().
TIMELM_EVENT_HUB := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libinput_intermediates/EventHub.o
$(TIMELM_EVENT_HUB): override PRIVATE_DEBUG_CFLAGS += -include $(TARGET_DEVICE_DIR)/init/event_clock.h
$(TIMELM_EVENT_HUB): $(TARGET_DEVICE_DIR)/init/event_clock.h
