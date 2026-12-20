#!/usr/bin/env python3
"""Generate paired recovery ZIPs from a checked split release and full source images."""
import argparse
import hashlib
from pathlib import Path
import re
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
p.add_argument('release', type=Path, help='verified make-trial --split release')
p.add_argument('source', type=Path, help='directory with boot.img, system.img, layout and partitions.sha256')
p.add_argument('prefix', type=Path)
args = p.parse_args()
# A downgrade to another split build must retain the direct userdata layout.
layout_file = args.source/'layout'
if not layout_file.is_file():
    p.error('Record the installed data layout (v1 or v2) in source/layout')
previous = layout_file.read_text().strip()
if previous not in ('v1', 'v2'):
    p.error('Unknown source data layout')
recovery = Path(__file__).resolve().parents[2]/'recovery'
tools = {'system-map': args.release/'system-map', 'migrate-data': recovery/'migrate-data'}
checks = {name: digest(path) for name, path in tools.items()}
for row in (args.source/'partitions.sha256').read_text().splitlines():
    match = re.fullmatch(r'([0-9a-f]{64})  /dev/block/(?:by-name|mapper)/(boot_a|system_a|recovery_a|dtbo_a|vbmeta_a)', row)
    if not match or match[2] in checks:
        p.error('Unexpected source manifest')
    checks[match[2]] = match[1]
if len(checks) != 7:
    p.error('Incomplete source manifest')
old = {'boot': args.source/'boot.img', 'system': args.source/'system.img'}
new = {'boot': args.release/'rev102-empty-dtbo/boot.img', 'system': args.release/'system.img'}
for name, spec in [('boot', (100663296, b'ANDROID!', 0)), ('system', (1192992768, b'\x53\xef', 1080))]:
    checks[name+'-source'] = image(old[name], *spec)
    if checks.pop(name+'_a') != checks[name+'-source']:
        p.error('Incorrect source '+name)
    checks[name+'-target'] = image(new[name], *spec)
package(str(args.prefix)+'.zip', dict(checks, layout='v2'), tools, new)
for name in old:
    a, b = name+'-source', name+'-target'
    checks[a], checks[b] = checks[b], checks[a]
package(str(args.prefix)+'_back.zip', dict(checks, layout=previous), tools, old)
