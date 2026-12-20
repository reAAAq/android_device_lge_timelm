# Adreno 650 on CM10.1

See the [CM10.1 product build](../docs/BUILD.md#optional-app-gpu-runtime) for
the per-app EGL service and the [graphics guide](../docs/GRAPHICS.md) for HWUI selection. The earlier CM7 procedures below describe the backend
and standalone tests. Keep the standalone trial separate from the system
EGL driver.

E10.0–E10.3 exercise the **ARM64 rendering backend** on a running timelm
CM7 engineering image. The board's normal system build does not depend
on these tools. For later stages see the [E10.4 ARM32 offscreen bridge](bridge/README.md),
the [E10.5 CM7 window trial](window/README.md), the
[E10.6 shared-buffer implementation](window/DIRECT.md) and
[E10.7 third-party app measurements](window/APPS-RESULTS.md). The window test
is opt-in and scoped to one test APK.

## Build on an x86-64 Linux host

Run from this directory. The build needs GNU make/toolchain utilities,
aarch64-linux-gnu-gcc and g++, cross binutils, Python 3 with Mako, packaging,
PyYAML and PLY, Meson, Ninja, pkg-config, flex, bison, m4, glslangValidator,
patch, tar, xz, wget and the host zlib development headers. The reference
build used GCC 15, Meson 1.10.1 and glslang 16.2. APT, dpkg-deb and the Debian
archive keyring are used to prepare a private Debian trixie arm64 sysroot.
Set DEBIAN_KEYRING to the absolute path of a local archive keyring if needed.

```sh
export OUT="$PWD/.out"
export SYSROOT="$OUT/root"
./sysroot
JOBS=20 ./mesa
./pack
```

The sysroot helper uses a separate APT source list and package cache. It
records the arm64 package checksums in `$SYSROOT/packages.sha256`. Use a
fresh OUT directory when changing the toolchain or sysroot. To build offline
after provisioning, prepopulate `$OUT/mesa-25.0.7.tar.xz` with the upstream
[release](https://docs.mesa3d.org/relnotes/25.0.7.html). The build checks
the archive SHA-256 before unpacking.

Mesa 25.0.7 disables DRI when Turnip is configured for KGSL alone. Enable
both KMDs so that surfaceless EGL builds. The phone has a display card
and no DRM render node. The local patch lets explicit Zink selection use
Mesa's no-fd Kopper path. Turnip opens /dev/kgsl-3d0 directly. The EGL
device here is a placeholder. The Vulkan identity, GL renderer, process
file descriptor, pixel checks and optional ioctl trace establish which
GPU performs the work. No software rasterizer is built.

## Test on the engineering image

Use the existing authenticated USB adb bridge. Set ANDROID_SERIAL when
more than one device is attached. Copy the archive from the build host
if adb runs elsewhere.

```sh
# Read-only comparison of the stock 32-bit libraries with this CM7 build.
# Set READELF to llvm-readelf on a Mac.
./audit.py

# Use the archive produced by ./pack. This needs the engineering root shell.
./test-adb.py .out/timelm-e10.tar.gz --rounds 10

# Also count successful IOCTL_KGSL_GPU_COMMAND submissions in separate runs.
# Supply an extracted Debian trixie arm64 strace (tested with 6.13).
./test-adb.py .out/timelm-e10.tar.gz --rounds 10 --strace /path/to/arm64/strace
```

The runner checks the ROM identity and archive checksum, unpacks under a
private /data/local/tmp directory, runs the suite and removes that directory.
For manual investigation, extract the same archive in an empty private
directory there and use `/bin/sh ./inventory`, `/bin/sh ./run identify`,
`/bin/sh ./run triangle`, `/bin/sh ./run es1` or `/bin/sh ./run es2`.
The private loader uses only process-local settings. Do not put the glibc
runtime in /system/lib. Keep generated libraries, firmware, stock vendor
files and debug credentials out of Git.

## V60 results

Tested on Android 2.3.7, kernel 4.19.325-cip137-st21-perf-ga4e9fffcfdf1,
with the phone layout and three-key strip. The clean build ran ten complete
rounds plus one GLES 2.0 capped run. Separate traced draws used the same
archive.

| Stage | Observed result |
| --- | --- |
| E10.0 | Adreno650v3, /dev/ion and /dev/kgsl-3d0 present. Six ARM32 vendor libraries plus the matching CM7 providers still lacked libc++.so, libion.so and libsync.so. The name-only comparison found 121 unmatched strong imports. |
| E10.1 | Turnip Mesa 25.0.7, Vulkan 1.3.305, vendor 0x5143, device 0x06050002. The process held a KGSL fd. |
| E10.2 | Vulkan graphics pipeline, dynamic rendering, fence, buffer readback. All ten RGB triangles matched exactly. One successful GPU command in the traced draw. |
| E10.3 | EGL 1.5 surfaceless Zink on Turnip. ES-CM 1.1 client arrays and GLSL ES 100 both matched exactly. RGB565 glDrawTexiOES quadrants matched all 4,096 pixels each round. Four successful submissions for the ES1 sequence and two for ES2 in the traced runs. |

The 64×64 RGBA triangle check compares 2,016 interior and 2,016 background
pixels against a CPU reference. It skips 64 pixel centers exactly on the
diagonal, accepts at most two levels of rounding error per channel and
measured zero. Requesting ES2 normally yielded ES 3.2. The last pass
limited Mesa to ES 2.0 and checked the reported version explicitly.

The KGSL reset_count field advanced from 20 to 52 during 32 independent
process launches. In this kernel adreno.c increments it on normal device
start as well as reset. No GPU fault or IOMMU fault appeared during the
suite. A command count is evidence of a submission on this build, not a
performance target. These results cover root-shell offscreen rendering only.
They do not establish application compatibility, frame rate, power use or
suspend stability.
