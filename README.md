# LG V60 ThinQ (timelm) · CyanogenMod 7.2

Experimental ARM32 build target for Android 2.3.7 (API 10) on LG's SM8250.
This branch builds the Gingerbread userspace with CM7's own toolchain.
The phone kernel, board DTB and boot image remain separate build products.

**Build artifacts only. Do not flash these images.** The ext4 sizes are
offline image budgets. They carry no mapping to the phone's dynamic
partitions. The build produces no boot, recovery or OTA image.

## Build from a CM7 source root

Use a complete CyanogenMod `gb-release-7.2` checkout with its device
dependencies, Java 6, Make 3.81, Python 2, the ARM GCC 4.4.3 prebuilt and
the required 32-bit host libraries. CM7's common product also references
`vendor/cyanogen/proprietary/RomManager.apk`. Supply that historical
dependency separately. It is not distributed here.

```sh
git clone --depth=1 --branch cm-7.2-android-2.3.7 \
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

## Scope

- `BoardConfig.mk` selects ARMv7-A with NEON, SMP, the ARM TLS register and
  the armeabi-v7a / armeabi combination. Camera and audio use generic
  build options. No proprietary LG hardware modules are included.
- `root/init.rc` expects an externally provided `/system`, uses tmpfs for
  data and starts servicemanager and Zygote without system_server.
  The diagnostic profile leaves SurfaceFlinger disabled.
- `androidboot.hardware=timelm` selects `root/init.timelm.rc`. Its static
  helper populates the required character devices and mounts binderfs
  after init replaces /dev. The profile does not coldplug storage.
- The external kernel must support ARM32 compat, 4 KiB pages, ashmem and
  Binder protocol 7. The [LG SM8250 kernel baseline](https://github.com/reAAAq/android_kernel_lge_sm8250/tree/cm-7.2-android-2.3.7)
  alone does not enable the experimental protocol. The QEMU kernel is a
  separate test build and must never be used on the phone.

See [VALIDATION.md](VALIDATION.md) for test coverage and known limits.
