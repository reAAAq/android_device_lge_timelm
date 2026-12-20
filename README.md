# LG V60 ThinQ (timelm) · MIUI V4

This branch builds a MIUI V4 port on Android 4.0.4 (API 15). It inherits
the ARMv7 userspace and device HALs from [CM9.1 at ca22480](https://github.com/reAAAq/android_device_lge_timelm/tree/ca224809095fbbd42d7f6605aa3e852bdec4cb49)
and keeps the [existing ARM64 kernel](https://github.com/reAAAq/android_kernel_lge_sm8250/tree/4c6a72d7d2e03513ac44addbc6128718a8c38e1e).
The product remains `cm_timelm-eng`. The variant adds
`ro.miui.ui.version.name=V4` and uses `.timelm-miui-v4/{data,cache}`
on the existing userdata volume.

## Scope

- **M0** pins the four [MiCode](https://github.com/MiCode) PatchROM
  `ics` projects in [sources.lock](miui/sources.lock). The CM9 platform
  and this device checkout are both read-only inside the build.
- **M1** merges 117 Java sources and one AIDL interface into a private
  overlay. The [merge rules](miui/merge.py) check the expected conflict
  counts. [Extension selection](miui/extensions.py) retains the additional
  396 framework, 322 policy and 15 service classes supplied only as DEX.
  Javac sees generated signatures. Dalvik loads the real implementations
  in `timelm-miui.jar` on the boot class path.
- **M2** adds the resource package, Android framework and SettingsProvider
  overlays, shared Java library, stock theme assets, MIUI Home, System UI,
  Settings and Theme Manager. Other apps and the native graphics stack
  remain from CM9. Xiaomi's package binaries and generated files stay
  outside Git. Upstream licenses apply to these inputs.

The first boot, keyguard, navigation, themes and device hardware need
separate runtime testing. The [CM9 hardware results](VALIDATION.md) and
[engineering notes](CM9.md) document the parent branch.

## Build on Linux

Use a dedicated empty work directory on a filesystem supporting user
namespace overlay mounts. Install Git, Python 3.10+, bubblewrap with
`--overlay`, util-linux and e2fsprogs. The legacy build root needs Java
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
```

For an offline builder set `MIRROR` to a directory containing the four
named Git projects or populate `$WORK/patchrom/{android,build,miui,tools}`
at the locked commits. The preparation step verifies clean inputs. The
build wrapper runs the default make goal with 18 jobs. Set `JOBS` to
change concurrency. The [optional GPU runtime](CM9.md#optional-app-gpu-runtime)
uses the parent branch's local `gpu/.out/apps` layout.

## Host checks

The output directory is `$WORK/out/target/product/timelm`. The checks
read the ramdisk, verify ARM HALs and the staged GPU runtime when present,
resolve DEX field and method references, inspect APK manifests and resource
IDs, and compare selected installed files against the raw ext4 `system.img`.
They do not execute Android or exercise JNI. The generated `userdata.img`
is a build fixture. Keep it off the device. A hardware boot image still
requires the existing external kernel, modules and device-specific helpers.
