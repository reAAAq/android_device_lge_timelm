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

## Android 4.4.4

[GPU dispatch](../gpu/egl) selects a renderer after fork. The platform
owns GLConsumer, HWUI and SurfaceFlinger. [HWC 1.2](../hardware/display)
translates plane alpha and layer geometry for the display controller.
[Power](../hardware/power) and [healthd](../hardware/health) implement
the interaction hint and physical battery selection. [Sensors](../hardware/sensors)
uses the HAL 1.1 flush protocol with immediate reporting.

[Camera HAL1](../hardware/camera) connects the native Camera2 app to the
ARM64 worker. Gallery2 handles viewing and the legacy camera shortcut.
[Media](../hardware/media) exposes an AVC decoder through OMX. The device
uses the existing [vendor inputs](VENDOR.md) from the CM10.1 branch.

## Data isolation

[services/mount-data](../services/mount-data) selects `.timelm-cm11` on userdata.
Keep the format marker and mount path paired when porting changes across branches.
