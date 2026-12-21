#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Let SystemUI handle the case where the user disabled OPPO Gesture."""
from pathlib import Path
import sys

root = Path(sys.argv[1])
path = root / "com/oppo/gesture/external/GestureMain.smali"
text = path.read_text()
begin = text.index(".method private set()V")
end = text.index(".end method", begin)
method = text[begin:end]
invoke = "    invoke-virtual {v2, v1}, Landroid/content/Context;->startActivity(Landroid/content/Intent;)V"
if method.count(invoke) != 1 or "com.oppo.gesture.activity.GestureListActivity" not in method:
    raise SystemExit("Unexpected gesture settings activity")
# A disabled package still has its manifest components. Resolve with the
# caller's PackageManager and retain the user's choice on a failed launch.
safe = """    :timelm_start
""" + invoke + """
    :timelm_end
    .catch Landroid/content/ActivityNotFoundException; {:timelm_start .. :timelm_end} :timelm_disabled
    return-void

    :timelm_disabled
    move-exception v3
    const-string v1, "android.settings.APPLICATION_DETAILS_SETTINGS"
    const-string v3, "package:com.oppo.gesture"
    invoke-static {v3}, Landroid/net/Uri;->parse(Ljava/lang/String;)Landroid/net/Uri;
    move-result-object v3
    new-instance v0, Landroid/content/Intent;
    invoke-direct {v0, v1, v3}, Landroid/content/Intent;-><init>(Ljava/lang/String;Landroid/net/Uri;)V
    const/high16 v1, 0x10000000
    invoke-virtual {v0, v1}, Landroid/content/Intent;->setFlags(I)Landroid/content/Intent;
    invoke-virtual {v2}, Landroid/content/Context;->getPackageManager()Landroid/content/pm/PackageManager;
    move-result-object v1
    invoke-virtual {v0, v1}, Landroid/content/Intent;->resolveActivity(Landroid/content/pm/PackageManager;)Landroid/content/ComponentName;
    move-result-object v1
    if-eqz v1, :timelm_done
    invoke-virtual {v2, v0}, Landroid/content/Context;->startActivity(Landroid/content/Intent;)V
    :timelm_done"""
path.write_text(text[:begin] + method.replace(invoke, safe) + text[end:])
