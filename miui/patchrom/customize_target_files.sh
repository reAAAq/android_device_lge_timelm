#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
set -eu
cd out/target_files
cmp BOOTABLE_IMAGES/boot.img ../ZIP/boot.img
# The legacy template contains a different handset's recovery image.
rm -f BOOTABLE_IMAGES/recovery.img
cat > META/misc_info.txt <<EOF
recovery_api_version=3
blocksize=131072
boot_size=100663296
system_size=1192992768
tool_extensions=.
EOF
# Preserve package identity when updating from the early timelm builds.
sed -i '/^name="MiuiHome.apk"/s|security/shared|security/platform|g' META/apkcerts.txt
test "$(find SYSTEM/app -name '*.apk' | wc -l)" -eq 69
test -z "$(find DATA -name '*.apk' -print -quit)"
test -s SYSTEM/lib/libshellservice.so
test -s SYSTEM/xbin/shelld
grep -qx ro.product.mod_device=timelm SYSTEM/build.prop
# MiCode installd writes optimized system APKs to /data/dalvik-cache.
# Select the same directory in CM9 libdex before zygote starts.
if grep -q '^dalvik.vm.dexopt-data-only=' SYSTEM/build.prop; then
    sed -i 's/^dalvik.vm.dexopt-data-only=.*/dalvik.vm.dexopt-data-only=1/' SYSTEM/build.prop
else
    echo 'dalvik.vm.dexopt-data-only=1' >> SYSTEM/build.prop
fi
