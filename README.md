# LG V60 ThinQ (timelm) · MIUI V5

Branch `android-4.2.2/miui-v5` pairs a CM10.1.3 ARMv7 build with the
existing ARM64 kernel for LAO rev 1.02. The Android display is 720 × 1640
at 320 dpi (360 dp wide). The DPU scales both axes by 1.5 to the native
1080 × 2460 panel. Android maps input to the logical display.

## Sources

The [MiCode manifest](https://github.com/MiCode/patchrom/tree/jellybean42)
selects the Jelly Bean 4.2 patches. The XHDPI system payload is
[13097086](https://github.com/MiCode/patchrom_miui/commit/13097086a8f50690d910276a5dc4782eac31696a)
from 24 August 2014. The project includes 57 MiCode system apps and
15 base packages. CM's installd implements the package service's four
argument install command.

[The source lock](port/sources.lock) lists each repository, branch and
exact object ID. This is an independent device port. Vendor archives,
firmware, runtime binaries and debug keys stay on the build host.

## Rear camera

The [camera guide](docs/CAMERA.md) covers the standalone JB camera and
the arm64 worker. Prepare the [shared vendor tree](docs/VENDOR.md)
under `$CM10/vendor/lge/timelm`. Stage the worker and EROFS tools under
this branch’s device checkout. The split installer takes all three images
from the same build. The legacy file-based OTA omits the vendor partition.

## Full build

Use a separate work directory with this tree at `device/lge/timelm`.
Prepare the [CM10.1 build environment and boot inputs](docs/BUILD.md)
and the [GPU runtime](gpu/README.md). The host needs bubblewrap with
overlay support, Python 3, AArch64 binutils, e2fsprogs and zip tools.
The isolated root supplies the legacy JDK and Android host dependencies.

```sh
export WORK="$HOME/build/miui-v5" CM10="$HOME/build/cm10"
export ROOTFS="$HOME/build/cm7-env/rootfs"
export BOOT_TEMPLATE=/path/to/verified/boot.img BOOT_TOOLS=/path/to/boot-tools
export JOBS=10
"$WORK/device/lge/timelm/port/fullbuild"
```

The entry point checks the pinned sources, runs default Android `make`
and creates a unique `port-XXXXXXXX` workspace under `WORK`. The port
merges vendor changes at method and field boundaries against a pristine
CM disassembly, then uses the upstream `make -j1 fullota` target.
The split step resolves duplicate classes between framework, framework_ext
and telephony-common.

## Installation and checks

The vendor `out/fullota.zip` and `out/target_files.zip` are build
output. The legacy file installer intentionally stops on this layout.
Validate the hashes in `OTA.sha256` and `images/SHA256SUMS`. Boot the
images in the test VM and check the log with `tools/check-display-log`.
Use `images/` as the release directory for the [paired installer](docs/BUILD.md).
It requires a source hash manifest for the installed system. Writes are
limited to `system_a`, `vendor_a` and `boot_a`. Data and cache use `.timelm-miui-v5`
on the existing ext4 volume. Recovery and other ROM profiles are retained.

The historical performance data in [graphics](docs/GRAPHICS.md) and
[validation](docs/VALIDATION.md) describe the CM baseline. Validate
MiuiHome, Settings and SystemUI again on each new vendor build.
