#!/usr/bin/env python3
"""Generate a bounded boot, system and vendor update for a specific installed release."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZipFile, ZIP_DEFLATED


def digest(path):
    with path.open('rb') as stream:
        result = hashlib.sha256()
        for chunk in iter(lambda: stream.read(1048576), b''):
            result.update(chunk)
    return result.hexdigest()


def image(path, size, magic, offset):
    with path.open('rb') as stream:
        stream.seek(offset)
        if path.stat().st_size != size or stream.read(len(magic)) != magic:
            raise ValueError('Unexpected image ' + str(path))
    return digest(path)


def package(out, checks, tools, target):
    with ZipFile(out, 'x', compression=ZIP_DEFLATED, compresslevel=1) as z:
        prefix = 'META-INF/com/google/android/'
        z.write(recovery/'install-split', prefix+'update-binary')
        z.writestr(prefix+'updater-script', '# See update-binary.\n')
        for name, value in checks.items():
            z.writestr('checks/'+name, value+'\n')
        for name, path in tools.items():
            z.write(path, 'tools/'+name)
        for name, path in target.items():
            z.write(path, name+'.img')
    print('Created', out, flush=True)


p = argparse.ArgumentParser(description=__doc__)
p.add_argument('release', type=Path, help='verified release with raw system, vendor and rev102 boot')
p.add_argument('source', type=Path, help='installed partition hash manifest')
p.add_argument('prefix', type=Path)
args = p.parse_args()
recovery = Path(__file__).resolve().parents[2]/'recovery'
tools = {name: args.release/name for name in ('system-map', 'vendor-map')}
checks = {name: digest(path) for name, path in tools.items()}
for row in args.source.read_text().splitlines():
    match = re.fullmatch(r'([0-9a-f]{64})  /dev/block/(?:by-name|mapper)/(boot_a|system_a|vendor_a|recovery_a|dtbo_a|vbmeta_a)', row)
    if not match or match[2] in checks:
        p.error('Unexpected source manifest')
    checks[match[2]] = match[1]
if len(checks) != 8:
    p.error('Incomplete source manifest')
new = {'boot': args.release/'rev102-empty-dtbo/boot.img',
       'system': args.release/'system.img', 'vendor': args.release/'vendor.img'}
for name, spec in [('boot', (100663296, b'ANDROID!', 0)), ('system', (1192992768, b'\x53\xef', 1080)),
                   ('vendor', (375083008, b'\xe2\xe1\xf5\xe0', 1024))]:
    checks[name+'-source'] = checks.pop(name+'_a')
    checks[name+'-target'] = image(new[name], *spec)
subprocess.run([sys.executable, recovery.parent/'tools/check-vendor.py', new['vendor']], check=True)
package(str(args.prefix)+'.zip', checks, tools, new)
