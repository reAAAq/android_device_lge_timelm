# LG V60 ThinQ (timelm) · CyanogenMod 10.1.3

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

## Installation

Use the V60 boot, system and vendor package described in the build guide.
The generated userdata image is a host test fixture. Keep it off the device.
Hardware binaries, private keys and build outputs stay outside this repository.
