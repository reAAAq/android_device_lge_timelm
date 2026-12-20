#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check the unpacked CM7 product, ramdisk and sparse ext4 headers."""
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


def check_graphics(source, system, lines):
    manifest = source / "gpu/.out/apps/SHA256SUMS"
    enabled = manifest.is_file()
    require(enabled == ("ro.opengles.version=131072" in lines), "GPU property disagrees with staging")
    client = system / "lib/egl/libGLES_timelm.so"
    require(client.is_file() == enabled, "EGL client selection")
    require((system / "lib/egl/libGLES_android.so").is_file(), "software EGL")
    if not enabled:
        return
    require((system / "lib/egl/egl.cfg").read_text().splitlines() ==
            ["0 0 android", "0 1 timelm"], "EGL selection order")
    require(b"/dev/socket/timelm_gpu" in client.read_bytes(), "expected the app EGL driver")
    require((system / "bin/timelm-gpu").read_bytes() ==
            (source / "gpu/bridge/start-apps").read_bytes(), "renderer startup")
    targets = {"libGLES_timelm.so": client, "timelm-ld64": system / "bin/timelm-ld64"}
    names = set()
    for line in manifest.read_text().splitlines():
        digest, name = line.split("  ", 1)
        target = targets.get(name, system / "lib64/timelm" / Path(name).name)
        require(name not in names and hashlib.sha256(target.read_bytes()).hexdigest() == digest, name)
        names.add(name)
    require(set(targets) | {"runtime/timelm-gpud", "runtime/libvulkan_freedreno.so",
                            "runtime/turnip.json"} <= names, "incomplete GPU runtime")
    print("PASS application EGL, ARM64 runtime and software fallback")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="out/target/product/timelm")
    product = parser.parse_args().output
    source = Path(__file__).resolve().parents[1]
    # CM7 Make can reuse the generic vibrator.o after enabling the board
    # hook. Both sendit implementations then link, with the local one winning.
    legacy = (product / "system/lib/libhardware_legacy.so").read_bytes()
    require(b"/dev/tspdrv\0" in legacy and
            b"/sys/class/timed_output/vibrator/enable\0" not in legacy,
            "stale vibrator hook, rebuild libhardware_legacy/vibrator/vibrator.o")
    print("PASS libhardware_legacy uses the DW7800 device")
    flinger = (product / "system/lib/libaudioflinger.so").read_bytes()
    hardware = (product / "system/lib/libaudio.so").read_bytes()
    policy = (product / "system/lib/libaudiopolicy.so").read_bytes()
    require(b"libaudio.so\0" in flinger and b"libaudiopolicy.so\0" in flinger
            and b"createAudioPolicyManager\0" in flinger,
            "rebuild libaudioflinger after disabling generic audio")
    require(b"ro.kernel.qemu\0" in hardware and b"createAudioHardware\0" in hardware
            and b"PRI_MI2S_RX Audio Mixer MultiMedia1\0" in hardware
            and b"/dev/snd/afe/msm_audio_cal\0" in hardware
            and b"createAudioPolicyManager\0" in policy,
            "rebuild libaudiointerface, libaudio and libaudiopolicy")
    print("PASS AudioFlinger uses the timelm output and CM7 policy factories")
    # An incremental CM7 build may not invalidate these objects when
    # BOARD_HAVE_BLUETOOTH changes. The stub PAN path kills system_server.
    netd = (product / "system/bin/netd").read_bytes()
    require(b"/system/bin/pand\0" in netd and b"bt_is_enabled\0" in netd
            and b"Cannot start PAN services - No Bluetooth support" not in netd,
            "stale Bluetooth support, rebuild netd_intermediates/PanController.o")
    runtime = (product / "system/lib/libandroid_runtime.so").read_bytes()
    require(b"bt_enable\0" in runtime and b"libbluedroid.so\0" in runtime,
            "rebuild libandroid_runtime after enabling Bluetooth")
    for daemon in ("hciattach", "bluetoothd", "dbus-daemon", "pand"):
        require((product / "system/bin" / daemon).is_file(), daemon)
    lines = (product / "system/build.prop").read_text().splitlines()
    check_graphics(source, product / "system", lines)
    for item in ("ro.product.device=timelm", "ro.product.name=cyanogen_timelm",
                 "ro.build.version.release=2.3.7", "ro.build.version.sdk=10",
                 "ro.product.cpu.abi=armeabi-v7a", "ro.product.cpu.abi2=armeabi",
                 "ro.board.platform=kona", "system_init.startsurfaceflinger=0"):
        require(item in lines, item)
    require(any(s.startswith("ro.modversion=CyanogenMod-7-") and s.endswith("-timelm")
                for s in lines), "CM version")
    print("PASS cyanogen_timelm Android 2.3.7 SDK 10")
    for name in ("root/init", "root/sbin/timelm_nodes", "system/bin/servicemanager",
                 "system/bin/app_process", "system/bin/dalvikvm", "system/lib/libbinder.so",
                 "system/lib/libaudio.so", "system/lib/libaudiopolicy.so",
                 "system/lib/libaudioflinger.so", "system/lib/libdvm.so", "system/lib/libandroid_servers.so"):
        with (product / name).open("rb") as f:
            header = f.read(20)
        require(header[:6] == b"\x7fELF\x01\x01" and header[18:20] == b"\x28\0", name)
    for name in ("framework/framework.jar", "framework/services.jar", "framework/pm.jar",
                 "framework/timelm-pm.jar", "app/CMParts.apk"):
        require((product / "system" / name).stat().st_size > 0, name)
    print("PASS ARM32 and CM7 framework files")
    entries = read_ramdisk(product / "ramdisk.img")
    for name in ("init", "sbin/timelm_nodes", "init.rc", "init.timelm.rc", "ueventd.timelm.rc"):
        mode, payload = entries[name]
        require(payload == (product / "root" / name).read_bytes(), name)
        if name.endswith(".rc"):
            require(payload == (source / "rootdir" / name).read_bytes(), name)
        else:
            require(mode & 0o111, "executable " + name)
    require(b"/sys/class/power_supply/usb/type\0" in entries["sbin/timelm_nodes"][1],
            "rebuild timelm_nodes for SMB5 power supply mapping")
    print("PASS CM7 ramdisk and timelm init files")
    for name in ("system.img", "userdata.img"):
        with (product / name).open("rb") as f:
            magic, major, _, _, _, block, count = struct.unpack("<I4H2I", f.read(20))
        require(magic == 0xed26ff3a and major == 1 and count > 0, name)
        print("PASS sparse", name, "expanded bytes", block * count)
    for name in ("boot.img", "recovery.img"):
        require(not (product / name).exists(), "unexpected " + name)


if __name__ == "__main__":
    main()
