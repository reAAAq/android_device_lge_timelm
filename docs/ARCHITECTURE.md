# Timelm device tree

Check out this branch at `device/lge/timelm`. Paths below describe the source
checkout. The image layout is defined by [device.mk](../device.mk) and
[AndroidBoard.mk](../AndroidBoard.mk).

| Area | Source and purpose |
| --- | --- |
| Product | [BoardConfig.mk](../BoardConfig.mk) sets target options. [Android.mk](../Android.mk) includes each module once with the device root as `LOCAL_PATH`. |
| HALs | [hardware](../hardware) groups audio, Bluetooth, display, lights, sensors, vibration and Wi-Fi. |
| Graphics | [hardware/display](../hardware/display) owns scanout. [gpu/bridge](../gpu/bridge) and [gpu/window](../gpu/window) provide the application renderer. [gpu/patches](../gpu/patches) and [gpu/probes](../gpu/probes) hold Mesa patches and standalone test sources. |
| Startup | [rootdir](../rootdir) contains the ramdisk inputs and node initializer. [services](../services) contains the firmware, storage, power, radio and ADB helpers. |
| Configuration | [configs](../configs) holds device maps and feature declarations. [overlay](../overlay) overrides platform resources. |
| Packaging | [tools](../tools) provides the host commands. [tools/ota](../tools/ota) builds packages for [recovery](../recovery). [tools/diagnostics](../tools/diagnostics) contains device reports and calibration checks. |
| Validation | [tests](../tests) contains hardware probes. [tools/check-product.py](../tools/check-product.py) validates the product and ramdisk before packaging. |

## Gingerbread

[Navigation](../hardware/navigation) shares geometry with the display HAL and
[touch bridge](../hardware/input). [compat/commands](../compat/commands)
supplies the package manager wrapper. The external engineering harness reads
the original audio, Bluetooth, sensor, Wi-Fi, bringup and command paths via
relative links. Keep the API 10 Java sources and native Bionic media probes at
the root of `tests/` for that harness. The [display](../tests/display) and
[power](../tests/power) checks have their own directories.

## Data isolation

[services/mount-data](../services/mount-data) selects `.timelm-cm7` on userdata.
Keep the format marker and mount path paired when porting changes across branches.
