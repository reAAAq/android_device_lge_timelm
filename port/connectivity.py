#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Drop the unused single-SIM bridge left by the reference project."""
from pathlib import Path

root = Path("services.jar.out/smali/com/android/server")
path = root / "ConnectivityService.smali"
text = path.read_text()
service = "Lcom/android/server/ConnectivityService;"
feature = service[:-1] + "$FeatureUser;"
old = f"access$500({service}{feature}Z)I"
new = f"access_stopUsingNetworkFeature({service}{feature}ZI)I"
if any(service + "->" + old in p.read_text() for p in root.rglob("*.smali")):
    raise ValueError("single-SIM feature accessor is still in use")
if service + "->" + new not in (root / "ConnectivityService$FeatureUser.smali").read_text():
    raise ValueError("missing SIM-specific feature teardown")
start = ".method static synthetic " + old + "\n"
if text.count(start) != 1 or ".method static synthetic " + new not in text:
    raise ValueError("unexpected network feature accessors")
before, tail = text.split(start)
obsolete, after = tail.split(".end method", 1)
if f"->stopUsingNetworkFeature({feature}Z)I" not in obsolete:
    raise ValueError("unexpected single-SIM teardown")
path.write_text(before + after.lstrip("\n"))
