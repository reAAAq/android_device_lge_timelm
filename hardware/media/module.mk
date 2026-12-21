# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := libstagefrighthw
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_SRC_FILES := hardware/media/plugin.cpp hardware/media/decoder.c
LOCAL_C_INCLUDES := frameworks/av/media/libstagefright/include frameworks/native/include/media/openmax
LOCAL_CONLYFLAGS := -std=gnu99
LOCAL_SHARED_LIBRARIES := libstagefright libstagefright_omx libstagefright_foundation libutils liblog
timelm_avc := frameworks/av/media/libstagefright/codecs/avc
timelm_encoder := $(call local-intermediates-dir)/TimelmAVCEncoder.cpp
$(timelm_encoder): $(timelm_avc)/enc/SoftAVCEncoder.cpp $(LOCAL_PATH)/hardware/media/level3.awk
	@mkdir -p $(dir $@)
	$(hide) awk -f $(word 2,$^) $< > $@.tmp && mv $@.tmp $@
LOCAL_GENERATED_SOURCES := $(timelm_encoder)
LOCAL_C_INCLUDES += frameworks/native/include/media/hardware $(timelm_avc)/enc \
    $(timelm_avc)/enc/src $(timelm_avc)/enc/include $(timelm_avc)/common/include $(timelm_avc)/common
LOCAL_CPPFLAGS := -DOSCL_IMPORT_REF= -DOSCL_UNUSED_ARG= -DOSCL_EXPORT_REF= \
    -DSoftAVCEncoder=TimelmAVCEncoder
LOCAL_STATIC_LIBRARIES := libstagefright_avcenc
LOCAL_SHARED_LIBRARIES += libstagefright_avc_common libstagefright_enc_common libui
include $(BUILD_SHARED_LIBRARY)
