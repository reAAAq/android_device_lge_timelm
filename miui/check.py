#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""M2 host preflight. Never opens the device or writes a partition."""
import os
import re
import subprocess
import xml.etree.ElementTree as ET
from functools import lru_cache
from pathlib import Path
from zipfile import ZipFile

from verify import check_dex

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
    # AAPT can leave a resource ID with no value after filtering density
    # buckets. A reference in a style still compiles in that case.
    for package, table in [('android', config), ('miui', resources)]:
        missing = re.findall(r'INVALID TYPE CONFIG FOR RESOURCE (0x\w+)', table)
        require(not missing, f'{package} resources without values {missing}')
    for name in ['ab_tab_bg', 'ab_tab_divider', 'dialog_button_bottom_holo_light',
                 'dialog_button_bottom_holo_dark']:
        require(re.search(r'resource \w+ android:drawable/' + name + r':', config),
                'missing MIUI drawable ' + name)
    icons = re.search(r'resource \w+ android:array/config_statusBarIcons: <bag>(.*?)\n +resource ', config, re.S)
    require(icons and all(s in icons[1] for s in ('"privacy_mode"', '"call_record"')), 'MIUI status slots')
    require(not (system / 'framework/headers.jar').exists(), 'compile-only signatures in system')
    print('PASS MIUI resource ID 0x06 and Android status bar overlay')


@lru_cache(None)
def library(name):
    path = system / name if '/' in name else system / 'lib' / name
    data = path.read_bytes()
    require(data[:6] == b'\x7fELF\x01\x01' and data[18:20] == b'\x28\x00', name)
    output = subprocess.check_output(['readelf', '--dyn-syms', '--wide', '-d', path],
                                     env=dict(os.environ, LC_ALL='C'), text=True)
    deps = re.findall(r'\(NEEDED\).*?\[(.*?)\]', output)
    provided, required = set(), set()
    for row in output.splitlines():
        entry = row.split()
        if len(entry) < 8 or not entry[0].rstrip(':').isdigit():
            continue
        binding, visibility, index, symbol = entry[4:8]
        if index == 'UND':
            if binding == 'GLOBAL':
                required.add(symbol)
        elif binding in ['GLOBAL', 'WEAK'] and visibility in ['DEFAULT', 'PROTECTED']:
            provided.add(symbol)
    return deps, provided, required


def check_native():
    # ICS resolves against direct dependencies. A symbol match alone
    # cannot verify the behavior of a JNI implementation.
    for name in ['libjni_resource_drm.so', 'libshell.so', 'libshell_jni.so',
                 'libshellservice.so', 'xbin/shelld']:
        deps, exports, imports = library(name)
        require(deps and imports, 'missing dynamic table for ' + name)
        missing = imports - exports.union(*(library(dep)[1] for dep in deps))
        require(not missing, f'{name} unresolved symbols {sorted(missing)}')
        print('PASS', name, len(imports), 'required ARM symbols')


def check_image():
    paths = ['build.prop', 'etc/permissions/miui-framework.xml', 'media/theme/default/icons',
             'media/theme/default/lockscreen', 'media/bootanimation.zip', 'app/SettingsProvider.apk',
             'lib/hw/hwcomposer.timelm.so', 'lib/hw/gralloc.timelm.so']
    paths += ['framework/' + name for name in ['framework.jar', 'services.jar', 'android.policy.jar',
              'framework-res.apk', 'framework-miui-res.apk', 'miui-framework.jar', 'timelm-miui.jar']]
    paths += ['app/' + name + '.apk' for name in apps]
    paths += ['lib/libshellservice.so', 'xbin/shelld']
    for rel in paths:
        data = subprocess.check_output(['debugfs', '-R', 'cat /' + rel, product / 'system.img'],
                                       stderr=subprocess.PIPE)
        require(data and data == (system / rel).read_bytes(), 'system.img contents ' + rel)
    print('PASS', len(paths), 'files matched inside the raw ext4 image')


if __name__ == '__main__':
    subprocess.run(['python3', here.parent / 'tools/check-product.py', product], check=True)
    check_sdk()
    check_packages()
    check_native()
    check_dex.check(product)
    check_image()
