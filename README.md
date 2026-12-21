# LG V60 ThinQ (timelm) · CyanogenMod 11

This branch targets Android 4.4.4 (API 19). It starts from the
[CM10.1 device tree](https://github.com/reAAAq/android_device_lge_timelm/tree/82a20bb3a4bba151a3b10b11f03c5beb6fbb6c85).
The first KitKat build and device tests are pending. The guides and
measurements below describe the CM10.1 baseline.

## Porting plan

Keep the ARM64 kernel, ARMv7 userspace, vendor inputs and native panel
resolution. Use KitKat's platform interfaces and keep device changes here.

| Stage | Planned changes |
| --- | --- |
| K0–K3 · Boot | Update the product, build checks, ramdisk, SELinux policy and storage. Isolate CM11 data and validate a full build with HWC 1.1. |
| K4–K7 · Graphics | Replace the old EGL loader hook. Support GLES2 composition, HWUI, shared textures and fence handling. Test HWC 1.2 plane alpha on the DPU. |
| K8–K9 · Devices | Update audio, sensors, Wi-Fi and Bluetooth. Bring up healthd and USB ADB over FunctionFS, then MTP. |
| K10 · Camera | Connect KitKat's Camera2 app to the rear HAL1 camera. Verify live preview, capture and saving through MediaStore. |
| K11–K12 · Power and media | Integrate the Power HAL, measure suspend and wake, and evaluate Venus through MediaCodec. Test ART separately after Dalvik is stable. |

## CM10.1 baseline

Android 4.2.2 (API 17) for the LG V60 ThinQ (SM8250). The product runs ARMv7
userspace on the external ARM64 kernel. The hardware composer uses HWC 1.1
to drive the 1080 × 2460 panel. The GPU build accelerates eligible Views and
SurfaceFlinger composition. Compatible linear layers can go straight
from the producer to the Qualcomm display controller. See the [graphics guide](docs/GRAPHICS.md).

| Task | Guide |
| --- | --- |
| Build `cm_timelm-eng` and package the engineering image | [Build and installation](docs/BUILD.md) |
| Find a HAL, service or tool | [Device tree guide](docs/ARCHITECTURE.md) |
| Review hardware results and limitations | [Validation](docs/VALIDATION.md) |
| Build the arm64 rear camera worker | [Camera guide](docs/CAMERA.md) |
| Prepare the separate vendor image | [Vendor inputs](docs/VENDOR.md) |
| Run hardware probes | [Tests](tests/README.md) |
| Prepare the optional graphics runtime | [GPU build](gpu/README.md) |

## CM10.1 installation reference

Use the V60 boot, system and vendor package described in the build guide.
The generated userdata image is a host test fixture. Keep it off the device.
Hardware binaries, private keys and build outputs stay outside this repository.
