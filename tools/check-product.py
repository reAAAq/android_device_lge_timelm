#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Verify the native product before a timelm split boot."""
import argparse
import gzip
import hashlib
import re
import struct
import subprocess
import sys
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


def check_gpu_pair(client, worker):
    # A matching SHA256SUMS can still describe two different protocol
    # builds or the legacy ES2 runtime. Reject both before a flash.
    def protocol(path):
        tags = set(re.findall(rb"timelm-gles3-wire-[0-9a-f]{8}", path.read_bytes()))
        require(len(tags) == 1, f"missing or ambiguous ES3 wire version in {path.name}")
        return tags.pop()
    require(protocol(client) == protocol(worker), "EGL client and GPU worker wire mismatch")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="out/target/product/timelm")
    product = parser.parse_args().output
    system = product/"system"
    props = (system/"build.prop").read_text().splitlines()
    for kv in ("ro.product.name=cm_timelm", "ro.product.device=timelm",
               "ro.build.version.release=4.4.4", "ro.build.version.sdk=19",
               "ro.zygote.disable_gl_preload=true", "ro.sf.lcd_density=480", "ro.radio.noril=true"):
        require(kv in props, kv)
    require(any(line.startswith("ro.cm.version=11") for line in props), "CM version")
    for path in ("framework/framework.jar", "framework/services.jar", "priv-app/SystemUI.apk",
                 "priv-app/Settings.apk", "media/bootanimation.zip", "usr/idc/touch_dev.idc",
                 "etc/media_profiles.xml", "etc/media_codecs.xml", "etc/timelm-audio.load", "etc/audio_policy.conf", "bin/timelm-adb-session"):
        require((system/path).stat().st_size > 0, path)
    for path in ("bin/wpa_supplicant", "bin/servicemanager", "bin/surfaceflinger", "bin/timelm-adbd",
                 "bin/timelm-ffs-watch", "bin/sdcard", "bin/app_process", "lib/egl/libGLES_android.so", "lib/libhardware_legacy.so",
                 "lib/libandroid_runtime.so", "lib/egl/libGLES.so",
                 "lib/libstagefrighthw.so", "lib/hw/power.timelm.so", "lib/hw/gralloc.timelm.so", "lib/hw/hwcomposer.timelm.so", "lib/hw/lights.timelm.so", "lib/hw/sensors.timelm.so",
                 "lib/hw/camera.timelm.so", "lib/hw/bluetooth.default.so", "lib/hw/audio.primary.timelm.so", "lib/hw/audio_policy.default.so"):
        elf = (system/path).read_bytes()
        require(elf[:5] == b"\x7fELF\x01" and elf[18:20] == b"\x28\x00", path)
        if "/hw/" in path:
            require(b"HMI\0" in elf, "missing HAL descriptor "+path)
    decoder = b'OMX.timelm.video.decoder.avc'
    plugin = (system/"lib/libstagefrighthw.so").read_bytes()
    require(b'createOMXPlugin\0' in plugin and decoder in plugin
            and decoder in (system/"etc/media_codecs.xml").read_bytes(), "Venus OMX registration")
    camera = system/"etc/timelm-camera"
    worker = (camera/"worker").read_bytes()
    require(worker[:5] == b"\x7fELF\x02" and worker[18:20] == b"\xb7\0", "arm64 CamX worker")
    require((camera/"props.bin").stat().st_size == 131072, "camera property area")
    require((system/"app/Gallery2.apk").stat().st_size > 0, "gallery application")
    require((system/"etc/permissions/android.hardware.camera.xml").is_file(), "rear camera feature")
    tree = Path(__file__).resolve().parents[1]
    subprocess.run([sys.executable, tree/"tools/check-camera.py", system], check=True)
    for name in ("launch", "worker", "props.bin"):
        source = tree/("hardware/camera" if name == "launch" else "out/camera")/name
        require(source.read_bytes() == (camera/name).read_bytes(), "camera " + name)
    runtime = (system/"lib/libandroid_runtime.so").read_bytes()
    driver = (system/"lib/egl/libGLES.so").read_bytes()
    require(b"debug.timelm.hwui" in driver and b"eglGetProcAddress" in driver, "EGL dispatch")
    require(b"BLUETOOTH_VENDOR_LIB_INTERFACE" in (system/"lib/libbt-vendor.so").read_bytes(),
            "Bluedroid vendor interface")
    require((system/"etc/permissions/android.hardware.bluetooth.xml").is_file(), "Bluetooth feature")
    legacy = (system/"lib/libhardware_legacy.so").read_bytes()
    for token in (b"/dev/tspdrv\0", b"vibrator_exists\0", b"/lib/timelm/wlan.ko\0"):
        require(token in legacy, str(token))
    require(not (system/"bin/timelm-touch").exists(), "stale touch bridge")
    ramdisk = read_ramdisk(product/"ramdisk.img")
    for path in ("init", "init.rc", "init.environ.rc", "sepolicy", "file_contexts", "fstab.timelm", "sbin/healthd", "ueventd.rc", "init.timelm.rc", "ueventd.timelm.rc",
                 "init.usb.rc", "bin/timelm-gadget", "sbin/timelm_nodes", "sbin/timelm_log",
                 "bin/timelm-prepare", "bin/timelm-fs", "bin/timelm-data"):
        require(ramdisk[path][1] == (product/"root"/path).read_bytes(), path)
    require(b"ro.adb.secure=1" in ramdisk["default.prop"][1].splitlines(), "USB ADB authentication")
    require(b"service timelm_gadget " in ramdisk["init.usb.rc"][1], "configfs USB configuration")
    require(b"service timelm_ffs /system/bin/timelm-ffs-watch" in ramdisk["init.usb.rc"][1].splitlines(),
            "FunctionFS reconnect service")
    require(b"setprop ctl.start timelm_ffs" in ramdisk["bin/timelm-gadget"][1],
            "start FunctionFS watcher before adbd")
    require(b"timelm_qos_device" in ramdisk["sepolicy"][1], "device policy")
    require(b"androidboot.emmc\0" in ramdisk["init"][1], "init built with WANTS_EMMC_BOOT")
    require(b"on emmc-fs" in ramdisk["init.timelm.rc"][1], "emmc-fs trigger")
    require(b"service wpa_supplicant /system/bin/wpa_supplicant " in ramdisk["init.timelm.rc"][1],
            "CM11 BSS delimiter support")
    require(b"service sdcard /system/bin/sdcard -u 1023 -g 1023 -l /data/media /mnt/shell/emulated\n    class main"
            in ramdisk["init.timelm.rc"][1], "emulated storage startup")
    require(b"socket timelm_cam stream 0600 media camera" in ramdisk["init.timelm.rc"][1],
            "camera socket ownership")
    init = ramdisk["init.rc"][1] + ramdisk["init.environ.rc"][1]
    for item in (b"/init.${ro.hardware}.rc", b"export BOOTCLASSPATH",
                 b"/system/framework/telephony-common.jar", b"/system/framework/services.jar"):
        require(item in init, item.decode())
    data = ramdisk["bin/timelm-data"][1]
    require(b"root=$host/.timelm-miui-v6\n" in data and b"timelm-miui-v6-v1" in data,
            "isolated userdata")
    require(not (system/"bin/hciattach").exists(), "obsolete kernel H4 adapter")
    require(ramdisk["bin/timelm-gpu-ready"][1] ==
            (product/"root/bin/timelm-gpu-ready").read_bytes(), "GPU readiness script")
    manifest = Path(__file__).resolve().parents[1]/"gpu/.out/apps/SHA256SUMS"
    gpu = "ro.opengles.version=196608" in props
    require(gpu == manifest.is_file(), "GPU product and local runtime disagree")
    require(gpu == (system/"lib/egl/libGLES_timelm.so").exists(), "EGL client selection")
    if gpu:
        require(b"debug.timelm.sf" in driver, "SF routing")
        require("debug.timelm.sf=gpu" in props, "SF GPU policy")
        require((system/"lib/libhwui.so").is_file() and b"libhwui.so" in runtime, "HWUI JNI")
        require(b"socket timelm_gpu seqpacket 0666 root root" in ramdisk["init.timelm.rc"][1],
                "GPU service socket")
        require(b"/dev/socket/timelm_gpu" in (system/"lib/egl/libGLES_timelm.so").read_bytes(),
                "expected the apps build of the EGL client")
        check_gpu_pair(system/"lib/egl/libGLES_timelm.so", system/"lib64/timelm/timelm-gpud")
        paths = {"libGLES_timelm.so": "lib/egl/libGLES_timelm.so",
                 "timelm-ld64": "bin/timelm-ld64"}
        for line in manifest.read_text().splitlines():
            digest, name = line.split("  ", 1)
            target = paths.get(name, "lib64/timelm/" + Path(name).name)
            require(hashlib.sha256((system/target).read_bytes()).hexdigest() == digest, name)
        require((system/"bin/timelm-gpu").read_bytes() ==
                (manifest.parents[2]/"bridge/start-apps").read_bytes(), "GPU launcher")
        print("PASS per-app EGL, ARM64 runtime and init socket")
    subprocess.run([sys.executable, tree/"tools/check-vendor.py", product/"vendor.img"], check=True)
    img = product/"system.img"
    require(img.stat().st_size == 1192992768, "raw system_a size")
    with img.open("rb") as f:
        f.seek(1080)
        require(f.read(2) == b"\x53\xef", "ext4 magic")
    print("PASS cm_timelm API 19, ARM32 HALs, native init, raw system_a")


if __name__ == "__main__":
    main()
