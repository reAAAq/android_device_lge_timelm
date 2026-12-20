# CM7 EGL window trial

For the integrated app renderer see [the engineering image](../INTEGRATION.md).
The bind-mount procedure below belongs to the earlier per-APK tests.
Use it only on a software-only image with matching gralloc. The current
direct client asks gralloc for an Adreno-aligned allocation. Older images
without that support may reject imports. Never mount the trial over an
installed timelm EGL driver.

This opt-in test targets the timelm Gingerbread engineering image. The
APK uses the platform's EGL, GLES 1.x and GLES 2.0 libraries. CM7 loads
the ARMv7 driver through its own egl.cfg. The [ARM64 service](../bridge/README.md)
has two presentation paths. E10.5 reads RGBA8 from a pbuffer and copies
rows into a gralloc window with a vertical flip. [E10.6](DIRECT.md)
lets the GPU render straight into the window's shared backing store.
[E10.7](APPS.md) defaults to three direct buffers and extends the trial
to six pinned, unmodified APKs. See the [device measurements](APPS-RESULTS.md).

The trial leaves the normal boot configuration intact. While mounted,
the EGL directory is visible system-wide. The software library stays
available and the new DSO is readable by the test app group and root.
The service drops to the app UID with the graphics group, uses a private
socket and checks peer credentials. Use only a trusted test APK and
runtime on this development phone. This configuration is unsuitable for
arbitrary apps. It has one render thread, an 8 MiB frame limit and
synchronous completion. The platform's compositor still uses software.

See the [E10.5 results](RESULTS.md) and the [E10.6 comparison](DIRECT-RESULTS.md)
for the tested scenes, rotation, resume and power measurements.

## Build and stage

Use the [bridge build environment](../bridge/README.md#build) with the
same CM7 host tools and product. From the gpu directory run
`./mesa` to apply the private Mesa patches, then `./window/package`.
Use a fresh Mesa source directory in OUT when upgrading from E10.6.
Copy `$OUT/timelm-e107.tar.gz` to the adb host. The
archive contains a test-key APK and private runtime. Keep it local.

Use the authenticated root USB adb session. Start with no prior Vista
installation, no timelm-e105 staging directory and the stock software
EGL layout. Check that the selected serial is the intended test device.

```sh
adb shell 'getprop ro.product.device; getprop ro.build.version.release; id; ls /system/lib/egl'
adb shell 'test ! -e /data/data/org.cyanogenmod.timelm.gpu && mkdir -m 700 /data/local/tmp/timelm-e105'
adb push .out/timelm-e107.tar.gz /data/local/tmp/timelm-e105/
adb shell 'cd /data/local/tmp/timelm-e105 && tar xzf timelm-e107.tar.gz && sha256sum -cs SHA256SUMS'
adb shell 'cd /data/local/tmp/timelm-e105 && chmod 755 . && chmod 644 TimelmVista.apk && pm install "$PWD/TimelmVista.apk"'
adb shell 'cd /data/local/tmp/timelm-e105 && /bin/sh ./trial start triple'
```

Stop on any failed check. For Vista use `start direct` for the two-buffer
comparison and `start copy` for the readback control.
The original timelm-e105 directory name is part of the socket path and
is shared by all modes. To run the demo, unlock the screen and use

```sh
adb shell 'am start -n org.cyanogenmod.timelm.gpu/.Vista --ei es 2 --ei wide 0'
```

Use `--ei es 1` for the fixed-function triangle, `--ei wide 1` for
landscape and `--ei still 1` to retain a single frame. A tap rotates the
scene. Use `--ei fast 1` to remove Vista’s 33 ms delay. Press Home and
reopen the activity, then try screen off and
unlock. Each pause should release EGL and the render worker. The idle
listener stays available. In this CM7 build the am shell process may
linger after delivery. Verify foreground state with `dumpsys window`.
The app rejects a renderer string without Turnip and 650.

## Optional evidence

On the single-plane XRGB path, read one frame only with the test activity
visible. The scanout reader
uses GETRESOURCES, GETCRTC, GETFB and MAP_DUMB with a read-only mapping.
The result is the 1080 × 2460 panel in BGRX byte order, tightly packed
after removal of pitch padding, including the separate navigation strip.
With two DPU planes this reader cannot represent the final panel image.
Use the plane and rotation probes in the engineering image guide instead.

```sh
adb shell 'cd /data/local/tmp/timelm-e105 && dumpsys window | grep mCurrentFocus | grep -q org.cyanogenmod.timelm.gpu && ./ld-linux-aarch64.so.1 --library-path . ./scanout >preview.raw'
adb pull /data/local/tmp/timelm-e105/preview.raw
```

For the foreground power test keep the phone unlocked, untouched and
connected by USB for about three minutes. Use the same panel brightness
throughout. Inspect the printed ES version, dimensions and still or fps
status for every stage. Check the frame and release counters in the
engineering log before accepting the measurements.

```sh
adb shell 'cd /data/local/tmp/timelm-e105 && /bin/sh ./measure'
adb pull /data/local/tmp/timelm-e105/power.csv
python3 bridge/power.py power.csv
```

## Remove

Return to Home first. Stop the trial before removing the APK or staging
files. Check for the original software library, an unmounted EGL directory
and the absence of a service socket.

```sh
adb shell 'cd /data/local/tmp/timelm-e105 && /bin/sh ./trial stop'
adb shell 'ls -l /system/lib/egl; grep " /system/lib/egl " /proc/self/mountinfo; test ! -S /data/local/tmp/timelm-e105/ipc/timelm-gpu.sock'
adb shell 'pm uninstall org.cyanogenmod.timelm.gpu'
adb shell 'rm -rf /data/local/tmp/timelm-e105'
```
