#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Align the archived resource layouts with VolumePanel.createSliders."""
import sys
from pathlib import Path
from xml.etree import ElementTree as ET

android = "http://schemas.android.com/apk/res/android"
ET.register_namespace("android", android)
attr = "{" + android + "}"


def find(root, name, tag):
    node, = (n for n in root.iter() if n.get(attr + "id") == "@+id/" + name)
    if node.tag != tag:
        raise ValueError("Unexpected type of volume control " + name)
    return node


def layouts(source, output):
    output.mkdir()
    panel = ET.parse(source / "layout/oppo_volume_adjust.xml")
    visible = find(panel, "visible_panel", "LinearLayout")
    sliders = find(visible, "slider_group", "LinearLayout")
    sliders.set(attr + "layout_height", "wrap_content")
    sliders.set(attr + "minHeight", "69dp")
    # The archived layouts put both controls in the panel. This revision
    # of the JAR binds and toggles a separate pair per stream.
    buttons = [find(visible, name, "ImageView")
               for name in ("expand_button_divider", "expand_button")]
    for button in buttons:
        visible.remove(button)
    panel.write(output / "panel.xml", encoding="utf-8", xml_declaration=True)
    for folder in ("layout", "layout-sw720dp"):
        row = ET.parse(source / folder / "oppo_volume_adjust_item.xml")
        root = row.getroot()
        root.set(attr + "layout_height", "wrap_content")
        root.set(attr + "gravity", "center_vertical")
        seek = find(row, "oppo_seekbar", "SeekBar")
        seek.tag = "android.widget.OppoSeekBar"
        seek.set(attr + "layout_width", "0dp")
        seek.set(attr + "layout_weight", "1")
        root.extend(buttons)
        row.write(output / (folder + ".xml"), encoding="utf-8", xml_declaration=True)


if __name__ == "__main__":
    layouts(Path(sys.argv[1]), Path(sys.argv[2]))
