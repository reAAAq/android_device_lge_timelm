# Adreno and SDE on API 15

The port follows the [CM10.1 implementation](https://github.com/reAAAq/android_device_lge_timelm/tree/e5e76ab). All integration lives under the device tree. The build generates private compiler inputs for a few API 15 objects under the output directory. Keep the platform sources and the external kernel unchanged.

## Frame ownership

1. The optional ARM32 EGL client connects to the ARM64 renderer over a local socket. The render process imports tagged linear ION buffers and fences the final KGSL write. The Zink patch closes temporary descriptors when implicit synchronization is unavailable.
2. With the runtime staged, `debug.timelm.hwui=apps` enables HWUI in eligible app processes. UID 1000 uses an explicit allowlist. Settings and SurfaceFlinger have separate workers running as nobody. SystemUI under that UID keeps the software path. SurfaceFlinger selects its GLES1 session via `debug.timelm.sf=gpu` when KGSL and the listener are available. Without the hardware the VM uses Android's software EGL.
3. HWC 0.1 can promote a complete scene or a contiguous group of top layers. For a mixed scene, the framebuffer post inside `eglSwapBuffers` submits the GPU client target below the promoted layers. Three framebuffer slots cover rendering, scanout and handoff. A temporary rotation mask can hold the previous presentation.
4. SDE imports eligible layer descriptors through PRIME. Crop and destination coordinates stay separate. Unsupported buffers use staging or client composition. Full DPU updates may queue one nonblocking flip. A completion worker waits for the KMS event before signalling release. A failed submission retains the previous front buffer.
5. API 15 lacks the HWC 1.1 release-fence slots. The gralloc module supplies a duplicate of the outgoing KGSL fence to SurfaceTexture. Dequeue waits outside the queue mutex. The API 15 ABI also has no HWC 1.1 VSYNC callback. Flip completion and framework animation scheduling remain separate.

## Reproduce the checks

Build the product, stage the patched GPU runtime and run the default full make again. Use the branch's [build guide](BUILD.md) for packaging. Run `tools/check-product.py` on the product directory and `tools/check-display-log` on the completed VM console log. The VM covers software fallback and buffer ownership. Use hardware for DPU, KGSL and power measurements.

Build `board9.jar` with `tests/build-api15`. Compile display-cadence, display-planes, display-rotation and display-palette as static AArch64 programs using `-Ihardware/display/drm`. Put them in one writable directory on the engineering device with the jar and the shell scripts in [tests/display](../tests/display).

- From an unlocked workspace run `sh transitions 3` and save stdout. Run `python3 tests/display/transition-report.py TRACE` on the host. It separates the first contiguous client burst from the boundary intervals. Missing phases invalidate that metric. The CRTC probe sees changes to the primary framebuffer ID. It cannot measure every extra overlay update.
- Run `sh launcher-bench bench` on a workspace with a translucent plane. Pull bench.cad and bench.pwr together for `python3 tests/display/report.py bench.cad`. The run includes input pauses and page settling.
- From Settings run `sh rotation-check`. It restores the initial rotation settings and checks the original PIDs and all three framebuffer IDs. Near-black sampling covers client frames only.
- Build the separate test APKs with `tests/display/palette/build` and `tests/display/palette/build canvas`. For a 32-bit accelerated palette pass `--ei bits 32 --ez hwui true`. Pass `client` as the second argument to display-palette only for a full client target.

In SurfaceFlinger dumps, compare deltas for `direct`, `released`, `copied`, `reused` and `async`. A layer can remain live at the end of a run. A direct layer and a staged layer may appear in the same frame. USB readings include panel, SoC and charging load. They cannot isolate GPU power.

## MIUI V4 integration

The PatchROM SystemUI APK supplies its own ImageWallpaper. It uses
ActivityManager.isHighEndGfx independently of the View renderer and can
request an ES2 context in a software-only UID 1000 process. The device
javac wrapper selects the low-end graphics policy for the SystemUI
process. This also applies to other calls to that method in the same
process. It leaves the global graphics property unset. MiuiHome, Settings
and SurfaceFlinger can continue to use the GPU. The prebuilt APK and
platform source checkout stay untouched.

The default 720 × 1640 profile uses 320 dpi. The compositor translates
both endpoints of the layer rectangle to the 1080 × 2460 panel. The source
rectangle and buffer stride stay in logical pixels. For the client target
check scaledPrimary, scaleFailed and nativeCopies. A single native copy
can occur during initial mode setting. Scaled overlays can also be active
without increasing the scaledPrimary counter.

Run `miui/verify/phone SERIAL` on the real device. Check the system log
for wallpaper initialization exceptions even if the process still has a
PID. A crash dialog can leave that process alive. On TCG, keep the virtual
machine awake through the widget broadcast and the final checks.
A wake lock alone was insufficient on this virtual board. For the VM
run only, the test runner appended a separate initramfs entry, invoked
the original /init and bound a temporary file over /sys/power/state
once the VM marker appeared. The recorded request was mem. This test
covers launcher readiness and the software display path. It cannot
validate suspend or wake. The phone image contains no such helper.
