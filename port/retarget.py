#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Resolve inlined OPPO resource IDs against this port's aapt output."""
import sys
from pathlib import Path
import re


# Only explicit, type-preserving renames from the pinned widget library.
WIDGET_NAMES = {
    ("attr", "oppoScrollingTabContainerViewStyle"): "OppoScrollingTabContainerViewStyle",
    ("attr", "oppoPagerTabStripStyle"): "OppoPagerTabStripStyle",
    ("attr", "oppoOptionMenuBarStyle"): "OppoOptionMenuBarStyle",
    ("id", "oppo_listview_scrollchoice_checkbox"): "oppolistview_scrollchoice_checkbox",
    ("id", "oppo_search_src_voice"): "search_voice_btn",
    ("id", "expand_divider"): "expand_button_divider",
    ("style", "Animation_OPPO_TextMagnifier_Popup"): "oppo_text_magnifier_popup",
    ("style", "Animation_OPPO_OppoTouchSearchView_PopupWindow"): "OppoTouchSearch_PopupWindow_Animation",
    ("drawable", "oppo_alertdialog_content_full_background"): "oppo_popup_alertdialog_content_full",
    ("drawable", "oppo_divider_horizontal_default"): "oppo_divider_horizontal_dark_opaque",
}
for suffix in ("", "_left", "_right", "_middle"):
    WIDGET_NAMES["drawable", "oppo_optionmenubar_major_btn" + suffix] = (
        "oppo_option_menu_bar_major_btn" + suffix)


def bindings(smali, generated):
    values = {}
    kind = None
    for line in generated.read_text().splitlines():
        header = re.search(r'class (\w+) *\{', line)
        if header:
            kind = header[1]
        item = re.search(r' int (\w+)\s*=\s*(0x[0-9a-fA-F]+);', line)
        if item:
            values[kind, item[1]] = int(item[2], 16)
    mapping = {}
    missing = []
    for file in sorted(smali.glob("R$*.smali")):
        kind = file.stem.split("$")[1]
        if kind == "styleable":
            continue
        for key, raw in re.findall(r' (\w+):I = (0x[0-9a-f]+)', file.read_text()):
            old = int(raw, 16)
            if old >> 24 != 12:
                continue
            new = values.get((kind, key))
            if new is None and (kind, key) in WIDGET_NAMES:
                new = values[kind, WIDGET_NAMES[kind, key]]
            # The archive dropped the oppo_ prefix from the locale patterns.
            # Bind by name, since two inserted entries shifted only some IDs.
            if (new is None and kind == "string" and key.startswith("oppo_")
                    and re.search(r"_(ymd|dmy|mdy|wday)(_|$)|^oppo_wday_", key)):
                new = values[kind, key[5:]]
            if new is None:
                missing.append(key)
            elif old != new:
                mapping[old] = new
    return mapping, missing

def seekbar_resources(root):
    # The old OPPO IDs now refer to shortcut animation and selector inset.
    # Use the same overlayable Android resources that CM AudioService reads.
    seek = root / "oppo-framework.jar.out/smali/android/widget/OppoSeekBar.smali"
    internal = root / "framework.jar.out/smali/com/android/internal"
    source = seek.read_text()
    for kind, name, old in (("bool", "config_safe_media_volume_enabled", "0xc0c0408"),
                            ("integer", "config_safe_media_volume_index", "0xc0d0419")):
        symbols = (internal / ("R$" + kind + ".smali")).read_text()
        resource, = re.findall(r" " + name + r":I = (0x[0-9a-f]+)", symbols)
        key = "const v1, " + old
        if source.count(key) != 1:
            raise ValueError("Unknown OPPO seek bar resources")
        source = source.replace(key, "const v1, " + resource)
    seek.write_text(source)


def theme_flag(root, table):
    # The resources here call the flag isOPPOTheme. The archived styleable
    # has isOppoTheme at index 1 with a different ID. Obtain the single
    # boolean by name without changing any other styleable indices.
    flag, = re.findall(r"spec resource (0x[0-9a-f]+) oppo:attr/isOPPOTheme:", table)
    context = root / "framework.jar.out/smali/android/content/Context.smali"
    text = context.read_text()
    start = text.index(".method public isOppoStyle()Z")
    end = text.index(".end method", start)
    body = text[start:end]
    attrs = "    sget-object v3, Lcom/oppo/internal/R$styleable;->OppoTheme:[I"
    if body.count(attrs) != 1 or body.count("const/4 v2, 0x1") != 1:
        raise ValueError("unexpected OPPO theme query")
    single = ("    const v3, " + flag + "\n"
              "    filled-new-array {v3}, [I\n"
              "    move-result-object v3")
    body = body.replace(attrs, single).replace("const/4 v2, 0x1", "const/4 v2, 0x0")
    context.write_text(text[:start] + body + text[end:])


def action_bar_listeners(root):
    # Holo activities may use the OPPO selection helpers too. Their
    # platform bars do not expose OPPO animation listener interfaces.
    lib = root / "oppo-framework.jar.out/smali/com/oppo"
    bar = "Lcom/android/internal/app/OppoActionBarImpl;"
    for name, register, count in (("util/OppoMultiSelectHelper", "v0", 1),
                                  ("widget/OppoMultiChoiceAdapter", "v0", 2),
                                  ("widget/OppoSearchViewAnim", "p1", 1)):
        path = lib / (name + ".smali")
        text = path.read_text()
        cast = "    check-cast " + register + ", " + bar
        if text.count(cast) != count:
            raise ValueError("unexpected OPPO animation listeners in " + name)
        # Each method already skips listeners for an absent action bar.
        parts = text.split(".method ")
        for i, method in enumerate(parts):
            if cast not in method:
                continue
            if ":cond_0" not in method or method.count(cast) != 1:
                raise ValueError("no listener fallback in " + name)
            available = ("    instance-of v1, " + register + ", " + bar + "\n"
                         "    if-eqz v1, :cond_0\n")
            parts[i] = method.replace(cast, available + cast)
        path.write_text(".method ".join(parts))


def check_window_layouts(root, table):
    window = root / "oppo-framework.jar.out/smali/com/android/internal/policy/impl/OppoPhoneWindow.smali"
    # The three branches select overlay, normal and startup decor in that order.
    names = ("oppo_screen_action_bar_overlay", "oppo_screen_action_bar", "android_screen_simple")
    expected = []
    for name in names:
        value, = re.findall(r"spec resource (0x[0-9a-f]+) oppo:layout/" + name + ":", table)
        expected.append(int(value, 16))
    actual = re.findall(r"(?m)^\s*const p1, (0x0?c09[0-9a-f]{4})\b", window.read_text())
    if [int(value, 16) for value in actual] != expected:
        raise ValueError("OppoPhoneWindow does not select the compiled decor layouts")


def retarget(stage):
    root = stage / "smali"
    internal = "com/oppo/internal"
    ids, missing = bindings(root / "framework.jar.out/smali" / internal,
                            stage / "out/gen-oppo" / internal / "R.java")
    table = (stage / "out/oppo-resources.txt").read_text()
    label, = re.findall(r"spec resource (0x[0-9a-f]+) oppo:string/oppo_volume_system_description:",
                        table)
    ids[0x0c040527] = int(label, 16)
    # Private drawables are absent from the generated public R. Both
    # search popup modes share the single top cap supplied in this archive.
    cap, = re.findall(r"spec resource (0x[0-9a-f]+) oppo:drawable/oppo_touchsearch_popup_top_bg:", table)
    ids[0x0c08049f] = ids[0x0c0804a0] = int(cap, 16)
    # These are the Zygote preload arrays in the pinned donor. They occur
    # after resource entries added in the mirrored OPPO overlay.
    for old in (0x0c070411, 0x0c070412):
        if old not in ids:
            raise ValueError("unrecognized OPPO resource table")
    if ids.get(0x0c09040a) != 0x0c09040b or 0x0c030002 in ids:
        raise ValueError("unexpected shortcut layout or OPPO theme")
    if ids.get(0x0c0404c9) != 0x0c0404cb or ids.get(0x0c04051a) != 0x0c04051c:
        raise ValueError("date patterns drifted into unrelated OPPO strings")
    # The OPPO theme sets android:datePickerStyle. The old vendor
    # attribute at the same number now selects the URL text color.
    android = root / "framework.jar.out/smali/com/android/internal/R$attr.smali"
    picker, = re.findall(r" datePickerStyle:I = (0x[0-9a-f]+)", android.read_text())
    ids[0x0c010406] = int(picker, 16)
    if ids.get(0x0c02049d) != 0x0c020445 or ids.get(0x0c080062) != 0x0c0800ca:
        raise ValueError("unexpected search or shortcut widget resources")
    count = 0
    # OppoPhoneWindow replaces its layout argument in p1. A const can
    # target a parameter register as well as a local.
    token = re.compile(r"(?m)(^\s*const(?:/high16)? [vp]\d+, |^\.field [^\n]+:I = )"
                       r"(0x0?c[0-9a-f]{6})\b")
    def replace(match):
        value = int(match[2], 16)
        return match[1] + hex(ids.get(value, value))
    for file in root.rglob("*.smali"):
        source = file.read_text()
        if "0xc0" not in source:
            continue
        updated = token.sub(replace, source)
        if source != updated:
            file.write_text(updated)
            count += 1
    check_window_layouts(root, table)
    seekbar_resources(root)
    theme_flag(root, table)
    action_bar_listeners(root)
    print("Updated", count, "classes using", len(ids), "mapped resource IDs")
    print("Symbols outside generated R.java", len(missing))


if __name__ == "__main__":
    retarget(Path(sys.argv[1]))
