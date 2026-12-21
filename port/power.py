#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Update the reference project's power callbacks to MiCode's V6 service ABI."""
from pathlib import Path
import re

path = Path("services.jar.out/smali/com/android/server/power/PowerManagerService.smali")
service = "Lcom/android/server/power/PowerManagerService;"
hook = service[:-1] + "Injector;->"
text = path.read_text()


def change(pattern, new):
    global text
    text, matched = re.subn(pattern, new, text, flags=re.M)
    if matched != 1:
        raise ValueError(pattern)


# The updated call needs v0..v3 for BatteryService, display, locks and monitor.
change(r"(^\.method public init\(Landroid/content/Context;.*\n    \.locals )3$", r"\g<1>4")
change(r"^    invoke-static \{p0\}, " + hook + r"init\(.*$", f"""    iget-object v0, p0, {service}->mBatteryService:Lcom/android/server/BatteryService;
    iget-object v1, p0, {service}->mDisplayPowerRequest:Lcom/android/server/power/DisplayPowerRequest;
    iget-object v2, p0, {service}->mWakeLocks:Ljava/util/ArrayList;
    iget-object v3, p0, {service}->mLock:Ljava/lang/Object;
    invoke-static {{p0, v0, v1, v2, v3}}, {hook}init({service}Lcom/android/server/BatteryService;Lcom/android/server/power/DisplayPowerRequest;Ljava/util/ArrayList;Ljava/lang/Object;)V""")
change(r"^    invoke-static \{v5, p3\}, " + hook + r"checkWhenSleepRequested\(.*$",
       "    invoke-static {p3}, " + hook + "checkWhenSleepRequestedLocked(I)V")
change(r"^    invoke-static \{v0, v2, v3, v4\}, " + hook + r"checkUserActivityTimeout\(.*$",
       "    iget v0, p0, " + service + "->mStayOnWhilePluggedInSetting:I\n"
       "    invoke-static {v0}, " + hook + "checkUserActivityTimeoutLocked(I)V")
# MiCode's timeout injector calls the same locked method as the service.
# Keep the method non-overridable and limit access to this package.
change(r"^\.method private goToSleepNoUpdateLocked\(JI\)Z$",
       ".method final goToSleepNoUpdateLocked(JI)Z")
text, count = re.subn(r"invoke-direct (\{[^}]*\}, " + re.escape(service) +
                      r"->goToSleepNoUpdateLocked\(JI\)Z)", r"invoke-virtual \1", text)
if count != 3:
    raise ValueError("unexpected internal sleep calls")
path.write_text(text)
