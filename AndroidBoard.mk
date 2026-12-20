# SPDX-License-Identifier: Apache-2.0
# Explicit dependencies also cover a direct "make ramdisk" invocation.
$(INSTALLED_RAMDISK_TARGET): \
    $(TARGET_ROOT_OUT)/init.rc \
    $(TARGET_ROOT_OUT)/init.timelm.rc \
    $(TARGET_ROOT_OUT)/ueventd.timelm.rc \
    $(TARGET_ROOT_OUT_SBIN)/timelm_nodes

TIMELM_RAMDISK_TOOLS := prepare fs check usb mount-system data
$(INSTALLED_RAMDISK_TARGET): $(addprefix $(TARGET_ROOT_OUT)/bin/timelm-,$(TIMELM_RAMDISK_TOOLS))
