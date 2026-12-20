# LG V60 ThinQ (timelm) · MIUI V4

This branch builds a MIUI V4 port on Android 4.0.4 (API 15). It inherits
the ARMv7 userspace and device HALs from [CM9.1 at ca22480](https://github.com/reAAAq/android_device_lge_timelm/tree/ca224809095fbbd42d7f6605aa3e852bdec4cb49)
and keeps the [existing ARM64 kernel](https://github.com/reAAAq/android_kernel_lge_sm8250/tree/4c6a72d7d2e03513ac44addbc6128718a8c38e1e).
The product remains `cm_timelm-eng`. The variant adds
`ro.miui.ui.version.name=V4` and uses `.timelm-miui-v4/{data,cache}`
on the existing userdata volume.

## Scope

- **M0** pins the four [MiCode](https://github.com/MiCode) PatchROM
  `ics` projects in [sources.lock](../miui/sources.lock). The CM9 platform
  and this device checkout are both read-only inside the build.
- **M1** merges 117 Java sources and one AIDL interface into a private
  overlay. The [merge rules](../miui/base/merge.py) check the expected conflict
  counts. [Extension selection](../miui/base/extensions.py) retains the additional
  396 framework, 322 policy and 15 service classes supplied only as DEX.
  Javac sees generated signatures. Dalvik loads the real implementations
  in `timelm-miui.jar` on the boot class path. The runtime lets
  `MiuiResources` extend `Resources.Theme` and override `newTheme()`.
  The SDK view keeps the two API 15 `final` qualifiers. Both platform API
  checks run against the existing CM9 reference files.
- **M2** adds the resource package, Android framework and SettingsProvider
  overlays, shared Java library, stock theme assets, MIUI Home, System UI,
  Settings and Theme Manager. This is the source-built base for PatchROM.
- **M3** starts the MIUI shell service as the system user. MIUI Home
  copies private clock assets with the launcher's own UID. The framework
  overlay retains local Binder references across JNI service lookups.
- **M4** runs the original [MiCode ics build](https://github.com/MiCode/patchrom_build/tree/ics)
  with the [timelm product](../miui/patchrom/Makefile). It installs all 56
  official system APKs including the Google components and retains 13
  device packages. The five optional data APKs are excluded. The platform
  uses the same Dalvik cache directory as the MIUI package installer.

Xiaomi's binaries, keys and generated files stay outside Git. Upstream
licenses apply. The [CM9 hardware results](cm9/VALIDATION.md) and
[engineering notes](cm9/README.md) document the parent branch.

## Build on Linux

Use a dedicated empty work directory on a filesystem supporting user
namespace overlay mounts. Install Git, Python 3.10+, bubblewrap with
`--overlay` and `--tmp-overlay`, util-linux, binutils and e2fsprogs. The
legacy build root needs Java
6 at `/usr/lib/jvm/java-6-openjdk-amd64`, Python 2.7, GNU Make 3.81,
32-bit host libraries and the standard Android 4 build dependencies.
The unmodified CM9 checkout must include `frameworks/base` at
`3e8e93a28cf4ab2d13c22c2a6637c8b92f8cf538` and the original ARM 4.4.x
toolchain. Keep its output separate.

```sh
export CM9=/path/to/cm9 ROOTFS=/path/to/legacy-rootfs
export WORK=/path/to/miui-v4
T="$WORK/device/lge/timelm"
git clone --single-branch -b android-4.0.4/miui-v4 \
  https://github.com/reAAAq/android_device_lge_timelm.git "$T"
"$T/miui/prepare"
"$T/miui/make"
python3 -B "$T/miui/check.py"
"$T/miui/smoke"
```

For an offline builder set `MIRROR` to a directory containing the four
named Git projects or populate `$WORK/patchrom/{android,build,miui,tools}`
at the locked commits. The preparation step verifies clean inputs. The
build wrapper runs the default make goal with 18 jobs. Set `JOBS` to
change concurrency. The [optional GPU runtime](cm9/README.md#optional-app-gpu-runtime)
uses the parent branch's local `gpu/.out/apps` layout.

## Display profiles

Set `TIMELM_WIDTH` on the `miui/make` command. The default is 720.
Each profile keeps the viewport at 360 × 820 dp and the panel at 1080 × 2460.

| Render size | Density | Panel scale |
| --- | --- | --- |
| 540 × 1230 | 240 dpi | 2× |
| 720 × 1640 | 320 dpi | 1.5× |
| 1080 × 2460 | 480 dpi | 1× |

The first modeset uses a native buffer. The DPU then scales the composed
frame or individual planes. Check `dumpsys SurfaceFlinger` for
`scaleFailed=0` and a stable `nativeCopies` count. The fallback uses
CPU expansion. The input reader derives its scale from the logical display.

## PatchROM fullota

Use the verified boot template and the matching external kernel and module
bundle for this phone. Start from a new release directory. The legacy build
root also needs zip, unzip, Python 2 and OpenSSL.

```sh
Y="$WORK/out/target/product/timelm"
mkdir -p "$BASE"
python3 "$T/tools/pack-timelm" "$TEMPLATE" "$Y/root" "$BOOT_TOOLS" "$BASE"
cp -a "$Y/root" "$Y/ramdisk.img" "$BASE/"
"$T/miui/fullota" "$BASE/rev102-empty-dtbo/boot.img"
# Set PORT_OUT to the directory printed after PASS PatchROM fullota.
"$T/miui/split-images" "$PORT_OUT" "$BASE" "$RELEASE"
python3 -B "$T/miui/check_port.py" "$RELEASE" "$PORT_OUT/target_files.zip"
```

The wrapper sources `build/envsetup.sh -p timelm` and runs `make fullota`
under MiCode's `build/porting.mk`. The source build already merged the three
framework JARs and both resource APKs. Make reuses these five inputs to
avoid duplicating the MIUI hooks. PatchROM handles package selection,
prebuilts, properties, target files, APK signing and legacy OTA generation.

**Do not flash the legacy fullota.zip.** Its device hook aborts before
formatting. The V60 uses dynamic partitions. Build the device package from
the signed target files, verify the same release in the VM, then use
`tools/split-ota.py` with the installed source hashes and the matching
Recovery signer. This engineering port uses public test keys even where
the legacy tooling labels a build `release-keys`. Keep real accounts off
the test phone.

## Host checks

The output directory is `$WORK/out/target/product/timelm`.
[check.py](../miui/check.py) compares the generated API with CM9, reads the
ramdisk, verifies ARM HALs, native imports and any staged GPU runtime,
resolves DEX member references, inspects APK manifests and resources,
and reads selected files back from the raw ext4 `system.img`.

[smoke](../miui/smoke) uses the host Dalvik built by CM9. It loads platform
extensions in one VM and gives each of the four base apps its own VM. It checks the
theme override and calls `Configuration.needNewResources` with Android,
CM and MIUI flags. Class loading does not initialize app components or
exercise ARM JNI. The host VM can report a 44-byte LinearAlloc warning
at shutdown. The same warning occurred when loading stock CM9 Settings.

The generated `userdata.img` is a build fixture. Keep it off the device.
A hardware boot image still requires the existing external kernel,
modules and device-specific helpers.
