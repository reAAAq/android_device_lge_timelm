#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Keep the public OPPO themes at the IDs used by the archived APKs."""
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET


def align(source, output):
    public = source / "build/res-build/oppo-framework-res/res/values/oppo_public.xml"
    smali = source / "smali/color/framework.jar.out/smali/oppo/R$style.smali"
    ids = {name: int(value, 16) for name, value in
           re.findall(r" (\w+):I = (0xc03[0-9a-f]{4})\b", smali.read_text())}
    tree = ET.parse(public)
    styles = tree.findall("./public[@type='style']")
    old = {int(x.get("id"), 16): x.get("name") for x in styles}
    # The exported style names use dots in XML and underscores in R.
    fixed = {ids[n]: v for v in old.values() if (n := v.replace(".", "_")) in ids}
    if (fixed.get(0x0c030002) != "Theme.OPPO" or
            fixed.get(0x0c030011) != "Widget.OPPO.ActionBar" or
            len(fixed) != 38 or not fixed.keys() <= old.keys()):
        raise ValueError("unexpected OPPO style ABI")
    # Preserve unrelated assignments whenever possible. Only move entries
    # displaced by one of the names the vendor exported.
    result = dict(fixed)
    for number, name in old.items():
        if number not in result and name not in result.values():
            result[number] = name
    free = sorted(set(old) - set(result))
    displaced = [name for name in old.values() if name not in result.values()]
    result.update(zip(free, displaced))
    if sorted(old.values()) != sorted(result.values()) or len(styles) != len(result):
        raise ValueError("lost a style while assigning vendor IDs")
    for node in styles:
        node.set("name", result[int(node.get("id"), 16)])
    tree.write(output, encoding="utf-8", xml_declaration=True)
    print("Pinned", len(fixed), "OPPO styles for the prebuilt applications")


if __name__ == "__main__":
    align(Path(sys.argv[1]), Path(sys.argv[2]))
