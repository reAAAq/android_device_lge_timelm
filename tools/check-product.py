#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Verify the native product before a timelm split boot."""
import argparse
import gzip
import hashlib
import struct
from pathlib import Path


def require(ok, message):
    if not ok:
        raise SystemExit("FAIL " + message)


def read_ramdisk(path):
    data = gzip.decompress(path.read_bytes())
    entries = {}
    offset = 0
    while True:
        require(data[offset:offset+6] == b"070701", "invalid newc header")
        fields = [int(data[i:i+8], 16) for i in range(offset+6, offset+110, 8)]
        size, namesize = fields[6], fields[11]
        offset += 110
        name = data[offset:offset+namesize-1].decode("utf-8")
        if name == "TRAILER!!!":
            return entries
        offset = (offset + namesize + 3) & ~3
        require(name not in entries and offset + size <= len(data), name)
        entries[name] = (fields[1], data[offset:offset+size])
        offset = (offset + size + 3) & ~3


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="out/target/product/timelm")
    product = parser.parse_args().output
    system = product/"system"
    props = (system/"build.prop").read_text().splitlines()
    for kv in ("ro.product.name=cm_timelm", "ro.product.device=timelm",
               "ro.build.version.release=4.0.4", "ro.build.version.sdk=15",
               "ro.radio.noril=true"):
        require(kv in props, kv)
    densities = [p.split('=')[1] for p in props if p.startswith('ro.sf.lcd_density=')]
    require(len(densities) == 1 and densities[0] in ('240', '320', '480'), 'display density')
    require(any(line.startswith("ro.cm.version=9.") for line in props), "CM version")
    require("ro.miui.ui.version.name=V4" in props, "MIUI V4 product")
    for path in ("framework/framework.jar", "framework/services.jar", "app/MiuiSystemUI.apk",
                 "app/MiuiSettings.apk", "app/MiuiHome.apk", "app/MiuiThemes.apk",
                 "framework/framework-miui-res.apk", "framework/miui-framework.jar",
                 "framework/timelm-miui.jar", "etc/permissions/miui-framework.xml",
                 "media/theme/default/lockscreen", "media/theme/default/icons",
                 "media/bootanimation.zip", "usr/idc/touch_dev.idc",
                 "etc/vold.fstab", "etc/timelm-audio.load", "bin/timelm-adb-session"):
        require((system/path).stat().st_size > 0, path)
    for path in ("bin/servicemanager", "bin/surfaceflinger", "bin/timelm-adbd",
                 "bin/timelm-sdcard", "bin/app_process", "lib/egl/libGLES_android.so", "lib/libhardware_legacy.so",
                 "lib/hw/gralloc.timelm.so", "lib/hw/hwcomposer.timelm.so", "lib/hw/lights.timelm.so", "lib/hw/sensors.timelm.so",
                 "lib/hw/audio.primary.timelm.so", "lib/hw/audio_policy.default.so"):
        elf = (system/path).read_bytes()
        require(elf[:5] == b"\x7fELF\x01" and elf[18:20] == b"\x28\x00", path)
        if "/hw/" in path:
            require(b"HMI\0" in elf, "missing HAL descriptor "+path)
    legacy = (system/"lib/libhardware_legacy.so").read_bytes()
    for token in (b"/dev/tspdrv\0", b"vibrator_exists\0", b"/lib/timelm/wlan.ko\0"):
        require(token in legacy, str(token))
    require(not (system/"bin/timelm-touch").exists(), "stale touch bridge")
    ramdisk = read_ramdisk(product/"ramdisk.img")
    require(b"root=$host/.timelm-miui-v4\n" in ramdisk["bin/timelm-data"][1], "MIUI data root")
    require(b":/system/framework/timelm-miui.jar\n" in ramdisk["init.rc"][1], "MIUI boot jar")
    for path in ("init", "init.rc", "ueventd.rc", "init.timelm.rc", "ueventd.timelm.rc",
                 "sbin/timelm_nodes", "bin/timelm-prepare", "bin/timelm-fs", "bin/timelm-data"):
        require(ramdisk[path][1] == (product/"root"/path).read_bytes(), path)
    require(b"on emmc-fs" in ramdisk["init.timelm.rc"][1], "emmc-fs trigger")
    require(b"service sdcard /system/bin/timelm-sdcard /data/media 1023 1023\n    class main"
            in ramdisk["init.timelm.rc"][1], "emulated storage startup")
    inputs = product/"obj/SHARED_LIBRARIES/libinput_intermediates"
    require("device/lge/timelm/compat/input/event_clock.h" in (inputs/"EventHub.P").read_text(),
            "EventHub clock selection")
    for path in inputs.glob("*.P"):
        if path.name != "EventHub.P":
            require("compat/input/event_clock.h" not in path.read_text(), path.name)
    bluez = product/"obj/SHARED_LIBRARIES/libbluetoothd_intermediates"
    require("timelm-adapter.c" in (bluez/"adapter.P").read_text(), "BlueZ power ordering")
    require((system/"etc/permissions/android.hardware.bluetooth.xml").exists(), "Bluetooth feature")
    require(ramdisk["bin/timelm-gpu-ready"][1] ==
            (product/"root/bin/timelm-gpu-ready").read_bytes(), "GPU readiness script")
    manifest = Path(__file__).resolve().parents[1]/"gpu/.out/apps/SHA256SUMS"
    gpu = "ro.opengles.version=131072" in props
    require(gpu == manifest.is_file(), "GPU product and local runtime disagree")
    require(gpu == (system/"lib/egl/libGLES_timelm.so").exists(), "EGL client selection")
    require("ro.config.disable_hw_accel=true" not in props, "HWUI globally disabled")
    require((system/"lib/libhwui.so").is_file(), "hardware renderer")
    runtime = (system/"lib/libandroid_runtime.so").read_bytes()
    require(b"libhwui.so" in runtime and b"uirenderer" in runtime, "HWUI JNI objects")
    for resource in (b"EP8SkBitmap", b"EP6SkPath", b"EPNS0_10SkiaShaderE", b"EPNS0_15SkiaColorFilterE"):
        require(b"ResourceCache10destructor" + resource in runtime,
                "missing HWUI resource destructor " + resource.decode())
    require(b"ResourceCache7recycleEP8SkBitmap" in runtime, "HWUI bitmap recycling")
    require(b"debug.timelm.hwui" in (system/"lib/libEGL.so").read_bytes(), "HWUI routing")
    if gpu:
        require("debug.timelm.hwui=apps" in props and "debug.timelm.sf=gpu" in props, "GPU policy")
        require(b"debug.timelm.sf" in (system/"lib/libEGL.so").read_bytes(), "EGL compositor selection")
        require((system/"lib/egl/egl.cfg").read_text().splitlines() ==
                ["0 0 android", "0 1 timelm"], "software fallback and hardware EGL")
        require(b"socket timelm_gpu seqpacket 0666 root root" in ramdisk["init.timelm.rc"][1],
                "GPU service socket")
        require(b"/dev/socket/timelm_gpu" in (system/"lib/egl/libGLES_timelm.so").read_bytes(),
                "expected the apps build of the EGL client")
        paths = {"libGLES_timelm.so": "lib/egl/libGLES_timelm.so",
                 "timelm-ld64": "bin/timelm-ld64"}
        for line in manifest.read_text().splitlines():
            digest, name = line.split("  ", 1)
            target = paths.get(name, "lib64/timelm/" + Path(name).name)
            require(hashlib.sha256((system/target).read_bytes()).hexdigest() == digest, name)
        require((system/"bin/timelm-gpu").read_bytes() ==
                (manifest.parents[2]/"bridge/start-apps").read_bytes(), "GPU launcher")
        print("PASS per-app EGL, ARM64 runtime and init socket")
    img = product/"system.img"
    require(img.stat().st_size == 1192992768, "raw system_a size")
    with img.open("rb") as f:
        f.seek(1080)
        require(f.read(2) == b"\x53\xef", "ext4 magic")
    print("PASS cm_timelm API 15, ARM32 HALs, native init, raw system_a")


if __name__ == "__main__":
    main()
