# Rear camera on API 17

The Android camera service loads `camera.timelm.so` from `/system/lib/hw`.
This HAL1 module exposes the rear sensor as ID 0, with a 90 degree mount.
It queues RGBA buffers to the framework preview window and supplies NV21
to applications that request preview callbacks. A still request obtains a
1920 × 1440 frame from the same stream. The module encodes JPEG with
libjpeg, embeds the requested EXIF orientation and resumes when the caller
restarts preview. JPEG quality and rotation are configurable.

## Camera app and desktop entry

The normal platform build installs `/system/app/Camera.apk`. Its app ID
is `com.android.camera`. The `.Camera` launcher alias opens
`.CameraActivity`. The app also handles standard and secure still-photo
and capture intents. It uses the CM10.1 Camera and Gallery2 sources with
the device's preview and teardown changes. The build keeps Gallery2's
resource namespace for XML references and renames the final APK package.

On early builds, Gallery2 could remember that no camera was available
and disable the old launcher alias. The standalone app is independent
of that saved state. CM10.1 and ColorOS build Gallery2 with a generated
gallery-only manifest. MIUI V5 keeps MiuiGallery. Neither the installer
nor init changes package settings in user data.

After building, use `tools/check-camera.py` with the extracted system
directory as its argument. On the phone, run `TimelmCameraEntries`
from the jar produced by `tests/build-api17` to check package resolution
for user 0. See [the preview checks](../tests/README.md) for the three UI
paths. The API test below decodes the captured JPEG in memory.

## Device requirements

The [vendor image](VENDOR.md) bundles the selected Kona libraries and
the matching arm64 runtime in the read-only `vendor_a` filesystem.
The camera service uses this runtime without mounting the inactive slot.
Install the corresponding system and vendor images together.

The camera worker uses a private mount namespace. Camera nodes exist with
camera-only permissions inside it. Other namespaces retain their original
device permissions. The service drops to the camera UID and accepts
only the media UID on an init-owned socket. The service never exports
a TCP listener or a file-based image interface.

## Module and session lifetimes

The V60 [LineageOS product](https://github.com/LineageOS/android_device_lge_timelm/blob/8edf676c4bd4d4a32ee692b315cf091428dcbef8/device.mk#L120-L122)
starts the [LG camera provider](https://github.com/LineageOS/android_hardware_lge/blob/9871ae2879ba56e73d22da3264aa5d6372542a70/aidl/camera/provider/android.hardware.camera.provider-service.lge.rc)
with the HAL class. Its [initialization](https://github.com/LineageOS/android_hardware_lge/blob/9871ae2879ba56e73d22da3264aa5d6372542a70/aidl/camera/provider/CameraProvider.cpp#L212-L278)
retains the module and enumerates camera IDs. An application opens a
device for a [session](https://github.com/LineageOS/android_hardware_lge/blob/9871ae2879ba56e73d22da3264aa5d6372542a70/aidl/camera/device/CameraDeviceSession.cpp#L1349-L1387).

CM10.1 follows that lifecycle with its existing HAL1 socket transport.
The supervisor starts one arm64 child after dropping privileges. The child
loads CamX, enumerates S5KGW1 and waits for a request. Enumeration briefly
powers the sensor for identification and then powers it down. It does not
configure a preview or submit captures. The init socket queues early opens
until enumeration completes. No change to CameraService or the kernel is
required.

Each session begins with a valid frame command from the media UID. The
worker opens the device, uses the QTI allocator, waits on release fences
and reads the supplied Y, Cb and Cr plane layouts. The private namespace
exposes only the S5KGW1 module for selection. The worker returns the latest
640 × 480 preview or a full stream frame. On disconnect it flushes camera3,
frees the buffers, closes the device, releases request metadata and clears
the outgoing image. CamX remains initialized for the next client.

The watchdog applies during enumeration and active use. Idle waiting has
no deadline. On a fault the child exits, and the supervisor starts a fresh
child that defers enumeration until the next request. This avoids repeated
probing if the hardware is unavailable. That first request pays the full
initialization cost again.

The 30 fps AE setting is a request. Actual preview cadence depends on
lighting, CamX and the consumer. The HAL1 focus mode is fixed from the
app's perspective. The vendor preview template manages continuous focus.
Touch focus, manual controls, other cameras, recording, flash and full
sensor resolution are outside this implementation.

## Build and on-device check

Build the worker on a current host with Android NDK r27 and Python 3
before running the CM10.1 build. Set `ANDROID_NDK_HOME` to the NDK root.
The worker and process-local properties go into the ignored `out/camera`
directory in the device tree. Keep the two files together when copying
to a separate build machine. The selected binary dependencies live in the vendor checkout.

The following check opens the rear camera, receives NV21 callbacks and
decodes a JPEG in RAM and resumes preview. Run only when the
phone is pointed at a suitable test target. No image leaves the phone.

```sh
# From device/lge/timelm with JDK 11 and SDK build-tools 29.0.2
mkdir -p out/camera-check/classes
javac --release 7 -cp "$ANDROID_HOME/platforms/android-29/android.jar" \
    -d out/camera-check/classes tests/framework/TimelmCamera.java tests/framework/TimelmReopen.java
"$ANDROID_HOME/build-tools/29.0.2/dx" --dex \
    --output=out/camera-check/rear.jar out/camera-check/classes
adb push out/camera-check/rear.jar /data/local/tmp/timelm-rear.jar
adb shell 'CLASSPATH=/data/local/tmp/timelm-rear.jar app_process /system/bin TimelmCamera'
# Optional rapid reopen test with one frame per session
adb shell 'CLASSPATH=/data/local/tmp/timelm-rear.jar app_process /system/bin TimelmReopen'
adb shell rm /data/local/tmp/timelm-rear.jar
```

## V60 LAO rev 1.02 validation

The engineering build at `da6c952` passed default make, product and ext4
checks, ARM64 virtual boot, Recovery dry run and on-device partition
readback. The checks below ran after a fresh boot into CM10.1.3. The VM
checks boot and composition only.

| Check | Result |
| --- | --- |
| Camera service | One rear HAL1 device at 90 degrees, available to Gallery2 |
| Lock screen | 7 to 27 successful buffer submissions in two seconds, returned to Keyguard |
| Launcher | 4 to 25 submissions in two seconds, returned to Trebuchet |
| Portrait preview | Rotated 640 × 480 preview centered at x 0–1080 and y 438–1878, preserving the full 4:3 view |
| API 17 capture | First callback in 5329 ms. 31 callbacks in 2997 ms from the first to last. JPEG decoded at 1920 × 1440 with EXIF orientation 6. After restart the first callback took 32 ms and 31 callbacks spanned 3000 ms. |
| Gallery2 capture intent | Shutter issued, one still reported, JPEG callback observed. Canceled from review. The camera directory file list stayed unchanged. |
| Lifecycle | No active camera client after exit. Screen off, wake and slide back to the launcher succeeded. No Gallery2 crash or ANR observed in the final checks. |

The kernel enumerated 25 camera subdevices including five sensor slots,
six CSI PHYs, two actuators, four EEPROMs, OIS, two flash nodes, ISP, ICP,
JPEG, face detection and CPAS. The request manager and sync nodes were
also present. The main sensor streamed, the ICP firmware loaded and OIS
powered up and down. Registration alone does not verify each lens or
peripheral. Photo encoding currently uses the CPU. These tests did not
assess visual quality, stabilization effectiveness or permanent gallery saves.

## Separate vendor image and preview queue

The V60 LAO rev 1.02 ran the system from `0a753b3` and the installer
from `6c71cbe` with vendor branch `00e1954`. Only the Recovery mapper
changed during repackaging. The three partition images were identical
to the checked build. Recovery verified all three installed hashes.
After boot, all 225 files in the mounted EROFS matched the device lists.
The camera service ran without the former loop1 mapping.

The original eight-buffer experiment delivered 31 application callbacks
in 2,997 ms. Temporary instrumentation showed a shutter event about
every 33 ms while synchronous camera3 submissions blocked the socket
thread across multiple frames. Four outstanding buffers let the thread
service each preview request. This limit is specific to the tested
single-stream 1920 × 1440 configuration.

| Post-install check | Result |
| --- | --- |
| Gallery2 preview | Queue counter increased from 19 to 80 in the two-second sample, then returned to the launcher and released the device |
| API 17 first callback | 5,305 ms |
| NV21 preview | 31 callbacks over 1,000 ms, or 30 frame intervals per second |
| Capture | 1920 × 1440 JPEG decoded in memory with the requested orientation |
| Preview after capture | First frame in 2 ms, 31 callbacks over 985 ms |
| Release | No active client and the arm64 listener remained running |

Cold-start profiling on the same phone attributed about 4.9 seconds to
the module camera-count call and about 0.2 seconds to stream setup.
The original queue change left the per-client process lifecycle intact.

## Provider reuse measurements

During initial on-device testing, pre-enumeration used about 145 MiB RSS.
After capture the resident child used about 171 MiB with 49 file descriptors
and 24 threads. Four independent preview, JPEG and resume runs gave first
callbacks in 353, 352, 346 and 345 ms. Twelve back-to-back opens gave a
405.5 ms median. Driver logs showed power-down after close. Forcing the
idle test child to exit exercised the fallback path. The next open took
5,248 ms, and the following open took 356 ms.

These measurements cover the interval from Camera.open to the first NV21
callback. They exclude application startup and the work moved to boot.

### Installed build 4810a60

The default build passed the product, VM boot, virtual HWC and Recovery
checks. Recovery replaced boot and system and verified the unchanged vendor
extent. After the reboot, kernel logs showed a short S5KGW1 probe and
power-down before the first client. CameraService reported a closed
device. The waiting child used 147,280 KiB RSS.

| Check | Result |
| --- | --- |
| First API 17 open after boot | 375 ms from open to first callback, previously 5,305 ms |
| Preview and capture | 31 frames in 995 ms, 1920 × 1440 JPEG decoded, preview resumed in 2 ms |
| Twelve immediate reopens | 408 ms median, 354–419 ms range |
| Lock-screen camera | 60 buffer submissions in a two-second sample, returned to Keyguard |
| After close | Sensor powered down, 49 descriptors, 24 threads, 174,664 KiB RSS in the child |

## Standalone camera on ColorOS

The V60 LAO rev 1.02 ran device tree `ab9f848` with the shared vendor
inputs from `fc231c6`. Recovery verified the three partition hashes.
PackageManager resolved the desktop alias and four photo intents to
`/system/app/Camera.apk` without a duplicate Gallery2 camera target.

| Check | Result |
| --- | --- |
| API 17 open to first preview callback | 383 ms |
| Twelve consecutive reopens | 414.0 ms median |
| In-memory capture | 1920 × 1440 JPEG decoded with 90° EXIF orientation |
| First callback after capture | 8 ms after restarting preview |
| Desktop, still and secure preview | 60, 61 and 60 submissions in separate two-second samples |

The first secure check lost focus. A second run from Keyguard opened
SecureCameraActivity, submitted preview buffers and released the device.
The callback timings measure the camera API with the provider running.
The checks did not measure icon-to-preview latency or verify a gallery save.
