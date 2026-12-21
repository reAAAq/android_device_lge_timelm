#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Retry GlassBoard's exact RGBA/depth request without multisampling."""
from pathlib import Path
import re
import sys

path = Path(sys.argv[1]) / "com/oppo/LockScreenGlassBoard/MsSurfaceView$1.smali"
text = path.read_text()
begin = text.index(".method public chooseConfig(")
end = text.index(".end method", begin)
method = text[begin:end]
table = method.split(".array-data 4\n", 1)[1].split(".end array-data", 1)[0]
attrs = [int(value, 0) for value in table.split()]
if (attrs != [0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3025, 16,
              0x3026, 0, 0x3020, 4, 0x3032, 1, 0x3031, 4, 0x3038]
        or ".locals 6" not in method or method.count("    return-object v0") != 1):
    raise SystemExit("Unexpected GlassBoard EGL attributes or register layout")
invoke, = re.findall(r"^    invoke-interface/range \{v0 \.\. v5\}, .*->eglChooseConfig\(.*\)Z$",
                     method, re.M)
# Keep the original choice when available. timelm imports single-sample
# buffers, so the stock chooser returns null for EGL_SAMPLE_BUFFERS=1.
# Terminate the list before that pair, leaving all earlier constraints intact.
retry = """    if-nez v0, :timelm_config
    const/16 v0, 0x3038
    const/16 v1, 0xe
    aput v0, v2, v1
    move-object v0, p1
    move-object v1, p2
""" + invoke + """
    const/4 v0, 0x0
    aget-object v0, v3, v0
    :timelm_config
    return-object v0"""
path.write_text(text[:begin] + method.replace("    return-object v0", retry) + text[end:])
