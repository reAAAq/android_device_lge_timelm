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

## KitKat frame pacing

The installed images were `c0121a0` and `dfd7ad2`. Both used the same V60,
1080 × 2460 display, USB supply, full battery and brightness setting 102.
The [UI probe](../tests/README.md#matched-kitkat-ui-measurements) sampled
two eight-second windows per scrolling scene. Each excludes the initial
wait for motion. A run that landed in Settings.SubSettings was discarded
and the entire comparison pass on the new build was repeated.

| Measurement | Baseline | Updated |
| --- | ---: | ---: |
| Launcher updates per second during motion | 43.42 | 59.39 |
| Launcher p95 interval | 33.93 ms | 17.80 ms |
| Launcher intervals above 25 ms | 251 / 645 | 9 / 869 |
| HWC layer copies during launcher drags | 312 | 0 |
| Settings updates per second during motion | 59.99 | 59.94 |
| Settings intervals above 25 ms | 0 / 956 | 1 / 955 |
| Warm Settings open, median interval | 33.23 ms | 16.61 ms |
| Warm return home, median interval | 33.26 ms | 16.62 ms |
| Mean USB input during launcher drags | 2.333 W | 2.185 W |
| Mean USB input during Settings scrolls | 1.859 W | 1.991 W |
| Mean USB input across three open and return cycles | 1.729 W | 1.797 W |

The animation samples cover the first 350 ms of observed changes in each
of two warm repetitions. Three of 77 intervals still exceeded 25 ms on
the new build. The longest was 49.93 ms. In the separate metered run all
209 submissions used full hardware composition, including 90 five-plane
submissions. The baseline had 66 mixed submissions. Short USB samples
include system activity and cannot establish battery endurance.
A further eight-second pass per scene measured 2.384 W on the launcher
and 1.898 W in Settings. The variation is too large to establish a
repeatable power saving.

The launcher used 475 direct panorama moves during the measured drags.
ImageWallpaper still fell back to Canvas at initialization. In separate
128-frame HWUI samples the mean launcher swap time fell from 20.15 ms to
1.57 ms. The bridge can now wait elsewhere before submitting commands.
Use the observed plane changes to judge animation cadence.

The updated image passed 12 Settings rotations with stable processes and
no near-black frames in 146 software samples. The 120-tick vblank mean
was 16.632 ms. Rotation still exercised mixed composition. No HWC failures,
SDE commit errors or rejected five-plane plans appeared during testing.
One screen-off and wake cycle returned to Keyguard with the original
SurfaceFlinger, system server and launcher processes.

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
