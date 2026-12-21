# LG V60 ThinQ (timelm) · CyanogenMod 11

This branch targets Android 4.4.4 (API 19). It starts from the
[CM10.1 device tree](https://github.com/reAAAq/android_device_lge_timelm/tree/82a20bb3a4bba151a3b10b11f03c5beb6fbb6c85).
The product builds with the CM11 platform makefiles. See the
[KitKat validation notes](docs/VALIDATION.md) for the hardware results.

## KitKat integration

Keep the ARM64 kernel, ARMv7 userspace, vendor inputs and native panel
resolution. Use KitKat's platform interfaces and keep device changes here.

| Stage | Implementation |
| --- | --- |
| K0–K3 · Boot | CM11 product, SELinux policy, native init, vold and emulated storage. CM11 has its own data and cache directories. |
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

Use the V60 boot, system and vendor package described in the build guide.
The generated userdata image is a host test fixture. Keep it off the device.
Hardware binaries, private keys and build outputs stay outside this repository.
