# SPDX-License-Identifier: Apache-2.0
# Explicit dependencies also cover a direct "make ramdisk" invocation.
$(INSTALLED_RAMDISK_TARGET): \
    $(TARGET_ROOT_OUT)/init.rc \
    $(TARGET_ROOT_OUT)/init.timelm.rc \
    $(TARGET_ROOT_OUT)/ueventd.timelm.rc \
    $(TARGET_ROOT_OUT_SBIN)/timelm_nodes

# CM7's build-userimage-ext-target assumes that all of its host tools
# share a single directory when constructing PATH.
MKEXT2USERIMG := $(HOST_OUT_EXECUTABLES)/mkuserimg_timelm.sh
$(MKEXT2USERIMG): $(TARGET_DEVICE_DIR)/tools/mkuserimg.sh
	$(hide) mkdir -p $(dir $@)
	$(hide) cp -f $< $@
	$(hide) chmod +x $@
