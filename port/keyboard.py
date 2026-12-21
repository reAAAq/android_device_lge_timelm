#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Use the bundled LatinIME for a fresh CN profile, preserving existing settings."""
from pathlib import Path
import sys

path = Path(sys.argv[1]) / "com/android/providers/settings/OppoSettingsUtils.smali"
text = path.read_text()
start = text.index(".method private static loadDefaultInputMethodConfigs(")
end = text.index("    :cond_24", start)
block = text[start:end]
if "const v3, 0x7f07002c" not in block or '"oppo_default_input_method"' not in block:
    raise SystemExit("Unexpected default input method resource")
# The OEM Sogou component in config_default_input_method is absent.
# Seed only the two CN defaults on first database creation.
call = ("    invoke-static {p0, p1, v1, v3}, Lcom/android/providers/settings/OppoSettingsUtils;"
        "->loadStringSetting(Landroid/content/Context;Landroid/database/sqlite/SQLiteStatement;Ljava/lang/String;I)V")
if block.count(call) != 2:
    raise SystemExit("Unexpected number of keyboard defaults")
direct = """    const-string v2, "com.android.inputmethod.latin/.LatinIME"
    invoke-static {p1, v1, v2}, Lcom/android/providers/settings/OppoSettingsUtils;->loadSetting(Landroid/database/sqlite/SQLiteStatement;Ljava/lang/String;Ljava/lang/Object;)V"""
path.write_text(text[:start] + block.replace(call, direct) + text[end:])
