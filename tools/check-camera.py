#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check the final package, including the files extracted from PatchROM OTAs."""
from pathlib import Path
from zipfile import ZipFile
import sys

system = Path(sys.argv[1])
with ZipFile(system / 'app/Camera.apk') as apk:
    manifest = apk.read('AndroidManifest.xml')
    for name in ('com.android.camera', 'android.intent.category.LAUNCHER',
                 'android.media.action.IMAGE_CAPTURE', 'android.media.action.STILL_IMAGE_CAMERA',
                 'android.media.action.STILL_IMAGE_CAMERA_SECURE'):
        if name.encode('utf-16le') not in manifest:
            sys.exit('Camera.apk missing ' + name)
    if b'Lcom/android/camera/CameraActivity;' not in apk.read('classes.dex'):
        sys.exit('Camera.apk missing CameraActivity')
gallery = system / 'app/Gallery2.apk'
if gallery.exists():
    with ZipFile(gallery) as apk:
        if 'com.android.camera.CameraLauncher'.encode('utf-16le') in apk.read('AndroidManifest.xml'):
            sys.exit('Duplicate Gallery2 camera launcher')
for path in ['lib/hw/camera.timelm.so', 'etc/permissions/android.hardware.camera.xml',
             'etc/timelm-camera/launch', 'etc/timelm-camera/worker', 'etc/timelm-camera/props.bin',
             'lib/libjni_eglfence.so', 'lib/libjni_mosaic.so', 'lib/libjni_filtershow_filters.so']:
    if not (system / path).stat().st_size:
        sys.exit('Missing camera dependency ' + path)
print('PASS standalone camera and HAL')
