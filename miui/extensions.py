#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Select MIUI additions without replacing CM's Android classes."""
import os
import shutil
import subprocess
from pathlib import Path
from zipfile import ZipFile
from headers import write_jar

work = Path(os.environ['WORK'])
src = work / 'patchrom'
lab = work / 'lab'
output = work / 'overlay/vendor/timelm-miui'
output.mkdir(parents=True, exist_ok=True)
lab.mkdir(exist_ok=True)
extra = lab / 'extra'
if extra.exists():
    shutil.rmtree(extra)


def java(tool, *args):
    subprocess.run(['bwrap', '--unshare-all', '--die-with-parent',
                    '--ro-bind', os.environ['ROOTFS'], '/', '--dev', '/dev',
                    '--proc', '/proc', '--tmpfs', '/tmp', '--ro-bind', src, '/mnt',
                    '--bind', lab, '/tmp/lab', '--chdir', '/tmp/lab', '--clearenv',
                    '/usr/lib/jvm/java-6-openjdk-amd64/bin/java', '-Xmx1g',
                    '-jar', '/mnt/tools/' + tool + '.jar', *args], check=True)


files = {}
for name, expected in [('framework', 396), ('android.policy', 322), ('services', 15)]:
    base = src / 'android/google-framework' / (name + '.jar.out') / 'smali'
    donor = lab / name
    if donor.exists():
        shutil.rmtree(donor)
    java('baksmali', '-o', name, '/mnt/miui/system/framework/' + name + '.jar')
    before = len(files)
    for path in sorted(donor.rglob('*.smali')):
        rel = path.relative_to(donor)
        key = str(rel.with_suffix(''))
        outer = key.partition('$')[0]
        if (base / (outer + '.smali')).exists():
            continue
        if outer == 'com/android/internal/telephony/cat/BIPClientParams':
            continue  # CM9 also defines this type.
        if key in files:
            raise ValueError(key)
        target = extra / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, target)
        files[key] = target
    if len(files) - before != expected:
        raise ValueError((name, len(files) - before))
    print(name, expected, flush=True)

write_jar(files, output / 'headers.jar')
java('smali', '-o', 'classes.dex', 'extra')
with ZipFile(output / 'timelm-miui.jar', 'w') as runtime:
    runtime.write(lab / 'classes.dex', 'classes.dex')
