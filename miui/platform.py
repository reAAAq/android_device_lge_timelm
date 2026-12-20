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
        text = text.replace('include $(BUILD_DROIDDOC)', docs + 'include $(BUILD_DROIDDOC)')
    emit(rel, text)

rc = 'system/core/rootdir/init.rc'
original = (base / rc).read_text()
last = ':/system/framework/filterfw.jar\n'
if original.count(last) != 1:
    raise ValueError('unexpected CM9 boot class path')
emit(rc, original.replace(last, last.rstrip() + ':/system/framework/timelm-miui.jar\n'))
