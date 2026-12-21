# Vendor image for the V60 LAO rev 1.02

Use the matching `android-4.2.2/cm10.1` device and vendor branches.
The binary inputs come from [TheMuppets](https://github.com/TheMuppets/proprietary_vendor_lge_timelm/tree/6802a157e3146c5b84096e7c087cf2b83b8418a2)
at the revision used for this port of [LineageOS timelm](https://github.com/LineageOS/android_device_lge_timelm/tree/lineage-24.0).
The upstream `timelm-vendor.mk` targets a different platform build.
The CM10.1 device makefile selects individual files instead of inheriting it.

| List | Inputs | Image paths |
| --- | --- | --- |
| [Lineage](../vendor/lineage.sha256) | 146 upstream files including Kona CamX, S5KGW1 tuning, firmware, audio and sensor calibration | `etc`, `firmware`, `lib64` |
| [Platform](../vendor/platform.sha256) | 55 arm64 vendor libraries and one Wi-Fi configuration from the matching installed build | `lib64`, `etc/wifi` |
| Platform | 23 system runtime files from the matched Android 16 installation | `timelm/system` |

The 32-bit OS sees the read-only filesystem at `/run/timelm-stock/vendor`.
Only the isolated arm64 camera service binds the in-image runtime to
`/system` inside its own namespace. This keeps the legacy linker and
normal system search paths unchanged. The booted phone no longer needs
to open `system_b` for the camera. The existing modem firmware mount remains.

## Prepare on the host

Place this device tree under `device/lge/timelm`. Check out the matching
vendor branch under `vendor/lge/timelm`. It is a shallow fork of
`lineage-24.0` with a local `cm10.1/prepare` helper. Keep this helper
when updating from upstream. A sparse checkout is supported.

Use extracted roots from the matching donor with `lib64` under each root.
Keep the vendor-side libraries and the system-side linker together.
The expected hashes are version-specific. The ignored platform directory
contains only the required files. The original vendor image, device data
and any other donor files are excluded.

```sh
vendor/lge/timelm/cm10.1/prepare "$VENDOR_ROOT" "$SYSTEM_ROOT"
# On the x86-64 Linux host, with erofs-utils 1.9 on PATH
device/lge/timelm/vendor/prepare-host
```

The host helper copies the EROFS utilities and their runtime into the ignored
device `out/erofs` directory for the legacy Linux build environment.
After lunch, `make vendorimage` builds only the image. Ordinary `make`
includes it in `droidcore`. The output is raw, read-only EROFS, padded to
375,083,008 bytes. EROFS verification extracts the payload and compares
all 225 hashes. The host product checker repeats this on the final artifact.

## Flash scope

For this single-extent layout the Recovery installer verifies the LP metadata
and maps exactly 732,584 sectors starting at sector 8,434,064 of super.
The zip carries boot, system and vendor. Its first source hash for vendor
is the digest of the entire original extent, including padding. For later
updates use the previously installed target hashes. The manifest path
`/dev/block/mapper/vendor_a` identifies the extent even on Recovery builds
that do not automatically create an alias.

Keep a copy of the original vendor image before switching systems. This
file set supports the CM10.1 hardware paths and the rear camera. A modern
ROM may need other services and HALs from its own matching vendor image.
The new camera launcher also requires the paired vendor when installed.
Do not write the image to the whole super device or to the other slot.
