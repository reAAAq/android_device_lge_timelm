# SPDX-License-Identifier: Apache-2.0
# Explicit dependencies also cover a direct "make ramdisk" invocation.
$(INSTALLED_RAMDISK_TARGET): \
    $(TARGET_ROOT_OUT)/init.rc \
    $(TARGET_ROOT_OUT)/init.timelm.rc \
    $(TARGET_ROOT_OUT)/ueventd.timelm.rc \
    $(TARGET_ROOT_OUT_SBIN)/timelm_nodes

TIMELM_RAMDISK_TOOLS := prepare fs check usb gpu-ready mount-system data
$(INSTALLED_RAMDISK_TARGET): $(addprefix $(TARGET_ROOT_OUT)/bin/timelm-,$(TIMELM_RAMDISK_TOOLS))

# The platform does not track changes to WANTS_EMMC_BOOT in LOCAL_CFLAGS.
$(TARGET_OUT_INTERMEDIATES)/EXECUTABLES/init_intermediates/init.o: $(TARGET_DEVICE_DIR)/BoardConfig.mk

# Product property overrides do not trigger regeneration on this build system.
$(TARGET_OUT)/build.prop: $(addprefix $(TARGET_DEVICE_DIR)/,device.mk cm.mk)

# Keep the framework checkout untouched. Scope the driver policy to Loader.o.
timelm_egl_loader := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libEGL_intermediates/EGL/Loader.o
$(timelm_egl_loader): $(TARGET_DEVICE_DIR)/AndroidBoard.mk $(TARGET_DEVICE_DIR)/compat/graphics/egl-routing.h
$(timelm_egl_loader): override PRIVATE_DEBUG_CFLAGS += -include $(TARGET_DEVICE_DIR)/compat/graphics/egl-routing.h

# Leave the platform's doc-comment-check enabled, including -werror.
timelm_doc_check := $(call doc-timestamp-for,doc-comment-check)
$(timelm_doc_check): $(TARGET_DEVICE_DIR)/compat/droiddoc/javadoc
$(timelm_doc_check): export PATH := $(abspath $(TARGET_DEVICE_DIR)/compat/droiddoc):$(PATH)

# Only the SystemUI javac input list is eligible for the Canvas selection.
timelm_systemui := $(call intermediates-dir-for,APPS,SystemUI,,COMMON)/classes-full-debug.jar
$(timelm_systemui): $(TARGET_DEVICE_DIR)/compat/graphics/systemui-javac
$(timelm_systemui): TARGET_JAVAC := $(TARGET_DEVICE_DIR)/compat/graphics/systemui-javac

# Jelly Bean Make does not invalidate the JNI stubs on a board flag change.
timelm_view_jni := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libandroid_runtime_intermediates
# A display list can outlive the Java Bitmap, Shader, Path or ColorFilter.
# All corresponding destructors must use the same HWUI resource cache.
timelm_hwui_objects := $(addprefix $(timelm_view_jni)/android_view_,GLES20Canvas.o GLES20DisplayList.o HardwareRenderer.o)
timelm_hwui_objects += $(addprefix $(timelm_view_jni)/android/graphics/,Bitmap.o Path.o Shader.o ColorFilter.o)
$(timelm_hwui_objects): $(addprefix $(TARGET_DEVICE_DIR)/,BoardConfig.mk AndroidBoard.mk)

# GLES20Canvas is preloaded in Zygote. Decide eligibility once per app process.
timelm_framework := $(call intermediates-dir-for,JAVA_LIBRARIES,framework,,COMMON)/classes-full-debug.jar
$(timelm_framework): $(TARGET_DEVICE_DIR)/compat/graphics/hwui-javac
$(timelm_framework): TARGET_JAVAC := $(TARGET_DEVICE_DIR)/compat/graphics/hwui-javac

$(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libsurfaceflinger_intermediates/DisplayHardware/FramebufferSurface.o: $(TARGET_DEVICE_DIR)/BoardConfig.mk

# Keep the userspace fence ABI local to the timelm libsync build.
timelm_sync := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libsync_intermediates/sync.o
$(timelm_sync): $(TARGET_DEVICE_DIR)/AndroidBoard.mk $(TARGET_DEVICE_DIR)/compat/graphics/sync-file.h
$(timelm_sync): override PRIVATE_DEBUG_CFLAGS += -include $(TARGET_DEVICE_DIR)/compat/graphics/sync-file.h

# Use the built-in SurfaceView branch for the CM10.1 still camera.
timelm_gallery := $(call intermediates-dir-for,JAVA_LIBRARIES,com.android.gallery3d.common2,,COMMON)/classes-full-debug.jar
$(timelm_gallery): $(TARGET_DEVICE_DIR)/hardware/camera/gallery-javac
$(timelm_gallery): TARGET_JAVAC := $(TARGET_DEVICE_DIR)/hardware/camera/gallery-javac

timelm_photo := $(foreach app,Camera Gallery2,$(call intermediates-dir-for,APPS,$(app),,COMMON)/classes-full-debug.jar)
$(timelm_photo): $(TARGET_DEVICE_DIR)/hardware/camera/photo-javac
$(timelm_photo): TARGET_JAVAC := $(TARGET_DEVICE_DIR)/hardware/camera/photo-javac

include $(TARGET_DEVICE_DIR)/vendor/image.mk

# Strip the old camera declarations at build time, including the receiver
# that disabled the launcher permanently on devices without a camera HAL.
timelm_gallery_dir := $(call intermediates-dir-for,APPS,Gallery2,,COMMON)
timelm_gallery_manifest := $(timelm_gallery_dir)/gallery-only/AndroidManifest.xml
$(timelm_gallery_manifest): packages/apps/Gallery2/AndroidManifest.xml $(TARGET_DEVICE_DIR)/hardware/camera/app/gallery-manifest.py
	@mkdir -p $(@D)
	$(hide) python $(word 2,$^) $< $@
timelm_gallery_targets := $(timelm_gallery_dir)/src/R.stamp $(call intermediates-dir-for,APPS,Gallery2)/package.apk
$(timelm_gallery_targets): $(timelm_gallery_manifest)
$(timelm_gallery_targets): override PRIVATE_ANDROID_MANIFEST := $(timelm_gallery_manifest)
