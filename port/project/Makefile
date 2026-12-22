# SPDX-License-Identifier: Apache-2.0
local-zip-file := stockrom.zip
local-out-zip-file := MIUI_timelm.zip
local-density := XXHDPI
local-phone-apps := Bluetooth BluetoothExt Camera2 CertInstaller KeyChain \
    LatinIME PacProcessor PicoTts PrintSpooler WAPPushManager
local-phone-priv-apps := BackupRestoreConfirmation \
    ExternalStorageProvider FusedLocation InputDevices OneTimeInitializer \
    ProxyHandler SharedStorageBackup Shell
local-pre-zip := local-search
include $(PORT_BUILD)/porting.mk

local-search:
	mv $(ZIP_DIR)/system/app/QuickSearchBox.apk $(ZIP_DIR)/system/priv-app/
