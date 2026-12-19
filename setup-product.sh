#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Run from the top of gb-release-7.2. The cyanogen_* shortcut in
# build/core/product_config.mk looks only in vendor/cyanogen/products.
set -eu
product=device/lge/timelm/cyanogen_timelm.mk
directory=vendor/cyanogen/products
entry=$directory/cyanogen_timelm.mk
if [ ! -f "$product" ] || [ ! -f "$directory/common_full.mk" ] || [ ! -f build/envsetup.sh ]; then
    echo 'Run this from the root of a CM7 tree containing device/lge/timelm.' >&2
    exit 1
fi
if [ -e "$entry" ] || [ -L "$entry" ]; then
    if [ "$entry" -ef "$product" ]; then exit 0; fi
    echo "Refusing to replace an existing product definition at $entry." >&2
    exit 1
fi
ln -s "../../../$product" "$entry"
echo "Registered $entry"
