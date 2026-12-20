# Android 4.0.4 on LG V60

The tested product is `cm_timelm-eng`, CM 9.1.0, API 15. The hardware
is Timelm LAO rev 1.02 on slot A. The system payload comes from device
tree revision `f789ced`. The device previously ran `1ae596d`. The earlier
storage, audio and sensor measurements below come from that baseline.

## Build and installation

- Built the complete default make target with 18 jobs in an isolated
  Linux environment. The platform projects remained unmodified. Reference
  revisions include build `4b62551`, system/core `67ffcea` and
  frameworks/base `3e8e93a2`.
- Verified ARM32 binaries and HALs, system geometry, the native ramdisk,
  kernel, DTB and boot footer. The VM reached Trebuchet with the navigation
  bar present. The physical device runs the ARM64 4.19.325 kernel.
- Installed through Recovery after a check-only pass. The installer
  read back both new partition digests. A second check of the mounted
  system_a device after boot matched the same digest. Recovery, DTBO and vbmeta hashes
  remained unchanged. Existing CM7 userdata was isolated from CM9.

| Target | SHA-256 |
| --- | --- |
| boot_a | `3573f8d13a11f0ed2fee42d91e5f4ee64c7bce36073df57485d1c18a5c4ff766` |
| system_a | `a8c09aac716827ad1b676cdd46d8ca5a61f3a46c22602744595ce8b926fff8fb` |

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
and an 8 MiB frame limit. Keep usage to trusted applications.

Cellular telephony, the camera, hardware UI composition and hardware
video decoding remain outside this build's validated capabilities. Deep
sleep, charging behavior, removable storage and headset paths need
separate hardware tests. See [probe instructions](tests/README.md).
