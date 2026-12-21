#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Match the resource layouts to the bundled OPPO widget classes."""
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
    # The framework sets the system stream's title and accessibility
    # label from this missing string. Its original ID now means "Copied".
    for folder, label in (("values", "System sounds"), ("values-zh-rCN", "系统音量"),
                          ("values-zh-rHK", "系統音量"), ("values-zh-rTW", "系統音量")):
        text = (source / folder / "oppo_strings.xml").read_text()
        if text.count("</resources>") != 1 or "oppo_volume_system_description" in text:
            raise ValueError("Unexpected system volume labels")
        entry = '<string name="oppo_volume_system_description">' + label + '</string>'
        (output / (folder + ".xml")).write_text(text.replace("</resources>", entry + "</resources>"))
    # The list header class wires a voice listener unconditionally.
    # Reuse the regular search action and leave visibility to the caller.
    header = ET.parse(source / "layout/oppo_search_view_list_header.xml")
    search = ET.parse(source / "layout/oppo_search_view.xml")
    voice = find(search, "search_voice_btn", "ImageView")
    if voice.get(attr + "visibility") != "gone":
        raise ValueError("Unexpected OPPO voice button visibility")
    find(header, "search_plate", "LinearLayout").append(voice)
    header.write(output / "search.xml", encoding="utf-8", xml_declaration=True)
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
