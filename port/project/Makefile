# SPDX-License-Identifier: Apache-2.0
local-zip-file := stockrom.zip
local-out-zip-file := MIUI_timelm.zip
local-density := XXHDPI
local-miui-modified-apps := miuisystem
local-phone-apps := Bluetooth BluetoothExt Camera2 CertInstaller HTMLViewer KeyChain \
    LatinIME PacProcessor PicoTts PrintSpooler UserDictionaryProvider WAPPushManager
local-phone-priv-apps := BackupRestoreConfirmation DefaultContainerService \
    ExternalStorageProvider FusedLocation InputDevices OneTimeInitializer \
    ProxyHandler SharedStorageBackup Shell VpnDialogs
local-pre-zip := local-search
include $(PORT_BUILD)/porting.mk

local-search:
	mv $(ZIP_DIR)/system/app/QuickSearchBox.apk $(ZIP_DIR)/system/priv-app/
