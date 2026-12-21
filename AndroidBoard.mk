# SPDX-License-Identifier: Apache-2.0
# Explicit dependencies also cover a direct "make ramdisk" invocation.
$(INSTALLED_RAMDISK_TARGET): \
    $(TARGET_ROOT_OUT)/init.rc \
    $(TARGET_ROOT_OUT)/init.timelm.rc \
    $(TARGET_ROOT_OUT)/ueventd.timelm.rc \
    $(TARGET_ROOT_OUT_SBIN)/timelm_nodes $(TARGET_ROOT_OUT_SBIN)/timelm_log

TIMELM_RAMDISK_TOOLS := prepare fs check usb gadget gpu-ready mount-system data
$(INSTALLED_RAMDISK_TARGET): $(addprefix $(TARGET_ROOT_OUT)/bin/timelm-,$(TIMELM_RAMDISK_TOOLS))

# The platform does not track changes to WANTS_EMMC_BOOT in LOCAL_CFLAGS.
$(TARGET_OUT_INTERMEDIATES)/EXECUTABLES/init_intermediates/init.o: $(TARGET_DEVICE_DIR)/BoardConfig.mk

# Product property overrides do not trigger regeneration on this build system.
$(TARGET_OUT)/build.prop: $(addprefix $(TARGET_DEVICE_DIR)/,device.mk cm.mk)

$(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libsurfaceflinger_intermediates/DisplayHardware/FramebufferSurface.o: $(TARGET_DEVICE_DIR)/BoardConfig.mk

# Keep the userspace fence ABI local to the timelm libsync build.
timelm_sync := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libsync_intermediates/sync.o
$(timelm_sync): $(TARGET_DEVICE_DIR)/AndroidBoard.mk $(TARGET_DEVICE_DIR)/compat/graphics/sync-file.h
$(timelm_sync): override PRIVATE_DEBUG_CFLAGS += -include $(TARGET_DEVICE_DIR)/compat/graphics/sync-file.h

include $(TARGET_DEVICE_DIR)/vendor/image.mk

# KitKat compiles these JNI entry points differently once HWUI is enabled.
# Rebuild the bootstrap objects when the GPU runtime is first staged.
timelm_runtime := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libandroid_runtime_intermediates
timelm_hwui_jni := android_view_GLES20Canvas.o android_view_GLES20DisplayList.o \
    android_view_HardwareRenderer.o $(addprefix android/graphics/,Bitmap.o ColorFilter.o NinePatch.o Path.o Shader.o)
$(addprefix $(timelm_runtime)/,$(timelm_hwui_jni)): $(TARGET_DEVICE_DIR)/AndroidBoard.mk \
    $(TARGET_DEVICE_DIR)/BoardConfig.mk $(wildcard $(TARGET_DEVICE_DIR)/gpu/.out/apps/SHA256SUMS)
$(TARGET_ROOT_OUT)/default.prop $(TARGET_ROOT_OUT)/init.usb.rc: $(TARGET_DEVICE_DIR)/cm.mk

# The read-only MIUI resource packages stay open across Zygote forks.
timelm_dvm_zygote := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libdvm_intermediates/native/dalvik_system_Zygote.o
$(timelm_dvm_zygote): $(TARGET_DEVICE_DIR)/compat/dalvik/compile-zygote dalvik/vm/native/fd_utils-inl.h
$(timelm_dvm_zygote): override PRIVATE_CXX := $(TARGET_DEVICE_DIR)/compat/dalvik/compile-zygote $(TARGET_CXX)

# V6 reserves three package UIDs below AID_APP. Give KitKat's seapp lookup
# the corresponding names without changing the platform checkout.
timelm_aids := $(TARGET_OUT_INTERMEDIATES)/TIMELM/miui-ids.h
$(timelm_aids): system/core/include/private/android_filesystem_config.h $(TARGET_DEVICE_DIR)/AndroidBoard.mk
	@mkdir -p $(dir $@)
	$(hide) awk '{print} /^static const struct android_id_info android_ids\[\] = \{/ { \
	    print "    { \"miui_backup\", 9800 },"; \
	    print "    { \"miui_theme\", 9801 },"; \
	    print "    { \"miui_updater\", 9802 },"; n++ } END {exit n != 1}' $< >$@.tmp
	$(hide) mv $@.tmp $@
timelm_seapp := $(addsuffix /libselinux_intermediates/src/android.o,$(addprefix $(TARGET_OUT_INTERMEDIATES)/,STATIC_LIBRARIES SHARED_LIBRARIES))
$(timelm_seapp): $(timelm_aids)
$(timelm_seapp): override PRIVATE_DEBUG_CFLAGS += -include $(timelm_aids)

# Keep the CM Binder service manager and its UID checks. V6 publishes
# additional per-slot telephony names even when no modem is available.
timelm_svc_mgr := $(TARGET_OUT_INTERMEDIATES)/EXECUTABLES/servicemanager_intermediates/service_manager.o
$(timelm_svc_mgr): $(TARGET_DEVICE_DIR)/compat/binder/compile-servicemanager
$(timelm_svc_mgr): override PRIVATE_CC := $(TARGET_DEVICE_DIR)/compat/binder/compile-servicemanager $(TARGET_CC)

# The MIUI contacts provider needs Android's pre-KitKat index function.
timelm_sqlite := $(TARGET_OUT_INTERMEDIATES)/STATIC_LIBRARIES/libsqlite3_android_intermediates/sqlite3_android.o
$(timelm_sqlite): $(wildcard $(TARGET_DEVICE_DIR)/compat/sqlite/*)
$(timelm_sqlite): override PRIVATE_CXX := $(TARGET_DEVICE_DIR)/compat/sqlite/compile-android $(TARGET_CXX)
