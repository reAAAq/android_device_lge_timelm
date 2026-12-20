#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Summarize timelm CRTC observations, separating animation and handoff."""
import argparse
import re
from pathlib import Path
from statistics import mean, median


def summary(values):
    a = sorted(values)
    if not a:
        raise ValueError("missing client frame transitions")
    return ("n=%d median=%.2f p95=%.2f max=%.2f late=%d" %
            (len(a), median(a), a[(len(a)*95-1)//100], a[-1], sum(v > 25 for v in a)))


def parse(path, override):
    raw = path.read_text()
    head, *windows = raw.split("WINDOW ")
    match = re.search(r"^SLOTS (\d+) (\d+) (\d+)$", head, re.M)
    slots = set(override or (map(int, match.groups()) if match else []))
    if len(slots) != 3 or min(slots) <= 0 or not windows or len(windows) % 2:
        raise ValueError("need three live client slot IDs and complete open/home pairs")
    print(path.name, sorted(slots))
    for index, step in enumerate(("open", "home")):
        inside, edge_in, edge_out, visible = [], [], [], []
        for k, window in enumerate(windows[index::2], 1):
            if window.splitlines()[0] != step + str(k):
                raise ValueError("unexpected window order")
            events = [(int(t), int(delta)/1000, int(fb)) for t, delta, fb in
                      re.findall(r"^F (\d+) (\d+) (\d+) ", window, re.M)]
            end = re.search(r"^END \d+ (\d+)$", window, re.M)
            if not end or int(end[1]) != len(events):
                raise ValueError("incomplete CRTC sample")
            # An initial stationary DPU frame includes shell launch time.
            # Keep both boundary intervals out of the animation distribution.
            first = next((i for i, row in enumerate(events) if row[2] in slots), None)
            if not first or first + 1 >= len(events):
                raise ValueError("missing transition into GPU composition")
            last = first
            while last+1 < len(events) and events[last+1][2] in slots:
                last += 1
                inside.append(events[last][1])
            if last+1 >= len(events):
                raise ValueError("missing handoff to DPU")
            if first > 1:
                edge_in.append(events[first][1])
            edge_out.append(events[last+1][1])
            visible.append(last-first+1)
        print(step, "client_frames", visible, "intra_ms", summary(inside),
              "before_ms", edge_in, "after_ms", edge_out)
    for field in ("direct", "released", "async", "scaled", "copied", "reused",
                  "failures", "errors", "demoted", "syncFallback"):
        series = [int(v) for v in re.findall(r"\b" + field + r"=(\d+)", raw)]
        if series:
            print("%s=%+d" % (field, series[-1]-series[0]), end=" ")
    print()
    power = [list(map(float, line.split())) for line in raw.splitlines()
             if re.fullmatch(r"\d+\.\d+(?: -?\d+){5}", line)]
    if power:
        print("USB n=%d mean_W=%.3f peak_battery_C=%.1f" %
              (len(power), mean(row[1]*row[2] for row in power)/1e12,
               max(row[4] for row in power)/10))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("--slots", type=int, nargs=3, help="older captures without SLOTS")
    args = parser.parse_args()
    try:
        parse(args.trace, args.slots)
    except (ValueError, OSError) as err:
        parser.error(str(err))
