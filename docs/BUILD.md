# LG V60 ThinQ (timelm) · CyanogenMod 7.2

Experimental ARM32 build target for Android 2.3.7 (API 10) on LG's SM8250.
This branch builds the Gingerbread userspace with CM7's own toolchain.
The phone kernel, board DTB and boot image remain separate build products.

**Use a paired recovery package for hardware.** The default build produces
a sparse system image sized to the validated 1,192,992,768-byte system_a
extent. The 128 MiB userdata image is a host test fixture. The engineering
release adds its matching boot image and hardware support after the build.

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
make -j8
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
- `rootdir/init.rc` expects an externally provided `/system`, uses tmpfs for
  data and starts servicemanager and Zygote without system_server.
  The diagnostic profile leaves SurfaceFlinger disabled.
- `androidboot.hardware=timelm` selects `rootdir/init.timelm.rc`. Its static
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

The earlier boot-only image embeds a subset of CM7, a matching ARM64 kernel and
a few ARM64 helpers. Only the 32-bit CM7 runtime participates in Binder.
The helpers read firmware and sensor calibration from the test phone.
These files and the debug keys are excluded from the device repository.

The bringup directory supplies board hooks. The harness inserts these
into its own init sequence. On boot-only builds, mount-data binds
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

## Split system and data

On the validated LAO rev 1.02 layout, early init checks the super metadata
and exposes system_a as one read-only dm-linear device. It starts at sector
2048 and covers 2330064 sectors. The full CM7 product and board additions
live on ext4. The boot ramdisk contains the mount helper and no system files.

The installer accepts an existing v1 or v2 timelm data volume. It migrates
the v1 Android tree to the root of userdata with same-filesystem renames.
The prior host tree is retained under the root-owned .timelm-cm7/legacy
directory. There is no physical cache partition, so .timelm-cache backs
/cache. Public storage still uses the FAT32 image managed by vold.

Use tools/split-ota.py with a verified split release and a private source
directory containing boot.img, system.img, partitions.sha256 and layout.
Record the installed layout in the layout file as v1 (nested data) or v2
(direct userdata). The
manifest holds hashes for boot_a, system_a, recovery_a, dtbo_a and vbmeta_a.
Sign both ZIPs with signapk -w and verify the certificate and payloads on
the host. Each installer supports TIMELM_CHECK_ONLY=1 under recovery.
The reverse ZIP restores both source images and the recorded layout. It preserves
the current Android files and does not revert app data to a snapshot.
Keep backups and signed packages private. These engineering packages are
bound to the measured partition layout and source images.

See [the test notes](../tests/README.md) for the CM7 hardware probes.

## Accelerated applications

The optional [application renderer](../gpu/INTEGRATION.md) uses the stock
Gingerbread EGL loader and three ashmem buffers per window. It requires
a locally built ARM64 Mesa runtime. Without it, the base product keeps
the original software EGL driver. The display backend works in both builds.

## Phone status bar and device navigation

The CM7 resource overlay leaves the phone status bar in its stock position.
The device build supplies gralloc.timelm, timelm-touch and the key layout.
It uses CM7's original gralloc allocation and mapping code, with stride
and allocation height alignment for marked GPU buffers only. The KMS ABI
headers under hardware/display/drm are taken from the LG SM8250 kernel's exported
UAPI and retain their original notices.

The Android framebuffer is 720 by 1544 at 320 dpi. After navigation starts,
the display HAL tests both banks of a two-plane atomic arrangement. The
Qualcomm DPU scales the RGB565 scene by 1.5 and crops the navigation strip
from a separate XRGB8888 buffer. If unavailable, the HAL scales in software
and presents one full-size buffer. Android occupies the first 2316
physical rows. The remaining 144 belong to Back, Home and Menu in that
order, even when a fullscreen app hides the status bar. The strip stays
on the physical chin in landscape, like hardware buttons. A screenshot
taken from Android captures only its own framebuffer.

The touch bridge routes a contact once at the first complete Type B report.
A drag from Android into the strip stays a display touch. A navigation
contact produces key down and up through uinput. CM7's key policy handles
long presses. A local socket requests visual feedback without requiring
an app or a framework window. Simulated gestures run in the VM only.

After the default make and verify-build, run the device-owned adapter from
the split engineering lab to stage the built modules and validate the new
geometry. It creates an isolated copy of the QEMU fixtures.

```sh
cm7/device/lge/timelm/tools/build-navigation >nav.log 2>&1
```

Use the lab's sign-split with a matching source manifest. For split-to-split
updates, verify both whole-file signatures first and then check the pair
using tests/display/check-navigation-ota.py with the installed partition manifest,
upgrade ZIP and rollback ZIP, in that order.
