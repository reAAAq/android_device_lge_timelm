# Hardware probes on Android 4.0.4

Run `device/lge/timelm/tests/build-api15 out` from the platform source root
in the Java 6 build environment. Transfer `out/board9.jar` to the connected
engineering image. These probes use the private API 15 framework.

```sh
adb push out/board9.jar /data/local/tmp/board9.jar
adb shell 'CLASSPATH=/data/local/tmp/board9.jar app_process /system/bin TimelmSensors'
adb shell 'CLASSPATH=/data/local/tmp/board9.jar app_process /system/bin TimelmAudio'
```

`TimelmAudio` streams silence at two sample rates. `TimelmLoopback acoustic`
plays two short, quiet tones and samples the microphone for two seconds.
Run it with consent. It retains only signal statistics. `TimelmNetwork`
needs an already joined network and tests DNS and a TCP connection to
example.com. Passing `cycle` also disconnects and reconnects Wi-Fi.

The same JAR also provides `TimelmWifi` for a scan through WifiService,
`TimelmBluetooth status` for a read-only adapter check, and
`TimelmBluetooth inquiry` for an off → on → inquiry → cancel → off cycle.
When the adapter is already on, `TimelmDiscovery` performs only the
inquiry. It checks A2DP connection states before starting and prints
no Bluetooth device identifiers. Allow the H4 service to finish shutdown
before checking rfkill and the disappearance of hci0.

## Display cadence

Build the read-only AArch64 probe with a Linux cross compiler from the
device tree. It reads the active CRTC every 1.7 ms plus scheduling and
ioctl time. Capture on tmpfs to avoid streaming delays.

```sh
aarch64-linux-gnu-gcc -O2 -static -Idisplay/drm tests/display-cadence.c -o /tmp/cadence
adb push /tmp/cadence /run/cadence
adb shell 'chmod 700 /run/cadence && /run/cadence 10 >/run/cadence.tsv'
adb pull /run/cadence.tsv
```

Each `F` row gives elapsed microseconds, interval, framebuffer ID, longest
poll gap since the previous transition and ioctl time. Discard the initial
state and the delay before the first actual flip. Compare the same continuous
motion on both builds. An idle scene can legitimately stop flipping. This
measures observed display updates, with polling uncertainty, independent
of the app's render counter.

## Hardware composition and rotation

Build these read-only diagnostics from the device directory. They require
the engineering shell and the current boot's DRM devices.

```sh
for name in planes rotation; do
    aarch64-linux-gnu-gcc -O2 -static -Idisplay/drm tests/display-$name.c -o /tmp/$name
    adb push /tmp/$name /run/$name
done
adb shell 'chmod 700 /run/planes /run/rotation'
adb shell 'dumpsys SurfaceFlinger | grep -E "OVERLAY|timelm HWC|timelm SDE"'
adb shell '/run/planes && grep HW_FB /data/e84/kms.log | tail -2'
```

On the launcher, match the visible layers against the destinations,
z positions and blend modes of the active planes. The HWC counter
`held` counts presentations skipped while a rotation mask was visible.
`rejected` counts unsupported layer stacks. Inspect `errors` separately.

Open Settings with the normal light text visible. Run
`adb shell '/run/rotation FIRST SECOND 10'`, replacing FIRST and SECOND
with the two numeric HW_FB framebuffer IDs above. Turn the phone from
portrait to each landscape orientation and back during the ten seconds.
Check the orientation in SurfaceFlinger and confirm the final planes.

Each row records monotonic time in ms, the primary framebuffer ID and
the number of dark sample points. A value of -1 marks a plane outside
the two full-screen software buffers. A near-black state requires at
least 624 of 630 samples to have all channels below 8. Run this only
on a known nonblank scene. Each observed ID change is sampled once.
The probe cannot see the final color of blended hardware planes.
Verify the transitions on the physical panel too. The older single-plane
scanout helper assumes a 1080 × 2460 primary and cannot inspect a stack.

## Historical CM7 procedures

The remaining notes describe the older engineering image. See
[validation](../VALIDATION.md) for the actual coverage of this branch.

## GPU and decoder

Build kgsl.c, venus.c and vidc.c separately with the ARM32 CM7 static
Bionic toolchain. The latter also builds on AArch64 Linux with modern
V4L2 headers. The phone requires its matching firmware, read/write
access to /dev/kgsl-3d0, /dev/video32 and /dev/ion, and an engineering
shell. Keep the character devices private to the test. The ION heap
and plane metadata are specific to the downstream Qualcomm kernel.

Generate a single Annex B IDR frame on the host.

```sh
ffmpeg -f lavfi \
  -i 'color=black:s=384x256,drawbox=x=192:y=0:w=192:h=256:color=white:t=fill' \
  -frames:v 1 -pix_fmt yuv420p -c:v libx264 -profile:v baseline \
  -preset ultrafast -x264-params keyint=1 -f h264 bars.264
```

Copy the clip and the three executables into a temporary directory.
Run the following on the phone.

```sh
./cm7-kgsl
./cm7-venus
timeout 10 ./cm7-vidc bars.264
```

The KGSL test creates and destroys a context. The format test lists the
Venus queues. The decode test submits the IDR several times and checks
the first NV12 frame using the returned stride. All 98,304 luma samples
must be within three levels of 16 on the left and 235 on the right. It
does not test chroma, seeking, sustained playback or Stagefright.

## Continuous AVC decode

On the host, use FFmpeg with libx264 and a software H.264 decoder.

```sh
python3 tests/venus-clip.py clip.bin
python3 tests/venus-clip.py --full-hd hd.bin
```

Cross-compile vidc-stream.c with the same static ARM32 Bionic toolchain,
adding the CM7 zlib headers and libz.a. Transfer the clips and binary into
a temporary directory on the phone. Run each probe separately.

```sh
timeout 24 ./cm7-vidc-stream clip.bin
timeout 24 ./cm7-vidc-stream hd.bin
```

The input begins with a V60Y header and three little-endian 32-bit words
for width, height and frame count. Each access unit has three 32-bit
words describing the encoded length and the software decoder's CRC32
values for the visible Y and interleaved UV planes. The H.264 payload
follows immediately. The decoder recycles both queues. A repeated IDR
starts the drain after 120 frames. No B pictures are present.

Use the macroblock-aligned coded dimensions in VIDIOC_S_FMT. On this
kernel, passing 1080 for a 1088-line picture stalled the first buffer.
Take stride and scanline counts from the negotiated format. Check only
visible rows and columns. The probe compares 240 plane checksums per
clip and excludes display, scaling, presentation timing and audio.

## Primary audio output

The board must be running the engineering boot with its matching audio
modules. The AFE stage reads two files from the read-only vendor volume.
Before using another firmware revision, run the independent table reader
on a local copy of the device's acdbdata directory. The script compares
its results against the exact bytes produced by the staging shell.

```sh
python3 tools/check-afe.py /path/to/acdbdata
```

The loader requires the tested hashes and uses a 48 kHz stereo PCM output
on MultiMedia1 with the primary MI2S route. It registers the stock core
topologies for this single-client environment. The CM7 kernel uses
AFE_PORT_CMD_SET_PARAM_V2 with a 12-byte header per parameter. Changing
the instance ID control requires a corresponding wire format change.
Reapply the RX block and topology on each new stream. The Q6 driver
marks them stale after use. Keep the control and calibration descriptors
until the output closes.

Build TimelmAudio with the other Java probes. Use a fresh JAR path after
replacing the classes. The program writes two seconds of digital silence
at 48 kHz and 44.1 kHz and waits for all 96,000 and 88,200 frames.

```sh
CLASSPATH=/data/local/tmp/testing.jar app_process /system/bin TimelmAudio
sleep 4
dumpsys media.audio_flinger
cat /proc/asound/card0/pcm0p/sub0/status
dmesg | grep -E 'TFADSP|tfa_dev_start failed|No cal sent'
```

For both sessions, confirm increasing hardware pointers during playback,
one DSP configuration and close event per open, zero HAL errors and
eventual standby. Check the log for calibration failures even if the
Java test passes. For a separate direct test, link tests/pcm.c with
audio/primary.c and audio/afe.c against CM7 Bionic and the headers in
external/alsa-lib/include. Run cm7-pcm only after AudioFlinger is idle.
It checks two one-second silent sessions and restores the mixer control.
Neither test verifies audible output, gain, distortion or capture.

## Package manager client

The engineering ramdisk installs commands/pm as /system/bin/pm and retains
the CM7 pm.jar. A small entry point calls the original Pm.main, then exits
the client after it returns. Without this step, pm path printed its result
and waited in a futex until terminated. The stock command still reports
some package errors in text. Check the install result and resulting APK
in addition to the client exit status.

Use a test application installed under /data/app. Record its digest and
UID from /data/system/packages.list. Reinstall the same APK with pm install
-r, query the resulting path, then repeat the checks after a reboot. A
different numeric suffix on the APK is normal after replacement.

## Gingerbread I/O and sleep

Run these commands through the USB engineering shell with the CM7
property workspace, BOOTCLASSPATH and CLASSPATH set. Use a private build
of the Java probes. The tests are separate from the shipping services.

- Run `TimelmNetwork cycle` on an already selected WLAN. It disconnects
  and reconnects through WifiService, resolves example.com and opens a
  TCP socket. It does not print network names or transmit credentials.
- Run `TimelmDiscovery` on an enabled, idle Bluetooth adapter. It checks
  the A2DP service, starts an inquiry and cancels it. Confirm that HCI RX
  increases and no new command timeout appears. A paired sink is still
  required to check audio.
- Run `TimelmSensors` on a stationary device, away from magnets. Compare
  the angular velocity, acceleration and gravity magnitudes with the
  reference values. Repeat with different orientations before considering
  a change to the factory calibration.
- Only with the operator's consent, run `TimelmLoopback acoustic` at a
  comfortable media setting. AudioTrack plays two brief low-amplitude
  tones, first left, then right. AudioRecord measures both frequencies in
  memory. Inspect the HAL counters after standby. This checks the signal
  path without distinguishing individual drivers in the enclosure.

In the build container run `bash device/lge/timelm/tests/app/build` from
the CM7 source root. Install out/timelm-check.apk on the test device.
The service has no launcher entry. Start it with the explicit component
`org.cyanogenmod.timelm.check/.Probe` and an action of `media` or `alarm`.
Read the app-private files/report through the engineering shell. Repeat
`media` after a reboot, then use `cleanup` to remove the verified silent
WAV. Uninstall the test app when finished.

After one app test, launch `tests/timelm-suspend` on the phone in a
detached session. Redirect output to a private file in /run. Let the
initial trial wake lock expire and switch off Bluetooth before testing
deep sleep. Disconnect the cable for at least 35 seconds. The script
measures USB state, temperature, power and kernel counters before and
after a framework sleep request. Compare the difference between elapsed
and uptime clocks with the alarm deadline and kernel wake source. A
successful suspend count alone cannot establish residency or RTC wake.
