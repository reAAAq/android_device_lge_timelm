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
while read -r file; do
    if test -e "$file" || test -L "$file"; then exit 1; fi
    mkdir -p "$(dirname "$file")"
    cp -P "$p/system/$file" "$file"
done < <(cd "$p/system" && find . -type l)
test -s app/Camera2.apk
test -s priv-app/MiuiHome.apk
test -s priv-app/MiuiKeyguard.apk
test -s priv-app/MiuiSystemUI.apk
grep -qx ro.miui.ui.version.name=V6 build.prop
grep -qx ro.product.mod_device=timelm build.prop
sed -i -e 's/^ro.product.locale.language=.*/ro.product.locale.language=zh/' \
    -e 's/^ro.product.locale.region=.*/ro.product.locale.region=CN/' build.prop
