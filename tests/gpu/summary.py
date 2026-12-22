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
        trace = root / 'app-worker.log'
        if trace.is_file():
            start, end = data[0][0], data[-1][0]
            frames = [int(m[2])/1e6 for m in re.finditer(
                r"^frame (\d+) \d+ \d+ \d+ (\d+)$", trace.read_text(), re.M)
                if start <= int(m[2])/1e6 <= end]
            if len(frames)<2 or frames[-1]-frames[0] < (end-start)*0.95:
                raise ValueError("game stopped or frame log incomplete")
            intervals = [(b-a)*1000 for a,b in zip(frames,frames[1:])]
            if min(intervals)<=0:
                raise ValueError("non-monotonic frames")
            print('submit_ms',stats(intervals),'average_fps=%.2f' % (1000/mean(intervals)),
                  'over_50_ms=%d' % sum(t>50 for t in intervals))
        return
    home = (root / 'home.log').read_text()
    trace = (root / 'icons.log').read_text()
    if 'PASS MIUI' not in home or trace.count('PASS com.android.settings') != 3:
        raise ValueError("incomplete UI run")
    print(home[home.index("full="):].strip())
    for side in ('open', 'home'):
        values, response, stack = [], [], []
        for w in trace.split('WINDOW ')[1:]:
            if not w.startswith(side):
                continue
            stamps = [int(t) for t in re.findall(r'^Z (\d+) ', w, re.M)]
            epoch = re.search(r'^STACK_START (\d+)$', w, re.M)
            command = re.search(r'^INPUT_COMMAND (\d+)$', w, re.M)
            if epoch and command:
                # Includes Android's input command startup and the polling delay.
                t = int(command[1]) - int(epoch[1])
                changes = [int(x) for x in re.findall(r'^F (\d+) ', w, re.M) if int(x) >= t]
                if not changes:
                    raise ValueError("no stable DPU change after input")
                response.append((changes[0]-t)/1000)
                # Some launchers redraw without changing a plane's scale.
                # Keep all visible plane updates separate from scaler events.
                # Limit the window to 500 ms after the first observed change.
                stack.extend((b-a)/1000 for a,b in zip(changes, changes[1:])
                             if a < b <= changes[0]+500000)
            values.extend((b-a)/1000 for a, b in zip(stamps, stamps[1:]) if b > a)
        if response:
            if len(response) != 3:
                raise ValueError("incomplete input trace")
            print(side, 'command_to_first_change_ms', stats(response))
        if stack:
            print(side, 'display_changes_500ms', stats(stack),
                  'over_25_ms=%d' % sum(t > 25 for t in stack))
        if values:
            print(side, 'scaler_ms', stats(values))


if __name__ == '__main__':
    for path in sys.argv[1:]:
        report(Path(path))
