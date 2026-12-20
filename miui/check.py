#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""M2 host preflight. Never opens the device or writes a partition."""
import os
import re
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZipFile

import check_dex

here = Path(__file__).resolve().parent
work = Path(os.environ['WORK'])
out = work / 'out'
product = out / 'target/product/timelm'
system = product / 'system'
source = work / 'patchrom/miui/system'
apps = {'MiuiHome': 'com.miui.home', 'MiuiSystemUI': 'com.android.systemui',
        'MiuiSettings': 'com.android.settings', 'MiuiThemes': 'com.android.thememanager'}


def require(condition, reason):
    if not condition:
        raise SystemExit('FAIL ' + reason)


def check_sdk():
    obj = out / 'target/common/obj'
    reference = Path(os.environ['CM9']) / 'frameworks/base/api/current.txt'
    require((obj / 'PACKAGING/public_api.txt').read_bytes() == reference.read_bytes(),
            'public API differs from CM9')
    for target in ['checkapi-current', 'checkapi-last']:
        require((obj / 'PACKAGING' / (target + '-timestamp')).is_file(), target)
    stubs = obj / 'JAVA_LIBRARIES/android_stubs_current_intermediates/src'
    resources = (stubs / 'android/content/res/Resources.java').read_text().split()
    text = ' '.join(resources)
    require('public final class Theme' in text and
            'public final android.content.res.Resources.Theme newTheme()' in text,
            'theme API in generated SDK stubs')
    print('PASS CM9 public API and SDK theme declarations')


def aapt(*args):
    return subprocess.check_output([
        'bwrap', '--unshare-all', '--die-with-parent', '--ro-bind', os.environ['ROOTFS'], '/',
        '--proc', '/proc', '--dev', '/dev', '--tmpfs', '/tmp', '--ro-bind', out, '/mnt',
        '--clearenv', '--setenv', 'LD_LIBRARY_PATH', '/mnt/host/linux-x86/lib',
        '--chdir', '/mnt/target/product/timelm/system',
        '/mnt/host/linux-x86/bin/aapt', 'dump', *args
    ], text=True, errors='replace')


def check_packages():
    lib = ET.parse(system / 'etc/permissions/miui-framework.xml').find('library')
    require(lib is not None and lib.get('name') == 'miui-framework' and
            lib.get('file') == '/system/framework/miui-framework.jar', 'shared library')
    for stale in ['Trebuchet', 'Launcher2', 'SystemUI', 'Settings', 'ThemeManager', 'ThemeChooser']:
        require(not (system / 'app' / (stale + '.apk')).exists(), 'stale package ' + stale)
    for name, package in apps.items():
        rel = 'app/' + name + '.apk'
        info = aapt('badging', rel)
        require(f"package: name='{package}'" in info and "sdkVersion:'15'" in info and
                "uses-library:'miui-framework'" in info, rel)
        original = {'MiuiSettings': 'Settings', 'MiuiThemes': 'ThemeManager'}.get(name, name)
        with ZipFile(system / rel) as installed, ZipFile(source / 'app' / (original + '.apk')) as src:
            for entry in ('classes.dex', 'resources.arsc'):
                require(installed.read(entry) == src.read(entry), f'{rel} {entry}')
    print('PASS MIUI packages, API level, shared library and original app code/resources')
    resources = aapt('resources', 'framework/framework-miui-res.apk')
    require('id=6 packageCount=1 name=miui' in resources, 'MIUI resource namespace')
    config = aapt('--values', 'resources', 'framework/framework-res.apk')
    icons = re.search(r'resource \w+ android:array/config_statusBarIcons: <bag>(.*?)\n +resource ', config, re.S)
    require(icons and all(s in icons[1] for s in ('"privacy_mode"', '"call_record"')), 'MIUI status slots')
    require(not (system / 'framework/headers.jar').exists(), 'compile-only signatures in system')
    print('PASS MIUI resource ID 0x06 and Android status bar overlay')


def check_image():
    paths = ['build.prop', 'etc/permissions/miui-framework.xml', 'media/theme/default/icons',
             'media/theme/default/lockscreen', 'media/bootanimation.zip', 'app/SettingsProvider.apk',
             'lib/hw/hwcomposer.timelm.so', 'lib/hw/gralloc.timelm.so']
    paths += ['framework/' + name for name in ['framework.jar', 'services.jar', 'android.policy.jar',
              'framework-res.apk', 'framework-miui-res.apk', 'miui-framework.jar', 'timelm-miui.jar']]
    paths += ['app/' + name + '.apk' for name in apps]
    for rel in paths:
        data = subprocess.check_output(['debugfs', '-R', 'cat /' + rel, product / 'system.img'],
                                       stderr=subprocess.PIPE)
        require(data and data == (system / rel).read_bytes(), 'system.img contents ' + rel)
    print('PASS', len(paths), 'files matched inside the raw ext4 image')


if __name__ == '__main__':
    subprocess.run(['python3', here.parent / 'tools/check-product.py', product], check=True)
    check_sdk()
    check_packages()
    check_dex.check(product)
    check_image()
