# Application GLES on the CM7 engineering image

## Build

Build the [base product](../docs/BUILD.md) once for its Gingerbread CRT
objects and libraries. On the Linux host, build [Mesa](README.md) through
`./pack` and keep OUT and SYSROOT exported. Set CM7, CM7_PRODUCT and
CM7_ROOTFS as in the [bridge instructions](bridge/README.md#build).
From this directory run

```sh
./bridge/build
./stage-apps
```

The second command stages the application variant, private loader and
libraries under the ignored `.out/apps`. The local SHA256SUMS file selects
the accelerated product. Run the default make for cyanogen_timelm-eng
again. Run `tools/check-product.py` against the result. It compares the
installed binaries with the manifest and checks the EGL configuration
and GLES version. To return to a software-only product, move the staging
directory out of the tree and use a fresh product output directory.

Follow the [split boot procedure](../docs/BUILD.md#phone-status-bar-and-device-navigation).
The device adapter includes the init services only when the runtime is
staged. The VM skips KGSL. A successful VM boot establishes software
fallback and startup, while Adreno and DPU require the handset.

## Rendering path

* Android init provides a local sequenced-packet socket after firmware
  setup. The listener accepts application UIDs 10000 through 19999 from
  SO_PEERCRED, with three concurrent workers per UID and 24 in total.
  Each child drops to the peer UID and retains the graphics group before
  handling commands. The listener never initializes the rendering API.
* The 32-bit client sends GLES commands to a 64-bit worker using Zink
  and Turnip on KGSL. Each worker supports one rendering thread. The
  engineering build targets trusted test apps. EGL and extension coverage
  are incomplete.
* The window path asks gralloc for three linear buffers. Pitch aligns to
  64 bytes and storage height to four rows. Logical dimensions stay intact.
  The worker imports ashmem and finishes GPU writes before queuing the
  buffer. An allocation change can replace a cached import after validation.
* SurfaceFlinger and boot animation retain the software driver. Gingerbread
  exposes the completed framebuffer to this HAL. It has no CM9 HWC layer
  callbacks. The app path avoids a readback into the window, but composing
  Android, retaining a RAM front and feeding the DPU still involve CPU work.

The [SM8250 display HAL](https://github.com/LineageOS/android_hardware_qcom_display/blob/lineage-20.0-caf-sm8250/sdm/libs/core/drm/hw_device_drm.cpp#L196-L201)
maps Android RGB565 to BG16. This mapping is specific to the Qualcomm
unpacker. The actual 16-bit pixels in RAM remain unchanged. After initial
blocking setup, the HAL requests a flip event and waits before reusing
the retired buffers. If asynchronous submission fails it retries blocking.

See the [V60 results](../docs/VALIDATION.md#application-gles-and-two-plane-scanout).

## Handset checks

Check `getprop init.svc.timelm_gpu`, `getprop ro.opengles.version` and
`/data/e84/kms.log`. Verify the foreground worker has the application's
UID, a KGSL descriptor, Turnip and three gralloc maps. Check the listener
separately. The earlier E10.7 bind mount is unnecessary.

With the same build environment, run from the device directory

```sh
./tests/display/palette/build
for file in tests/display/display-planes.c tests/display/display-cadence.c gpu/window/rotation.c; do
    aarch64-linux-gnu-gcc --sysroot="$SYSROOT" -O2 -Wall -Werror -static \
        -Ihardware/display/drm "$file" -o "$OUT/$(basename "$file" .c)"
done
```

Use the authenticated USB adb connection. Run the probes from RAM.
`display-planes` reports source and destination rectangles. The cadence
probe polls primary framebuffer IDs and can miss flips. It measures
observed updates, independently of how often an app draws. The rotation
probe checks for a majority of bright green samples on the primary.

Install the test APK from `$OUT/palette/TimelmPalette.apk`, launch
`org.cyanogenmod.timelm.palette/.Palette` and run `rotation --palette`
in portrait on CM7. Compare the red, green, blue, yellow, cyan, magenta
and white swatches with the printed labels. The probe reads seven samples
before hardware color unpacking. It cannot measure the emitted light.
Uninstall the test package when done.
