# SPDX-License-Identifier: Apache-2.0
# Run under the MiCode ics workspace after sourcing build/envsetup.sh.
# The base already contains the merged framework, policy and services jars.
# The wrapper marks those five compiled targets as old (-o) to avoid merging
# identical classes a second time through apktool.
local-zip-file := stockrom.zip
local-out-zip-file := timelm.zip
local-phone-apps := ApplicationsProvider BackupRestoreConfirmation Camera CertInstaller \
    DefaultContainerService DrmProvider HTMLViewer KeyChain LiveWallpapersPicker \
    PicoTts SharedStorageBackup UserDictionaryProvider WAPPushManager
local-rewrite-skia-lib := false
local-pre-zip := timelm-metadata
otabase := timelm
include $(PORT_BUILD)/porting.mk

# The ics shell script otherwise continues after failed metadata or signing.
BUILD_TARGET_FILES := /bin/bash -e $(TOOL_DIR)/build_target_files.sh

.PHONY: timelm-metadata
timelm-metadata:
	@test "$$(echo $(MIUIAPPS) | wc -w)" -eq 56
	@mkdir -p metadata
	@cp recovery.fstab metadata/
	@: > metadata/linkinfo.txt
	@cd $(ZIP_DIR) && find system \( -type d -printf '%p/\n' \) -o \( ! -type d -print \) | LC_ALL=C sort | fs_config > ../../metadata/filesystem_config.txt
	@for app in $(local-phone-apps) framework-res; do \
	  echo "name=\"$$app.apk\" certificate=\"PRESIGNED\" private_key=\"\""; \
	done > metadata/apkcerts.txt
