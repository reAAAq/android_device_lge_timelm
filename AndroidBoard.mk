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

# Keep the framework checkout untouched. Scope the driver policy to Loader.o.
timelm_egl_loader := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libEGL_intermediates/EGL/Loader.o
$(timelm_egl_loader): $(TARGET_DEVICE_DIR)/AndroidBoard.mk $(TARGET_DEVICE_DIR)/compat/graphics/egl-routing.h
$(timelm_egl_loader): override PRIVATE_DEBUG_CFLAGS += -include $(TARGET_DEVICE_DIR)/compat/graphics/egl-routing.h

# Only the SystemUI javac input list is eligible for the Canvas selection.
timelm_systemui := $(call intermediates-dir-for,APPS,SystemUI,,COMMON)/classes-full-debug.jar
$(timelm_systemui): $(TARGET_DEVICE_DIR)/compat/graphics/systemui-javac
$(timelm_systemui): TARGET_JAVAC := $(TARGET_DEVICE_DIR)/compat/graphics/systemui-javac

# The API 15 build does not invalidate the JNI stubs on a board flag change.
timelm_view_jni := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES/libandroid_runtime_intermediates
# A display list can outlive the Java Bitmap, Shader, Path or ColorFilter.
# All corresponding destructors must use the same HWUI resource cache.
timelm_hwui_objects := $(addprefix $(timelm_view_jni)/android_view_,GLES20Canvas.o HardwareRenderer.o)
timelm_hwui_objects += $(addprefix $(timelm_view_jni)/android/graphics/,Bitmap.o Path.o Shader.o ColorFilter.o)
$(timelm_hwui_objects): $(addprefix $(TARGET_DEVICE_DIR)/,BoardConfig.mk AndroidBoard.mk)

# GLES20Canvas is preloaded in Zygote. Decide eligibility once per app process.
timelm_framework := $(call intermediates-dir-for,JAVA_LIBRARIES,framework,,COMMON)/classes-full-debug.jar
$(timelm_framework): $(TARGET_DEVICE_DIR)/compat/graphics/hwui-javac
$(timelm_framework): TARGET_JAVAC := $(TARGET_DEVICE_DIR)/compat/graphics/hwui-javac

# Build temporary inputs for the API 15 queue, keeping framework files pristine.
timelm_gfx := $(TARGET_DEVICE_DIR)/compat/graphics
timelm_objs := $(TARGET_OUT_INTERMEDIATES)/SHARED_LIBRARIES
timelm_fb := $(timelm_objs)/libui_intermediates
timelm_gui := $(timelm_objs)/libgui_intermediates
timelm_dh := $(timelm_objs)/libsurfaceflinger_intermediates/DisplayHardware
timelm_fbh := $(timelm_fb)/timelm-framebuffer.h
$(timelm_fbh): frameworks/base/include/ui/FramebufferNativeWindow.h $(TARGET_DEVICE_DIR)/AndroidBoard.mk
	@mkdir -p $(dir $@)
	@sed 's/^#define NUM_FRAME_BUFFERS  *2$$/#define NUM_FRAME_BUFFERS 3/' $< >$@
	@grep -q '^#define NUM_FRAME_BUFFERS 3$$' $@
$(timelm_fb)/FramebufferNativeWindow.o $(timelm_dh)/DisplayHardware.o: $(timelm_fbh)
$(timelm_fb)/FramebufferNativeWindow.o $(timelm_dh)/DisplayHardware.o: override PRIVATE_DEBUG_CFLAGS += -include $(timelm_fbh)
$(timelm_fb)/FramebufferNativeWindow.o: $(timelm_gfx)/queue-cxx
$(timelm_fb)/FramebufferNativeWindow.o: override PRIVATE_CXX := $(timelm_gfx)/queue-cxx frameworks/base/libs/ui/FramebufferNativeWindow.cpp $(timelm_fb)/timelm-window.cpp $(TARGET_CXX) -Iframeworks/base/libs/ui
$(timelm_gui)/SurfaceTexture.o: $(timelm_gfx)/queue-cxx $(timelm_gfx)/queue.h $(TARGET_DEVICE_DIR)/AndroidBoard.mk
$(timelm_gui)/SurfaceTexture.o: override PRIVATE_CXX := $(timelm_gfx)/queue-cxx frameworks/base/libs/gui/SurfaceTexture.cpp $(timelm_gui)/timelm-queue.cpp $(TARGET_CXX) -Iframeworks/base/libs/gui -include $(timelm_gfx)/queue.h
