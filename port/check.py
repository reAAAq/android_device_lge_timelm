#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check app selection, boot class ownership and the native timelm stack."""
from pathlib import Path
import sys
import struct
import zipfile
from xml.etree import ElementTree as ET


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
    origin = stage.parent / "patchrom/build/ColorSystem/app"
    flags = "etc/permissions/com.oppo.features.xml"
    def features(base):
        return {node.attrib["name"] for node in ET.parse(base / flags).findall("feature")}
    unsupported = {"oppo." + item + ".support" for item in
                   ("camflash", "camfocus", "frontcam", "breath.light")}
    donor = features(origin.parent)
    require(unsupported <= donor and features(system) == donor - unsupported, flags)
    apps = {p.name for p in (system / "app").glob("*.apk")}
    expected = {p.name for p in origin.glob("*.apk")}
    require(len(expected) == 78 and expected <= apps, sorted(expected - apps))
    require("OppoLauncher.apk" in apps and "SystemUI.apk" in apps, "launcher and UI")
    for app in ("OppoLockScreenManager", "OppoLockScreenGlassBoard", "OppoPatternUnlock",
                "OppoPasswordUnlock", "OppoSimUnlockScreen"):
        require(app + ".apk" in apps, app)
    with zipfile.ZipFile(system / "framework/android.policy.jar") as policy:
        dex = policy.read("classes.dex")
        for token in (b"OppoKeyguardViewMediator;", b"com.oppo.keyguard.LockScreenManagerService",
                      b"com.oppo.LockScreenGlassBoard.OppoLockScreenGlassBoard"):
            require(token in dex, "missing keyguard dependency " + token.decode())
    for name in ("SystemUI", "SettingsProvider", "OppoLauncher", "OppoLockScreenGlassBoard"):
        with zipfile.ZipFile(system / "app" / (name + ".apk")) as apk:
            require(apk.read("classes.dex") == (stage / "out" / name / "classes.dex").read_bytes(),
                    name + " lost its rebuilt dex during fullota")
    require("Trebuchet.apk" not in apps, "conflicting home")
    for apk in sorted(system.glob("*/*.apk")):
        with zipfile.ZipFile(apk) as package:
            require("AndroidManifest.xml" in package.namelist(), apk)
            require(any(f.startswith("META-INF/") and f.endswith((".RSA", ".DSA", ".EC"))
                        for f in package.namelist()), "unsigned " + apk.name)
    require((system / "framework/oppo-framework-res.apk").stat().st_size > 0, "vendor resources")
    init = (stage / "root/init.rc").read_text().splitlines()
    paths, = [s.split()[-1].split(":") for s in init if s.strip().startswith("export BOOTCLASSPATH ")]
    require("/system/framework/oppo-framework.jar" in paths, "boot extension")
    owners = {}
    for name in paths:
        jar = system / name.removeprefix("/system/")
        for key in descriptors(jar):
            require(key not in owners, (key, owners.get(key), name))
            owners[key] = name
    require(any(k.startswith(b"Loppo/") for k in owners), "vendor classes")
    with zipfile.ZipFile(system / "framework/framework.jar") as framework:
        require(b"debug.timelm.hwui" in framework.read("classes.dex"), "HWUI policy")
    for pattern in ["etc/timelm-camera/*", "lib/hw/*.so", "lib/egl/*", "lib64/timelm/*", "bin/timelm-*",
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
