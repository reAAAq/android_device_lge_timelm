# Timelm device tree

Check out this branch at `device/lge/timelm`. Paths below describe the source
checkout. The image layout is defined by [device.mk](../device.mk) and
[AndroidBoard.mk](../AndroidBoard.mk).

| Area | Source and purpose |
| --- | --- |
| Product | [BoardConfig.mk](../BoardConfig.mk) sets target options. [Android.mk](../Android.mk) includes each module once with the device root as `LOCAL_PATH`. |
| HALs | [hardware](../hardware) groups audio, Bluetooth, camera, display, lights, sensors, vibration and Wi-Fi. |
| Graphics | [hardware/display](../hardware/display) owns scanout. [gpu/bridge](../gpu/bridge) and [gpu/window](../gpu/window) provide the application renderer. [gpu/patches](../gpu/patches) and [gpu/probes](../gpu/probes) hold Mesa patches and standalone test sources. |
| Startup | [rootdir](../rootdir) contains the ramdisk inputs and node initializer. [services](../services) contains the firmware, storage, power, radio and ADB helpers. |
| Configuration | [configs](../configs) holds device maps and feature declarations. [overlay](../overlay) overrides platform resources. |
| Packaging | [tools](../tools) provides the host commands. [tools/ota](../tools/ota) builds packages for [recovery](../recovery). [tools/diagnostics](../tools/diagnostics) contains device reports and calibration checks. |
| Validation | [tests](../tests) contains hardware probes. [tools/check-product.py](../tools/check-product.py) validates the product and ramdisk before packaging. |

## Android 4.2.2

The platform provides the input clock selection and multi-user FUSE service.
[compat/graphics](../compat/graphics) coordinates per-process HWUI selection
with the EGL loader. [hardware/bluetooth](../hardware/bluetooth) provides the
Bluedroid vendor interface and native GENI clock vote.
The original CM7-only image helpers are retained in [tools/legacy](../tools/legacy).

[hardware/camera](../hardware/camera) connects the 32-bit HAL1 module to
a camera-only arm64 worker. The device build selects Gallery2's existing
SurfaceHolder path for the photo preview. Gallery2 uses a software canvas
for UI controls to avoid contention with the GL surface in that process.
See [Rear camera](CAMERA.md) for runtime requirements and the capture test.

## Data isolation

[services/mount-data](../services/mount-data) selects `.timelm-coloros` on userdata.
Keep the format marker and mount path paired when porting changes across branches.
