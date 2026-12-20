#!/usr/bin/env python3
"""Check a pair of already signature-verified v2 to v2 navigation packages."""
from hashlib import sha256
from pathlib import Path
import argparse
import re
from zipfile import ZipFile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('installed', type=Path)
p.add_argument('upgrade', type=Path)
p.add_argument('rollback', type=Path)
args = p.parse_args()
board = Path(__file__).resolve().parents[1]


def check(ok, msg):
    if not ok:
        raise ValueError(msg)


def digest(z, entry):
    h = sha256()
    with z.open(entry) as f:
        for chunk in iter(lambda: f.read(1024*1024), b''):
            h.update(chunk)
    return h.hexdigest()


initial = {}
for line in args.installed.read_text().splitlines():
    value, path = line.split()
    key = Path(path).name
    check(re.fullmatch('[0-9a-f]{64}', value) and key not in initial, path)
    initial[key] = value
state = dict(initial)
for package in (args.upgrade, args.rollback):
    with ZipFile(package) as z:
        def field(key):
            return z.read('checks/'+key).decode('ascii').strip()
        check(len(z.namelist()) == len(set(z.namelist())), 'duplicate entries')
        check(field('layout') == 'v2', 'manual data migration requested')
        check(z.read('META-INF/com/google/android/update-binary') ==
              (board/'recovery/install-split').read_bytes(), 'installer mismatch')
        check(z.read('tools/migrate-data') == (board/'recovery/migrate-data').read_bytes(),
              'layout tool mismatch')
        for binary in ('system-map','migrate-data'):
            check(digest(z,'tools/'+binary) == field(binary), binary)
        for name in ('dtbo_a','recovery_a','vbmeta_a'):
            check(field(name) == initial[name], name)
        for name,size in [('boot',100663296),('system',1192992768)]:
            entry = name+'.img'
            check(z.getinfo(entry).file_size == size, entry)
            check(state[name+'_a'] == field(name+'-source'), 'unexpected source for '+entry)
            state[name+'_a'] = digest(z,entry)
            check(state[name+'_a'] == field(name+'-target'), 'target mismatch for '+entry)
        print('PASS', package, 'v2')
check(initial == state, 'rollback images differ')
print('PASS reverse restores both original images with v2 userdata')
