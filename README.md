# LG V60 ThinQ (timelm) · MIUI 7

Android 4.4.4 (API 19), based on the [CM11 device tree](https://github.com/reAAAq/android_device_lge_timelm/tree/3f3d0aaa2a953cdec936a0fdc373f463c74c50b7)
with the [MIUI 6 device changes](https://github.com/reAAAq/android_device_lge_timelm/tree/7067b29fba384291a06c3bb7d8ea505c42d5d030)
and MiCode PatchROM. Follow the [MIUI build and installation guide](docs/MIUI7.md)
for this branch. The reference phone is a Timelm LAO rev 1.02 on slot A.
MIUI has separate data and cache directories. The guides below describe
the underlying CM11 port and its hardware tests.

**Known issue.** Xiaomi services repeatedly show an invalid device ID
warning, including after unlock. It can be dismissed and may return within
a minute. Cellular service is unavailable in this build. Xiaomi account
and cloud features may be unavailable. See the
[V60 test results](docs/MIUI7.md#hardware-observations).

## KitKat integration

Keep the ARM64 kernel, ARMv7 userspace, vendor inputs and native panel
resolution. Use KitKat's platform interfaces and keep device changes here.

| Stage | Implementation |
| --- | --- |
| K0–K3 · Boot | CM11 product, SELinux policy, native init, vold and emulated storage. MIUI uses its own data and cache directories. |
| K4–K7 · Graphics | EGL dispatch, GLES 2.0, HWUI, shared images, synchronization fences and HWC 1.2 plane alpha on the 1080 × 2460 DPU. |
| K8–K9 · Devices | Audio, sensor HAL 1.1, nl80211, Bluedroid, healthd, FunctionFS ADB and configfs USB functions. |
| K10 · Camera | KitKat Camera2 application backed by the rear HAL1 device. |
| K11–K12 · Power and media | Power HAL, alarm checks, Venus AVC decoding, VGA software AVC encoding and an isolated ART probe. |

## Guides

The CM10.1 [graphics guide](docs/GRAPHICS.md) describes the original bridge
design. KitKat uses the platform EGL loader and HWC 1.2. The ARM64 kernel
runs the 32-bit Android userspace and the device-specific workers.

| Task | Guide |
| --- | --- |
| Build `cm_timelm-eng` and package the engineering image | [Build and installation](docs/BUILD.md) |
| Find a HAL, service or tool | [Device tree guide](docs/ARCHITECTURE.md) |
| Review hardware results and limitations | [Validation](docs/VALIDATION.md) |
| Build the arm64 rear camera worker | [Camera guide](docs/CAMERA.md) |
| Prepare the separate vendor image | [Vendor inputs](docs/VENDOR.md) |
| Run hardware probes | [Tests](tests/README.md) |
| Prepare the optional graphics runtime | [GPU build](gpu/README.md) |

## Installation

Use the [MIUI split package](docs/MIUI7.md) for boot, system and vendor.
The generated userdata image is a host test fixture. Keep it off the device.
Hardware binaries, private keys and build outputs stay outside this repository.
