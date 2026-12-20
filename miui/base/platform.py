#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Connect the additional boot types to the source build and Dalvik."""
import os
from pathlib import Path

base = Path(os.environ['CM9'])
stage = Path(os.environ['WORK']) / 'overlay'


def emit(rel, text):
    path = stage / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


# MiuiResources overrides newTheme and subclasses Theme inside the platform.
# Keep both closed to SDK clients, as in API 15. Generate the SDK view from
# the merged source so every other declaration follows the actual runtime.
resources = 'android/content/res/Resources.java'
framework = Path('frameworks/base')
sdk = (stage / framework / 'core/java' / resources).read_text()
for declaration in ('class Theme {', 'Theme newTheme() {'):
    internal = 'public ' + declaration
    public = 'public final ' + declaration
    if sdk.count(internal) != 1 or public not in (base / framework / 'core/java' / resources).read_text():
        raise ValueError('Unexpected theme declaration: ' + declaration)
    sdk = sdk.replace(internal, public)
emit(framework / 'miui-sdk' / resources, sdk)

for module in ['', 'policy', 'services/java', 'cmds/pm',
               'packages/SettingsProvider', 'packages/VpnDialogs']:
    rel = Path('frameworks/base') / module / 'Android.mk'
    text = (base / rel).read_text()
    target = 'BUILD_PACKAGE' if module.startswith('packages/') else 'BUILD_JAVA_LIBRARY'
    marker = 'include $(' + target + ')'
    if marker not in text:
        raise ValueError(rel)
    add = 'LOCAL_CLASSPATH += vendor/timelm-miui/headers.jar\n'
    text = text.replace(marker, add + marker, 1)
    if not module:
        # ICS droiddoc drops LOCAL_CLASSPATH when it builds the list of
        # non-host libraries. Its static inputs are relative to LOCAL_PATH.
        docs = 'LOCAL_STATIC_JAVA_LIBRARIES += ../../vendor/timelm-miui/headers.jar\n'
        docs += (f'LOCAL_SRC_FILES := $(subst core/java/{resources},'
                 f'miui-sdk/{resources},$(LOCAL_SRC_FILES))\n')
        text = text.replace('include $(BUILD_DROIDDOC)', docs + 'include $(BUILD_DROIDDOC)')
    emit(rel, text)

rc = 'system/core/rootdir/init.rc'
original = (base / rc).read_text()
last = ':/system/framework/filterfw.jar\n'
if original.count(last) != 1:
    raise ValueError('unexpected CM9 boot class path')
emit(rc, original.replace(last, last.rstrip() + ':/system/framework/timelm-miui.jar\n'))

# The PatchROM xbin directory ends at offset 4092. ICS make_ext4fs
# reserves a dummy entry but writes its header across the block boundary.
# Extend the final real entry instead, as add_dentry does between blocks.
contents = Path('system/extras/ext4_utils/contents.c')
text = (base / contents).read_text()
start = text.index('/* include size of the dentry used to pad')
end = text.index('return len;', start)
text = text[:start] + text[end:]
start = text.index('dentry = (struct ext4_dir_entry_2 *)(data + offset);')
end = text.index('return inode_num;', start)
if 'dentry->rec_len = len - offset;' not in text[start:end] or end - start > 300:
    raise ValueError('unexpected make_ext4fs directory padding')
emit(contents, text[:start] + 'dentry->rec_len += len - offset;\n\n\t' + text[end:])

# A temporary sp<IBinder> can release JavaBBinder's global reference before
# the VM consumes the JNI result. Local services need a caller-owned local
# reference, just as the remote proxy branch already returns.
binder = framework / 'core/jni/android_util_Binder.cpp'
text = (base / binder).read_text()
start = text.index('jobject javaObjectForIBinder(')
end = text.index('AutoMutex _l(mProxyLock);', start)
local = text[start:end]
if local.count('return object;') != 1 or 'JavaBBinder*' not in local:
    raise ValueError('unexpected local Binder conversion')
emit(binder, text[:start] + local.replace('return object;',
                                         'return env->NewLocalRef(object);') + text[end:])
