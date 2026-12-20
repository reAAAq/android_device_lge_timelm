# SPDX-License-Identifier: Apache-2.0
"""Emit class signatures for javac from the pinned baksmali output.

Only the header jar sees these classfiles. The boot jar contains the actual
MiCode implementations assembled by smali.
"""
import ast
import re
import struct
from collections import defaultdict
from zipfile import ZipFile


def u2(*args):
    return struct.pack('>' + 'H' * len(args), *args)


class Pool:
    def __init__(self):
        self.entries = {}

    def put(self, entry):
        return self.entries.setdefault(entry, len(self.entries) + 1)

    def utf(self, s):
        b = s.encode('utf-8').replace(b'\x00', b'\xc0\x80')
        return self.put(b'\1' + u2(len(b)) + b)

    def cls(self, s):
        return self.put(b'\7' + u2(self.utf(s)))

    def constant(self, desc, s):
        if desc == 'Ljava/lang/String;' and s.startswith('"'):
            return self.put(b'\10' + u2(self.utf(ast.literal_eval(s))))
        if desc in ('I', 'C', 'Z', 'B', 'S'):
            value = {'true': '1', 'false': '0'}.get(s, s)
            if re.fullmatch(r'-?(?:0x[\da-fA-F]+|\d+)[st]?', value):
                return self.put(b'\3' + struct.pack('>I', int(value.rstrip('st'), 0) & 0xffffffff))


def access(tokens):
    flags = 'public private protected static final synchronized volatile transient native interface abstract strictfp synthetic annotation enum'.split()
    return sum(1 << i for i, flag in enumerate(flags) if flag in tokens)


def write_jar(files, dest):
    nested = defaultdict(list)
    for name, path in files.items():
        if '$' not in name:
            continue
        owner, child = name.rsplit('$', 1)
        if owner in files and not child[0].isdigit():
            flags = re.search(r'InnerClass;\s+accessFlags = (\S+)', path.read_text())
            entry = (name, owner, child, int(flags[1], 0) if flags else 1)
            nested[owner].append(entry)
            nested[name].append(entry)
    with ZipFile(dest, 'w') as jar:
        for name, path in sorted(files.items()):
            pool = Pool()
            members = {'.field': [], '.method': []}
            interfaces = []
            for line in path.read_text().splitlines():
                if not line.startswith(('.class ', '.super ', '.implements ', '.field ', '.method ')):
                    continue
                decl, _, value = line.partition(' = ')
                kind, *flags, sig = decl.split()
                mask = access(flags)
                if kind == '.class':
                    assert sig == 'L' + name + ';'
                    header = u2(mask, pool.cls(name))
                elif kind == '.super':
                    header += u2(pool.cls(sig[1:-1]))
                elif kind == '.implements':
                    interfaces.append(pool.cls(sig[1:-1]))
                else:
                    attrs = u2(0)
                    if kind == '.field':
                        key, desc = sig.split(':', 1)
                        idx = pool.constant(desc, value) if value and mask & 16 else None
                        if idx:
                            attrs = u2(1, pool.utf('ConstantValue'), 0, 2, idx)
                    else:
                        key, desc = sig.split('(', 1)
                        desc = '(' + desc
                    members[kind].append(u2(mask, pool.utf(key), pool.utf(desc)) + attrs)
            body = header + u2(len(interfaces), *interfaces)
            for group in members.values():
                body += u2(len(group)) + b''.join(group)
            table = b''.join(u2(pool.cls(n), pool.cls(o), pool.utf(c), f)
                             for n, o, c, f in nested[name])
            if table:
                body += u2(1, pool.utf('InnerClasses'), 0, 2 + len(table), len(nested[name])) + table
            else:
                body += u2(0)
            data = b'\xca\xfe\xba\xbe' + u2(0, 50, 1 + len(pool.entries))
            jar.writestr(name + '.class', data + b''.join(pool.entries) + body)
