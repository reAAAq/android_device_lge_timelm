# CM9 hardware validation on LG V60

These measurements apply to CyanogenMod. The MIUI variant has its own
[host checks](../../README.md). See the main project page for current results.

The tested product is `cm_timelm-eng`, CM 9.1.0, API 15. The hardware
is Timelm LAO rev 1.02 on slot A. The D4 rotation fix was packaged at
`a44b10fb` and the BG16 correction at `45b4b766`. Both use the D4 boot
image. The D1–D3 build uses device tree revision `5a45c13`.
Both `f789ced` and the intermediate display build
`63ef915` ran on the same device. The storage, radio, audio and sensor
observations below include earlier measurements on `1ae596d` and `f789ced`.

## Build and installation

- Built the complete default make target with 18 jobs in an isolated
  Linux environment. The platform projects remained unmodified. Reference
  revisions include build `4b62551`, system/core `67ffcea` and
  frameworks/base `3e8e93a2`.
- Verified ARM32 binaries and HALs, system geometry, the native ramdisk,
  kernel, DTB and boot footer. The VM reached Trebuchet with the navigation
  bar present. The physical device runs the ARM64 4.19.325 kernel.
- Installed through Recovery after a check-only pass. The installer
  read back both partition digests. The rotation fix changed only system_a.
  A second check of the mounted system_a device after boot matched the
  same digest. Recovery, DTBO and vbmeta hashes remained unchanged.
  Existing CM7 userdata was isolated from CM9.

| Build | Target | SHA-256 |
| --- | --- | --- |
| D4 | boot_a | `300784e03600a3cce325d3a796946dfedfbcaa383b4a9f27fd6b0513e18236b5` |
| D4 with BG16 | system_a | `51b7879a5f757e6ade872ffdac3fca266f2877341c309f513083280eb7a6db7d` |
| D4 | system_a | `fd5c3bf75ceea2b6310e3ff64ed16e1b38644e73f4e5da657d11b3d187f55489` |
| D3 | boot_a | `54af67d41c9b615c114954c8cc99e45aa0456b257865dd9ba92795eb3159a46e` |
| D3 | system_a | `7a2287b70fef4e46e1a11729352ad3b56c33e6f121080b0a8041240b6a500603` |

## Native display before hardware composition

SurfaceFlinger used Android PixelFlinger 1.4. The physical DSI-1 mode
was 1080 × 2460 at 60 Hz with a logical density of 480 dpi. The two
HW_FB slots and the two XBGR8888 DRM framebuffer IDs matched. The
4352-byte pitch leaves eight pixels of padding beyond the visible row.
The VM verified that padding across three alternating posts. On the
device, the first modeset and flip succeeded, with no mirror file or
periodic full-screen readback. Three evdev power-key and unlock cycles
returned to Trebuchet. The Home touch target worked from Settings.

We polled the active CRTC via GETCRTC every 1.7 ms plus overhead and
timed framebuffer ID changes. The [cadence probe](../../tests/README.md#display-cadence)
reproduces the measurement. The initial snapshot and delay to the first
flip are excluded. Rates are approximate, with polling and clock error.
The Settings trial replayed six pairs of opposing vertical swipes at
the same physical coordinates. Each run contained about 11.5 seconds
of motion. The longest gap between polls was 3.01 ms on the baseline
and 8.85 ms on the final image.

| Scene | Revision | Intervals | Updates/s | P99 (ms) | Gaps over 45 ms |
| --- | --- | ---: | ---: | ---: | ---: |
| Settings scroll | f789ced | 603 | 52.45 | 60.38 | 20 |
| Settings scroll | 5a45c13 | 689 | 60.09 | 18.19 | 0 |
| Gears ES2 portrait | 5a45c13 | 360 | 60.14 | 17.89 | 0 |
| GLTron landscape | 5a45c13 | 360 | 60.13 | 18.00 | 0 |
| Vista ES2 portrait | f789ced | 231 | 28.95 | 76.99 | 8 |
| Vista ES2 portrait | 5a45c13 | 240 | 30.06 | 34.35 | 0 |
| Vista ES2 landscape | 5a45c13 | 119 | 20.03 | 51.73 | 119 |

These short runs measure visible buffer changes. Applications can post
identical frames. Vista still has a substantial landscape cost with
software composition. No sustained power or thermal claims follow
from these results.

The first native build exposed the last eight columns of a padded
GPU window. CM9 reset its crop when the bridge changed window geometry.
On the final image SurfaceFlinger reported 1080 × 2316 with stride 1088
in portrait and 2334 × 1080 with stride 2336 in landscape. Checking
the rightmost eight columns of the app area in KMS snapshots showed
zero stray colored pixels on the black Gears background and zero black
pixels in the Vista scene. The rotation probe sampled 684 points 750
times across three verified changes of orientation. It saw 84 flips
and no green flash. The standalone import test also checked nine sizes
in RGB565 and RGBA8888 with eight patterns each.

## Qualcomm DPU and application pacing

The installed D4 build loaded HWC 0.1. Trebuchet used four planes for
the wallpaper, launcher, status bar and navigation bar. The primary
and premultiplied launcher covered rows 75 through 2315. The status bar
occupied 75 rows and the navigation bar 144. A software override on
`27aa34d` brought back a single full-screen primary. Removing it restored
all four planes. The final image completed three more off, wake and
unlock cycles. Trebuchet kept its process across repeated widget previews.

| Scene | Active DPU layers | Intervals | Updates/s | P99 (ms) |
| --- | ---: | ---: | ---: | ---: |
| Settings scroll | 3 | 711 | 60.07 | 16.81 |
| Gears ES2 portrait | 2 | 300 | 60.17 | 16.65 |
| GLTron landscape | Software primary | 300 | 60.15 | 17.91 |
| Vista ES2 portrait | 3 | 300 | 60.15 | 16.67 |
| Vista ES2 landscape | 3 | 300 | 60.13 | 16.65 |

We used the earlier CRTC probe. Settings had three seconds to settle
before twelve swipes. The app trials ran for five seconds each. No gap
exceeded 45 ms. Atomic commits can block the observer for a refresh.
These short rates describe buffer changes and exclude app launch time.
GLTron reached about 30 updates/s when staged as a rotated RGB565 plane.
Falling back to the software primary kept GPU rendering in the app.
HWC uses per-plane staging and ARMv7 rotation. Power savings and
zero-copy display have not been established.

### RGB565 unpacking

After the D4 measurements, `45b4b76` changed only the 16-bit SDE format
selection. Android stores red in the high five bits and blue in the low
five. The [SM8250 display HAL](https://github.com/LineageOS/android_hardware_qcom_display/blob/lineage-20.0-caf-sm8250/sdm/libs/core/drm/hw_device_drm.cpp#L196-L201)
uses BG16 for this layout. The RGBA, RGBX and software paths are unchanged.
The full product build, filesystem check and QEMU boot with the previous
D4 ramdisk passed. The VM reached Trebuchet using software composition.

The V60 passed the Recovery preflight from CM7 and booted the signed
CM9 package. Both the mounted system image and the display HAL matched
the build host. The phone mounted its separate CM9 data and cache paths.
The [palette test](../../tests/README.md#hardware-color-checks) produced the
following portrait results on a 1080 × 2316 primary.

| Requested window | Active bits per pixel | Pitch in bytes | Swatches | Gray steps |
| --- | ---: | ---: | ---: | ---: |
| RGB565 | 16 | 2176 | 7/7 | 16/16 |
| RGBX8888 | 32 | 4352 | 7/7 | 16/16 |

Trebuchet returned to four active planes with zero SDE errors. The
wallpaper, launcher and navigation bar used 32 bits and the status bar
used 16. The handset owner confirmed both palettes, the desktop and the
status bar looked correct. No colorimeter measurements were made.

## Rotation regression

On `27aa34d`, Settings and Trebuchet separately stalled in the TextView
attribute switch at line 568. The Settings main thread was still there
more than a minute after its first stack trace. With the constructor
trace exclusion enabled, the same Settings process handled twelve
orientation changes. Its Dalvik JIT code cache was still present.

With that exclusion in both runs, the same phone switched from portrait
to each landscape orientation and back three times. We polled the
primary framebuffer ID and recorded the monotonic time of each change.
The delay below starts just before requesting rotation through
WindowManager. It ends at the first observed change to a DPU primary
at least 15 ms later. Sensor latency and panel response are outside
this measurement. The request timestamp has 10 ms granularity.

| Settings | Directions verified | Median delay | Range | Full-screen software states | Near-black states |
| --- | ---: | ---: | ---: | ---: | ---: |
| Original effect | 12/12 | 689 ms | 646–750 ms | 255 | 163 |
| Direct switch | 12/12 | 175 ms | 158–200 ms | 0 | 0 |

The [probe](../../tests/README.md#hardware-composition-and-rotation) only
samples colors on full-screen software buffers. The fixed run stayed
on the DPU, with three planes active after every switch and no increase
in the primary restore count. The previous complete frame stays visible
until the new layout is ready. There is no animated spin. PixelFlinger
still lacks framebuffer objects, so the framework may log screenshot
capture failures during rotation and ordinary screencap remains limited.

## Hardware observations

| Area | Test | Result |
| --- | --- | --- |
| Display and input | Inject evdev power events and a touch swipe on the stock lock screen | Three consecutive off, wake and unlock cycles returned to Trebuchet. No further input timeout was logged during the test. |
| Navigation | Launch Settings and tap the native Home target using evdev coordinates | Trebuchet regained focus. |
| Data | Install and update a test APK, reboot with a data marker | Package and marker survived the system update. |
| Emulated storage | Copy 4 MiB of random bytes to /sdcard and verify after reboot | SHA-256 matched, with FUSE serving /data/media. MediaScanner indexed a 1,000 ms WAV file. |
| Audio | Stream silence through AudioTrack for two seconds per rate | 96,000 frames at 48 kHz and 88,200 at 44.1 kHz. |
| Speaker and microphone | Play sequential left and right tones and measure in memory | 16 and 17 matching windows. The second signal followed the first by 380 ms. No recording saved. |
| Sensors | Register six SensorManager listeners | Accelerometer, gyroscope, magnetic field, gravity, ambient light and proximity delivered events. Calibration accuracy remains unverified. |
| Wi-Fi | Start the framework radio and scan with wlan0 | A radio restart unloaded and reloaded the driver. WifiService returned eight scan results after the update. Association and end-to-end connectivity require a selected network. |
| Bluetooth | Exercise Android adapter and inquiry | Three complete cycles on the staged fix, followed by a successful inquiry on the installed image. No accessory was paired. |
| USB | Connect ADB through the authenticated USB NCM transport | Shell, transfer and package operations worked. |

## Bluetooth power sequencing

With quick switch enabled, turning the adapter off left the H4 transport
cycling. The board now requests a full shutdown. A separate startup race
occurred when Linux supplied a scan mode before BlueZ had announced
adapter power. The device build gates that early update in a generated
copy of the BlueZ adapter source. The normal scan-mode request follows
adapter startup. The source checkout of BlueZ stays unchanged.

The API 15 probe observed discovery start and cancellation. Two repeated
cycles also verified rfkill state 0, stopped hciattach and bluetoothd,
and removal of hci0. On the final boot the saved Bluetooth preference
was on. Discovery worked and the adapter stayed on.

## Application graphics

All three test applications used the same EGL directory and listener.
The short instrumented runs below took place before packaging. Separate
checks on the installed build verified the app UID, Turnip mapping,
KGSL file descriptor and visible output for each app.

| App | GL path | Direct frames in one run | Bridge readbacks |
| --- | --- | ---: | ---: |
| Gears ES2 | GLES 2, RGB565 | 536 | 0 |
| GLTron | GLES 1, RGB565 | 838 | 0 |
| Timelm Vista | GLES 2, RGBA8888 | 133 | 0 |

Different run durations preclude comparing these counts as frame rates.
Each run imported three buffers. Zero readbacks covers the GPU bridge.
SurfaceFlinger reported Android PixelFlinger 1.4 and mapped only the
software EGL driver. No device-wide HWUI or power benchmark is implied.

The init listener runs as root. Each connection forks a child which
drops to the kernel-reported app UID with the graphics group before
reading commands. The measured workers had zero effective capabilities
and NoNewPrivs enabled. Only the listener remained after the test apps
exited. The engineering driver supports one render thread per process
and allows up to 12 MiB per direct import. RPC payloads remain bounded
to 8 MiB. Keep usage to trusted applications.

Cellular telephony, the camera, GPU-accelerated framework UI drawing and
hardware video decoding remain outside this build's validated capabilities. Deep
sleep, charging behavior, removable storage and headset paths need
separate hardware tests. See [probe instructions](../../tests/README.md).
