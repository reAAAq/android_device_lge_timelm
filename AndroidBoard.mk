# SPDX-License-Identifier: Apache-2.0
# Explicit dependencies also cover a direct "make ramdisk" invocation.
$(INSTALLED_RAMDISK_TARGET): \
    $(TARGET_ROOT_OUT)/init.rc \
    $(TARGET_ROOT_OUT)/init.timelm.rc \
    $(TARGET_ROOT_OUT)/ueventd.timelm.rc \
    $(TARGET_ROOT_OUT_SBIN)/timelm_nodes

TIMELM_RAMDISK_TOOLS := prepare fs check usb gpu-ready mount-system data
$(INSTALLED_RAMDISK_TARGET): $(addprefix $(TARGET_ROOT_OUT)/bin/timelm-,$(TIMELM_RAMDISK_TOOLS))

# Product property overrides do not trigger regeneration on this build system.
$(TARGET_OUT)/build.prop: $(addprefix $(TARGET_DEVICE_DIR)/,device.mk cm.mk)

# The CM9 input dispatcher compares event timestamps with systemTime().
TIMELM_EVENT_HUB := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libinput_intermediates/EventHub.o
$(TIMELM_EVENT_HUB): override PRIVATE_DEBUG_CFLAGS += -include $(TARGET_DEVICE_DIR)/compat/input/event_clock.h
$(TIMELM_EVENT_HUB): $(TARGET_DEVICE_DIR)/compat/input/event_clock.h

# The controller can report scan mode while BlueZ is still starting. CM9
# interprets it as readiness and treats the following Powered as a reset.
# BlueZ writes the requested scan mode again after btd_adapter_start().
TIMELM_BT_OBJ := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libbluetoothd_intermediates
TIMELM_BLUEZ := external/bluetooth/bluez/src
TIMELM_BT_CC := $(TARGET_DEVICE_DIR)/hardware/bluetooth/compile-adapter
$(TIMELM_BT_OBJ)/adapter.o: $(TIMELM_BT_OBJ)/timelm-adapter.c $(TIMELM_BT_CC)
$(TIMELM_BT_OBJ)/adapter.o: override PRIVATE_CC := $(TIMELM_BT_CC) $(TIMELM_BLUEZ)/adapter.c $(TIMELM_BT_OBJ)/timelm-adapter.c $(TARGET_CC)
$(TIMELM_BT_OBJ)/adapter.o: override PRIVATE_DEBUG_CFLAGS += -I$(TIMELM_BLUEZ)
$(TIMELM_BT_OBJ)/timelm-adapter.c: $(TIMELM_BLUEZ)/adapter.c $(TARGET_DEVICE_DIR)/AndroidBoard.mk
	@mkdir -p $(dir $@)
	@test "$$(grep -Fc 'if (adapter->scan_mode == scan_mode)' $<)" = 1
	@sed 's/if (adapter->scan_mode == scan_mode)/if (!adapter->up || adapter->scan_mode == scan_mode)/' $< > $@
