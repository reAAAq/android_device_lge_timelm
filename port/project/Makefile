# SPDX-License-Identifier: Apache-2.0
local-zip-file := stockrom.zip
local-out-zip-file := timelm.zip
local-density := XHDPI
local-phone-apps := ApplicationsProvider BackupRestoreConfirmation Bluetooth Camera \
    CertInstaller DefaultContainerService DrmProvider HTMLViewer InputDevices \
    KeyChain LatinIME PicoTts SharedStorageBackup UserDictionaryProvider WAPPushManager
local-rewrite-skia-lib := false
local-pre-zip := timelm-metadata
otabase := timelm
include $(PORT_BUILD)/porting.mk

# apktool 1.5 needs more heap for the merged CM classes. Fail immediately
# if a metadata or signing subcommand fails in the legacy shell recipe.
APKTOOL := $(TOOL_DIR)/apktool -JXmx1024m $(APK_VERBOSE)
BUILD_TARGET_FILES := /bin/bash -e $(TOOL_DIR)/build_target_files.sh

.PHONY: timelm-metadata
timelm-metadata:
	@test "$(words $(MIUIAPPS))" = 57
	@mkdir -p metadata
	@cp recovery.fstab metadata/
	@: >metadata/linkinfo.txt
	@cd $(ZIP_DIR) && find system \( -type d -printf '%p/\n' \) -o \( ! -type d -print \) | LC_ALL=C sort | fs_config > ../../metadata/filesystem_config.txt
	@for app in $(local-phone-apps) BarcodeScanner; do \
	  echo "name=\"$$app.apk\" certificate=\"PRESIGNED\" private_key=\"\""; \
	done >metadata/apkcerts.txt
	@echo 'name="framework-res.apk" certificate="build/target/product/security/platform.x509.pem" private_key="build/target/product/security/platform.pk8"' >>metadata/apkcerts.txt
