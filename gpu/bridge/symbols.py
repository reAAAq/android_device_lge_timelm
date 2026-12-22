#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Fail when the KitKat GLES header gains an unimplemented public entry point."""
from pathlib import Path
import re
from subprocess import check_output
import sys

include, build = map(Path, sys.argv[1:])
lib = build / "libGLES_timelm.so"
defined = check_output(["nm", "-D", "--defined-only", lib], text=True)
for api in ("GLES/gl.h", "GLES2/gl2.h", "GLES3/gl3.h"):
    expected = set(re.findall(r"GL_APIENTRY\s+(gl\w+)\s*\(", (include / api).read_text()))
    missing = expected.difference(defined.split())
    if not expected or missing:
        sys.exit(f"{api}: empty API or missing {sorted(missing)}")
    print(api, len(expected), "symbols present")

for program in ("cm7-es1", "cm7-es2", "cm7-load", "cm7-lifecycle", "cm7-es3", "cm7-threads"):
    elf = check_output(["readelf", "-hld", build / program], text=True)
    needed = set(re.findall(r"Shared library: \[(.*?)\]", elf))
    if not ("ELF32" in elf and "/system/bin/linker" in elf and "libGLES_timelm.so" in needed
            and needed <= {"libGLES_timelm.so", "libc.so", "libm.so", "libdl.so"}):
        sys.exit(f"{program}: wrong ARM32 linker or unexpected dependencies: {needed}")
