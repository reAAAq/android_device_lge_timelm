#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Preserve the CM11 Dalvik fork protocol and skip the absent video editor."""
from pathlib import Path
from shutil import copyfile
import re

rel = Path("smali/com/android/internal/os")
source = Path("cm/framework2") / rel
dest = Path("framework2.jar.out") / rel
# This dalvik.system.Zygote requires the array of descriptors to close.
for f in source.glob("ZygoteConnection*.smali"):
    copyfile(f, dest / f.name)
name = "ZygoteInit.smali"
accessor = re.search(r"(?ms)^\.method static getServerSocketFileDescriptor\(\).*?^\.end method",
                     (source / name).read_text())
text = (dest / name).read_text()
if not accessor or "sServerSocket:Landroid/net/LocalServerSocket;" not in text:
    raise ValueError("Unexpected ZygoteInit socket")
if "getServerSocketFileDescriptor()" not in text:
    (dest / name).write_text(text + "\n" + accessor[0] + "\n")

preload = Path("framework.jar.out/unknown/preloaded-classes")
lines = [x for x in preload.read_text().splitlines()
         if not x.startswith("android.media.videoeditor.")]
preload.write_text("\n".join(lines) + "\n")

# Only the CM theme engine sends --refresh_theme. The MIUI font path
# belongs to ThemeManager and has no Typeface.recreateDefaults entry.
connection = dest / "ZygoteConnection.smali"
text = connection.read_text()
call = "    invoke-static {}, Landroid/graphics/Typeface;->recreateDefaults()V"
if text.count(call) != 1:
    raise ValueError("Unexpected CM font refresh callback")
connection.write_text(text.replace(call, "    nop"))
