#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check app selection, boot class ownership and the native timelm stack."""
from pathlib import Path
import sys
import struct
import zipfile


def require(value, detail):
    if not value:
        raise SystemExit("FAIL " + str(detail))


def descriptors(path):
    with zipfile.ZipFile(path) as archive:
        data = archive.read("classes.dex")
    require(data[:8] in (b"dex\n035\0", b"dex\n036\0"), path)
    def word(offset):
        return struct.unpack_from("<I", data, offset)[0]
    require(word(32) == len(data) and word(88) <= 65536, path)
    # class_def -> type_id -> string_id -> length-prefixed descriptor.
    for i in range(word(96)):
        index = word(word(100) + i * 32)
        sid = word(word(68) + index * 4)
        address = word(word(60) + sid * 4)
        while data[address] & 128:
            address += 1
        yield data[address + 1:data.index(b"\0", address + 1)]


def verify(stage, product):
    system = stage / "images/system"
    props = (system / "build.prop").read_text().splitlines()
    for prop in ["ro.build.version.sdk=17", "ro.build.version.release=4.2.2",
                 "ro.product.device=timelm", "ro.sf.lcd_density=320",
                 "ro.product.locale.language=zh", "ro.product.locale.region=CN",
                 "debug.timelm.sf=gpu", "debug.timelm.hwui=apps"]:
        require(prop in props, prop)
    # Every vendor system app in the pinned release must be present.
    origin = stage.parent / "patchrom/miui/XHDPI/system/app"
    apps = {p.name for p in (system / "app").glob("*.apk")}
    expected = {p.name for p in origin.glob("*.apk")}
    require(len(expected) == 57 and expected <= apps, sorted(expected - apps))
    require("MiuiHome.apk" in apps and "MiuiSystemUI.apk" in apps, "launcher and UI")
    require("Trebuchet.apk" not in apps, "conflicting home")
    for apk in sorted(system.glob("*/*.apk")):
        with zipfile.ZipFile(apk) as package:
            require("AndroidManifest.xml" in package.namelist(), apk)
            require(any(f.startswith("META-INF/") and f.endswith((".RSA", ".DSA", ".EC"))
                        for f in package.namelist()), "unsigned " + apk.name)
    require((system / "framework/framework-miui-res.apk").stat().st_size > 0, "vendor resources")
    init = (stage / "root/init.rc").read_text().splitlines()
    paths, = [s.split()[-1].split(":") for s in init if s.strip().startswith("export BOOTCLASSPATH ")]
    require("/system/framework/framework_ext.jar" in paths, "boot extension")
    rc = (stage / "root/init.timelm.rc").read_text()
    require("service miui_shelld /system/xbin/shelld\n    class main\n    user root\n    group root\n" in rc and
            (system / "xbin/shelld").stat().st_size, "MIUI shell service")
    owners = {}
    for name in paths:
        jar = system / name.removeprefix("/system/")
        for key in descriptors(jar):
            require(key not in owners, (key, owners.get(key), name))
            owners[key] = name
    require(any(k.startswith(b"Lmiui/") for k in owners), "vendor classes")
    with zipfile.ZipFile(system / "framework/framework.jar") as framework:
        require(b"debug.timelm.hwui" in framework.read("classes.dex"), "HWUI policy")
    for pattern in ["etc/timelm-camera/*", "lib/hw/*.so", "lib/egl/*", "lib64/timelm/*", "bin/installd", "bin/timelm-*",
                    "lib/libhwui.so", "lib/libEGL.so", "lib/libandroid_runtime.so", "bin/surfaceflinger"]:
        for base in (product / "system").glob(pattern):
            if base.is_file():
                entry = system / base.relative_to(product / "system")
                require(entry.read_bytes() == base.read_bytes(), entry)
    for base in (product / "system").rglob("*"):
        if base.is_symlink():
            entry = system / base.relative_to(product / "system")
            require(entry.is_symlink() and entry.readlink() == base.readlink(), entry)
    print("PASS", len(apps), "system apps,", len(expected), "vendor apps,",
          len(owners), "boot classes, ARM HALs, EGL and xhdpi")


if __name__ == "__main__":
    verify(*map(Path, sys.argv[1:]))
