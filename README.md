# LG V60 ThinQ (timelm) · CyanogenMod 7.2

Experimental ARM32 build target for Android 2.3.7 (API 10) on LG's SM8250.
This branch builds the Gingerbread userspace with CM7's own toolchain.
The phone kernel, board DTB and boot image remain separate build products.

**Build artifacts only. Do not flash these images.** The ext4 sizes are
offline image budgets. They carry no mapping to the phone's dynamic
partitions. The standard droid target produces no boot, recovery or OTA image.

## Build from a CM7 source root

Use a complete CyanogenMod `gb-release-7.2` checkout with its device
dependencies, Java 6, Make 3.81, Python 2, the ARM GCC 4.4.3 prebuilt and
the required 32-bit host libraries. CM7's common product also references
`vendor/cyanogen/proprietary/RomManager.apk`. Supply that historical
dependency separately. It is not distributed here.

```sh
git clone --depth=1 --branch android-2.3.7/cm7.2 \
    https://github.com/reAAAq/android_device_lge_timelm.git device/lge/timelm
./device/lge/timelm/setup-product.sh
. build/envsetup.sh
lunch cyanogen_timelm-eng
make -j8 droid
python3 device/lge/timelm/tools/check-product.py out/target/product/timelm
```

Run the final check on a modern host with Python 3.9 or later, outside the
legacy build environment if needed. Use a fresh output directory when
changing products. The setup script adds one relative symlink under
`vendor/cyanogen/products/` because CM7 looks up `cyanogen_*` products
there when `CM_BUILD` is set. It refuses to overwrite an existing unrelated
file. The base `full_timelm-eng` target is also registered for bring-up.

## Standalone product scope

- `BoardConfig.mk` selects ARMv7-A with NEON, SMP, the ARM TLS register and
  the armeabi-v7a / armeabi combination. The camera uses the generic build
  option. AudioFlinger links a duplex handset HAL and the CM7 policy
  manager. The speaker path requires the engineering DSP setup below.
  No proprietary LG modules or calibration files are included.
- `root/init.rc` expects an externally provided `/system`, uses tmpfs for
  data and starts servicemanager and Zygote without system_server.
  The diagnostic profile leaves SurfaceFlinger disabled.
- `androidboot.hardware=timelm` selects `root/init.timelm.rc`. Its static
  helper populates the required character devices and mounts binderfs
  after init replaces /dev. The profile does not coldplug storage.
- The external kernel must support ARM32 compat, 4 KiB pages, ashmem and
  Binder protocol 7. The [LG SM8250 kernel baseline](https://github.com/reAAAq/android_kernel_lge_sm8250/tree/android-2.3.7)
  requires the optional vendor/timelm-gingerbread.config fragment after
  kona-perf_defconfig and vendor/timelm.config. The QEMU kernel is a
  separate test build and must never be used on the phone.

See [VALIDATION.md](VALIDATION.md) for test coverage and known limits.


## V60 engineering boot

The E9 harness builds a separate boot image for the rev 1.02 board.
CM7 stays running until a manual reboot. To return to recovery, run
`sync && /bin/to-recovery` in the authenticated USB root shell.

The image embeds a subset of the CM7 product, a matching ARM64 kernel and
a few ARM64 helpers. Only the 32-bit CM7 runtime participates in Binder.
The helpers read firmware and sensor calibration from the test phone.
These files and the debug keys are excluded from the device repository.

The bringup directory supplies board hooks. The harness inserts these
into its own init sequence. On a supported ext4 volume, mount-data binds
separate .timelm-cm7/data and .timelm-cm7/cache directories to /data
and /cache. The public volume is a sparse 4 GiB FAT32 image in the
private Android data directory. Vold manages only that loop device.
The PMIC clock remains unchanged. The boot hook restores a recorded
UTC offset when the hardware epoch is invalid. On an unrecognized filesystem
the trial keeps its temporary data mount. Confirm /run/timelm-data
before testing persistence.

tools/boot-ota.py wraps a complete tested boot image with an A-slot
installer. Supply a fresh sha256sum list for boot_a, dtbo_a, recovery_a
and vbmeta_a. Sign the resulting ZIP with signapk -w. The installer checks
those hashes at install time and only writes boot_a. The test packages
are device specific. Keep a separate copy of the previous boot image.
The emergency copy in /tmp only survives the current recovery session.

See [the test notes](tests/README.md) for the CM7 hardware probes.
