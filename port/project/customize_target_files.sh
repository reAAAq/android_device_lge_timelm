#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
set -eu
cd out/target_files
# The CM package service passes seinfo as the fourth install argument.
# MiCode's prebuilt installer rejects it before creating provider data.
cp "$p/system/bin/installd" SYSTEM/bin/installd
cmp BOOTABLE_IMAGES/boot.img ../ZIP/boot.img
rm -f BOOTABLE_IMAGES/recovery.img
cat > META/misc_info.txt <<EOF
recovery_api_version=3
blocksize=131072
boot_size=100663296
system_size=1192992768
tool_extensions=.
EOF
test "$(find SYSTEM/app -name '*.apk' | wc -l)" -eq 72
test -s SYSTEM/app/Camera.apk
test -s SYSTEM/app/MiuiHome.apk
test -s SYSTEM/app/MiuiSystemUI.apk
test -s SYSTEM/framework/framework_ext.jar
test -s SYSTEM/xbin/shelld
test -s SYSTEM/lib/libshellservice.so
grep -qx ro.product.mod_device=timelm SYSTEM/build.prop
echo 'ro.miui.ui.version.code=3' >> SYSTEM/build.prop
echo 'ro.miui.ui.version.name=V5' >> SYSTEM/build.prop
# Keep optimized dex alongside the per-ROM package data.
sed -i '/^dalvik.vm.dexopt-data-only=/d' SYSTEM/build.prop
echo 'dalvik.vm.dexopt-data-only=1' >> SYSTEM/build.prop
# Follow the language used on the existing V4 install for a fresh profile.
sed -e 's/^ro.product.locale.language=.*/ro.product.locale.language=zh/' \
    -e 's/^ro.product.locale.region=.*/ro.product.locale.region=CN/' -i SYSTEM/build.prop
