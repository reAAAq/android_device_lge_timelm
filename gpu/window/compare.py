#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Validate Vista's matched runs and report whole-device power and swap intervals."""
import csv
import re
import statistics
import sys
from pathlib import Path

def check(ok, reason):
    if not ok:
        sys.exit(reason)

base = Path(sys.argv[1])
expected = [f"es{v}_{p}_{r}" for v in (2, 1)
            for p, r in (("copy", "a"), ("direct", "a"), ("direct", "b"), ("copy", "b"))]
expected += ["es2_copy_fast", "es2_direct_fast", "es1_direct_fast", "es1_copy_fast"]
log = (base / "compare.log").read_text().splitlines()
triple = bool(log and log[-1] == "PASS triple comparison")
if triple:
    expected = [f"es{v}_triple_{r}" for v in (2, 1) for r in ("a", "b", "fast")]
else:
    check(log and log[-1] == "PASS window comparison", "Incomplete window comparison")
stats = {}
for line in log:
    if " bench " in line:
        name = line.split()[0]
        check(name not in stats, "Repeated result for " + name)
        stats[name] = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", line)}

samples = {}
with (base / "power.csv").open(newline="") as f:
    for row in csv.DictReader(f):
        name = row.pop("phase")
        samples.setdefault(name, []).append({k: float(v) for k, v in row.items()})
check(list(stats) == expected == list(samples), "Missing or reordered phases")
brightness = {s["brightness"] for rows in samples.values() for s in rows}
check(len(brightness) == 1 and min(brightness) > 0, "Panel brightness changed")
print("Brightness", int(min(brightness)), "samples", sum(map(len, samples.values())))
print("phase               n     sec    watts     fps    p95_ms   gpu_C   bat_C    direct  reads   fds")
power = {}
fps = {}
for name in expected:
    rows = samples[name]
    b = stats[name]
    ver, path, mode = name.split("_")
    direct = path != "copy"
    fast = mode == "fast"
    check(b["es"] == int(ver[-1]) and b["fast"] == fast, "Mode mismatch in " + name)
    check((b["imported"] == (3 if triple else 2) and b["readback"] == 0 and b["direct"] > 0) if direct else
          (b["imported"] == b["direct"] == 0 and b["readback"] > 0), "Path mismatch in " + name)
    sec = rows[-1]["t"] - rows[0]["t"]
    check(sec >= (10 if fast else 18) and len(rows) > sec * 3, "Short sample in " + name)
    check(b["total_us"] >= sec * 1e6 and b["intervals"] < 4096, "Timing coverage in " + name)
    check(0 < b["intervals"] < b["direct"] + b["readback"], "Swap count in " + name)
    fps[name] = b["intervals"] * 1e6 / b["total_us"]
    power[name] = statistics.mean((s["usb_uv"] * s["usb_ua"] + s["bat_uv"] * s["discharge_ua"]) / 1e12
                                  for s in rows)
    gpu = max(s["gpu_mc"] for s in rows) / 1000
    bat = max(s["bat_decic"] for s in rows) / 10
    print(f"{name:17} {len(rows):3} {sec:7.2f} {power[name]:8.3f} {fps[name]:7.2f} "
          f"{b['p95_us']/1000:9.2f} {gpu:7.1f} {bat:7.1f} {b['direct']:9} {b['readback']:6} {b['fds']:5}")
for ver in ("es2", "es1"):
    def average(series, path):
        return statistics.mean(series[f"{ver}_{path}_{r}"] for r in ("a", "b"))
    if triple:
        w, hz = average(power, "triple"), average(fps, "triple")
        print(f"{ver} triple paced: {w:.3f} W, {hz:.2f} fps, {1000*w/hz:.2f} mJ/swap")
        continue
    a, b = [average(power, p) for p in ("copy", "direct")]
    x, y = [average(fps, p) for p in ("copy", "direct")]
    print(f"{ver} paced: {a:.3f} -> {b:.3f} W ({b-a:+.3f} W, {(b/a-1)*100:+.1f}%), "
          f"{x:.2f} -> {y:.2f} fps, {1000*a/x:.2f} -> {1000*b/y:.2f} mJ/swap")
print("Direct frames", sum(b["direct"] for b in stats.values()),
      "copy frames", sum(b["readback"] for b in stats.values()))
