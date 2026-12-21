#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Use the CM11 installd client, including its asynchronous reply poller."""
from pathlib import Path
from shutil import copyfile

rel = Path("smali/com/android/server/pm")
source = Path("cm/services") / rel
dest = Path("services.jar.out") / rel
for f in source.glob("Installer*.smali"):
    if f.name == "Installer.smali" or f.name.startswith("Installer$"):
        copyfile(f, dest / f.name)
main = dest / "Installer.smali"
text = main.read_text()
if "createUserData(Ljava/lang/String;IILjava/lang/String;)I" not in text:
    raise ValueError("Expected CM11 installd seinfo protocol")
# The upstream three-argument entry point uses the default seinfo.
main.write_text(text + """
.method public createUserData(Ljava/lang/String;II)I
    .locals 1
    const/4 v0, 0x0
    invoke-virtual {p0, p1, p2, p3, v0}, Lcom/android/server/pm/Installer;->createUserData(Ljava/lang/String;IILjava/lang/String;)I
    move-result v0
    return v0
.end method
""")
