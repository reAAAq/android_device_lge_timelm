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

This target stops at Zygote. The engineering image starts system_server,
storage, display and input in a separate boot harness.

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

## Engineering boots on timelm rev 1.02

The tests below use a separate arm64 4.19 kernel with 32-bit Binder,
a premerged board DTB and the installed device firmware. Earlier tests
returned to recovery automatically after 120 seconds. Current E9 builds
leave CM7 running. A physical boot may resume the launcher behind
Keyguard. Only the VM generates test touches.

| Subsystem | Tested | Outstanding |
| --- | --- | --- |
| Display and input | CM7 boot animation, software SurfaceFlinger, aligned touchscreen and three navigation keys. InputReader sees qpnp_pon and gpio-keys | Verify each physical switch with an operator |
| Power | BatteryService reports USB, temperature and charge. Brightness changes and restores. VibratorService enables and disables the DW7800 amplifier | Physical feedback, calibration and sustained load |
| Data | Installed and replaced SpareParts through PackageManager. The replacement APK digest and UID survived a reboot. The engineering pm client returned after the original CM7 command finished | Other filesystem layouts and encrypted storage |
| Wireless | CM7 WifiService enables the QCA6390, returns scan results and shuts down the supplicant | Association, IP configuration and data transfer |
| Debug | CM7 ADB shell, push and pull through an SSH-key gated USB NCM session | Native USB ADB endpoints |
| Bluetooth | H4 controller version read, hci0 registration, two Binder enable/disable cycles. Adapter reached connectable mode and the UART was released | HCI command 0x0c24 still times out. Firmware setup, pairing, transfers and audio remain unverified |
| Audio | Both WCD938x SoundWire endpoints bound. The CM7 HAL streamed silent AudioTrack data at 48 and 44.1 kHz through a 48 kHz mixer. Four Java sessions and two ARM32 ALSA sessions each received DSP configuration and close events | Audible output, full ASM calibration, headphones, microphone and gain verification |
| Sensors | Real SensorManager events for acceleration, angular velocity, magnetic field, gravity, ambient light and proximity | Accuracy, axis orientation and power characterization |
| Suspend | Screen and backlight turn off and recover under PowerManager. RTC alarm expires | USB controller rejects deep suspend on the tethered test bench |
| Graphics | ARM32 KGSL context creation and teardown | Hardware GLES and accelerated composition |
| Video | ARM32 Bionic drove Venus directly. The luma fixture passed all 98,304 samples. 120 H.264 frames each at 720p and 1080p matched all 480 software Y and UV plane checksums | Stagefright integration, presentation, seeking, B pictures and additional codecs |

Build the product with a fresh output directory when board options change.
The checker detects stale vibration, generic audio, Bluetooth JNI and netd PAN objects.
See [hardware probes](tests/README.md) for the sample and coverage.

### Power source classification

The SMB5 driver uses pc_port/online for a computer port and usb/online
for its other wired supply. CM7 discovers only the USB and Mains classes.
The device helper binds a read-only Mains label over the USB_PD type.
Both online files and usb/real_type retain their original kernel values.
There are no charge current or voltage writes.

A physical boot with pc_port online showed USB power in BatteryService.
The second branch was tested with a Linux replay using the native CM7
discovery and boolean reader, a file link in place of the mount and a
JNI field recorder. Run `python3 tests/power-supply.py /path/to/cm7`.
Before mapping, usb online alone appeared disconnected. After mapping,
CM7 classified it as AC. Confirm on a physical PD supply as a separate test.
