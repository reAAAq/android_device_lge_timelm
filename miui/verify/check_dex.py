#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check member references in the installed MIUI jars and APKs against CM9.

This reads DEX tables without loading code. It checks names and descriptors,
not access checks, resources, reflection, JNI resolution or runtime behavior.
"""
import struct
import sys
from pathlib import Path
from zipfile import ZipFile


class Dex:
    def __init__(self, path):
        with ZipFile(path) as archive:
            data = archive.read('classes.dex')
        if data[:8] != b'dex\n035\0':
            raise ValueError(f'{path}: expected Dalvik DEX 035')

        def table(offset, fmt):
            count, start = struct.unpack_from('<II', data, offset)
            row = struct.Struct('<' + fmt)
            return row.iter_unpack(data[start:start + count * row.size])

        def string(pos):
            while data[pos] & 128:  # skip the UTF-16 length
                pos += 1
            return data[pos + 1:data.index(b'\0', pos + 1)].decode('utf8', 'replace')

        def type_list(offset):
            if not offset:
                return []
            count, = struct.unpack_from('<I', data, offset)
            return [types[i] for i in struct.unpack_from(f'<{count}H', data, offset + 4)]

        strings = [string(p) for p, in table(56, 'I')]
        types = [strings[t] for t, in table(64, 'I')]
        protos = ['(' + ''.join(type_list(p)) + ')' + types[t]
                  for _, t, p in table(72, 'III')]
        fields = [(types[c], strings[n] + ':' + types[t]) for c, t, n in table(80, 'HHI')]
        methods = [(types[c], strings[n] + protos[t]) for c, t, n in table(88, 'HHI')]
        self.references = fields + methods
        self.classes = {}

        def read_uleb():
            nonlocal pos
            value = 0
            for bits in range(0, 35, 7):
                byte = data[pos]
                pos += 1
                value |= (byte & 127) << bits
                if byte < 128:
                    return value
            raise ValueError('invalid ULEB128')

        for cls, _, parent, interfaces, _, _, pos, _ in table(96, '8I'):
            parents = ([] if parent == 0xffffffff else [types[parent]]) + type_list(interfaces)
            definitions = set()
            if pos:
                counts = [read_uleb() for _ in range(4)]
                for group, count in enumerate(counts):
                    index = 0
                    for _ in range(count):
                        index += read_uleb()
                        definitions.add((fields if group < 2 else methods)[index][1])
                        read_uleb()  # access flags
                        if group >= 2:
                            read_uleb()  # code offset
            self.classes[types[cls]] = parents, definitions


def resolves(classes, owner, member):
    if owner not in classes:
        return False
    parents, members = classes[owner]
    if member in members:
        return True
    return not member.startswith('<') and any(resolves(classes, p, member) for p in parents)


def check(product):
    framework = product / 'system/framework'
    rc = (product / 'root/init.rc').read_text().splitlines()
    boot, = [line.split()[2].split(':') for line in rc
             if line.strip().startswith('export BOOTCLASSPATH ')]
    classes = {}
    extra = None
    for absolute in boot:
        path = product / absolute.lstrip('/')
        dex = Dex(path)
        overlap = classes.keys() & dex.classes.keys()
        if overlap:
            raise ValueError(f'Duplicate boot classes in {path.name}: {sorted(overlap)[:5]}')
        classes.update(dex.classes)
        if path.name == 'timelm-miui.jar':
            extra = dex
    if extra is None or len(extra.classes) != 733:
        raise ValueError('Unexpected MIUI boot extension set')
    print('PASS', len(classes), 'unique boot classes including 733 MIUI additions')

    def verify(label, module, scope):
        missing = [c + '->' + m for c, m in module.references
                   if not c.startswith('[') and not resolves(scope, c, m)]
        if missing:
            raise ValueError(f'{label}: {len(missing)} unresolved references, {missing[:8]}')
        print('PASS', label, len(module.references), 'field and method IDs')

    verify('timelm-miui.jar', extra, classes)
    shared = Dex(framework / 'miui-framework.jar')
    if classes.keys() & shared.classes.keys():
        raise ValueError('Shared MIUI types shadowed by the boot loader')
    classes.update(shared.classes)
    verify('miui-framework.jar', shared, classes)
    for name in ('MiuiHome', 'MiuiSystemUI', 'MiuiSettings', 'MiuiThemes'):
        apk = Dex(product / 'system/app' / (name + '.apk'))
        if classes.keys() & apk.classes.keys():
            raise ValueError(f'{name} types shadowed by the platform')
        scope = classes.copy()
        scope.update(apk.classes)
        verify(name, apk, scope)


if __name__ == '__main__':
    check(Path(sys.argv[1]))
