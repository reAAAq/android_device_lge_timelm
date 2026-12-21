#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check the shipped file set independently of the build staging directory."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile


def expected(tree):
    files = {}
    for group in ('lineage', 'platform'):
        for line in (tree/'vendor'/(group+'.sha256')).read_text().splitlines():
            digest, src = line.split()
            part, name = src.split('/', 1)
            if part not in ('system', 'vendor') or '..' in Path(src).parts:
                raise ValueError('unexpected vendor input ' + src)
            dest = name if part == 'vendor' else 'timelm/' + src
            if dest in files:
                raise ValueError('duplicate vendor destination ' + dest)
            files[dest] = digest
    return files


def validate(image):
    tree = Path(__file__).resolve().parents[1]
    files = expected(tree)
    if image.stat().st_size != 375083008:
        raise ValueError('expected raw vendor_a extent')
    host = tree/'out/erofs'
    command = [host/'ld-linux-x86-64.so.2', '--library-path', host, host/'fsck.erofs']
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)/'vendor'
        subprocess.run(command + ['--preserve-perms', '--no-preserve-owner', '--extract='+str(root), image], check=True)
        got = {}
        for f in root.rglob('*'):
            if f.is_symlink() or not (f.is_dir() or f.is_file()):
                raise ValueError('unexpected vendor inode ' + str(f))
            if f.is_file():
                got[str(f.relative_to(root))] = hashlib.sha256(f.read_bytes()).hexdigest()
        if got != files:
            bad = sorted(k for k in set(got) | set(files) if got.get(k) != files.get(k))
            raise ValueError('vendor contents differ: ' + ', '.join(bad))
        if (root/'timelm/system/bin/bootstrap/linker64').stat().st_mode & 0o111 != 0o111:
            raise ValueError('arm64 linker is not executable')
    print('PASS vendor_a EROFS, %d verified files' % len(files))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    validate(parser.parse_args().image)
