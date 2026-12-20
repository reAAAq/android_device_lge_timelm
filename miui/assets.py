#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Stage a bounded set of unmodified PatchROM assets outside the repository."""
import os
import shutil
from pathlib import Path

work = Path(os.environ['WORK'])
donor = work / 'patchrom/miui'
dest = work / 'overlay/vendor/timelm-miui'
dest.mkdir(parents=True, exist_ok=True)


def copy(src, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    if not target.is_file() or src.read_bytes() != target.read_bytes():
        shutil.copyfile(src, target)


def stage_tree(src, target):
    for path in sorted(src.rglob('*')):
        if path.is_file():
            copy(path, target / path.relative_to(src))


stage_tree(donor / 'src/frameworks/miui/overlay/frameworks/base', dest / 'overlay/frameworks/base')
for path in ['framework/framework-miui-res.apk', 'framework/miui-framework.jar',
             'etc/permissions/miui-framework.xml', 'lib/libjni_resource_drm.so',
             'lib/libshell.so', 'lib/libshell_jni.so', 'lib/libshellservice.so',
             'xbin/shelld', 'media/bootanimation.zip']:
    copy(donor / 'system' / path, dest / path)
for path in ['etc/license', 'media/theme', 'media/wallpaper', 'media/lockscreen']:
    stage_tree(donor / 'system' / path, dest / path)
for app in ['MiuiHome', 'MiuiSystemUI', 'Settings', 'ThemeManager']:
    apk = Path('app') / (app + '.apk')
    copy(donor / 'system' / apk, dest / apk)
copy(Path(__file__).with_name('prebuilts.mk'), dest / 'Android.mk')
