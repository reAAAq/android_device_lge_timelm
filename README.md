# LG V60 ThinQ (timelm) · CyanogenMod 9.1

Android 4.0.4 (API 15) for the LG V60 ThinQ (SM8250). The product runs ARMv7
userspace on the external ARM64 kernel. The ICS hardware composer and gralloc drive the 1080 × 2460 panel.

| Task | Guide |
| --- | --- |
| Build `cm_timelm-eng` and package the engineering image | [Build and installation](docs/BUILD.md) |
| Find a HAL, service or tool | [Device tree guide](docs/ARCHITECTURE.md) |
| Review hardware results and limitations | [Validation](docs/VALIDATION.md) |
| Trace HWUI, SurfaceFlinger and scanout | [Adreno and SDE](docs/GRAPHICS.md) |
| Run hardware probes | [Tests](tests/README.md) |
| Prepare the optional graphics runtime | [GPU build](gpu/README.md) |

## Installation

Use the paired V60 boot and system package described in the build guide.
The generated userdata image is a host test fixture. Keep it off the device.
Hardware binaries, private keys and build outputs stay outside this repository.
