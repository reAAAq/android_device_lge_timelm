#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Match reference-device injector calls to the methods shipped by MiCode."""
from pathlib import Path
import re
import sys

JARS = ("framework", "framework2", "services", "android.policy", "telephony-common")
CALL = re.compile(r"^\s*invoke-static(?:/range)?\s+\{[^}]*\}, (L[^;\s]+Injector;)->(\S+)", re.M)
METHOD = re.compile(r"^\.method [^\n]*\bstatic (?:\S+ )*(\S+\(\S+)$", re.M)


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
