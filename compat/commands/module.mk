# SPDX-License-Identifier: Apache-2.0
include $(CLEAR_VARS)
LOCAL_MODULE := timelm-pm
LOCAL_MODULE_TAGS := optional
LOCAL_SRC_FILES := compat/commands/TimelmPm.java
LOCAL_JAVA_LIBRARIES := pm
include $(BUILD_JAVA_LIBRARY)
