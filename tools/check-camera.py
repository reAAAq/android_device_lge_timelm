#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check the native KitKat camera, launcher and rear HAL."""
from pathlib import Path
from zipfile import ZipFile
from xml.etree import ElementTree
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
# An unsupported quality triggers a fatal CHECK while Zygote preloads
# MediaProfiles, before the camera application can report the problem.
profiles = ElementTree.parse(system / 'etc/media_profiles.xml')
library = (system / 'lib/libmedia.so').read_bytes()
qualities = set()
for profile in profiles.findall('./CamcorderProfiles/EncoderProfile'):
    quality = profile.attrib['quality']
    if quality.encode('ascii') + b'\0' not in library:
        sys.exit('Unsupported CamcorderProfile quality ' + quality)
    qualities.add(quality)
if 'vga' not in qualities or not any(q.startswith('timelapse') for q in qualities):
    sys.exit('Missing main camera recording profile')
print('PASS standalone camera, HAL and recording profiles')
