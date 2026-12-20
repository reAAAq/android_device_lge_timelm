# LG V60 ThinQ (timelm) · CyanogenMod 9.1

> Historical reference for the CM9 branch at `ca22480`. See the
> [MIUI build instructions](../../README.md) for this branch.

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
CRT and libraries. Follow the [Mesa build](../../gpu/README.md) through `./pack`,
using the patched native-window backend. Keep its `OUT` and `SYSROOT` in
a separate shell from the Android product build. From `device/lge/timelm/gpu`
with the [bridge environment](../../gpu/bridge/README.md) set, run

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
pinned by SHA-256 in [pack-timelm](../../tools/pack-timelm). It supplies the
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
- SurfaceFlinger loads the board's [HWC 0.1 HAL](../../hardware/display/hwcomposer.cpp).
  It submits up to four rectangular, unscaled layers through gralloc's
  existing DRM master. The Qualcomm DPU mixes opaque and premultiplied
  layers in a single atomic commit after a test-only pass. Plane IDs,
  properties and availability come from the kernel at runtime.
- HWC 0.1 has no release fences. Each plane uses a pair of private ION
  buffers so the producer can reuse its input after presentation.
  The CPU copies visible pixels and rotates RGB tiles with ARMv7 NEON
  for quarter turns. This path still incurs memory traffic.
- If the complete stack cannot use the DPU, PixelFlinger draws into
  two cached RGBX8888 ION buffers with a stride of 1088. Gralloc restores
  the full-screen primary and disables unused planes in one transaction.
  Large quarter-turned RGB565 layers take this path for performance.
  The virtual display also uses the software path and checks row padding.
- CM9's rotation effect requires a framebuffer object that PixelFlinger
  cannot supply. The rotation resources switch directly to the first
  redrawn layout. [HWC](../../hardware/display/rotation.h) recognizes the full-screen
  synthetic top layer during relayout and keeps the last scanout in
  place. This avoids sampling a missing texture. HWC 0.1 provides no
  layer names, so the match uses the layer geometry and flags. Matching
  requests received after 350 ms resume ordinary presentation.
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
- Framework UI drawing remains software based. Composition can use the
  DPU independently of app rendering. With the optional runtime, ordinary
  GLES apps use Turnip on demand. The [single-app trial](../../gpu/window/README.md)
  is a separate diagnostic for a software-only image. The platform's
  high-density phone heap profile and a Trebuchet resource overlay give
  the launcher room for full-resolution widget previews. The device's
  Dalvik configuration single-steps TextView constructor traces after
  reproducible hangs in both Settings and Trebuchet.
- [USB debugging](../../tools/usb-adb.py) uses one ADB connection over SSH on
  the USB NCM link. Supply the matching private key and verified host-key
  file. The listener binds to localhost. Recovery has its own USB ADB.
