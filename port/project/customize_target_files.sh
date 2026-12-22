#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
cd out/target_files
cmp BOOTABLE_IMAGES/boot.img ../ZIP/boot.img
rm -f BOOTABLE_IMAGES/recovery.img
cat > META/misc_info.txt <<INFO
recovery_api_version=3
blocksize=131072
boot_size=100663296
system_size=1192992768
tool_extensions=.
INFO
# Zip staging cannot follow absolute links into a phone root. Restore
# exactly the CM product's links here, after replacing the app lists.
cd SYSTEM
# The prebuilt MIUI runtime expects the old two-argument AndroidRuntime::start.
# Use the matched CM binaries and supply MIUI's class path in the ramdisk.
for file in bin/app_process bin/dexopt bin/debuggerd bin/servicemanager lib/libselinux.so; do
    cp "$p/system/$file" "$file"
done
rm -f bin/{app_process,dexopt,debuggerd}_vendor lib/libselinux_orig.so
while read -r file; do
    if test -e "$file" || test -L "$file"; then exit 1; fi
    mkdir -p "$(dirname "$file")"
    cp -P "$p/system/$file" "$file"
done < <(cd "$p/system" && find . -type l)
# This branch ships a complete miuisystem.apk. Include timelm features
# before signing, keeping the original resource IDs and compiled classes.
features=assets/device_features/timelm.xml
mkdir -p assets/device_features
cp ../../../timelm.xml "$features"
zip -q app/miuisystem.apk "$features"
rm "$features"
rmdir assets/device_features assets
test -s app/Camera2.apk
test -s priv-app/MiuiHome.apk
test -s priv-app/MiuiKeyguard.apk
../../../keyguard priv-app/MiuiKeyguard.apk
test -s priv-app/MiuiSystemUI.apk
grep -qx ro.miui.ui.version.name=V7 build.prop
grep -qx ro.miui.ui.version.code=5 build.prop
grep -qx ro.product.mod_device=timelm build.prop
sed -i -e 's/^ro.product.locale.language=.*/ro.product.locale.language=zh/' \
    -e 's/^ro.product.locale.region=.*/ro.product.locale.region=CN/' build.prop
cd ..
# Slot updates never format userdata. Seed only the bundled MIUI data
# assets on first boot, without third-party data applications.
mkdir SYSTEM/etc/timelm-miui
cp -r DATA/miui/{cust,gallery,mms,yellowpage,precust_theme,videoplugins,resolves_miui.conf} SYSTEM/etc/timelm-miui/
# These four 32-bit libraries are bundled inside the APKs only.
# KitKat searches /system/lib for preinstalled system packages.
for lib in libkcmutil.so liblzma.so; do
    unzip -p SYSTEM/app/KingSoftCleaner.apk "lib/armeabi/$lib" >"SYSTEM/lib/$lib"
done
for lib in libxmpass_sdk_patcher.so xmpass_libweibosdkcore.so; do
    unzip -p SYSTEM/app/XMPass.apk "lib/armeabi-v7a/$lib" >"SYSTEM/lib/$lib"
done
# The CM manifest includes unrelated unit test and CTS keys. Sign the
# actual package set with the merged MiCode and product certificates.
python - <<'PY'
import os
import re
manifest = 'META/apkcerts.txt'
certs = {}
for line in open(manifest):
    item = re.match(r'name="([^"]+)" ', line)
    if item:
        certs[item.group(1)] = line
packages = set(f for _, _, files in os.walk('.') for f in files if f.endswith('.apk'))
with open(manifest, 'w') as out:
    for apk in sorted(packages):
        out.write(certs[apk])
PY
