#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Stage bundled ARM JNI dependencies for read-only system apps."""
import hashlib
from pathlib import Path
import re
import sys
import zipfile


def extract(system):
    # Android 4.2 skips native-library extraction for apps under /system.
    # Keep existing product libraries. Reject clashes between new payloads.
    dest = system / "lib"
    selected = {}
    for apk in sorted((system / "app").glob("*.apk")):
        with zipfile.ZipFile(apk) as package:
            for abi in ("armeabi-v7a", "armeabi"):
                files = [p for p in package.namelist()
                         if re.fullmatch("lib/" + abi + r"/lib[\w.+-]+\.so", p)]
                if files:
                    break
            for member in files:
                name = Path(member).name
                target = dest / name
                if target.is_symlink() or (target.exists() and name not in selected):
                    continue
                data = package.read(member)
                if data[:6] != b"\x7fELF\x01\x01" or data[18:20] != b"\x28\0":
                    raise ValueError((apk, member, "expected ARM32"))
                digest = hashlib.sha256(data).hexdigest()
                if name in selected and selected[name] != digest:
                    raise ValueError((apk, member, "incompatible duplicate"))
                selected[name] = digest
                target.write_bytes(data)
                target.chmod(0o644)
    print("Bundled ARM libraries", len(selected))


if __name__ == "__main__":
    extract(Path(sys.argv[1]))
