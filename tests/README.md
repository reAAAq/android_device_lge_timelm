# Hardware probes on Android 4.4.4

Run `device/lge/timelm/tests/build-api19 out` from the platform source root
in the Java 6 build environment. Transfer `out/timelm-api19.jar` to the connected
engineering image. These probes use the private API 19 framework.

```sh
adb push out/timelm-api19.jar /data/local/tmp/timelm-api19.jar
adb shell 'CLASSPATH=/data/local/tmp/timelm-api19.jar app_process /system/bin TimelmSensors'
adb shell 'CLASSPATH=/data/local/tmp/timelm-api19.jar app_process /system/bin TimelmAudio'
```

`TimelmAudio` streams silence at two sample rates. The `Loopback` instrumentation probe
plays two short, quiet tones and samples the microphone for two seconds.
Run it with consent. It retains only signal statistics. `TimelmNetwork`
needs an already joined network and tests DNS and a TCP connection to
example.com. Passing `cycle` also disconnects and reconnects Wi-Fi.

### AppOps and package identity

KitKat checks the process package name when it opens the camera, microphone
and network services. The API 19 build also emits an instrumentation APK.
Install it only on a test device. Run one probe at a time.

```sh
adb install -r out/timelm-probes.apk
adb shell am instrument -w -e probe Wifi org.cyanogenmod.timelm.probes/.Runner
adb shell am instrument -w -e probe Bluetooth org.cyanogenmod.timelm.probes/.Runner
```

The Wi-Fi probe reports a scan count. Bluetooth checks adapter power, starts
and cancels discovery, and restores the original state without pairing.
The `Loopback` probe needs permission to play short tones and use the microphone.
Remove the APK after finishing with `adb uninstall org.cyanogenmod.timelm.probes`.

## Rear camera

With consent, use `Camera` for a still in memory, `Reopen` for first-frame
timings, or `RecordWithMic` for a three-second recording. The recorder unlinks
its temporary MP4 before capture and closes the descriptor after checking both
tracks. For example, to run the still test on a target in a controlled scene,

```sh
adb shell am instrument -w -e probe Camera org.cyanogenmod.timelm.probes/.Runner
```

`TimelmCamera` opens rear camera 0 and checks 31 NV21 callbacks, a decoded
1920 × 1440 JPEG with EXIF orientation and 31 more callbacks after restart.
It keeps image data in RAM. Use a suitable test target and close other
camera clients first. For the built-in camera, check the separate window
submission counter in `dumpsys media.camera` while the viewfinder is open.
See the [camera guide](../docs/CAMERA.md) for the standalone test build.

## Display cadence

Build the read-only AArch64 probe with a Linux cross compiler from the
device tree. It reads the active CRTC every 1.7 ms plus scheduling and
ioctl time. Capture on tmpfs to avoid streaming delays.

```sh
aarch64-linux-gnu-gcc -O2 -static -Ihardware/display/drm tests/display/display-cadence.c -o /tmp/cadence
adb push /tmp/cadence /run/cadence
adb shell 'chmod 700 /run/cadence && /run/cadence 10 >/run/cadence.tsv'
adb pull /run/cadence.tsv
```

Each `F` row gives elapsed microseconds, interval, framebuffer ID, longest
poll gap since the previous transition and ioctl time. Discard the initial
zero interval. Keep start-up delays when comparing whole gestures. Compare the same continuous
motion on both builds. An idle scene can legitimately stop flipping. This
measures observed display updates, with polling uncertainty, independent
of the app's render counter.

### Timelm workspace

From the platform root run `device/lge/timelm/tests/build-native`.
Copy `display-planes` and `display-cadence` from `out/timelm-tests` together
with `tests/display/launcher-bench` and `tests/display/usb-samples` from this
tree to the same directory on the device. Make the binaries executable.
Focus the portrait Trebuchet workspace. From that directory run
`sh launcher-bench run1`. Wait for the foreground and plane checks to
pass. Pull run1.cad and run1.pwr to the host alongside one another.
Use `sh launcher-bench run2 drag` with the API 19 jar in that same directory
to send a paced 256 ms drag that lifts at its destination. Inspect the
printed input timing and keep the two workloads separate. For Settings
use four pairs of vertical TimelmSwipe calls with endpoints
`530 1760 530 480` and `530 490 530 1760`, sampling the primary for
eight seconds.

Run `python3 tests/display/report.py run1.cad` in the device tree. The
report includes the first nonzero interval and any pauses between swipes.
The p95 index is floor(0.95 × N) in the sorted zero-based array. The
USB estimate averages paired input voltage and current samples. Keep
charge state, brightness and power source consistent. Battery discharge
requires separate testing.

### Matched KitKat UI measurements

Use `tests/build-native` and `tests/build-api19` as above. Place the API 19
jar, the executable probes `display-planes`, `display-cadence` and
`display-stack`, and the four scripts `ui-bench`, `stack-transitions`,
`transitions` and `usb-samples` together in a fresh directory on the phone.
Start at the unlocked portrait workspace with HWUI profiling disabled and
`debug.hwui.profile` unset. Keep brightness, charge and USB source fixed.
Run `sh ui-bench >run.log` there and leave the phone idle until the script
exits. Keep the log with the captures. The script checks the exact window
at both boundaries so a Settings subpage will invalidate a run.
Check for a successful exit and verify that profiling is off again.
Pull the complete directory for each build.

Run `python3 tests/display/ui-report.py before after` on the host. The
two alternating eight-second samples per scene include pauses between
gestures. The first change in each sample includes shell startup and is
excluded. Active Hz is the inverse mean interval between observed buffer
changes. USB readings come from the same windows. The HWUI timings come
from separate profiled passes and may shift when fence waits move.

For opening Settings and returning home, the observer tracks buffer and
geometry changes across the display planes, including an idle fifth pipe
when available. The report compares the first 350 ms after the first
change in rounds two and three. This measures warm animation cadence.
Use a separate trace for input latency or cold application startup.
The `cycles` entry reports USB input and composition counters from three
separate open and return cycles including the pauses between gestures.
It also works when all layers stay on hardware planes.

## Opening Settings and returning home

Build the native probes. Put `display-cadence`, `usb-samples` and
`transitions` in one directory on the phone and make display-cadence
executable. Use the unlocked launcher in portrait. Keep display brightness,
charging state, animation scales and cable fixed for each comparison.

```sh
adb shell 'cd /data/local/tmp/jtest && sh transitions 3' | tr -d '\r' > transitions.log
python3 tests/display/transition-report.py transitions.log
```

Each pair opens Settings with am and returns using KEYCODE_HOME.
The script samples CRTC framebuffer changes for two seconds per action.
It checks focus, stable SurfaceFlinger PID and completion of each capture.
The report measures intervals between consecutive client framebuffer
IDs. A DPU frame before the first client update and the final switch
back to DPU are listed separately. The shell launch delay precedes
the first observed change. Counters capture DPU activity with static
primary planes too. This measures observed scanout state changes,
not touch latency, animation content or physical panel illumination.

For a control, set `debug.timelm.compose` to `stage` with setprop, then
restore `auto` and repeat. Compare mean input power at full charge with
the same USB supply. Repeated windows include idle periods. A sustained
battery discharge test requires a different setup.

With the palette APK in front, `./display-palette 16` and
`./display-palette 32` check the normal primary. For forced client
composition set `debug.timelm.compose` to `client`, relaunch the palette,
and run `./display-palette 16 client` or `./display-palette 32 client`.
The argument selects the source precision. Both client targets are 32-bit.
Restore `auto` after testing.

## Hardware composition and rotation

Build these read-only diagnostics from the device directory. They require
the engineering shell and the current boot's DRM devices.

```sh
for name in planes rotation; do
    aarch64-linux-gnu-gcc -O2 -static -Ihardware/display/drm tests/display/display-$name.c -o /tmp/$name
    adb push /tmp/$name /run/$name
done
adb shell 'chmod 700 /run/planes /run/rotation'
adb shell 'dumpsys SurfaceFlinger | grep -E "OVERLAY|timelm HWC|timelm SDE"'
adb shell '/run/planes && grep HW_FB /data/e84/kms.log | tail -3'
```

On the launcher, match the visible layers against the destinations,
z positions and blend modes of the active planes. The HWC counter
`held` counts presentations skipped while a rotation mask was visible.
`rejected` counts unsupported layer stacks. Inspect `errors` separately.

For an automated HWUI regression run, put `tests/display/rotation-check`,
`out/timelm-tests/display-rotation` and `out/timelm-api19.jar` in the same
directory on the phone. Make display-rotation executable. Open Settings
in portrait with the device flat and run `sh rotation-check` there. It
uses the three framebuffer IDs from the current boot, makes twelve changes
and checks that the original rotation settings and process IDs survive.
It writes rotation.log and rotation-ack.log. Check the compositor log for
buffer lock errors after the run.

For a manual test, open Settings with the normal light text visible. Run
`adb shell '/run/rotation FIRST SECOND THIRD 10'`, replacing FIRST, SECOND and THIRD
with the three numeric HW_FB framebuffer IDs above. Turn the phone from
portrait to each landscape orientation and back during the ten seconds.
Check the orientation in SurfaceFlinger and confirm the final planes.

Each row records monotonic time in ms, the primary framebuffer ID and
the number of dark sample points. A value of -1 marks a plane outside
the three full-screen software buffers. A near-black state requires at
least 624 of 630 samples to have all channels below 8. Run this only
on a known nonblank scene. Each observed ID change is sampled once.
The probe cannot see the final color of blended hardware planes.
Verify the transitions on the physical panel too. The older single-plane
scanout helper assumes a 1080 × 2460 primary and cannot inspect a stack.

## Hardware color checks

Set CM10 to the platform tree, CM10_OUT to its complete build output and
CM10_ROOTFS to the Java 6 build root. Set OUT to an absolute staging
directory outside the source files. On the Linux host with bubblewrap,
run these commands from the device directory. The APK uses the platform
test key and stays outside the product.

```sh
./tests/display/palette/build
aarch64-linux-gnu-gcc -Wall -Werror -O2 -static -Ihardware/display/drm \
    tests/display/display-palette.c -o "$OUT/palette/compare"
```

Transfer the palette directory to the adb host. From that directory, use
the engineering shell with the screen unlocked and no previous copy of
the test package installed.

```sh
adb push compare /run/compare
adb push TimelmPalette.apk /data/local/tmp/TimelmPalette.apk
adb shell 'chmod 700 /run/compare && chmod 644 /data/local/tmp/TimelmPalette.apk && pm install /data/local/tmp/TimelmPalette.apk'
adb shell 'am start -S -W -n org.cyanogenmod.timelm.palette/.Palette --ei bits 16'
adb shell 'dumpsys window | grep mCurrentFocus | grep -q timelm.palette && /run/compare 16'
```

Wait for the animation to finish before reading the primary. The test
requires a 1080 × 2316 DPU plane and a separate navigation strip. Repeat
the last two commands with 32 for RGBX8888. Append `--ez hwui true`
to the 32-bit launch for a separate accelerated run. Each run compares seven exact
swatches and 16 shades of gray. RGB565 allows one five-bit quantization
step on gray. The probe reads the input to the DPU. Check the visible
colors against the labels and compare the launcher and status bar too.

```sh
adb shell 'input keyevent 3'
adb shell 'pm uninstall org.cyanogenmod.timelm.palette'
adb shell 'rm -f /run/compare /data/local/tmp/TimelmPalette.apk'
```

## Historical CM7 procedures

The remaining notes describe the older engineering image. See
[validation](../docs/VALIDATION.md) for the actual coverage of this branch.

## GPU and decoder

Build gpu/kgsl.c, media/venus.c and media/vidc.c separately with the ARM32 CM7 static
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
python3 tests/media/venus-clip.py clip.bin
python3 tests/media/venus-clip.py --full-hd hd.bin
```

Cross-compile media/vidc-stream.c with the same static ARM32 Bionic toolchain,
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
Java test passes. For a separate direct test, link tests/audio/pcm.c with
hardware/audio/primary.c and hardware/audio/afe.c against CM7 Bionic and the headers in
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
- Only with the operator's consent, run the `Loopback` instrumentation probe at a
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

After one app test, launch `tests/power/timelm-suspend` on the phone in a
detached session. Redirect output to a private file in /run. Let the
initial trial wake lock expire and switch off Bluetooth before testing
deep sleep. Disconnect the cable for at least 35 seconds. The script
measures USB state, temperature, power and kernel counters before and
after a framework sleep request. Compare the difference between elapsed
and uptime clocks with the alarm deadline and kernel wake source. A
successful suspend count alone cannot establish residency or RTC wake.

For a Bluetooth control trial, verify that the idle adapter was previously
on. Run the `SuspendBtOff` instrumentation probe. It declines active links
or discovery and leaves the saved preference intact. After the test run
`RestoreBtOn` and confirm that the adapter returned to its initial state.

## Built-in camera lifecycle

Run `TimelmCameraEntries` with the API 19 test jar to verify the exported
launcher, still, capture and secure intents. The check accepts user-installed
camera apps and rejects duplicate camera targets from Gallery2.

Run `tests/camera-preview` with `/bin/sh` on an awake phone. Use `lock`
on the lock screen, `launcher` to exercise the app icon, or `normal` to
resolve the still camera intent on the unlocked phone. All three open
the real viewfinder briefly. Neither presses the shutter. The script
checks successful window submissions and camera release on Back.
After testing both entries check the system log for delayed pause errors
and try one screen-off and wake cycle.

### MIUI 7 startup

Run `tests/miui-smoke` with the Android shell after boot and telephony
service registration. A normal engineering shell with access to dumpsys
and the theme service's process attributes is required. The check is
read-only. It checks Binder services and the presence of the system apps.
It does not open the camera, read contacts or place a call.

```sh
adb -s "$serial" push tests/miui-smoke /data/local/tmp/timelm-miui-smoke
adb -s "$serial" shell sh /data/local/tmp/timelm-miui-smoke
adb -s "$serial" shell rm /data/local/tmp/timelm-miui-smoke
```

### KitKat texture transport

Run `tests/gles-upload` and `tests/gles-readback` on the build host with
`CM11` set to the platform checkout. Both compile the bridge entry points
against the platform GLES headers and simulate the transport. An upload
must also leave room for its command header. The 8 MiB readback area
allows a full 8 MiB reply.

Rebuild the client with `gpu/bridge/build`, stage it with `gpu/stage-apps`
and rerun the product build. On a V60 with the default MIUI theme, sleep
and wake the phone. Check the colored background behind the clock on
Keyguard and the launcher after swiping up. A black background with a
working clock can indicate an oversized texture upload. An entirely black
screen capture can indicate a separate readback failure. Compare with
the physical panel before diagnosing scanout.

### MIUI 7 FindDevice

Run `tests/miui-finddevice` from the engineering shell once the Android
framework is up. It watches the Binder provider and client until at least
180 seconds after boot and checks the current boot's system log for a
broadcast timeout. This local check does not use a Xiaomi account or
request the device location.

### MIUI 7 theme picker

Run `tests/gles-uids` on the host. After staging both the app client and
the GPU worker, rebuild the product. On the V60, open the theme picker
during setup or launch Themes. Run `tests/miui-themes` from the engineering
shell while the page is visible. It checks the foreground window, the
original theme UID and the mapped GLES library without selecting a theme.
Check the current boot log for an EGL initialization exception as well.

### MIUI 7 launcher icons

After setup, keep Settings and Themes visible on the home page. Run
`sh miui-launcher settings` and `sh miui-launcher themes` from the
engineering shell with the script on the device. Each run reads the
clickable icon's bounds using UI Automator, opens the app three times
and returns home after each launch. The test checks foreground packages
and the launcher PID. Run `miui-smoke` again after the last cycle to
catch crashes recorded earlier in this boot.

### MIUI 7 desktop and window transitions

Run `tests/build-native` and `tests/build-api19` in the KitKat build
environment. Put `display-cadence`, `display-planes`, `display-stack`,
`timelm-api19.jar`, `miui-cadence` and `miui-launcher` in one temporary
directory on the phone. Use the default static wallpaper in portrait.
Keep the floating assistant visible and Settings on the current home page.

```sh
sh miui-cadence
sh miui-launcher settings --trace
```

The first test tracks the workspace plane, the producer timestamps in
column three of SurfaceFlinger's latency dump, and HWC counter deltas.
It requires a 60 Hz refresh period and fewer than 10% long intervals
on both streams. Each 256 ms swipe has a pause after it. The HWC 1.2
implementation supplies layer release fences. Without a display retire
fence, KitKat estimates column two from refresh boundaries. It can repeat
a timestamp and skip the next one even when the producer cadence is stable.

The second test measures three real icon launches and Home presses. In
each window, `F` records a stable change across the monitored DRM planes.
`Z` records the time in microseconds since observation began, physical
plane ID, destination width and height for a changed, scaled plane.
Count differences between successive `Z` entries on the same plane
within one zoom. Time between an icon highlight and the first scale
step is a separate metric. Discard interrupted runs, including any
Xiaomi account warning that takes focus. Compare counter deltas across
the run, since the first sample includes boot and unlock activity.
