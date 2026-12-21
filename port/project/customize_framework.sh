#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
set -eu
if [ "$2" = out/android.policy ]; then
    # add_miui_smail.sh has now supplied the vendor implementation.
    impl=com/android/internal/policy/impl
    grep -Fqx ".method public onScreenTurnedOn(L${impl}/KeyguardViewManager\$ShowListener;)V" \
        "$2/smali/$impl/MiuiKeyguardViewMediator.smali" || {
        echo "Missing MIUI keyguard screen-on callback" >&2
        exit 1
    }
    exit 0
fi
[ "$2" = out/framework ] || exit 0
python - <<'PY'
import os
for sibling in ("out/telephony-common", "framework_ext.jar.out"):
    assert os.path.isdir(sibling + "/smali")
    for root, dirs, files in os.walk(sibling + "/smali"):
        for name in files:
            other = os.path.join(root, name).replace(sibling + "/", "out/framework/", 1)
            if os.path.isfile(other):
                os.remove(other)
PY
