#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Read back the actual PatchROM payload before signing the split OTA."""
from pathlib import Path
from zipfile import ZipFile
import re
import subprocess
import sys

import check
from verify.apps import APPS
from check import require

release = Path(sys.argv[1]).resolve()
system = release / 'system'
check.system = system
required = ['lib/' + name for name in (
    'libffmpeg_xm.so', 'libffplayer_jni.so', 'libjni_latinime.so',
    'liblocSDK_2.5OEM.so', 'libaudiofp.so', 'liblbesec.so', 'libphotocli.so',
    'libshellservice.so', 'libshell_jni.so', 'libshell.so', 'libjni_resource_drm.so')]
required += ['bin/installd', 'xbin/shelld', 'xbin/invoke-as']
for rel in required:
    deps, exports, imports = check.library(rel)
    require(imports and deps, rel)
    missing = imports - exports.union(*(check.library(d)[1] for d in deps))
    require(not missing, f'{rel} unresolved {sorted(missing)}')
print('PASS', len(required), 'native dependencies')

names = {p.stem for p in (check.source / 'app').glob('*.apk')}
require(names == set(APPS), 'MiCode package list changed')
with ZipFile(sys.argv[2]) as targets:
    require(not any(p.startswith('DATA/') and p.endswith('.apk') for p in targets.namelist()),
            'unexpected preinstall APK')
    require('BOOTABLE_IMAGES/recovery.img' not in targets.namelist(), 'foreign recovery')
    for app in APPS:
        rel = f'app/{app}.apk'
        with ZipFile(check.source / rel) as before, ZipFile(system / rel) as after:
            def payload(archive):
                return {n for n in archive.namelist()
                        if not n.endswith('/') and not n.startswith('META-INF/')}
            require(payload(before) == payload(after), rel + ' payload inventory')
            for name in payload(before):
                require(before.read(name) == after.read(name), rel + ' ' + name)
            require(any(re.match(r'META-INF/.*\.(RSA|DSA|EC)$', p) for p in after.namelist()),
                    'missing APK certificate ' + app)
    print('PASS 56 APK payloads and certificate presence')
    paths = required + [str(p.relative_to(system)) for p in (system / 'app').glob('*.apk')]
    paths += ['build.prop', 'lib/hw/gralloc.timelm.so', 'lib/hw/hwcomposer.timelm.so',
              'etc/permissions/miui-framework.xml', 'etc/weather_city.db',
              'etc/permission_config.json', 'etc/yellowpage.db', 'media/bootanimation.zip']
    paths += ['framework/' + f for f in ('framework.jar', 'services.jar', 'android.policy.jar',
              'timelm-miui.jar', 'miui-framework.jar', 'framework-res.apk', 'framework-miui-res.apk')]
    for name in paths:
        raw = subprocess.check_output(['debugfs', '-R', 'cat /' + name, release / 'system.img'],
                                      stderr=subprocess.PIPE)
        require(raw and raw == targets.read('SYSTEM/' + name), name + ' image mismatch')
    print('PASS', len(paths), 'files match signed target_files.zip in system.img')
