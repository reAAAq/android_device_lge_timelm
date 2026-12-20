#!/usr/bin/env python3
"""Package a timelm debug boot update. Sign the output with signapk -w."""
import argparse
import hashlib
from pathlib import Path
import re
from zipfile import ZIP_DEFLATED, ZipFile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('image', type=Path)
p.add_argument('preflight', type=Path, help='sha256sum output for boot_a, dtbo_a, recovery_a and vbmeta_a')
p.add_argument('output', type=Path)
args = p.parse_args()
boot = args.image.read_bytes()
if len(boot) != 96*1024*1024 or not boot.startswith(b'ANDROID!') or boot[-64:-60] != b'AVBf':
    p.error('Expected a complete timelm boot partition image')
hashes = {}
for line in args.preflight.read_text().splitlines():
    m = re.fullmatch(r'([0-9a-f]{64})  /dev/block/by-name/(boot_a|dtbo_a|recovery_a|vbmeta_a)', line)
    if m:
        if m[2] in hashes:
            p.error('Duplicate partition in preflight')
        hashes[m[2]] = m[1]
if len(hashes) != 4:
    p.error('Missing partition hashes')
hashes['source'] = hashes.pop('boot_a')
hashes['target'] = hashlib.sha256(boot).hexdigest()
installer = Path(__file__).resolve().parents[1]/'recovery/update-binary'
with ZipFile(args.output, 'x', compression=ZIP_DEFLATED, compresslevel=3) as z:
    z.write(installer, 'META-INF/com/google/android/update-binary')
    z.writestr('META-INF/com/google/android/updater-script', '# Installation handled by update-binary.\n')
    for name, value in hashes.items():
        z.writestr('checks/'+name, value+'\n')
    z.writestr('boot.img', boot)
print('Target SHA-256', hashes['target'])
