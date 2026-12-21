# LG V60 ThinQ (timelm) · ColorOS

Branch `android-4.2.2/coloros` pairs a CM10.1.3 ARMv7 build with the
existing ARM64 kernel for LAO rev 1.02. The Android display is 720 × 1640
at 320 dpi (360 dp wide). The DPU scales both axes by 1.5 to the native
1080 × 2460 panel. Android maps input to the logical display.

## Sources

The [DerekUI archive](https://github.com/DerekUI/patchrom/tree/jellybean42)
preserves a manifest referencing the original ColorOS repositories.
This port uses the six archived repositories from 10–11 March 2014
on `jellybean42`. The manifest is `de8757b` and OppoLauncher reports
`V2.02.W16989_131227`. This identifies the snapshot without assigning
a retail firmware version. It retains 78 vendor package names and adds five CM apps.
The CM build of Gallery2 handles photos while Camera owns the capture
intents and launcher entry. The CM window policy delegates locking to OPPO's
mediator and GlassBoard. See [ColorOS integration](docs/COLOROS.md)
for the window callbacks, application patches and device tests.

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
export WORK="$HOME/build/coloros" CM10="$HOME/build/cm10"
export ROOTFS="$HOME/build/cm7-env/rootfs"
export BOOT_TEMPLATE=/path/to/verified/boot.img BOOT_TOOLS=/path/to/boot-tools
export JOBS=10
"$WORK/device/lge/timelm/port/fullbuild"
```

The entry point checks the pinned sources, runs default Android `make`
and creates a unique `port-XXXXXXXX` workspace under `WORK`. The port
merges vendor changes at method and field boundaries against a pristine
CM disassembly, then uses the upstream `make -j1 fullota` target.
The resource pass maps OPPO resource constants to the rebuilt table.

## Installation and checks

The vendor `color-update.zip` is build
output. The legacy file installer intentionally stops on this layout.
Validate the hashes in `OTA.sha256` and `images/SHA256SUMS`. Boot the
images in the test VM and check the log with `tools/check-display-log`.
Use `images/` as the release directory for the [paired installer](docs/BUILD.md).
It requires a source hash manifest for the installed system. Writes are
limited to `system_a`, `vendor_a` and `boot_a`. Data and cache use `.timelm-coloros`
on the existing ext4 volume. Recovery and other ROM profiles are retained.

The historical performance data in [graphics](docs/GRAPHICS.md) and
[validation](docs/VALIDATION.md) describe the CM baseline. Validate
OppoLauncher, Settings and SystemUI again on each new vendor build.
