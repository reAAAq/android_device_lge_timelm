#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Compare Timelm UI traces without counting the initial stationary frame."""
import argparse
import math
import re
from pathlib import Path
from statistics import mean, median


def timing(values):
    if not values:
        raise ValueError("missing time samples")
    p95 = sorted(values)[math.ceil(.95 * len(values)) - 1]
    return (f"n={len(values)} median_ms={median(values):.2f} p95_ms={p95:.2f} "
            f"over25={sum(t > 25 for t in values)} max_ms={max(values):.2f}")


def events(text):
    frames = [list(map(int, line.split()[1:])) for line in text.splitlines()
              if line.startswith("F ")]
    end = re.search(r"^END \d+ (\d+)$", text, re.M)
    if not end or int(end[1]) != len(frames) or len(frames) < 2:
        raise ValueError("incomplete display capture")
    return frames


def counters(text):
    return {k: int(v) for k, v in re.findall(r"\b(\w+)=(\d+)", text)}


def check_windows(root):
    log = root / "run.log"
    if not log.exists():
        return  # The device script also checks focus at both boundaries.
    home = "com.cyanogenmod.trebuchet/org.cyanogenmod.trebuchet.CustomHomeLauncher"
    settings = "com.android.settings/com.android.settings.Settings"
    names = re.findall(r"^window=(.+)$", log.read_text(), re.M)
    if names != [home] + [home, settings] * 3:
        raise ValueError(f"unexpected benchmark windows in {log}")


def bench(root, prefix):
    times, power, temps, load = [], [], [], []
    totals = dict.fromkeys(("copied", "directPans", "errors", "failures"), 0)
    for i in (1, 2):
        def read(ext):
            return (root / f"{prefix}{i}.{ext}").read_text()
        frames = events(read("cad"))
        if any(not row[2] for row in frames):
            raise ValueError("plane deactivated during drag")
        # The first change includes app_process startup.
        times.extend(row[1] / 1000 for row in frames[2:])
        initial, final = counters(read("before")), counters(read("after"))
        for k in totals:
            if k == "directPans" and k not in initial:
                continue
            if final[k] < initial[k]:
                raise ValueError("compositor counters reset")
            totals[k] += final[k] - initial[k]
        lines = read("pwr").splitlines()
        if len(lines) != 28:
            raise ValueError("expected 26 USB samples")
        print(f"{prefix}{i}", lines[0])
        for line in lines[2:]:
            uv, ua, batt, temp, _ = map(int, line.split()[1:])
            power.append(uv * ua / 1e12)
            temps.append(temp / 10)
            load.append(batt / 1000)
    print(prefix, timing(times), f"active_hz={1000/mean(times):.2f}",
          f"USB_W={mean(power):.3f} batt_mA={mean(load):.1f} max_C={max(temps):.1f}", totals)
    gfx = (root / f"{prefix}p.gfx").read_text()
    execute = [float(row.split()[2]) for row in gfx.splitlines()
               if re.fullmatch(r"\s*(?:\d+\.\d+\s+){2}\d+\.\d+\s*", row)]
    print(prefix, "eglSwapBuffers", timing(execute), f"mean_ms={mean(execute):.2f}")


def transitions(root):
    text = (root / "stack.log").read_text()
    if "PASS activity transitions" not in text:
        raise ValueError("focus verification failed")
    windows = dict(re.findall(r"^WINDOW (\w+)\n(.*?)(?=^WINDOW |\Z)", text, re.M | re.S))
    for direction in ("open", "home"):
        delays = []
        # The first launch may start a new process. Compare the two warm
        # repetitions in the same 350 ms window after the first change.
        for i in (2, 3):
            frames = events(windows[direction + str(i)])
            delays.extend(row[1] / 1000 for row in frames[1:]
                          if row[0] - frames[0][0] <= 350000)
        print(direction, timing(delays))

    # A separate run meters three complete cycles including pauses. Do
    # not require client framebuffer IDs when the entire scene uses SDE.
    trace = (root / "transitions.log").read_text()
    if re.findall(r"^WINDOW (\w+)$", trace, re.M) != [
            f"{op}{i}" for i in range(1, 4) for op in ("open", "home")]:
        raise ValueError("expected three activity cycles")
    if re.findall(r"^(Home|Settings)$", trace, re.M) != ["Home"] + ["Settings", "Home"] * 3:
        raise ValueError("unexpected foreground window")
    parts = re.split(r"^status=", trace, flags=re.M)
    if len(parts) != 2:
        raise ValueError("missing or repeated USB trace")
    lines = parts[1].splitlines()
    if len(lines) != 42:
        raise ValueError("expected 40 USB samples")
    power = []
    for line in lines[2:]:
        uv, ua, _, _, _ = map(int, line.split()[1:])
        power.append(uv * ua / 1e12)
    changes = {}
    for key in ("full", "mixed", "software", "fivePlane", "fiveRejected", "errors", "failures"):
        counts = [int(x) for x in re.findall(r"\b" + key + r"=(\d+)", parts[0])]
        if not counts and key in ("fivePlane", "fiveRejected"):
            continue
        if len(counts) != 7 or counts != sorted(counts):
            raise ValueError(f"missing or reset counter {key}")
        changes[key] = counts[-1] - counts[0]
    print("cycles", "status=" + lines[0], f"USB_W={mean(power):.3f}", changes)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runs", nargs="+", type=Path)
    for run in parser.parse_args().runs:
        check_windows(run)
        print(run)
        for prefix in ("h", "s"):
            bench(run, prefix)
        transitions(run)
