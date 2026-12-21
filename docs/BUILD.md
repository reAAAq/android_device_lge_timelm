# LG V60 ThinQ (timelm) · CyanogenMod 11

This branch builds Android 4.4.4 (API 19) for the LG V60, SM8250.
It pairs a 32-bit ARMv7 userspace with the tested LineageOS ARM64 kernel.
The device tree supplies the product, board configuration, HALs, init
services, hardware helpers and recovery installer. The reference hardware
is the unlocked Timelm LAO rev 1.02 running slot A.

See [device validation](VALIDATION.md) for measured results and limitations.
The [Android 2.3.7 branch](https://github.com/reAAAq/android_device_lge_timelm/tree/android-2.3.7/cm7.2)
retains the CM7 build and its historical tests.

## Platform build

Place this checkout at `device/lge/timelm` in a complete CM11 checkout.
Use a legacy Linux environment with Java 6, Python 2.7, GNU Make 3.81,
the 32-bit host libraries and the tree's arm-linux-androideabi 4.7
toolchain. Start with an output directory dedicated to CM11. Packaging also requires AArch64 GNU binutils for the GENI helper
and a cross GCC with Linux headers for the vendor mapping helper.
Prepare the [vendor inputs and host tools](VENDOR.md) before building.

First build the [rear camera worker](CAMERA.md) with Android NDK r27 and
Python 3 on a modern host. Run `device/lge/timelm/hardware/camera/build-worker`
with `ANDROID_NDK_HOME` set. Make sure `device/lge/timelm/out/camera/`
is present in the legacy build environment.

```sh
. build/envsetup.sh
lunch cm_timelm-eng
export CM_BUILD=timelm CM_BUILDTYPE=RELEASE
make -j18
```

The common product omits Android Terminal when the old
vendor prebuilts are unavailable. The output includes a raw ext4 system
image, the raw EROFS vendor image and the Android root directory. The small userdata image is a host
fixture. **Never flash it to the phone.**

## Optional app GPU runtime

The default source-only build can run without external Mesa artifacts.
For an accelerated build, first build the full product to provide the ARM32
CRT and libraries. Follow the [Mesa build](../gpu/README.md) through `./pack`,
using the patched native-window backend. Keep its `OUT` and `SYSROOT` in
a separate shell from the Android product build. From `device/lge/timelm/gpu`
with the [bridge environment](../gpu/bridge/README.md) set, run

```sh
./bridge/build
./stage-apps
```

Run the full Android make again. The generated `gpu/.out/apps` tree is
ignored by Git. The system image carries the ARM32 EGL client, an ARM64
dynamic loader and the private Mesa runtime. Use a fresh product output
when switching back to a software-only image to avoid stale files.
The product checker verifies the client, socket and runtime manifest.

## Prepare the engineering image

On a Linux host with Python 3.10 or newer, set `PRODUCT` to the built
`out/target/product/timelm` directory. Set `TEMPLATE` to the verified
rev102 hardware boot image and `BOOT_TOOLS` to a directory containing
`mkbootimg.py`, `unpack_bootimg.py` and `avbtool.py`. The template is
pinned by SHA-256 in [pack-timelm](../tools/pack-timelm). It supplies the
kernel, DTB, matching ARM64 helpers, module, firmware access and the
authorized USB debugging key. These inputs are external to this repository.

```sh
set -eu
T=device/lge/timelm
R=$(mktemp -d)
python3 "$T/tools/check-product.py" "$PRODUCT"
python3 "$T/tools/pack-timelm" "$TEMPLATE" "$PRODUCT/root" "$BOOT_TOOLS" "$R"
cp --sparse=always "$PRODUCT/system.img" "$PRODUCT/vendor.img" "$R/"
e2fsck -pf "$R/system.img" || test "$?" = 1
e2fsck -fn "$R/system.img"
python3 "$T/tools/split-ota.py" "$R" "$SOURCE_MANIFEST" "$R/timelm"
```

Use the copy for filesystem normalization, VM boot testing and packaging.
Pass `lsm=selinux timelm.vmtest=1 qemu=1 androidboot.hardware=timelm androidboot.emmc=true`
to the ARM64 guest with the virtual block device at the verified system
offset. The guest needs ARM32 compatibility, SELinux and ext4 security labels. KitKat selects its software
driver on the guest. Require `tools/check-display-log` and compare the
hashes of boot, ramdisk, system and vendor before and after the VM run.
Never pass the VM switches on the handset.
The source manifest contains SHA-256 records for `/dev/block/by-name/boot_a`,
`recovery_a`, `dtbo_a`, `vbmeta_a` under the same directory, plus
`/dev/block/mapper/system_a` and `/dev/block/mapper/vendor_a`. Each line uses the standard sha256sum format.
Sign the resulting `timelm.zip` using the matching CM11 host tools.

```sh
key=build/target/product/security/testkey
java -Xmx3g -jar out/host/linux-x86/framework/signapk.jar -w \
    "$key.x509.pem" "$key.pk8" "$R/timelm.zip" "$R/timelm-signed.zip"
```

These builds use public Android test keys and a device-specific USB debug
configuration. Keep the images local. The installer requires this tested
partition layout and matching source hashes. It verifies the boot, system and
vendor payloads, board revision, power, metadata, partition mappings and
protected partition hashes. `TIMELM_CHECK_ONLY=1` stops before writes.
Installation updates the bounded 1,192,992,768-byte system_a extent and
375,083,008-byte vendor_a extent before boot_a. Each change gets SHA-256
readback. Retain a working recovery path.

## Runtime design

- Native init, ueventd, EventHub, SystemUI navigation, PackageManager and
  Trebuchet own their normal platform functions. The 1080 × 2460 panel
  runs at 60 Hz and 480 dpi with a logical width of 360 dp.
- [HWC 1.2](../hardware/display/composer1.cpp) drives the primary display.
  It tries up to four full DPU layers, then a client target with up to
  three consecutive overlays above it. With the optional runtime, Adreno
  draws remaining layers into a triple-buffered RGBX target (stride 1088).
  PixelFlinger handles the virtual panel and software configuration.
  The DPU uses runtime DRM IDs and test-only atomic validation.
- HWC waits for input fences. Linear ION buffers can be scanned out
  directly. See [graphics](GRAPHICS.md#composition) for release fences,
  cropping, scaling and asynchronous flips. Staged layers still use CPU
  copies and ARMv7 NEON rotation. A separate DRM file descriptor
  supplies vblank timestamps. Virtual displays and hardware timeouts use
  a timer. Set `debug.timelm.hwc=legacy` before SurfaceFlinger starts to
  select [HWC 0.1](../hardware/display/hwcomposer.cpp) for comparison.
- Ordinary app layers still use ashmem and the board mapper. The EGL bridge
  flags linear GPU windows with GRALLOC_USAGE_PRIVATE_0. Gralloc aligns
  each row to 64 bytes and the storage height to four rows, while the
  visible size stays unchanged across rotation.
- EventHub requests monotonic evdev timestamps directly.
- The ext4 userdata partition hosts `.timelm-cm11/data` and
  `.timelm-cm11/cache`. The platform FUSE service exports
  `/data/media` at `/mnt/shell/emulated`. Zygote maps storage per user.
- The accelerated product builds libhwui. Zygote defers GL initialization
  until fork. The KitKat EGL loader resolves the device dispatcher at
  `/system/lib/egl/libGLES.so`. No framework loader patches are needed.
- The USB service composes FunctionFS ADB and MTP with the existing NCM
  function. Use the [USB debugging bridge](../tools/usb-adb.py) with a
  matching private key and verified host key for the NCM fallback.
  Recovery has its own USB ADB.
