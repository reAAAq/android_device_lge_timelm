# Bring-up validation

## E8.1 • independent platform build

The reference environment uses CyanogenMod `gb-release-7.2`, Java 6,
Make 3.81, Python 2.7 and ARM GCC 4.4.3. The selected product is
`cyanogen_timelm-eng`. Run the commands in [README.md](README.md)
from the source root with a fresh output directory.

The host checker compares the newc ramdisk against the built init binary,
device helper and source rc files. It checks the ARM32 ELF headers, product
properties, framework files and Android sparse image headers. It does not
boot a phone or validate a hardware abstraction layer.

### Filesystem checks

Gingerbread's default make_ext4fs leaves zero padding in partial inode
bitmaps. Current e2fsck reports this as a filesystem error. The timelm
image recipe uses stock make_ext4fs with a full 32,768-inode bitmap per
128 MiB block group. This increases metadata size and keeps the original
sparse format. Check both images on a host with simg2img and e2fsprogs.

```sh
dir=out/target/product/timelm
work=$(mktemp -d)
for name in system userdata; do
    simg2img "$dir/$name.img" "$work/$name.raw" || exit 1
    e2fsck -fn "$work/$name.raw" || exit 1
done
```

### Virtual boot scope

A QEMU virt test uses an ARM64 kernel with Binder 7, ashmem and 32-bit
compatibility. A separate test-only init fragment mounts the raw system
image read-only on /system and provides RAM logs. The product's own init,
servicemanager and Zygote are the processes under test. Neither a device
kernel nor private phone data is included in this repository.

The next hardware milestone is a timed RAM boot using the independently
built files. Full system_server startup, storage, display, input and
vendor devices remain outside this build target's validation scope.

### Reference results

| Check | Observed result |
| --- | --- |
| Product | `cyanogen_timelm-eng`, `kona`, Android 2.3.7, SDK 10, ARMv7-A NEON |
| Output | `system.img`, `userdata.img`, `ramdisk.img` |
| Ext4 | Both expanded filesystems passed all five read-only e2fsck passes |
| Virtual boot | CM7 init ran as PID 1. Servicemanager and Zygote stayed up. Zygote preloaded 1,829 classes and accepted command socket connections |

The test guest still logs two legacy setreuid errno warnings during
preloading. The RAM profile omits /acct. Resource preloading is disabled
in the CM7 framework. This test does not validate app UID changes, GPU,
or a boot on the V60.
