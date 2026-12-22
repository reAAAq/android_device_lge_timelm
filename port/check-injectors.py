#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Match reference-device injector calls to the methods shipped by MiCode."""
from pathlib import Path
import re
import sys

JARS = ("framework", "framework2", "services", "android.policy", "telephony-common")
CALL = re.compile(r"^\s*invoke-static(?:/range)?\s+\{[^}]*\}, (L[^;\s]+Injector;)->(\S+)", re.M)
METHOD = re.compile(r"^\.method [^\n]*\bstatic (?:\S+ )*(\S+\(\S+)$", re.M)


def check_activity_policy(root):
    # Some KitKat hooks have an ordinary service as their target. They do
    # not appear in the static Injector set below.
    server = root / "services/smali/com/android/server"
    app = root / "framework/smali/android/app"
    security = root / "framework2/smali/miui/security/SecurityManager.smali"
    options = (app / "ActivityOptions.smali").read_text()
    for name in ("makeClipRevealAnimation", "makeScaleUpAnimation"):
        sig = name + "(Landroid/view/View;IIII)Landroid/app/ActivityOptions;"
        if options.count(".method public static " + sig + "\n") != 1:
            raise SystemExit("Missing or ambiguous MiuiHome launch API: " + sig)
    print("PASS MiuiHome icon launch animation API")
    checks = [
        (app / "Activity.smali", app / "ActivityInjector.smali",
         "checkAccessControl(Landroid/app/Activity;)V"),
        (app / "ActivityInjector.smali", security, "checkAccessControl(Landroid/app/Activity;I)V"),
        (server / "am/ActivityStackSupervisor.smali", server / "am/ExtraActivityManagerService.smali",
         "checkAccessControl(Landroid/content/Context;Landroid/content/pm/ActivityInfo;"
         "Landroid/content/Intent;ZII)Landroid/content/Intent;"),
        (server / "LocationManagerServiceInjector.smali", server / "LocationManagerService.smali",
         "callIsCurrentProfile(I)Z"),
    ]
    for caller, callee, signature in checks:
        body = callee.read_text()
        owner = re.search(r"^\.class .*?(L[^;]+;)$", body, re.M).group(1)
        if (owner + "->" + signature not in caller.read_text()
                or not re.search(r"^\.method (?:\S+ )*" + re.escape(signature) + "$", body, re.M)):
            raise SystemExit(f"Unresolved MIUI policy method in {caller.name}: {signature}")
    print("PASS MIUI launch, resume and location policy callbacks")


def check(root):
    definitions = {}
    calls = set()
    for jar in JARS:
        directory = root / jar / "smali"
        if not directory.is_dir():
            raise SystemExit("Missing merged smali in " + str(directory))
        for path in directory.rglob("*.smali"):
            text = path.read_text()
            if "Injector;" not in text:
                continue
            owner = "L" + path.relative_to(directory).with_suffix("").as_posix() + ";"
            if owner.endswith("Injector;"):
                definitions[owner] = set(METHOD.findall(text))
            calls.update(CALL.findall(text))

    # An external runtime class may live in an APK on BOOTCLASSPATH.
    checked = {(owner, method) for owner, method in calls if owner in definitions}
    missing = sorted(owner + "->" + method for owner, method in checked
                     if method not in definitions[owner])
    if missing or not checked:
        raise SystemExit("Unexpected MIUI injector calls\n" + "\n".join(missing))
    print("PASS", len(checked), "MIUI injector signatures across", len(JARS), "framework jars")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
    check_activity_policy(Path(sys.argv[1]))
