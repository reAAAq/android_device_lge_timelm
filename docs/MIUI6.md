# MIUI 6 for timelm

The build starts with the complete `cm_timelm-eng` product on Android 4.4.4.
It uses the V60 ARM64 kernel, 32-bit Android runtime, GPU services, HWC 1.2
and Camera2 application. MiCode supplies the XXHDPI system applications,
themes, boot animation and framework patches. The panel runs at 1080 × 2460
and 480 dpi. No Nexus 5 boot, partition map, vendor image or kernel is used.

## Prepare the work area

Use a Linux host with bubblewrap, overlay mounts, Python 3, GNU Make,
zip, unzip, e2fsprogs and the [CM11 prerequisites](BUILD.md). Prepare the
[GPU runtime](../gpu/README.md), [camera worker](CAMERA.md) and
[vendor files](VENDOR.md) before starting. Point the environment at absolute
paths outside the read-only inputs.

| Variable | Required input |
| --- | --- |
| `WORK` | Dedicated workspace containing this checkout at `device/lge/timelm` |
| `CM11` | Complete CM11 source tree |
| `PATCHROM` | Six checkouts matching [sources.lock](../port/sources.lock), with the listed directory names |
| `ROOTFS` | Legacy build root with Java 6, Python 2 and 32-bit host tools |
| `PATCHROM_JDK` | JDK 8 for MiCode tools, defaults to `$WORK/jdk8` |
| `TIMELM_VENDOR` | Prepared vendor tree for the V60 |
| `BOOT_TEMPLATE`, `BOOT_TOOLS` | Tested rev 1.02 boot template and packer tools |
| `TIMELM_VM` | ARM64 guest launcher taking the image directory and `qemu=1` |

## Build and verify

Run the following in the configured environment. On the original builder,
`$HOME/build/miui-v6/env` defines these paths. Start one build at a time.

```bash
set -e
cd "$WORK"
port="$WORK/device/lge/timelm/port"
"$port/fullbuild"
stage=$(cat current-stage)
"$port/preflight" "$stage"
cmp "$stage/images/SHA256SUMS" "$stage/images/validated"
```

The default make goal produces the entire CM11 base. The second make
invocation exports APK certificates. The build creates a fresh PatchROM
project, imports the reference resource and smali overlays and reconciles
the five framework archives against CM11. MiCode's `fullota` signs the
target files. The project includes 68 MiCode APKs and 22 product APKs.
Regional databases are copied into a fresh MIUI profile once. The build
uses development keys and omits optional applications installed under data.

The guest uses the generated ramdisk and system image, a separate ARM64
test kernel and virtual scanout. It checks first boot, the foreground
activity, SELinux enforcing mode and HWC buffer ownership. Hardware testing
on the V60 is required to verify the physical panel and peripherals.

## Installation

Keep `out/fullota.zip` as a build artifact. Its file-based installer aborts
on purpose because it cannot update the V60 dynamic partition layout.
Use the [split installer](../recovery/install-split) with the verified
`images` directory, previous partition hashes and the signing procedure
in the [build guide](BUILD.md). The installer checks the current device,
slot, logical partition metadata and source hashes before it can write
`system_a`, `vendor_a` and `boot_a`. Recovery and userdata stay in place.
The MIUI profile uses `.timelm-miui-v6/{data,cache}` on the existing ext4
volume. Do not flash the generated userdata image.

## Branch-specific dependencies

* Rebuild Mesa from this branch with `gpu/mesa`. A CM11 Turnip prebuilt from
  before the command buffer fix can submit a page-aligned 4 MiB IB, one
  dword beyond the KGSL limit. Run `tests/turnip-ib "$OUT/mesa-25.0.7"`
  against the patched source before staging the GPU runtime.
* The target SQLite extension supplies the phonebook index used by
  ContactsProvider. The local implementation is derived from
  [AOSP code in CM10.1](../compat/sqlite/README.md).
* The Camera2 application requires the CM11 Camera class family, including
  the Qualcomm callbacks and CM torch Binder interfaces. Camera open and
  close tolerate a missing TorchService.
* MIUI publishes per-slot telephony services under the radio UID. Having
  `phone.0` registered confirms the service is alive. The product retains
  `ro.radio.noril=true`, so the port has no cellular modem support.
* ThemeManager uses MiCode's `miui.shell` service, running as UID 1000 in
  the `timelm_theme` domain. The ramdisk labels binderfs and creates the
  theme directories. The executable has no setuid bit.

Run the [device checks](../tests/README.md#miui-6-startup) after unlocking
the phone. Also compare the SurfaceFlinger and system_server process IDs
with the earliest boot trace. Check the kernel log for `invalid ib size`
during the first launcher transition after an update.

## V60 validation

The image built from `0abc931` used the full CM11 make target and the
MiCode full OTA. The signed tree passed the 90-APK checks. The ARM64 guest
reached Provision with a fresh profile and one system_server process.
The split installer verified the phone's source hashes and the installed
partitions. The V60 booted the updated MIUI profile with SELinux enforcing
and USB debugging authorized.

* Native captures at 1080 × 2460 showed the stock colored lock wallpaper,
  clock, launcher, Settings and Calculator. The previous build decoded
  the same JPEG but showed a black background. The decoded 1080 × 2316
  RGBA texture needs 10,005,120 bytes, exceeding the 8 MiB command area.
  The client now allocates once and uploads aligned rows in batches.
* Three sleep, wake and swipe cycles returned to the launcher. Three
  rounds of Settings and Calculator launches returned home each time.
  Contacts opened successfully. The launcher, SystemUI, phone service,
  SurfaceFlinger and system_server kept their original process IDs.
* The Camera2 rear preview delivered 80 queued frames during the short
  check. Home released the camera. The test captured no stills or video.
* The Adreno 650 renderer and HWC 1.2 were active. The first 2,280 display
  commits reported zero SDE errors and zero HWC failures. No invalid KGSL
  IB submissions, app crashes or ANRs appeared during these checks.

Wi-Fi scanning worked. Association, DHCP, internet access, Bluetooth
audio and removable storage were outside this run. The phone used GMT
without a configured time zone. Cellular calls and mobile data require
separate modem support.
