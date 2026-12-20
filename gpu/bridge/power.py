#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Summarize V60 supply telemetry, including power borrowed from the battery."""
import csv
import statistics
import sys

phases = {}
with open(sys.argv[1], newline="") as fp:
    for sample in csv.DictReader(fp):
        phases.setdefault(sample.pop("phase"), []).append({k: int(v) if k != 't' else float(v)
                                                          for k, v in sample.items()})
expected = ["off", "idle", "hold", "draw", "copy", "released", "off_after"]
panel = [f"es{es}_{state}" for es in (2, 1) for state in ("still", "draw", "after")]
window = list(phases) == panel
if window:
    lights = {s["brightness"] for rows in phases.values() for s in rows}
    if len(lights) != 1 or not min(lights):
        sys.exit("Window test needs stable, nonzero panel brightness")
elif list(phases) != expected:
    sys.exit("Missing or unordered phases")
print("phase        n    sec    USB_W    BMS_W  total_W   p95_W   GPU_C  batt_C  busy%")
means = {}
for phase, rows in phases.items():
    if len(rows) < 60 or (not window and any(s["brightness"] for s in rows)):
        sys.exit(f"Short sample or unexpected screen state in {phase}")
    if window and rows[-1]["t"]-rows[0]["t"] < (38 if phase.endswith("_draw") else 18):
        sys.exit(f"Incomplete phase {phase}")
    usb = [s["usb_uv"] * s["usb_ua"] / 1e12 for s in rows]
    bms = [s["bat_uv"] * s["discharge_ua"] / 1e12 for s in rows]
    total = [u+b for u, b in zip(usb,bms)]
    p95 = statistics.quantiles(total, n=20, method="inclusive")[-1]
    # KGSL publishes a rolling count. Drop repeated copies of the same window.
    windows = [(s["busy_us"], s["total_us"]) for s in rows[1:]]
    windows = [(b,t) for i,(b,t) in enumerate(windows)
               if 0 < t < 2000000 and b <= t and (not i or windows[i-1] != (b,t))]
    busy = (100 * sum(b for b,t in windows) / sum(t for b,t in windows)) if windows else 0
    mean = statistics.mean
    means[phase] = mean(total)
    print(f"{phase:10s} {len(rows):3d} {rows[-1]['t']-rows[0]['t']:6.2f} "
          f"{mean(usb):8.3f} {mean(bms):8.3f} {mean(total):8.3f} {p95:7.3f} "
          f"{max(s['gpu_mc'] for s in rows)/1000:7.1f} {max(s['bat_decic'] for s in rows)/10:7.1f} {busy:6.2f}")
if window:
    for es in ("es2", "es1"):
        base = (means[es+"_still"] + means[es+"_after"])/2
        print(f"{es} animation over still frame {means[es+'_draw']-base:+.3f} W")
    sys.exit()
base = (means["off"] + means["off_after"])/2
print("Delta to bracketing baseline (W):",
      " ".join(f"{k}={v-base:+.3f}" for k,v in means.items()))
