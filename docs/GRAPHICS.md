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

## V60 validation

Build 79844cd ran at 1080 × 2460 and 480 dpi. The release passed the VM check, checksum verification and active-slot readback. SurfaceFlinger, Trebuchet and Settings mapped libGLES_timelm. SystemUI used the platform renderer. The layer tests passed for both 16-bit and 32-bit inputs, all four orientations, row padding, crop and coverage.

| Measurement | Result |
| --- | --- |
| Settings from Trebuchet, 3 opens | 23 client intervals, median 16.63 ms, p95 16.67 ms |
| Home, 3 returns | 75 client intervals, median 16.63 ms, p95 16.65 ms |
| Interval before the first Home client frame | 69.5–85.1 ms |
| SDE during those transitions | 188 direct, 188 releases, 18 copies, 958 reuses, 224 async commits, 0 errors |
| USB input during transitions | 1.55 W mean over 40 samples, peak battery temperature 28.7 °C |
| Trebuchet drag trial, 8 seconds | 300 plane intervals, median 16.28 ms, p95 40.82 ms, 115 above 25 ms, 1.80 W mean USB input |
| Settings rotation | 12 acknowledgements with stable PIDs. 33 observed states, 2 sampled client states and 0 near-black samples |
| RGB565, RGBX8888 and accelerated 32-bit palette | 7/7 colors and 16/16 gray levels in each mode |

The short transition sample excludes the Home handoff. The workspace trial still includes long gaps. The panel ran at 60 Hz on external power with a full battery. These observations do not establish sustained frame rate or unplugged battery life.
