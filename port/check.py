#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Inspect the signed tree before emitting a timelm partition image."""
from pathlib import Path
from zipfile import ZipFile
import os
import sys


def require(condition, why):
    if not condition:
        raise SystemExit("FAIL " + str(why))


def check(system):
    cm = Path(os.environ["WORK"]) / "out/target/product/timelm/system"
    miui = Path(os.environ["PATCHROM"]) / "miui/XXHDPI/system"
    props = (system / "build.prop").read_text().splitlines()
    for prop in ("ro.product.device=timelm", "ro.build.version.sdk=19",
                 "ro.miui.ui.version.name=V7", "ro.miui.ui.version.code=5", "ro.sf.lcd_density=480",
                 "ro.bq.gpu_to_cpu_unsupported=1"):
        require(prop in props, prop)
    stock = {a.name for a in miui.glob("*app/*.apk")}
    apps = [a for a in system.glob("*app/*.apk")]
    require(len(stock) == 81, "MiCode manifest")
    require(len(apps) == len({a.name for a in apps}) == 99, "app count or duplicate")
    require(stock.issubset({a.name for a in apps}), "missing MIUI app")
    for path in ("app/Camera2.apk", "priv-app/QuickSearchBox.apk", "priv-app/MiuiKeyguard.apk",
                 "priv-app/MiuiHome.apk", "priv-app/MiuiSystemUI.apk", "framework/framework-ext-res.apk",
                 "etc/timelm-miui/gallery/city.db", "lib/libkcmutil.so", "lib/liblzma.so",
                 "lib/libxmpass_sdk_patcher.so", "lib/xmpass_libweibosdkcore.so",
                 "etc/timelm-miui/precust_theme/precust.zip", "etc/timelm-miui/resolves_miui.conf"):
        require((system / path).stat().st_size > 0, path)
    for path in ("bin/app_process", "bin/servicemanager", "bin/debuggerd", "bin/dexopt",
                 "lib/libselinux.so", "lib/libdvm.so", "lib/libandroid_runtime.so",
                 "lib/hw/hwcomposer.timelm.so", "lib/hw/gralloc.timelm.so",
                 "lib/egl/libGLES.so", "lib/egl/libGLES_timelm.so", "lib64/timelm/timelm-gpud",
                 "lib64/timelm/libvulkan_freedreno.so"):
        require((system / path).read_bytes() == (cm / path).read_bytes(), path)
    staged = Path(__file__).resolve().parents[1] / "gpu/.out/apps"
    for path, source in (("lib/egl/libGLES_timelm.so", "libGLES_timelm.so"),
                         ("lib64/timelm/timelm-gpud", "runtime/timelm-gpud")):
        require((system / path).read_bytes() == (staged / source).read_bytes(),
                f"stale GLES component in CM11 product: {path}")
    with ZipFile(system / "app/miuisystem.apk") as device:
        features = Path(__file__).resolve().parent / "project/timelm.xml"
        require(device.read("assets/device_features/timelm.xml") == features.read_bytes(),
                "MIUI device features")
    with ZipFile(system / "priv-app/MiuiKeyguard.apk") as keyguard:
        require(b"isAdapterReady\0" in keyguard.read("classes.dex"), "BLE guard")
    selinux = (system / "lib/libselinux.so").read_bytes()
    for uid in (b"miui_backup", b"miui_theme", b"miui_updater"):
        require(uid + b"\0" in selinux, uid)
    require(b"GET_PHONEBOOK_INDEX\0" in (system / "lib/libsqlite.so").read_bytes(),
            "MIUI fast-scroll index")
    manager = (system / "bin/servicemanager").read_bytes()
    for service in ("phone", "isms", "iphonesubinfo", "simphonebook"):
        for slot in range(3):
            alias = f"{service}.{slot}"
            require(alias.encode() + b"\0" in manager, alias)
    for path in ("bin/fdpp", "lib/libfdpp.so", "lib/libfdpp_jni.so"):
        require((system / path).read_bytes() == (miui.parent.parent / "system" / path).read_bytes(), path)
    require((system / "xbin/shelld").stat().st_size > 0, "MIUI theme service")
    for path in ("media/bootanimation.zip", "media/theme/theme_compatibility.xml",
                 "media/theme/default/lock_wallpaper"):
        require((system / path).read_bytes() == (miui / path).read_bytes(), path)
    for jar in ("framework", "framework2", "services", "android.policy", "telephony-common"):
        with ZipFile(system / "framework" / (jar + ".jar")) as apk:
            require(b"Miui" in apk.read("classes.dex"), jar)
            if jar == "framework":
                require(b"android.media.videoeditor." not in apk.read("preloaded-classes"), "preload")
                camera = apk.read("classes.dex")
                for callback in (b"CameraDataCallback", b"CameraMetaDataCallback"):
                    require(b"Landroid/hardware/Camera$" + callback + b";" in camera, callback)
                for name in (b"ITorchService", b"ITorchService$Stub", b"ITorchService$Stub$Proxy"):
                    require(b"Landroid/hardware/" + name + b";" in camera, name)
                require(b"getSupportedSelectableZoneAf" in camera, "Qualcomm focus modes")
    for path in ("app/miui.apk", "app/miuisystem.apk", "framework/framework-ext-res.apk",
                 "media/theme/default/icons"):
        require(("/system/" + path).encode() + b"\0" in (system / "lib/libdvm.so").read_bytes(), path)
    print("PASS MIUI 7, 81 MiCode apps, 18 product apps, 5 patched jars, native runtime and display")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
