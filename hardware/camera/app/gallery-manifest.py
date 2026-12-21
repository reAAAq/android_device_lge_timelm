#!/usr/bin/env python
# SPDX-License-Identifier: Apache-2.0
"""Keep the JB gallery, but let the dedicated package handle camera intents."""
import sys
import xml.etree.ElementTree as ET

ns = 'http://schemas.android.com/apk/res/android'
ET.register_namespace('android', ns)
tree = ET.parse(sys.argv[1])
app = tree.find('application')
removed = set()
for item in list(app):
    name = item.get('{%s}name' % ns, '')
    if name.startswith('com.android.camera.') and not name.endswith('.ProxyLauncher'):
        removed.add(name.rsplit('.', 1)[-1])
        app.remove(item)
if not {'CameraLauncher', 'CameraActivity', 'DisableCameraReceiver',
        'SecureCameraActivity'}.issubset(removed):
    sys.exit('Unexpected Gallery2 camera manifest')
tree.write(sys.argv[2], encoding='utf-8', xml_declaration=True)
