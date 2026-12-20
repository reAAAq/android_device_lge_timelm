# Bring-up validation

## E8.1 • independent platform build

The reference environment uses CyanogenMod `gb-release-7.2`, Java 6,
Make 3.81, Python 2.7 and ARM GCC 4.4.3. The selected product is
`cyanogen_timelm-eng`. Run the commands in [README.md](BUILD.md)
from the source root with a fresh output directory.

The host checker compares the newc ramdisk against the built init binary,
device helper and source rc files. It checks the ARM32 ELF headers, product
properties, framework files and Android sparse image headers. It does not
boot a phone or validate a hardware abstraction layer.

### Filesystem checks

Gingerbread's default make_ext4fs leaves zero padding in partial inode
bitmaps. Current e2fsck reports this as a filesystem error. The timelm
image recipe uses stock make_ext4fs with a full 32,768-inode bitmap per
128 MiB block group, including the partial ninth group of system_a.
The default build keeps the Android sparse format. Check both images on a host with simg2img and e2fsprogs.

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
| Display and input | CM7 boot animation, software SurfaceFlinger, aligned touch and navigation keys. Repeated power cycles restored brightness, canDraw and live KMS scanout. Physical power-key wake confirmed | Other physical switches |
| Power | BatteryService reports USB, temperature and charge. Brightness changes and restores. VibratorService enables and disables the DW7800 amplifier | Physical feedback, calibration and sustained load |
| Data | Package replacement and retention, isolated data and cache mounts, private FAT32 public volume. An API 10 app retained a WAV across boots, verified its MediaStore row and read it back after a vold remount | Physical microSD, full partition installation and encrypted storage |
| Wireless | Real association, DHCP, DNS and TCP connect on a user-selected WLAN. Disconnect, reconnect, and automatic startup association passed. WoWLAN avoids cfg80211 disconnect on suspend | Long idle sessions and roaming |
| Debug | CM7 ADB shell, push and pull through an SSH-key gated USB NCM session | Native USB ADB endpoints |
| Bluetooth | Adapter enable, inquiry, cancel and shutdown with zero HCI timeouts or kernel warnings. The native launcher holds the GENI clock until CM7 hciattach closes the UART. The A2DP service responds | Bluetooth-on suspend, paired transfer and A2DP playback. H4 currently uses 115200 baud |
| Audio | 48 kHz full-duplex acoustic loopback. AudioRecord detected both tones. A single output open recovered four underruns. Separate 48 and 44.1 kHz silence streams completed without further underruns | Concurrent capture quality, ASM calibration, wired headphones, Quad DAC and gain verification |
| Sensors | All six API 10 callbacks. Removed above-range gyro startup samples and checked stationary gravity and angular rate. The sensor daemon waits for the SDSP FastRPC endpoint | Multi-pose calibration, magnetometer accuracy and proximity transitions |
| Suspend | USB unplugged and Bluetooth off. With non-wakeup continuous sensor delivery, one RTC test measured 10558 ms asleep. The kernel identified pm8xxx_rtc_alarm. Callback arrived 1725 ms late | Wake latency, repeated long sleeps and temperature under load |
| Graphics | [Per-application GLES and two-plane scanout](#application-gles-and-two-plane-scanout) | Broader app coverage and sustained power |
| Video | ARM32 Bionic drove Venus directly. The luma fixture passed all 98,304 samples. 120 H.264 frames each at 720p and 1080p matched all 480 software Y and UV plane checksums | Stagefright integration, presentation, seeking, B pictures and additional codecs |

Build the product with a fresh output directory when board options change.
The checker detects stale vibration, generic audio, Bluetooth JNI and netd PAN objects.
See [hardware probes](../tests/README.md) for the sample and coverage.

### Power source classification

The SMB5 driver uses pc_port/online for a computer port and usb/online
for its other wired supply. CM7 discovers only the USB and Mains classes.
The device helper binds a read-only Mains label over the USB_PD type.
Both online files and usb/real_type retain their original kernel values.
There are no charge current or voltage writes.

A physical boot with pc_port online showed USB power in BatteryService.
The second branch was tested with a Linux replay using the native CM7
discovery and boolean reader, a file link in place of the mount and a
JNI field recorder. Run `python3 tests/power/power-supply.py /path/to/cm7`.
Before mapping, usb online alone appeared disconnected. After mapping,
CM7 classified it as AC. Confirm on a physical PD supply as a separate test.

## Application GLES and two-plane scanout

The engineering image built from `d73700f` passed the default full make,
product checks, split VM boot, package signature and rollback checks.
Recovery verified the source and target on the handset. The phone booted
Android 2.3.7 with the original CM7 SurfaceFlinger and a separate
application renderer. The [build guide](../gpu/INTEGRATION.md) covers staging.

The active primary scaled 720 × 1544 to 1080 × 2316. A separate plane
covered the remaining 1080 × 144 pixels at y = 2316. The driver used BG16
for the Android RGB565 scene. All seven swatches matched both the RAM
front and the DPU input. The handset owner confirmed the visible colors
on the palette and desktop. This was a visual check, without colorimetry.

The standalone KGSL import test passed nine sizes in both 16-bit and
32-bit formats with eight patterns per combination. Vista, Gears and
GLTron each used a worker with the application's UID, Turnip, KGSL and
three imported buffers. SurfaceFlinger kept the stock software EGL driver.
The app tests used the installed system driver without a temporary mount.

| Foreground scene | Observed intervals | Primary updates/s | P99 gap (ms) | Longest gap (ms) |
| --- | ---: | ---: | ---: | ---: |
| Vista ES2 portrait | 299 | 60.13 | 17.81 | 17.91 |
| Vista ES2 landscape | 299 | 60.13 | 17.81 | 17.84 |
| Gears ES2 landscape | 300 | 60.17 | 17.86 | 17.96 |
| GLTron landscape | 300 | 60.12 | 26.62 | 27.78 |

The probe polled CRTC framebuffer IDs for five seconds per scene, after
a two-second settling period. It discarded the first transition. These
short observations can miss flips and do not measure unique app frames.
On `d15b881` periodic full-frame validation coincided with nine gaps of
at least 45 ms per scene. The first blocking two-plane build `87105ed`
averaged 30.08 and 30.07 updates/s in Gears and GLTron respectively.
The final asynchronous path had no gaps of 45 ms or longer in these runs.

Across three Vista orientation changes the rotation probe sampled 684
points 750 times per change, observed 529 flips and detected no green
flash. No new import rejection or GPU fault appeared during these tests.
Long sessions, untested EGL extensions and energy consumption remain open.
