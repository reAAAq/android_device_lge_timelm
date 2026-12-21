# Rear camera on API 17

The Android camera service loads `camera.timelm.so` from `/system/lib/hw`.
This HAL1 module exposes the rear sensor as ID 0, with a 90 degree mount.
It queues RGBA buffers to the framework preview window and supplies NV21
to applications that request preview callbacks. A still request obtains a
1920 × 1440 frame from the same stream. The module encodes JPEG with
libjpeg, embeds the requested EXIF orientation and resumes when the caller
restarts preview. JPEG quality and rotation are configurable.

## Device requirements

The reference LAO slot A layout has a matching read-only `vendor_a` and
Android 16 `system_b` runtime. The camera launcher verifies the known
super metadata block and loop offset before mounting the latter read-only
with journal replay disabled. The metadata check identifies the partition
layout only. Replacing either OS runtime may break this ABI. The paired
installer updates A only. Keep the working B runtime in place.

The launcher uses a private mount namespace. Camera nodes exist with
camera-only permissions inside it. Other namespaces retain their original
device permissions. The service drops to the camera UID and accepts
only the media UID on an init-owned socket. The service never exports
a TCP listener or a file-based image interface.

Each session loads the device's existing Kona camera module in a separate
arm64 process. It uses the QTI allocator, waits on release fences and
reads the supplied Y, Cb and Cr plane layouts. Only the S5KGW1 sensor
module is visible during selection. Other sensor drivers remain in the
kernel. The worker returns the latest 640 × 480 preview or a full stream
frame on request. After camera3 flush and close the child exits without
running vendor process destructors.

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
to a separate build machine. Proprietary libraries stay on the phone.

The following check opens the rear camera, receives preview frames and
textures, decodes a JPEG in RAM and resumes preview. Run only when the
phone is pointed at a suitable test target. No image leaves the phone.

```sh
# From device/lge/timelm with JDK 11 and SDK build-tools 29.0.2
mkdir -p out/camera-check/classes
javac --release 7 -cp "$ANDROID_HOME/platforms/android-29/android.jar" \
    -d out/camera-check/classes tools/diagnostics/RearCameraCheck.java
"$ANDROID_HOME/build-tools/29.0.2/dx" --dex \
    --output=out/camera-check/rear.jar out/camera-check/classes
adb push out/camera-check/rear.jar /data/local/tmp/timelm-rear.jar
adb shell 'CLASSPATH=/data/local/tmp/timelm-rear.jar app_process /system/bin RearCameraCheck'
adb shell rm /data/local/tmp/timelm-rear.jar
```
