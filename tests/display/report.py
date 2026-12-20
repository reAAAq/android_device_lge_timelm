#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Compare display-cadence traces, optionally paired with usb-samples."""
import argparse
from pathlib import Path
from statistics import mean, median


def summarize(path):
    rows = [line.split() for line in path.read_text().splitlines() if line.strip()]
    frames = [row for row in rows if row[0] == "F"]
    if not frames or not rows or rows[-1][0] != "END" or int(rows[-1][2]) != len(frames):
        raise ValueError("incomplete cadence capture")
    if len(frames) < 2 or int(frames[0][2]) != 0:
        raise ValueError("need an initial state and at least one transition")
    if any(int(row[3]) == 0 for row in frames):
        raise ValueError("observed a disabled plane")
    intervals = sorted(int(row[2]) / 1000 for row in frames[1:])
    count = len(intervals)
    p95 = intervals[count * 95 // 100]
    late = sum(t > 25 for t in intervals)
    result = (f"{path.name} n={count} median_ms={median(intervals):.2f} "
              f"p95_ms={p95:.2f} over_25ms={late} max_ms={max(intervals):.2f}")
    power = path.with_suffix(".pwr")
    if power.exists():
        lines = power.read_text().splitlines()
        if len(lines) < 3 or not lines[0].startswith("status="):
            raise ValueError("invalid USB capture")
        watts, temperatures = [], []
        for line in lines[2:]:
            _, uv, ua, _, temp, _ = line.split()
            watts.append(int(uv) * int(ua) / 1e12)
            temperatures.append(int(temp) / 10)
        result += (f" {lines[0]} usb_samples={len(watts)} usb_mean_W={mean(watts):.2f}"
                   f" max_battery_C={max(temperatures):.1f}")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cadence", nargs="+", type=Path)
    for trace in parser.parse_args().cadence:
        try:
            print(summarize(trace))
        except (OSError, ValueError, IndexError) as exc:
            parser.error(f"{trace}: {exc}")
