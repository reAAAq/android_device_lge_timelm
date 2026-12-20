#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Replay the published MiCode Java and AIDL changes on the CM9 platform."""
import os
import re
import subprocess
from collections import Counter
from pathlib import Path

# Each entry describes the diff3 regions in order for one pinned source.
# c and m select CM or MiCode, b keeps both additions in CM-first order.
choices = {
    'ActivityManager': ['c'],  # CM returns from the display-size branches.
    'ActivityThread': ['b', 'b', 'c'],  # Preserve the int configuration mask.
    'ContextImpl': ['b'],
    'Configuration': ['b'] * 5 + ['mask', 'b', 'b', 'b', 'hash'],
    'Resources': ['native', 'b'],
    'ShutdownThread': ['b', 'c', 'c'],  # CM power and recovery actions
    'MultiWaveView': ['expose'] * 3,
    'MediaFile': ['c'],
    'SettingsProvider': ['sound', 'sound'],
    'KeyguardViewMediator': ['b'],
    'LockPatternKeyguardView': ['expose'],
    'PhoneWindowManager': ['b', 'b', 'power', 'b'],
    'NotificationManagerService': ['c', 'b'],
    'PowerManagerService': ['expose', 'c', 'c'],
    'SystemServer': ['b'],
    'UiModeManagerService': ['expose', 'b', 'b'],
    'ActivityManagerService': ['m'],
    'PackageManagerService': ['m', 'b', 'm'],
}
region = re.compile(r'^<<<<<<< .*?\n(.*?)^\|{7} .*?\n(.*?)^=======\n(.*?)^>>>>>>> .*?\n', re.M | re.S)


def resolve(kind, cm, mi):
    if kind == 'c':
        return cm
    if kind == 'm':
        return mi
    if kind == 'b':
        return cm + mi
    if kind == 'mask':
        return cm.replace('!= 0;', '!= 0 || ExtraConfiguration.needNewResources(configChanges);')
    if kind == 'native':
        return mi.replace('ExtraActivityInfo.CONFIG_MASK',
                          '(ExtraActivityInfo.CONFIG_MASK | ActivityInfo.CONFIG_THEME_RESOURCE)')
    if kind == 'hash':
        return cm.replace('return result;', 'return result + extraConfig.hashCode();')
    if kind == 'sound':
        return cm.replace('RingtoneManager.THEME_AUTHORITY))',
                          'RingtoneManager.THEME_AUTHORITY) || android.media.ExtraRingtoneManager.isExtraCases(soundUri))')
    if kind == 'power':
        return cm.replace('private final Runnable mPowerLongPress', 'Runnable mPowerLongPress')
    if kind == 'expose':
        # Preserve CM-only fields and bounds checks, grant package access
        # only to members used by Xiaomi subclasses.
        for name in re.findall(r'CHANGE_ACCESS\)\s+[\w<>.]+\s+(\w+)', mi):
            cm = re.sub(r'\bprivate (?=(?:final )?[\w<>.]+\s+' + name + r'\b)', '', cm)
        return cm
    raise ValueError(kind)


def merge(work, src, cm):
    framework = Path('frameworks/base')
    src_base = src / 'android/src' / framework
    donor = src / 'miui/src' / framework
    counts = Counter()
    for file in sorted(donor.rglob('*')):
        if file.suffix not in {'.java', '.aidl'}:
            continue
        rel = file.relative_to(donor)
        result = subprocess.run(['git', 'merge-file', '-p', '--diff3',
                                 cm / framework / rel, src_base / rel, file], stdout=subprocess.PIPE)
        text = result.stdout.decode()
        rules = choices.get(file.stem, [])
        if result.returncode != len(rules) or len(region.findall(text)) != len(rules):
            raise ValueError(f'Unexpected merge in {rel}, verify the three revisions')
        pending = iter(rules)
        text = region.sub(lambda m: resolve(next(pending), m[1], m[3]), text)
        if file.stem == 'AudioService':
            # CM9 creates the themed panel on the handler after the first
            # adjustment. Treat that initial state as a hidden MIUI panel.
            guard = 'if (! mVolumePanel.isVisible())'
            if text.count(guard) != 1:
                raise ValueError('Unexpected MIUI volume panel guard')
            text = text.replace(guard, 'if (mVolumePanel == null || !mVolumePanel.isVisible())')
        # Source provenance annotations have no runtime behavior.
        text = re.sub(r'(?m)^[ \t]*import android\.annotation\.MiuiHook[^;]*;\n', '', text)
        text = re.sub(r'@(?:android\.annotation\.)?MiuiHook\([^)\n]*\)[ \t]*', '', text)
        if re.search(r'(?m)^(<<<<<<< |>>>>>>> |\|{7} )', text):
            raise ValueError(rel)
        path = work / 'overlay' / framework / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        if not path.exists() or path.read_text() != text:
            path.write_text(text)
        counts[file.suffix] += 1
        counts['regions'] += len(rules)
    if counts != {'.java': 117, '.aidl': 1, 'regions': 45}:
        raise ValueError(counts)
    print('Merged', dict(counts))


if __name__ == '__main__':
    work = Path(os.environ['WORK'])
    merge(work, work/'patchrom', Path(os.environ['CM9']))
