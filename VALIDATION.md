# Android 4.0.4 on LG V60

The tested product is `cm_timelm-eng`, CM 9.1.0, API 15. The hardware
is Timelm LAO rev 1.02 on slot A. The system payload comes from device
tree revision `1ae596d`. Later commits update host tools, probes and docs.

## Build and installation

- Built the complete default make target with 18 jobs in an isolated
  Linux environment. The platform projects remained unmodified. Reference
  revisions include build `4b62551`, system/core `67ffcea` and
  frameworks/base `3e8e93a2`.
- Verified ARM32 binaries and HALs, system geometry, the native ramdisk,
  kernel, DTB and boot footer. The VM reached Trebuchet with the navigation
  bar present. The physical device runs the ARM64 4.19.325 kernel.
- Installed through Recovery after a check-only pass. The revision with
  the input clock fix reused the previous boot image. The installer read
  back the expected partition digests. Recovery, DTBO and vbmeta hashes
  remained unchanged. Existing CM7 userdata was isolated from CM9.

| Target | SHA-256 |
| --- | --- |
| boot_a | `01168842d74255020e30e14e70d8f1b11eaa1c72dc24b1b052f2c98191036e85` |
| system_a | `d56cce4def771b26cfe7aa4b50e1cbd06b227a033582e4f0caa2475af952f4ce` |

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
| Wi-Fi | Start the framework radio and scan with wlan0 | Ten scan results on the last test. Association and end-to-end connectivity require a selected network. |
| Bluetooth | Inspect controller and Android services | hci0, bluetooth and bluetooth_a2dp were present. No external accessory was paired. |
| USB | Connect ADB through the authenticated USB NCM transport | Shell, transfer and package operations worked. |

## Graphics scope

The full-screen Vista probe used three 720 × 1544 buffers with the
separately staged Zink and Turnip backend on Adreno 650. The remaining
96 logical pixels belong to SystemUI navigation.

| Vista path | Direct frames | GPU bridge readbacks |
| --- | ---: | ---: |
| GLES 1.1 | 336 | 0 |
| GLES 2.0 | 272 | 0 |

These are counts from short runs at different durations. The demo paces
its own frames. Zero readbacks applies to the app bridge, with software
composition still active. The trial was stopped and the stock software
EGL directory was verified after testing.

Cellular telephony, the camera, system-wide GPU rendering and hardware
video decoding remain outside this build's validated capabilities. Deep
sleep, charging behavior, removable storage and headset paths need
separate hardware tests. See [probe instructions](tests/README.md).
