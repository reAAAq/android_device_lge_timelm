#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check the native KitKat camera, launcher and rear HAL."""
from pathlib import Path
from zipfile import ZipFile
import sys

system = Path(sys.argv[1])
with ZipFile(system / 'app/Camera2.apk') as apk:
    manifest = apk.read('AndroidManifest.xml')
    for name in ('com.android.camera2', 'android.intent.category.LAUNCHER',
                 'android.media.action.IMAGE_CAPTURE', 'android.media.action.STILL_IMAGE_CAMERA',
                 'android.media.action.STILL_IMAGE_CAMERA_SECURE'):
        if name.encode('utf-16le') not in manifest:
            sys.exit('Camera2.apk missing ' + name)
    if b'Lcom/android/camera/CameraActivity;' not in apk.read('classes.dex'):
        sys.exit('Camera2.apk missing CameraActivity')
gallery = system / 'app/Gallery2.apk'
if gallery.exists():
    with ZipFile(gallery) as apk:
        # Gallery2 retains a DEFAULT-only CameraLauncher shortcut for upgrades.
        manifest = apk.read('AndroidManifest.xml')
        for action in ('IMAGE_CAPTURE', 'STILL_IMAGE_CAMERA'):
            if ('android.media.action.' + action).encode('utf-16le') in manifest:
                sys.exit('Gallery2 also handles ' + action)
for path in ['lib/hw/camera.timelm.so', 'etc/permissions/android.hardware.camera.xml',
             'etc/timelm-camera/launch', 'etc/timelm-camera/worker', 'etc/timelm-camera/props.bin',
             'lib/libjni_eglfence.so', 'lib/libjni_mosaic.so', 'lib/libjni_tinyplanet.so', 'lib/libjni_filtershow_filters.so']:
    if not (system / path).stat().st_size:
        sys.exit('Missing camera dependency ' + path)
print('PASS standalone camera and HAL')
