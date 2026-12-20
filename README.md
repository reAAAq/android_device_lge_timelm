# LG V60 ThinQ (timelm) · CyanogenMod 9.1

This branch builds Android 4.0.4 (API 15) for the LG V60, SM8250.
It pairs a 32-bit ARMv7 userspace with the tested LineageOS ARM64 kernel.
The device tree supplies the product, board configuration, HALs, init
services, hardware helpers and recovery installer. The reference hardware
is the unlocked Timelm LAO rev 1.02 running slot A.

See [device validation](VALIDATION.md) for measured results and limitations.
The [Android 2.3.7 branch](https://github.com/reAAAq/android_device_lge_timelm/tree/android-2.3.7/cm7.2)
retains the CM7 build and its historical tests.

## Platform build

Place this checkout at `device/lge/timelm` in a complete CM9 checkout.
Use a legacy Linux environment with Java 6, Python 2.7, GNU Make 3.81,
the 32-bit host libraries and the tree's arm-linux-androideabi 4.4.x
toolchain. Start with an output directory separate from CM7.

```sh
. build/envsetup.sh
lunch cm_timelm-eng
export CM_BUILD=timelm CM_RELEASE=true
make -j18
```

The common product omits ROM Manager and Android Terminal when the old
vendor prebuilts are unavailable. The output includes a raw ext4 system
image and the Android root directory. The small userdata image is a host
fixture. **Never flash it to the phone.**

## Optional app GPU runtime

The default source-only build can run without external Mesa artifacts.
For an accelerated build, first build the full product to provide the ARM32
CRT and libraries. Follow the [Mesa build](gpu/README.md) through `./pack`,
using the patched native-window backend. Keep its `OUT` and `SYSROOT` in
a separate shell from the Android product build. From `device/lge/timelm/gpu`
with the [bridge environment](gpu/bridge/README.md) set, run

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
pinned by SHA-256 in [pack-timelm](tools/pack-timelm). It supplies the
kernel, DTB, matching ARM64 helpers, module, firmware access and the
authorized USB debugging key. These inputs are external to this repository.

```sh
set -eu
T=device/lge/timelm
R=$(mktemp -d)
python3 "$T/tools/check-product.py" "$PRODUCT"
python3 "$T/tools/pack-timelm" "$TEMPLATE" "$PRODUCT/root" "$BOOT_TOOLS" "$R"
cp --sparse=always "$PRODUCT/system.img" "$R/system.img"
e2fsck -pf "$R/system.img" || test "$?" = 1
e2fsck -fn "$R/system.img"
python3 "$T/tools/split-ota.py" "$R" "$SOURCE_MANIFEST" "$R/timelm"
```

Use the copy for filesystem normalization, VM boot testing and packaging.
The source manifest contains SHA-256 records for `/dev/block/by-name/boot_a`,
`recovery_a`, `dtbo_a`, `vbmeta_a` under the same directory and
`/dev/block/mapper/system_a`. Each line uses the standard sha256sum format.
Sign the resulting `timelm.zip` using the matching CM9 host tools.

```sh
key=build/target/product/security/testkey
java -Xmx3g -jar out/host/linux-x86/framework/signapk.jar -w \
    "$key.x509.pem" "$key.pk8" "$R/timelm.zip" "$R/timelm-signed.zip"
```

These builds use public Android test keys and a device-specific USB debug
configuration. Keep the images local. The installer requires this tested
partition layout and matching source hashes. It verifies the boot and
system payloads, board revision, power, metadata, partition mappings and
protected partition hashes. `TIMELM_CHECK_ONLY=1` stops before writes.
Installation updates the bounded 1,192,992,768-byte system_a extent, then
boot_a, with SHA-256 readback of both. Retain a working recovery path.

## Runtime design

- Native init, ueventd, EventHub, SystemUI navigation, PackageManager and
  Trebuchet own their normal platform functions. The 1080 × 2460 panel
  runs at 60 Hz and 480 dpi with a logical width of 360 dp.
- PixelFlinger composites directly into two cached RGBX8888 ION buffers.
  Gralloc exposes 1080 visible pixels and a stride of 1088. DRM imports
  each dma-buf once as a GEM object with XBGR8888 byte ordering. Posting
  selects the matching framebuffer ID and waits for flip completion.
  The CPU and display exchange ownership with DMA_BUF_IOCTL_SYNC.
  Only the virtual boot checks row padding. The physical presentation
  path has no periodic pixel checks, scaling or intermediate copy.
- Ordinary app layers still use ashmem and the CM9 mapper. The EGL bridge
  flags linear GPU windows with GRALLOC_USAGE_PRIVATE_0. Gralloc aligns
  each row to 64 bytes and the storage height to four rows, while the
  visible size stays unchanged across rotation.
- The board selects EventHub's monotonic receive-time fallback for its
  translation unit. Linux 4.19 defaults to realtime evdev timestamps.
- The existing ext4 userdata partition hosts `.timelm-cm9/data` and
  `.timelm-cm9/cache`. Keep the CM7 directories separate. CM9 exports
  `/data/media` as `/mnt/sdcard` via FUSE. The generated sdcard source
  uses its full request buffer to satisfy the kernel's max_write check.
- The desktop and SurfaceFlinger keep software rendering. With the optional
  runtime, ordinary GLES apps use Turnip on demand. The [single-app trial](gpu/window/README.md)
  is a separate diagnostic for a software-only image.
- [USB debugging](tools/usb-adb.py) uses one ADB connection over SSH on
  the USB NCM link. Supply the matching private key and verified host-key
  file. The listener binds to localhost. Recovery has its own USB ADB.
