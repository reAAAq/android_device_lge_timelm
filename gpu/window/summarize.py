#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Match completion timestamps in the trial log to supply telemetry."""
import csv
import math
import re
import statistics
import sys
from pathlib import Path


def summarize(base):
    with (base / "power.csv").open(newline="") as f:
        rows = list(csv.DictReader(f))
    if len({r["phase"] for r in rows}) != 1:
        raise ValueError("expected one sample window")
    data = [{k: float(v) for k, v in r.items() if k != "phase"} for r in rows]
    start, end = data[0]["t"], data[-1]["t"]
    duration = end - start
    lights = {row["brightness"] for row in data}
    if duration < 20 or len(rows) < duration * 3 or len(lights) != 1 or min(lights) <= 0:
        raise ValueError("short sample or unstable panel setting")
    watts = statistics.mean((r["usb_uv"] * r["usb_ua"] + r["bat_uv"] * r["discharge_ua"])
                            / 1e12 for r in data)
    gpu = max(r["gpu_mc"] for r in data) / 1000
    bat = max(r["bat_decic"] for r in data) / 10
    measurements = f"{duration:5.2f}s {len(rows):3} {int(min(lights)):3} {watts:5.3f}W {gpu:4.1f}C {bat:4.1f}C"
    log = (base / "server.log").read_text()
    frames = []
    for line in log.splitlines():
        if line.startswith("frame "):
            pid, surface, slot, sequence, t = map(int, line.split()[1:])
            if start * 1e6 <= t < end * 1e6:
                frames.append((pid, surface, slot, sequence, t))
    if not frames:
        print(base.name, measurements, "no native completions")
        return
    pid = frames[0][0]
    renderer = re.search(rf"^renderer pid={pid} (ES\d rgba=\d+) .*Turnip Adreno", log, re.M)
    slots = {f[2] for f in frames}
    if len({f[:2] for f in frames}) != 1 or not renderer or slots != {0, 1, 2}:
        raise ValueError("expected one Adreno worker, one surface and three slots")
    release = re.search(rf"^frames imported=3 direct=(\d+) readback=0\nsession pid={pid} ", log, re.M)
    if not release or int(release[1]) < frames[-1][3]:
        raise ValueError("stop the trial and pull the complete three-buffer session log")
    if any(b[3] != a[3]+1 or b[4] <= a[4] for a, b in zip(frames, frames[1:])):
        raise ValueError("lost or reordered frame records")
    gaps = sorted((b[4] - a[4])/1000 for a, b in zip(frames, frames[1:]))
    p95 = gaps[math.ceil(0.95 * len(gaps)) - 1]
    edge = max(frames[0][4]/1e6 - start, end - frames[-1][4]/1e6)
    if edge > 0.5:
        print(base.name, measurements, f"inactive for {edge:.1f}s at edge, reject FPS")
        return
    print(base.name, measurements, renderer[1], f"{len(frames)} frames",
          f"{len(frames)/duration:.2f} fps p95={p95:.2f}ms max={max(gaps):.2f}ms")


if __name__ == "__main__":
    if not sys.argv[1:]:
        sys.exit("usage: summarize.py <sample directory> ...")
    for folder in sys.argv[1:]:
        summarize(Path(folder))
