#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Report V60 rail estimates and actual DPU zoom changes, excluding idle gaps."""
from pathlib import Path
import re
from statistics import mean, median
import sys


def stats(v):
    if not v:
        raise ValueError("empty sample")
    return "n=%d mean=%.3f p50=%.3f p95=%.3f max=%.3f" % (
        len(v), mean(v), median(v), sorted(v)[(95 * len(v) - 1) // 100], max(v))


def report(root):
    print(root)
    phases = ['load'] if (root / 'load.power').exists() else ['idle', 'home', 'icons']
    for phase in phases:
        data = [list(map(float, s.split())) for s in (root / (phase + '.power')).read_text().splitlines()]
        light = {r[8] for r in data}
        if len(data) < 20 or len(light) != 1 or min(light) <= 0:
            raise ValueError(f"{phase}: insufficient samples or unstable brightness {light}")
        usb = [r[1] * r[2] * 1e-12 for r in data]
        total = [u + r[3] * r[4] * 1e-12 for u, r in zip(usb, data)]
        print(phase, 'rail_W', stats(total),
              'USB_W=%.3f peak_GPU_C=%.1f peak_battery_C=%.1f light=%d' %
              (mean(usb), max(r[6] for r in data)/1000, max(r[5] for r in data)/10, min(light)))
    if phases == ['load']:
        return
    home = (root / 'home.log').read_text()
    trace = (root / 'icons.log').read_text()
    if 'PASS MIUI' not in home or trace.count('PASS com.android.settings') != 3:
        raise ValueError("incomplete UI run")
    print(home[home.index("full="):].strip())
    for side in ('open', 'home'):
        values = []
        for w in trace.split('WINDOW ')[1:]:
            if not w.startswith(side):
                continue
            stamps = [int(t) for t in re.findall(r'^Z (\d+) ', w, re.M)]
            values.extend((b-a)/1000 for a, b in zip(stamps, stamps[1:]) if b > a)
        if values:
            print(side, 'scaler_ms', stats(values))


if __name__ == '__main__':
    for path in sys.argv[1:]:
        report(Path(path))
