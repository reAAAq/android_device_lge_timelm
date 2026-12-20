# CM10.1 graphics on timelm

## Current rendering policy

The product builds Android 4.2.2 libhwui and its JNI bindings. A device
[javac wrapper](../compat/graphics/hwui-javac) adds the selection logic to
a temporary copy of GLES20Canvas during compilation. This changes the
generated framework on the device. The platform checkout stays clean.
The decision is local to each app after the Zygote fork. Keep it in sync
with the [EGL loader](../compat/graphics/egl-routing.h).

| `debug.timelm.hwui` | Eligible processes |
| --- | --- |
| `off` | Software Canvas, default when no GPU runtime is packaged |
| Numeric app UID | That app UID in 10000–19999 |
| `home` | Trebuchet |
| `ui` | Trebuchet, SystemUI and Settings |
| `apps` | UIDs 10000–19999 and Settings, default with the GPU runtime |

An app still needs to request hardware acceleration and be able to access
the render socket. The loader checks the process name for Settings under
UID 1000. Its worker drops to UID 9999. System server and SurfaceFlinger
remain on the software driver. ImageWallpaper retains the Canvas path.
The separate `debug.timelm.gpu` override can select an app UID or `apps`
for direct GL trials independently of HWUI. Leave it unset or `off` during
HWUI comparisons. Restart the relevant process after changing either value.

The ARMv7 EGL client forwards commands to an ARM64 worker running Mesa
Zink and Turnip on Adreno 650. Window resize invalidates old buffer imports.
The worker waits for a KHR fence before KGSL cache handoff, falling back
to glFinish. This wait still serializes handoff. Only the implemented
extensions are exposed to HWUI. Windows use full redraws.

## Composition

See [the runtime guide](BUILD.md#runtime-design) for the HWC 1.1, mixed
and client paths. A premultiplied band over the implicit black background
can count as opaque only when it is disjoint from all lower content.
This lets the status bar qualify without hiding anything beneath it.
The DPU backend retains unchanged snapshots across consecutive commits
when the buffer generation and source geometry match. Changed content
still incurs a CPU copy. FramebufferSurface reserves three buffers so
EGL can dequeue before HWC presents the next target.

## Incremental build checks

The runtime must rebuild all seven renderer-dependent JNI units when
enabling HWUI. The three View objects provide the renderer. Bitmap, Path,
Shader and ColorFilter use the corresponding HWUI resource finalizers.
With stale software-only objects, destroying a Java bitmap can free pixels
still referenced by a display list. The product checker verifies the
finalizers and bitmap recycling imports in libandroid_runtime.

An all-overlay flip releases the previous framebuffer. When a rotation
holds a mixed scene, gralloc copies the current client target to the
replacement slot and rebinds it below the same overlays. Keep the rotation
and buffer-lock checks in the [hardware probe procedure](../tests/README.md#hardware-composition-and-rotation).

## Original software baseline

The remaining measurements in this section describe the J-series build.
### Who renders a frame

* The product builds without HWUI. The view hierarchy runs in the application
  and the ordinary Canvas rasterizes on the CPU. A manifest requesting hardware
  acceleration cannot supply a missing renderer. The SystemUI wallpaper selects
  its Canvas path at build time.
* The [loader policy](../compat/graphics/egl-routing.h) chooses one EGL driver
  in a process. The default is libagl. For a controlled GLES trial, choose the
  test application's numeric UID via `debug.timelm.gpu` before starting it.
  Only UIDs 10000 through 19999 with socket access qualify. Stop the process
  and restore the property afterwards. Do not route system processes through
  the app bridge.
* An opted-in 32-bit GLES client talks to an ARM64 worker. The worker runs
  Mesa Zink over Turnip on the Adreno 650. The [window adapter](../gpu/window/window.c)
  rotates three slots, waits for the acquire fence and queues a completed
  frame. The worker uses `glFinish` before handing back a native frame.
  This still serializes the producer and consumer.

### How it reaches the panel

SurfaceFlinger consumes application buffers from BufferQueue. The
[HWC 0.1 module](../hardware/display/hwcomposer.cpp) either promotes the
whole stack or returns every layer to the framebuffer path.

* Up to four eligible layers can use the DPU. The
  [planner](../hardware/display/layers.cpp) checks crops, transforms, blend
  modes and complete opaque coverage. The [backend](../hardware/display/dpu.cpp)
  tests the atomic KMS plan and takes CPU snapshots into the next bank of
  display buffers before committing it. Sharing a GPU render target does not
  remove this copy.
* Otherwise PixelFlinger composites the layers on the CPU and the display
  scans a single RGBX framebuffer with a 1088-pixel stride. Both paths drive
  the same 1080 x 2460 panel. The API 0.1 adapter uses the 60 Hz VSyncThread.
  The nominal refresh budget is 16.67 ms.

### Reproduction

At the Android root, run `device/lge/timelm/tests/app/build canvas`.
Install `out/timelm-canvas.apk`. Leave the navigation
bar visible. Each run requests acceleration and logs the actual Canvas type
with the tag `TimelmCanvas`. Run the following on the phone from the directory
containing the native display probes. Repeat with `fullscreen=true`.

```sh
fullscreen=false
package=org.cyanogenmod.timelm.canvas
am force-stop "$package"
am start -W -n "$package/.CanvasProbe" --ez fullscreen "$fullscreen"
sleep 2
dumpsys SurfaceFlinger | grep timelm
./display-cadence 6
dumpsys SurfaceFlinger | grep timelm
./display-planes
am force-stop "$package"
```

Compare counter differences within one run. The cadence probe polls CRTC
framebuffer IDs. Exclude its first observation, which lacks a preceding frame.
This measures observed scanout changes. It cannot measure input latency, count
identical refreshes or distinguish pauses in a gesture from a dropped frame.

### On-device measurements

Measured on LAO rev 1.02 using system build `3e17b1c`, with the default 480 dpi
and the original kernel. The launcher and Settings trials used four pairs of
opposing ADB swipes over eight seconds. All other windows ran continuously
for six seconds after a two-second warm-up. Values include idle gaps between
gestures. The different workloads are not a GPU speedup benchmark.

| Workload | Observed intervals | Median (ms) | p95 (ms) | Composition |
| --- | ---: | ---: | ---: | --- |
| Trebuchet, horizontal swipes | 228 | 33.81 | 37.41 | CPU |
| Settings, vertical swipes | 221 | 16.10 | 33.72 | CPU |
| Animated Canvas, status visible | 360 | 16.07 | 17.85 | CPU |
| Animated Canvas, status hidden | 360 | 16.64 | 16.66 | Two DPU planes |
| Vista ES 1, fast mode | 360 | 16.64 | 16.66 | Three DPU planes |
| Vista ES 2, fast mode | 360 | 16.64 | 16.65 | Three DPU planes |

For home and Settings the respective increments in the HWC `software` and
`stack` counters were 228/228 and 221/221. There were no extra skip, region,
geometry, DPU commit or hardware error counts. In portrait, all visible
application and wallpaper pixels started at y=75. The non-opaque status bar
alone occupied [0,75). Navigation covered [2316,2460). With no opaque base
under the top band, the coverage sweep rejected the entire stack. Neither
case included rotated RGB565 content, the other stack rejection condition.
The two earlier launcher medians were 33.77 and 33.83 ms.

The same eight-second launcher test on the final system build `2a590b1`
produced 208 observed intervals with a median of 33.82 ms and p95 of
37.40 ms. The software counter rose from 1035 to 1243 and the stack
counter from 989 to 1197. DPU commits stayed at 69, with zero DPU errors.
SurfaceFlinger used 514 CPU ticks and Trebuchet 231 over this interval.
This confirms the previous behavior after the Bluetooth-only runtime change.

The same Canvas APK kept navigation visible and reported
`Canvas.isHardwareAccelerated() == false` in both modes. With the status
bar visible, SurfaceFlinger consumed 369 CPU ticks. Without it the process
consumed 204 ticks, about 45% less. Application CPU ticks changed from 233
to 242. Counts are differences in utime + stime from each process's
`/proc/PID/stat` around the same six-second window, including sampling
overhead. The status-bar test isolates composition eligibility, not the cost
of rendering a particular launcher page. No power saving is inferred.

The ES 2 worker mapped Mesa Gallium and the freedreno Vulkan ICD and held
`/dev/kgsl-3d0`. In four further ES 2/1 start-stop cycles the app worker
exited each time and the parent returned to five open descriptors. This is
a short lifecycle check.

### HWUI feasibility

A separate output overlay compiled `libhwui` and `libandroid_runtime` with
`USE_OPENGL_RENDERER=true`. Force a rebuild of the three JNI objects for
GLES20Canvas, GLES20DisplayList and HardwareRenderer when toggling this
flag. A relink alone reused the stub implementations in the incremental
build. The rebuilt runtime had a dependency on libhwui and 37 imported
uirenderer symbols. These libraries were not installed on the device.

Of 73 distinct GL imports from libhwui, the bridge exported 65 directly.
The other eight were framebuffer discard, QCOM tile begin/end, three debug
marker functions and two debug label functions. The platform GLES wrapper
sits between HWUI and the driver. The optional paths are extension-gated.
Check the advertised extension string against working calls before enabling
them. A symbol match alone cannot demonstrate rendering correctness.

Start the Canvas probe with `--ez egl true` to request the API 17 ES 2
RGBA8888 window configuration. With the default software driver, neither
request matched. With the test UID routed to libGLES_timelm, a normal
window matched and a preserved-swap window did not. HardwareRenderer has
a full-frame retry for this case. Canvas remained software in both runs.
