# CM11 device validation

The test target is a Timelm LAO revision 1.02 on slot A. The product is
`cm_timelm-eng` (Android 4.4.4, API 19, KTU84Q) using Dalvik. The results
below combine several KitKat bring-up builds. See the
[CM10.1 report](CM10.1-VALIDATION.md) for the previous platform.

## Boot and installation

- The default platform make target completed with the ARMv7 userspace,
  the external ARM64 kernel and the separate vendor image.
- Host checks covered HALs, framework packages, the boot layout, AVB footer,
  ext4 integrity and 225 files in the vendor image. The ARM guest reached
  boot completion with SELinux enforcing and HWC 1.2 virtual scanout.
- Recovery checked the source and target digests, ran a dry run, installed
  the A-slot package and checked the installed hashes. The CM11 data and
  cache directories remained separate from older systems.
- On hardware, the launcher reached the foreground, the boot animation
  stopped and Settings opened. The first image could report boot completion
  even while HWUI clients crashed. Exposing the ES 2.0 client version kept
  KitKat HWUI from using unsupported pixel buffer operations.

## Results on hardware

| Area | Observation |
| --- | --- |
| Display | Native 1080 × 2460. A 120-tick vblank sample averaged 16.634 ms with no intervals above 25 ms. The RGB565 and RGBA layer tests passed. |
| Rendering | HWUI reported acceleration. The GLES client advertises ES 2.0 on Zink and Turnip. SurfaceFlinger reported HWC 1.2, active SDE planes and direct submissions. Twelve Settings rotations retained the app, SystemUI and compositor processes. The probe saw no near-black software frames. |
| Storage | Test APK installation, emulated storage, byte comparison after reboot and MediaStore WAV indexing passed. |
| Connectivity | WifiService returned 14 scan results. Bluedroid powered up, started and cancelled discovery and powered down. |
| Audio | 44.1 and 48 kHz AudioTrack streams completed. The acoustic probe recovered both distinct tones from the handset microphone. |
| Camera | All seven launch intents resolved. Camera2 queued 61 preview frames in two seconds. HAL1 first callback took 376 ms in one run. A 1920 × 1440 JPEG decoded with the expected EXIF orientation and preview resumed. |
| Recording | A three-second rear capture produced 67 VGA AVC samples and 139 AAC samples. The measured track durations were 2.63 and 2.97 seconds. The level 3 encoder is software. The test unlinks the temporary file before recording. |
| Decode | After booting `c0121a0`, MediaCodec explicitly selected the Venus component. The 120-frame fixtures passed in 1149 ms at 720p and 2298 ms at 1080p. The Google decoder remains first for general applications. |
| Runtime | The isolated class and arithmetic probe passed with both libdvm and libart. The system-wide runtime remained Dalvik. |
| Sensors | Accelerometer, gyroscope, compass, gravity, light and proximity events were observed. Proximity did not return an initial value in every run. An isolated SSC check sometimes returned an unavailable state. The HAL only reports valid near and far readings. |
| Power | The temporary brightness override restored the original panel value. PowerManager slept and woke the screen. An app RTC_WAKEUP alarm fired within 2 ms of its deadline while awake. BatteryService reported USB power, a full battery and 30.3 °C on the final boot. |
| USB | The host recognized NCM, MTP and authenticated FunctionFS ADB. After reconnect, a host-side MTP session opened, reported one store and closed successfully. |

## USB regression

Before `c0121a0`, the handset detected the Type-C connection and left
low power, but the Mac failed enumeration about 800 ms after each of two
insertions. Switching to PTP and back to MTP restored the link. Closing
all FunctionFS files had left the gadget without a controller binding
while Android still reported `mtp,adb`.

The live fix passed three adbd restarts and one two-second stop/start.
Each time, the Mac regained authenticated ADB, a working MTP session with
one store and USB networking. A six-second fallback never triggered.

The installed `c0121a0` image started the observer from init. A second
two-second stop/start showed an empty UDC while adbd was down. The
gadget reported restoration 76 ms after the control endpoint reopened.
This interval measures the device operation only. The host subsequently
enumerated the composite device, opened MTP and obtained its USB network
lease. The observer, SurfaceFlinger and system_server kept their PIDs.
These are software disconnect tests with the cable attached.

## Suspend and wakeup

With USB disconnected and Bluetooth on, the timed probe measured 0 ms
suspended. The Bluetooth process held `/dev/ttyHS0` and the
`998000.qcom,qup_uart` wake source remained active. The vendor library
keeps the GENI clock vote until close. Releasing it safely requires a
working controller wake protocol.

With Bluetooth temporarily off, the same alarm trial measured 8,373 ms
suspended. The kernel recorded two successful suspends across the
unplugged interval and one aborted attempt (`-EBUSY`). IRQ 393
(`pm8xxx_rtc_alarm`) woke the device. Android delivered the alarm
1,428 ms after its deadline and the screen came back on. Bluetooth was
restored. These short samples do not establish standby battery life.

## Coverage limits

- The handset was not joined to a Wi-Fi network. DHCP, DNS and reconnection
  still require a permitted network.
- A microSD card, Bluetooth audio accessory and wired headphones were
  unavailable. Pairing, A2DP, the headphone jack and Quad DAC need accessories.
- A rear capture was validated in memory. No photograph was exported or
  retained in the gallery. Continuous recording, long-term A/V sync and
  endurance remain unmeasured.
- Codec throughput covers only the supplied AVC fixtures. This does not
  qualify arbitrary streams, adaptive playback or zero-copy video display.
- The engineering image uses test keys. The device runs enforcing SELinux
  with the CM11 policy, which includes permissive domains.
