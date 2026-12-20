#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Compare the stock ARM32 Adreno libraries to this CM7 image, without loading them."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

reader = os.environ.get("READELF", "readelf")
vendor = "/run/timelm-stock/vendor/lib/"
drivers = ["egl/libEGL_adreno.so", "egl/libGLESv1_CM_adreno.so",
           "egl/libGLESv2_adreno.so", "libgsl.so", "libadreno_utils.so",
           "libllvm-glnext.so"]


def adb(*args):
    return subprocess.check_output(["adb", *args], text=True)


def inspect(path, tmp):
    file = tmp / Path(path).name
    adb("pull", path, str(file))
    data = subprocess.check_output([reader, "-h", "-d", "-W", "--dyn-syms", file],
                                   text=True)
    if not re.search(r"Class:\s+ELF32", data) or not re.search(r"Machine:\s+ARM\b", data):
        raise ValueError(f"Expected ELF32 ARM in {path}")
    imports, exports = set(), set()
    for line in data.splitlines():
        fields = line.split()
        if len(fields) < 8 or fields[4] not in ("GLOBAL", "WEAK"):
            continue
        name = fields[7].split("@")[0]
        if fields[6] != "UND":
            exports.add(name)
        elif fields[4] == "GLOBAL":
            imports.add(name)
    return set(re.findall(r"Shared library: \[(.*?)\]", data)), imports, exports


def main():
    system = set(adb("shell", "ls -1 /system/lib").split())
    needed, required, provided = set(), set(), set()
    with tempfile.TemporaryDirectory() as tmp:
        for lib in drivers:
            deps, imports, exports = inspect(vendor + lib, Path(tmp))
            print(f"{Path(lib).name} needs", *sorted(deps))
            needed.update(deps)
            required.update(imports)
            provided.update(exports)
        for lib in sorted(needed & system):
            if not re.fullmatch(r"lib[\w.+-]+\.so", lib):
                raise ValueError(lib)
            provided.update(inspect("/system/lib/" + lib, Path(tmp))[2])
    absent = needed - system - {Path(p).name for p in drivers}
    print("Missing DT_NEEDED after adding the six vendor libraries:", *sorted(absent))
    # Name-only lower bound on imports lacking a provider in this set.
    # Versions, dlopen and private structure layouts require separate checks.
    missing = sorted(required - provided)
    print("Unmatched strong import names:", len(missing))
    print("Non-C++ examples:", *[s for s in missing if not s.startswith("_Z")][:36])


if __name__ == "__main__":
    main()
