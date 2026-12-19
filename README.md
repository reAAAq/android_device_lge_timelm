# LG V60 ThinQ (timelm) • CyanogenMod 7.2

Experimental Android 2.3.7 (API 10) ARM32 product configuration for the LG
V60 ThinQ. The ARM64 kernel and boot image are built separately. The target
kernel is the [LG SM8250 LineageOS 24 tree](https://github.com/reAAAq/android_kernel_lge_sm8250)
with ARM32 compat, ashmem and Binder protocol 7 enabled.

Place this tree at `device/lge/timelm` in a CM7 `gb-release-7.2` checkout.
Use the original Gingerbread build tools (Java 6, Make 3.81, Python 2 and
the 32-bit host libraries). The CM common product requires the historical
`vendor/cyanogen/proprietary/RomManager.apk` supplied by the builder.

```sh
. build/envsetup.sh
lunch cyanogen_timelm-eng
make -j8 droid
```

The output directory is `out/target/product/timelm/`. The CM7 ramdisk
expects a RAM-backed test environment with `/system` supplied separately
and `androidboot.hardware=timelm`. The board configuration disables kernel,
recovery and bootloader builds. Ext4 sizes are local test budgets only.

**Do not flash these artifacts.** This tree is for compiling the userspace.
It does not describe physical partitions or provide a vendor HAL, radio,
working display, recovery package or standalone phone boot image.
